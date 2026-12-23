#ifndef HEF_STATUS_H
#define HEF_STATUS_H

#include <stdint.h>

#define HEF_STATUS_ABI 1u
#define HEF_STATUS_SCALE 1u
#define HEF_STATUS_FIRE 2u /* target_scale is fire buildup, 1..1000. Native duration. */
#define HEF_STATUS_CUSTOM 3u /* Consumer callback receives strength and duration. */
typedef uint64_t HefStatusId; /* HEF only. Zero is invalid. Never pass to game status functions. */

typedef struct HefStatusDef {
    uint32_t size, kind;
    const char *name; /* namespace/key, 3..95 lowercase ASCII bytes. Copied on registration. */
    float target_scale; /* multiplier of original XYZ, 0.5..1.5 */
    float ramp_seconds; /* time in each direction, 0.1..60 */
    float hold_seconds; /* 0..60 */
    int (*apply)(uint32_t entity, float strength, float seconds, void *user);
    void *user;
} HefStatusDef;

/* Stationary fields, game thread only. Coordinates are world metres (Z up).
   A hazard is spherical. A ground patch is a cylinder around the supplied
   contact point. Supply exactly one payload. Custom callbacks run per pulse.
   Zero lifetime means until cancelled or mission end for hazards only. */
#define HEF_HAZARD 1u
#define HEF_GROUND 2u
#define HEF_PLAYERS 1u
#define HEF_OTHER_RECEIVERS 2u
#define HEF_OUTLINE 1u
#define HEF_FEET 2u
#define HEF_MOVING 4u
#define HEF_COIL 8u
#define HEF_TOGGLE 16u
#define HEF_LOCAL_PLAYER 4u /* Custom field, local avatar only. */
typedef uint64_t HefFieldId;
typedef struct HefFieldDef {
    uint32_t size, kind, targets, native_status;
    HefStatusId custom_status;
    float radius, half_height, lifetime, interval, buildup;
} HefFieldDef;

/* Register during mod init for inclusion in the editor catalogue. Later
   registrations work for gameplay only. Other calls use the game thread.
   One active scale status per local avatar. Switching preserves the baseline. */
/* Local session inventory only. Game thread only. No peer or backend requests. */
enum { HEF_COMMON, HEF_RARE, HEF_SUPER };
enum { HEF_SAMPLE_READ, HEF_SAMPLE_ADD, HEF_SAMPLE_SET, HEF_SAMPLE_SPEND };
enum { HEF_SAMPLE_OK=1, HEF_SAMPLE_UNAVAILABLE=0, HEF_SAMPLE_RANGE=-1,
       HEF_SAMPLE_UNVERIFIED=-2, HEF_SAMPLE_STALE=-3 };
typedef struct HefSamples { uint32_t count[3]; } HefSamples;

typedef struct HefSampleJournal {
    uint32_t size,add_hook,remove_hook,storage,entries;
    uint32_t startup; /* 0 waiting, 1 ready, 2 failed/blocked */
    uint32_t current[3];
    uint64_t earned[3],spent[3];
    uint64_t awarded[3],credited[3],uncredited[3];
    uint32_t pending,enabled;
} HefSampleJournal;
typedef struct HefStatusApi {
    uint32_t size, abi;
    HefStatusId (*register_status)(const HefStatusDef *def); /* 0 on conflict or error */
    int (*apply_self)(HefStatusId id); /* 1 on success */
    HefStatusId (*active_self)(void);
    int (*cancel_self)(HefStatusId id); /* 1 if the matching active status was removed */
    int (*apply_target)(HefStatusId id, uint32_t entity); /* custom callback, host game thread */
    /* Check size before using these additions on older providers. */
    HefFieldId (*place_field)(const HefFieldDef *, const float position[3]);
    int (*cancel_field)(HefFieldId);
    int (*self_position)(float out[3]);
    /* Opt in to a local wireframe until this ground field expires. */
    int (*outline_ground)(HefFieldId);
    uint32_t (*local_entity)(void);
    uint64_t (*register_field)(const char *,const HefFieldDef *,unsigned flags);
    HefFieldId (*place_shared)(uint64_t key,const float p[3]);
    int (*at_feet)(uint64_t key);
    int (*destructible)(uint64_t key,uint32_t force,uint64_t model);
    int (*allow_self)(HefStatusId);
    int (*request_self)(HefStatusId,int cancel);

    /* expected is the prior balance of tier for writes. Never retry UNVERIFIED blindly. */
    int (*samples)(unsigned op,unsigned tier,uint32_t value,uint32_t expected,HefSamples *out);
    /* Reserved for compatibility. Returns -4. Use samples and sample_journal. */
    int (*samples_persistent)(unsigned,unsigned,uint32_t,uint32_t,HefSamples*);
    int (*sample_journal)(HefSampleJournal*);
    int (*sample_enable)(int enabled); /* Session-only framework switch, default on. */
    /* Game thread. Publish native war feed registrations in memory.
       Return 1 on registry update (live Dispatches only, Effects staged), 0 on failure. IDs >=90000. NULL text or zero
       stratagem removes that record. published is war seconds, or zero for current native war time. */
    int (*dispatch)(uint32_t id,uint32_t published,const char *utf8);
    int (*planet_stratagem)(uint32_t id,uint32_t planet,uint32_t stratagem,uint32_t uses);
    /* Visual only. Native localization keys, UINT32_MAX for all planets.
       Pass title=0 to unregister. Appears on next native list rebuild, space permitting. */
    int (*planet_card)(uint32_t id,uint32_t planet,uint32_t title,uint32_t description);
    /* Visual card text is copied. icon is a loaded native GUI resource hash.
       NULL title removes. Rebuild the native planet list to refresh. */
    int (*planet_card_text)(uint32_t id,uint32_t planet,const char *title,const char *description,uint64_t icon);
    /* Bind an existing CUSTOM status to a registered card. Refreshed each second
       on the local mission avatar. Handler gets seconds=0 on removal, death or
       leaving the mission, and must undo its effect then. status=0 unbinds.
       Host registrations and settings control joiners through periodic snapshots.
       Every participant must register the same card/status IDs and run the consumer. */
    int (*planet_card_status)(uint32_t card,HefStatusId status);
} HefStatusApi;
typedef const HefStatusApi *(*HefGetStatusApi)(uint32_t abi);

#if defined(_WIN32) && !defined(HEF_PROVIDER)
#include <windows.h>
#include <psapi.h>
/* HellForge can rename staged DLLs. Retry after startup if this returns NULL. */
static inline const HefStatusApi *HefFindStatusApi(void)
{
    HMODULE modules[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)
        || bytes > sizeof modules) return NULL;
    const HefStatusApi *result = NULL;
    for (DWORD i = 0; i < bytes / sizeof(HMODULE); ++i) {
        HefGetStatusApi get = (HefGetStatusApi)(uintptr_t)GetProcAddress(modules[i], "hef_get_status_api");
        if (!get) continue;
        const HefStatusApi *api = get(HEF_STATUS_ABI);
        if (result || !api || api->size < sizeof(*api) || api->abi != HEF_STATUS_ABI ||
            !api->register_status || !api->apply_self || !api->active_self || !api->cancel_self) return NULL;
        result = api;
    }
    return result;
}
#endif
#endif
