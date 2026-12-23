#include <math.h>
#include "grow.h"
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "hellforge_mod.h"
#include "status_editor.h"
#define HEF_PROVIDER
#include "hef_status.h"

typedef struct {
    HefStatusId id;
    char name[96];
    HefStatusDef def;
    double settings[3];
} Registered;

typedef struct {
    const Registered *status;
    uint32_t avatar, unit;
    float original[4], from, factor;
    double elapsed;
    int reported;
    double settings[3];
} Instance;

static const HfApi *hf;
static HfMod *owner;
/* Pointers held by live instances remain valid as registrations grow. */
static Registered **registry;
static unsigned registry_capacity;
static SRWLOCK registry_lock = SRWLOCK_INIT;
static int catalog_read;
static size_t count;
static Instance active;
static uint32_t local_avatar;
static int ready;
static HfFn_EntityDescriptor descriptor;
static HfFn_UnitFromHandle resolve;
static HfFn_UnitLocalScale get_scale;
static HfFn_UnitSetLocalScale set_scale;
static HfFn_UnitLocalPose get_pose;
static HfFn_UnitLocalPosition get_position;
static HfFn_UnitSetLocalPose set_pose;

/* Older SDK 20 loaders can omit names that their engine table exposes.
   Validate the documented table entry against the reviewed function bytes. */
static HfFn_UnitLocalScale engine_scale_reader(void)
{
    if (!hf->global || !hf->code_matches) return NULL;
    HfEngineApi *engine=hf_global_EngineApi(owner);
    uintptr_t table=0, function=0;
    if (!engine || hf->read((uintptr_t)&engine->unit,&table,8) || !table ||
        hf->read(table+0x10,&function,8) || !function) return NULL;
    const char *pin="40 53 48 83 EC 20 48 63 DA E8 D2 13 EA FF 48 8B C8 4C 8B 00 41 FF 90 E8 00 00 00 48 8B CB 48 C1";
    if (!hf->code_matches(function,pin)) {
        hf->log(owner,"HEF engine scale reader rejected: code differs from reviewed signature");
        return NULL;
    }
    hf->log(owner,"HEF resolved scale reader from verified EngineApi Unit entry");
    return (HfFn_UnitLocalScale)function;
}
static int using_network_record;

static Registered *lookup(HefStatusId id)
{
    for (size_t i = 0; i < count; ++i)
        if (registry[i]->id == id) return registry[i];
    return NULL;
}

/* FNV-1a over the key only, stable across registration orders. Reserve the
   upper half of uint64_t for HEF so IDs cannot be mistaken for game slots. */
static HefStatusId key_id(const char *name)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    int slash = 0;
    if (!name) return 0;
    for (size_t i = 0; i < sizeof(((Registered*)0)->name); ++i) {
        unsigned char c = name[i];
        if (!c) return slash && name[i-1] != '/' ? hash | (UINT64_C(1) << 63) : 0;
        if (c == '/') {
            if (!i || name[i-1] == '/') return 0;
            slash = 1;
        } else if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') &&
                   c != '-' && c != '_' && c != '.') return 0;
        hash = (hash ^ c) * UINT64_C(1099511628211);
    }
    return 0;
}

