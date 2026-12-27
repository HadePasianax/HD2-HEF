#pragma once
#include <stdint.h>
#define HEF_CONTENT_ABI 2u
#define HEF_CONTENT_SYNC_LOCAL 0u
#define HEF_CONTENT_SYNC_HOST 1u
#define HEF_CONTENT_SYNC_SQUAD 2u
#define HEF_CONTENT_WEAPON 1u
#define HEF_CONTENT_STRATAGEM 2u
#define HEF_CONTENT_ARMOR 3u
#define HEF_CONTENT_HELMET 4u
#define HEF_CONTENT_CAPE 5u
#define HEF_CONTENT_BOOSTER 6u /* booster enum, HF_BOOSTER_...; not a condition */
#define HEF_CONTENT_WEAPON_SKIN 7u /* weapon customization paint item ID */
#define HEF_CONTENT_VEHICLE_SKIN 8u /* unit skin ID */
#define HEF_CONTENT_MAX_CONDITIONS 8u
#define HEF_CONDITION_EQUIPPED 1u
#define HEF_CONDITION_STRATAGEM 2u
#define HEF_CONDITION_FLAG 3u
#define HEF_CONDITION_ARMOR 4u /* slot 0, equipped armor kit ID */
/* EQUIPPED: slot 1 primary, 2 secondary, 3 throwable, id loadout item.
   STRATAGEM: slot 0, id stratagem type.
   FLAG: slot 0, id consumer-owned positive boolean key. */
typedef struct HefContentCondition {uint32_t kind,slot,id;} HefContentCondition;
/* Game-thread calls. Owner token must be unique per consumer. Each owner's
   hidden claims combine with OR. Release all claims before unloading. */