static HefStatusId register_locked(const HefStatusDef *d)
{
    if (!d || d->size < offsetof(HefStatusDef,apply) ||
        (d->kind != HEF_STATUS_SCALE && d->kind != HEF_STATUS_FIRE && d->kind != HEF_STATUS_CUSTOM) ||
        !(d->target_scale >= (d->kind==HEF_STATUS_FIRE?1:d->kind==HEF_STATUS_CUSTOM?0:0.5f) &&
          d->target_scale <= (d->kind==HEF_STATUS_FIRE?1000:d->kind==HEF_STATUS_CUSTOM?1000.0f:1.5f)) ||
        !(d->ramp_seconds >= 0.1f && d->ramp_seconds <= 60) ||
        !(d->hold_seconds >= 0 && d->hold_seconds <= 60)) return 0;
    if(d->kind==HEF_STATUS_CUSTOM && (d->size<sizeof(*d) || !d->apply))return 0;
    HefStatusId id = key_id(d->name);
    if (!id) return 0;
    const Registered *prior = lookup(id);
    if (prior) {
        if (!strcmp(prior->name, d->name) && prior->def.kind == d->kind &&
            (d->kind!=HEF_STATUS_CUSTOM || (prior->def.apply==d->apply && prior->def.user==d->user)) && prior->def.target_scale == d->target_scale &&
            prior->def.ramp_seconds == d->ramp_seconds && prior->def.hold_seconds == d->hold_seconds)
            return id;
        return 0;
    }
    if (!grow_rows((void**)&registry,&registry_capacity,(unsigned)count+1,sizeof *registry,HEF_STATUS_LIMIT)) return 0;
    Registered *entry = calloc(1,sizeof *entry);
    if(!entry)return 0;
    registry[count++]=entry;
    entry->id = id;
    strcpy(entry->name, d->name);
    memset(&entry->def,0,sizeof entry->def);
    memcpy(&entry->def,d,d->size<sizeof(*d)?d->size:sizeof(*d));
    entry->def.name = entry->name;
    entry->settings[0] = d->target_scale;
    entry->settings[1] = d->ramp_seconds;
    entry->settings[2] = d->hold_seconds;
    return id;
}

static HefStatusId register_status(const HefStatusDef *d)
{
    AcquireSRWLockExclusive(&registry_lock);
    size_t before = count;
    HefStatusId id = register_locked(d);
    int added = before != count, late = catalog_read;
    ReleaseSRWLockExclusive(&registry_lock);
    if (!id) hf->log(owner, "HEF registration rejected (invalid, conflicting or registry full)");
    else if (added) hf->log(owner, "HEF registered %s id=0x%016llx %s", d->name,
            (unsigned long long)id, late ? "after editor snapshot (gameplay only)" : "before editor snapshot");
    return id;
}

unsigned HefStatusSnapshot(HefStatusEntry *out)
{
    AcquireSRWLockExclusive(&registry_lock);
    catalog_read = 1;
    unsigned n = (unsigned)count;
    for (unsigned i = 0; i < n; ++i) {
        out[i].id = registry[i]->id;
        strcpy(out[i].name, registry[i]->name);
        out[i].kind = registry[i]->def.kind;
    }
    n+=HefFieldSnapshot(out+n);
    ReleaseSRWLockExclusive(&registry_lock);
    return n;
}

/* These offsets identify HEF fields only. They are never game addresses. */
static int field_index(const HfField *field)
{
    if (!field || !field->component || strcmp(field->component, HEF_STATUS_COMPONENT) ||
        field->type != HF_TYPE_F32 || field->size != 4 ||
        field->offset < 4 || field->offset > 12 || field->offset % 4) return -1;
    return field->offset / 4 - 1;
}

static double default_value(const Registered *r, int i)
{
    return i == 0 ? r->def.target_scale : i == 1 ? r->def.ramp_seconds : r->def.hold_seconds;
}

int HefStatusGet(HfRef ref, const HfField *field, HfLiveValue *out)
{
    if(field && field->component && !strcmp(field->component,HEF_FIELD_COMPONENT))return HefFieldGet(ref,field,out);
    int i = field_index(field);
    if (i < 0 || !out) return 0;
    AcquireSRWLockShared(&registry_lock);
    const Registered *r = lookup(ref);
    if (r) *out = (HfLiveValue){HF_F32(r->settings[i]), HF_F32(default_value(r,i)), "hade.hef"};
    ReleaseSRWLockShared(&registry_lock);
    return r ? HF_APPLIES_NOW : 0;
}

int HefStatusSet(HfRef ref, const HfField *field, const HfValue *value)
{
    if(field && field->component && !strcmp(field->component,HEF_FIELD_COMPONENT))return HefFieldSet(ref,field,value);
    static const double low[] = {0.5, 0.1, 0}, high[] = {1.5, 60, 60};
    int i = field_index(field);
    if (i < 0 || (value && value->type != HF_TYPE_F32)) return 0;
    AcquireSRWLockExclusive(&registry_lock);
    Registered *r = lookup(ref);
    if (r && r->def.kind==HEF_STATUS_SCALE && value &&
        !(value->number>=low[i] && value->number<=high[i])) r=NULL;
    if (r && r->def.kind==HEF_STATUS_FIRE && value &&
        (i!=0 || !(value->number>=1 && value->number<=1000))) r=NULL;
    if (r && r->def.kind==HEF_STATUS_CUSTOM && value &&
        (i>1 || !(value->number>=(i?0.1:0) && value->number<=(i?60:1000))))r=NULL;
    if (r) r->settings[i] = value ? value->number : default_value(r,i);
    ReleaseSRWLockExclusive(&registry_lock);
    return r ? HF_APPLIES_NOW : 0;
}

static int bind_scale(void)
{
    if (!descriptor) descriptor = hf_fn_EntityDescriptor(owner);
    if (!resolve) resolve = hf_fn_UnitFromHandle(owner);
    if (!get_scale) get_scale = hf_fn_UnitLocalScale(owner);
    if (!get_scale) get_scale = engine_scale_reader();
    if (!set_scale) set_scale = hf_fn_UnitSetLocalScale(owner);
    if (!get_scale || !set_scale) {
        get_pose = hf_fn_UnitLocalPose(owner);
        set_pose = hf_fn_UnitSetLocalPose(owner);
    }
    if (!get_scale && !get_pose) get_position=hf_fn_UnitLocalPosition(owner);
    hf->log(owner,"HEF scale mappings: descriptor=%d resolve=%d get=%d set=%d poseGet=%d poseSet=%d",
            !!descriptor,!!resolve,!!get_scale,!!set_scale,!!get_pose,!!set_pose);
    if (!get_scale && !get_pose && !get_position)
        hf->log(owner,"HEF scale blocked: all reviewed local transform readers unavailable");
    return (get_scale || get_pose || get_position) && (set_scale || (get_pose && set_pose));
}

static int read_scale(uint32_t unit, float *out)
{
    const float *p;
    size_t offset;
    if (get_scale) { p=get_scale(unit,0);offset=0; }
    else if (get_pose) { p=get_pose(unit,0);offset=12*sizeof(float); }
    else { p=get_position(unit,0);offset=3*sizeof(float); }
    return p && !hf->read((uintptr_t)p+offset,out,3*sizeof(float));
}

static int write_scale(uint32_t unit, const float *xyz)
{
    if (set_scale) { set_scale(unit,0,xyz); return 1; }
    /* Preserve this frame's rotation and position if only pose access works. */
    _Alignas(16) float pose[16];
    const float *p = get_pose(unit,0);
    if (!p || hf->read((uintptr_t)p,pose,sizeof pose)) return 0;
    memcpy(pose+12,xyz,3*sizeof(float));
    set_pose(unit,0,pose);
    return 1;
}

/* SDK 20 PlayerManager / EntityManager layout for build 25480438. Follow
   HellForge's local peer -> network ID -> entity slot lookup on demand.
   The default layout can move, so require the Helldiver resource and full
   entity + unit identity. Never select an arbitrary player or repair a stale
   handle by substituting a newer generation. */