/* Native row IDs are distinct from their 0..161 table indices. */
typedef struct HefMissionInfo {
 uint32_t id,row,faction,minimum_difficulty,maximum_difficulty,kind,title_key;
} HefMissionInfo;
#define HEF_OPERATION_CITY_PRIMARY 1u /* all weighted primary rows require layout 3 */
#define HEF_OPERATION_COMMANDO 2u /* Automaton faction label or listed Commando missions */
#define HEF_OPERATION_GENERATION_ONLY 0u /* existing cached entries retained */
#define HEF_OPERATION_LIVE_VISIBILITY 1u /* keep cache; hide rendering/click targets */
#define HEF_OPERATION_LIVE_INACCESSIBLE 2u /* keep marker; block interaction */
typedef struct HefOperationInfo {
 uint32_t id,row,faction,minimum_difficulty,maximum_difficulty,kind,flags;
 uint64_t icon;
} HefOperationInfo;
typedef struct HefContentApi {
 uint32_t size,abi;
 int (*hide)(uint64_t owner,uint32_t kind,uint32_t id,int hidden);
 void (*release)(uint64_t owner);
 int (*hidden)(uint32_t kind,uint32_t id);
 /* Ship only. Zero replacement removes this owner's replacement.
    Uses the base card position and updates the corresponding equipped weapon if it
    matches the base or previous replacement. No in-mission entity swap. */
 int (*replace_weapon)(uint64_t owner,uint32_t base,uint32_t replacement);
 /* Directional rule. Selected type hides target; an already selected target
    is retained so it can be removed. Selection is local to this machine. */
 int (*link_selected)(uint64_t owner,uint32_t selected,uint32_t target,int on);
 /* Explicit ship equip request for this owner's active replacement.
    The consumer decides whether startup should equip it. Deferred like normal swaps.
    HEF stores no variant preferences on disk. */
 int (*equip_replacement)(uint64_t owner,uint32_t base);
 /* slot 1 primary, 2 secondary, 3 throwable. Directional visibility rule.
    Does not unequip an existing target or alter inventory ownership. */
 int (*link_equipped)(uint64_t owner,uint32_t slot,uint32_t item,uint32_t hidden_weapon,int on);
 /* Both conditions must be equipped. Slot numbering is shared with link_equipped. */
 int (*link_equipped_pair)(uint64_t owner,uint32_t slot1,uint32_t item1,uint32_t slot2,uint32_t item2,uint32_t hidden_weapon,int on);
 /* Upsert by owner/rule key. All 1..8 conditions must hold (AND).
    Multiple matching rules combine with OR. Conditions are copied.
    Uses the same 2048 slots as the one/two-condition equipment helpers. */
 int (*set_rule)(uint64_t owner,uint64_t key,uint32_t target_kind,uint32_t target,const HefContentCondition *conditions,uint32_t count);
 int (*remove_rule)(uint64_t owner,uint64_t key);
 /* Up to 2048 true flags across consumers. False releases its flag slot. */
 int (*set_condition_flag)(uint64_t owner,uint32_t key,int enabled);
 int (*equipped_kits)(uint32_t out_armor_helmet_cape[3]);
 /* English localized name fragment. Ambiguous or unavailable lookup returns 0. */
 uint32_t (*find_kit)(uint32_t kind,const char *fragment);
 /* Returns match count; writes at most capacity IDs. Reject count > capacity. */
 uint32_t (*find_kits)(uint32_t kind,const char *fragment,uint32_t *out,uint32_t capacity);
 /* Diagnostic targets discovered from opened presentation lists. */
 int (*skin_test_targets)(uint32_t out_weapon_vehicle[2]);
 /* Native name lookup without opening a customization screen. Optional unit collection name filter. */
 uint32_t (*find_skins)(uint32_t kind,const char *name,const char *collection,uint32_t *out,uint32_t capacity);
 /* Experimental generation filters. No objectives or existing missions are rewritten.
    Claims share the 4096-owner-claim budget and release(owner) removes them.
    Applied when the native board regenerates. Empty pools fall back to native.
    Layout IDs are mission layout classes (1..255), not generator map-type enums.
    Local by default; set_sync_policy may synchronize host configuration. */
 int (*hide_mission)(uint64_t owner,uint32_t mission_id,int hidden);
 int (*hide_map_layout)(uint64_t owner,uint32_t layout,int hidden);
 /* Returns total enabled mission rows; writes at most capacity, max 162. */
 uint32_t (*mission_catalogue)(HefMissionInfo *out,uint32_t capacity);
 /* Operation templates are selected before mission kinds. A fully filtered
    operation category may be empty; native selection handles 'no operation'.
    Existing/cached operation entries are not rewritten. Shared claim budget. */
 int (*hide_operation)(uint64_t owner,uint32_t operation_id,int hidden);
 uint32_t (*operation_catalogue)(HefOperationInfo *out,uint32_t capacity);
 /* Up to 512 owner/operation policies. Default is GENERATION_ONLY. Live mode
    keeps generation/cache data intact and evaluates disabled state each draw.
    Removing a hide claim immediately reveals the retained cached operation. */
 int (*set_operation_mode)(uint64_t owner,uint32_t operation_id,uint32_t mode);
 /* Up to 256 owner/source policies, 1..8 ordered layout class choices (1..255).
    Count 0 removes a policy. Missing/hidden/incompatible choices are skipped.
    Different owners' choices combine in ascending owner-token order.
    No valid fallback: exclude incompatible operations, never force objectives. */
 int (*set_layout_fallbacks)(uint64_t owner,uint32_t source,const uint32_t *choices,uint32_t count);
 /* 256 owner/source policies, up to 8 target operation IDs. Count 0 removes.
    Replaces whole operation templates during native generation, preserving
    native faction/difficulty/availability checks. With a same-owner live hide,
    also rebuilds matching unselected ship board slots while on the ship. */
 int (*set_operation_fallbacks)(uint64_t owner,uint32_t source,const uint32_t *targets,uint32_t count);
 /* Stable owner token shared by all copies of a consuming mod. Default LOCAL.
    HOST uses local configuration in solo/as host and host snapshots as joiner.
    Definitions/flags synchronize; equipment conditions evaluate per player.
    SQUAD also hides targets when any participating peer matches a whole
    equipment or armor rule. Earlier picks observed by the host win, with
    the host sampled first on ties. Every participating copy must opt in.
    Requires the same content IDs on all peers. Does not enforce mod installation.
    Returns 0 if unavailable/full; changing policy is not persisted by HEF. */
 int (*set_sync_policy)(uint64_t owner,uint32_t policy);
 /* LOCAL=0, authority=1, waiting for host=2, synchronized=3, capacity failure=4. */
 uint32_t (*sync_status)(uint64_t owner);
 /* Local diagnostic only. Hold an equipped primary hidden solely by this
    owner's remote squad matches. A single diagnostic owner may opt in. */
 int (*hold_remote_primary)(uint64_t owner,int hold);
 /* Picker replacement using eligible native candidates. Zero removes mapping.
    Active local mission-loadout drafts swap and restore through native commit
    when its build-validated hook is available. No in-mission entity replacement. */
 int (*replace_stratagem)(uint64_t owner,uint32_t base,uint32_t replacement);
 /* Armor only. Disable with enabled=0. Query returns the effective ID. */
 int (*replace_passive)(uint64_t owner,uint32_t source,uint32_t target,int enabled);
 uint32_t (*effective_passive)(uint32_t source);
} HefContentApi;
typedef const HefContentApi* (*HefGetContentApi)(uint32_t);