typedef struct { uint64_t resource; uint32_t avatar, unit; } AvatarRecord;
static int current_record(AvatarRecord *out)
{
    if (hf->size < offsetof(HfApi,global)+sizeof(hf->global) || !hf->global) return 0;
    HfLocalUser *me = hf_global_LocalUser(owner);
    HfPlayerManager *players = hf_global_PlayerManager(owner);
    HfEntityManager *entities = hf_global_EntityManager(owner);
    uint64_t peer;
    uint32_t count, network = 0;
    if (!me || !players || !entities || hf->read((uintptr_t)&me->peer,&peer,8) || !peer ||
        hf->read((uintptr_t)&players->count,&count,4) || count > 4) return 0;
    for (unsigned i=0; i<count; ++i) {
        uint64_t candidate;
        if (hf->read((uintptr_t)players+0x2C8+0x38*i,&candidate,8) || candidate!=peer) continue;
        uint32_t life;
        if (hf->read((uintptr_t)players+0x2E0+0x38*i,&life,4) || life!=3 ||
            hf->read((uintptr_t)players+0x3A8+0x20*i,&network,4)) return 0;
        break;
    }
    struct {uintptr_t buckets; uint32_t capacity, empty, multiplier;} map;
    if (!network || network==0x7FFF || hf->read((uintptr_t)entities+0xF22EC8,&map,20) ||
        !map.buckets || !map.capacity || map.capacity>1048576) return 0;
    for (uint32_t probe=0; probe<map.capacity && probe<4096; ++probe) {
        uint32_t entry[2], slot=(network*map.multiplier+probe)%map.capacity;
        if (hf->read(map.buckets+slot*8,entry,sizeof entry) || entry[0]==map.empty) return 0;
        if (entry[0]!=network) continue;
        if (entry[1]>=1048576 || hf->read((uintptr_t)entities+0xF32F18+24*entry[1],out,sizeof *out)) return 0;
        return out->resource==UINT64_C(0x4D1C334D294DFA97) && out->avatar && out->unit && out->unit!=UINT32_MAX;
    }
    return 0;
}

/* Only when UnitFromHandle is unavailable, use the SDK UnitRegistry
   checks used by HellForge's position poll. Never override a stale result. */
static int valid_handle(uint32_t handle, int trace)
{
    if (resolve) return resolve(handle)!=NULL;
    if (hf->size < offsetof(HfApi,global)+sizeof(hf->global) || !hf->global) return 0;
    HfUnitRegistry *reg = hf_global_UnitRegistry(owner);
    uintptr_t generations, objects, object;
    uint32_t count, index=handle & 0x3FFFFFu, identity;
    uint8_t gen;
    if (trace) hf->log(owner,"HEF using SDK UnitRegistry for handle validation");
    return reg && !hf->read((uintptr_t)&reg->count,&count,4) && index<count &&
        !hf->read((uintptr_t)&reg->generations,&generations,8) && generations &&
        !hf->read(generations+index,&gen,1) && gen==(uint8_t)(handle>>22) &&
        !hf->read((uintptr_t)&reg->objects,&objects,8) && objects &&
        !hf->read(objects+index*8,&object,8) && object &&
        !hf->read(object+8,&identity,4) && identity==handle;
}

static int unit_for(uint32_t avatar, uint32_t *out, int trace)
{
    AvatarRecord row = {0};
    if (using_network_record) {
        if (!current_record(&row)) return 0;
    } else {
        uint8_t *p = descriptor ? descriptor(avatar) : NULL;
        if (!p || hf->read((uintptr_t)p,&row,sizeof row)) {
            if (trace) hf->log(owner,"HEF avatar=%u descriptor %s",avatar,p?"read failed":"absent");
            return 0;
        }
    }
    if (trace) hf->log(owner,"HEF %s event=%u entity=%u resource=0x%016llx unit=0x%08x",
        using_network_record?"local peer":"descriptor",avatar,row.avatar,(unsigned long long)row.resource,row.unit);
    if (row.avatar!=avatar || !row.unit || row.unit==UINT32_MAX || !valid_handle(row.unit,trace)) {
        if (trace) hf->log(owner,"HEF lookup failed: %s",row.avatar!=avatar?"different entity":
            (!row.unit || row.unit==UINT32_MAX)?"no unit":resolve?"UnitFromHandle rejected handle":"registry validation failed");
        return 0;
    }
    *out = row.unit;
    return 1;
}

static int same_unit(void)
{
    uint32_t unit;
    return active.avatar == local_avatar && unit_for(active.avatar, &unit, 0) && unit == active.unit;
}

static void finish(const char *reason)
{
    if (!active.status) return;
    int valid = same_unit();
    if (valid) valid = write_scale(active.unit, active.original);
    hf->log(owner, "HEF %s ended (%s), %s", active.status->name, reason,
            valid ? "original scale requested" : "stale unit, skipped restore");
    active = (Instance){0};
}

static int apply_self(HefStatusId id)
{
    double settings[3];
    AcquireSRWLockShared(&registry_lock);
    const Registered *entry = lookup(id);
    if (entry) memcpy(settings, entry->settings, sizeof settings);
    ReleaseSRWLockShared(&registry_lock);
    if (!entry) return 0;
    if(entry->def.kind==HEF_STATUS_CUSTOM) {
        AvatarRecord current;
        uint32_t avatar=current_record(&current)?current.avatar:local_avatar;
        return avatar && entry->def.apply && entry->def.apply(avatar,(float)settings[0],(float)settings[1],entry->def.user);
    }
    uint32_t state = hf->game_state(owner);
    if (entry->def.kind==HEF_STATUS_FIRE) {
        if (state!=HF_STATE_MISSION || !hf->apply_status) {
            hf->log(owner,"HEF fire requires a hosted mission, state=%u",state);
            return 0;
        }
        AvatarRecord current;
        uint32_t avatar=current_record(&current)?current.avatar:local_avatar;
        if (!avatar) {hf->log(owner,"HEF fire: no local avatar");return 0;}
        HfLimbState health={0};
        if(hf->limb_state && hf->limb_state(owner,avatar,HF_LIMB_CHEST,&health))
            hf->log(owner,"HEF pre-fire chest=%d/%d",health.health,health.max_health);
        HfField damage=HF_FIELD(DamageInfo,standard_damage);
        HfLiveValue value={0};
        if(hf->get_live && hf->get_live(owner,519,&damage,&value))
            hf->log(owner,"HEF native Fire damage519=%.3f base=%.3f",value.now.number,value.base.number);
        HfSession session={0};
        if(hf->session)hf->session(owner,&session);
        if(session.role==HF_SESSION_JOINER){
            HfFn_QueueStatusRequest queue=hf_fn_QueueStatusRequest(owner);
            HfCombatQueues *q=hf->global?hf_global_CombatQueues(owner):NULL;
            uint32_t used;
            if(!queue || !q || hf->read((uintptr_t)&q->status_count,&used,4) || used>=4095)return 0;
            queue(NULL,HF_STATUS_FIRE,avatar,(float)settings[0],avatar,0);
            return 1;
        }
        int result=hf->apply_status(owner,avatar,HF_STATUS_FIRE,(float)settings[0]);
        hf->log(owner,"HEF fire id=0x%016llx avatar=%u native=%u buildup=%.1f result=%d (1 done, 2 requested, 3 waiting, 4 queued, 0 refused)",
                (unsigned long long)id,avatar,HF_STATUS_FIRE,settings[0],result);
        return result==HF_ACT_DONE || result==HF_ACT_REQUESTED || result==HF_ACT_QUEUED;
    }
    if (state!=HF_STATE_MISSION && state!=HF_STATE_SHIP) {
        hf->log(owner,"HEF scale unavailable in state=%u",state);
        return 0;
    }
    if (!bind_scale()) return 0;
    AvatarRecord live;
    int have_live = current_record(&live);
    hf->log(owner,"HEF player lookup: event=%u live=%u liveUnit=0x%08x",local_avatar,
            have_live?live.avatar:0,have_live?live.unit:0);
    if (have_live && live.avatar != local_avatar) {
        hf->log(owner,"HEF refreshed local avatar %u -> %u",local_avatar,live.avatar);
        finish("local player changed");
        local_avatar = live.avatar;
    }
    uint32_t unit;
    if (!active.status) using_network_record = 0;
    if (!local_avatar || !unit_for(local_avatar,&unit,1)) {
        if (active.status || !have_live) {
            hf->log(owner,"HEF %s: no validated current avatar. Switch equipment and retry.",entry->name);
            return 0;
        }
        using_network_record = 1;
        if (!unit_for(local_avatar,&unit,1)) return 0;
    }
    if (have_live && unit != live.unit) {
        hf->log(owner,"HEF unit mismatch with player record 0x%08x, skipped",live.unit);
        return 0;
    }
    if (active.status && (active.unit != unit || active.avatar != local_avatar))
        finish("unit changed");
    if (!active.status) {
        if (!read_scale(unit,active.original)) {
            hf->log(owner,"HEF root scale read failed, unit=%u",unit);
            return 0;
        }
        hf->log(owner,"HEF baseline %.4f %.4f %.4f",active.original[0],active.original[1],active.original[2]);
        for (int i = 0; i < 3; ++i)
            if (!(active.original[i] > 0 && active.original[i] <= 100)) return 0;
        active.factor = 1;
        active.unit = unit;
        active.avatar = local_avatar;
    }
    active.from = active.factor;
    active.elapsed = 0;
    active.reported = 0;
    active.status = entry;
    memcpy(active.settings, settings, sizeof settings);
    hf->log(owner, "HEF applied %s avatar=%u unit=%u scale=%.3f -> %.3f ramp=%.3f hold=%.3f",
            entry->name, local_avatar, unit, active.from, settings[0], settings[1], settings[2]);
    return 1;
}

static HefStatusId active_self(void) { return active.status ? active.status->id : 0; }

static int cancel_self(HefStatusId id)
{
    if (!id || id != active_self()) return 0;
    finish("cancelled");
    return 1;
}

static int apply_target(HefStatusId id,uint32_t entity);
#include "fields.inc"
#include "field_editor.inc"

static void sample_journal_tick(void);
static int journal_flush(void);
static void mission_status_tick(float dt);
void HefContentTick(void);
static void tick(HfMod *mod, float dt, void *user)
{
    HefContentTick();
    fields_tick(dt);
    mission_status_tick(dt);
    sample_journal_tick();
    if (!active.status) return;
    uint32_t state=hf->game_state(mod);
    if (state!=HF_STATE_MISSION && state!=HF_STATE_SHIP) {
        finish("left mission");
        local_avatar = 0;
        return;
    }
    if (!same_unit()) { finish("unit unavailable"); return; }
    if (!isfinite(dt) || dt <= 0) return;
    const HefStatusDef *d = &active.status->def;
    double ramp = active.settings[1], back = ramp + active.settings[2];
    if (!active.reported && active.elapsed >= ramp) {
        /* Sample before this frame's write, so animation resets are visible in logs. */
        float xyz[3];
        if (read_scale(active.unit,xyz))
            hf->log(owner, "HEF %s previous frame expected %.3fx, read %.3f/%.3f/%.3fx",
                    d->name, active.factor, xyz[0]/active.original[0],
                    xyz[1]/active.original[1], xyz[2]/active.original[2]);
        active.reported = 1;
    }
    double t = (active.elapsed += dt);
    if (t >= back + ramp) { finish("expired"); return; }
    float target = (float)active.settings[0];
    if (t < ramp) active.factor = active.from + (target - active.from) * (float)(t / ramp);
    else if (t < back) active.factor = target;
    else active.factor = target + (1 - target) * (float)((t - back) / ramp);
    float xyz[4] = {0};
    for (int i = 0; i < 3; ++i) xyz[i] = active.original[i] * active.factor;
    if (!write_scale(active.unit,xyz)) finish("pose write failed");
}

static void on_avatar(HfMod *mod, const HfWeaponEvent *e, void *user)
{
    if (local_avatar != e->avatar) hf->log(mod,"HEF local avatar changed %u -> %u",local_avatar,e->avatar);
    if (local_avatar != e->avatar) finish("avatar changed");
    local_avatar = e->avatar;
}

static void on_down(HfMod *mod, const HfPlayerEvent *e, void *user)
{
    if (!e->local) return;
    finish("player down");
    local_avatar = 0;
}

static void on_end(HfMod *mod, const HfStateEvent *e, void *user)
{
    fields_clear();memset(pending_self,0,sizeof pending_self);received=0;memset(avatars,0,sizeof avatars);
    journal_flush();
    finish("mission ended");
    local_avatar = 0;
}

static int apply_target(HefStatusId id,uint32_t entity)
{
    AcquireSRWLockShared(&registry_lock);
    const Registered *r=lookup(id);
    float seconds=r?(float)r->settings[1]:0, slow=r?(float)r->settings[0]:0;
    int custom=r && r->def.kind==HEF_STATUS_CUSTOM;
    int (*handler)(uint32_t,float,float,void*)=r?r->def.apply:NULL;
    void *user=r?r->def.user:NULL;
    ReleaseSRWLockShared(&registry_lock);
    return custom && handler && handler(entity,slow,seconds,user);
}

#include "samples.inc"
#include "sample_journal.inc"
#include "war.inc"
/* Backend mutation is unsupported in this build. */
static int samples_persistent(unsigned op,unsigned tier,uint32_t value,uint32_t expected,HefSamples *out){return -4;}
HF_MOD_EXPORT const HefStatusApi *hef_get_status_api(uint32_t abi)
{
    static const HefStatusApi api = {
        sizeof(HefStatusApi), HEF_STATUS_ABI, register_status, apply_self, active_self, cancel_self, apply_target,
        place_field, cancel_field, self_position, outline_ground, local_entity, register_field, place_shared, at_feet, destructible, allow_self, request_self, samples_guarded, samples_persistent, sample_journal_info, sample_enable, war_dispatch, war_stratagem, HefPlanetCard, HefPlanetCardText, mission_status_bind
    };
    return ready && abi == HEF_STATUS_ABI ? &api : NULL;
}

static void hef_message(HfMod *mod,const HfEventInfo *info,void *user){
 field_message(mod,info,user);
 mission_message(mod,info,user);
}
int HefStatusInit(const HfApi *api, HfMod *mod)
{
    hf = api;
    owner = mod;
    if (hf_on_weapon(mod, on_avatar, NULL, 0) || hf_on_player_down(mod, on_down, NULL, 0) ||
        hf_on_mission_end(mod, on_end, NULL, 0) || hf_on_game_thread(mod, tick, NULL)) {
        hf->log(mod, "HEF status callbacks unavailable");
        return 0;
    }
    channel=api->size>=offsetof(HfApi,send)+sizeof(api->send) &&
        api->subscribe(mod,HF_ON_MESSAGE,hef_message,NULL,0);
    if(channel)hf_on_player_spawn(mod,avatar_spawn,NULL,0);
    if(hf_on_explosion(mod,field_blast,NULL,10))hf->log(mod,"HEF destruction events unavailable");
    if(api->on&&api->on(mod,HF_EVENT_SESSION_END,journal_shutdown,NULL))
        hf->log(mod,"Sample normal-shutdown callback unavailable");
    mission_channel=channel&&api->send&&api->session;
    api->log(mod,"HEF mission sync channel=%d",mission_channel!=0);
    ready = 1;
    hf->log(mod, "HEF status ABI 1 ready (local scale, private IDs, environmental and ground fields)");
    return 1;
}

uint32_t HefContentLocalEntity(void){return local_entity();}
