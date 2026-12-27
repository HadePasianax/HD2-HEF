# HEF 0.1.1 C API

[Setup and discovery](DEVELOPERS.md) · [Build the examples](../examples/README.md) · [Limits](LIMITS.md)

Call through the returned table, for example `s->apply_self(id)`. Each block below reproduces the member declarations in header order. Open the linked guide for input ranges, behavior and cleanup. Use the headers directly so your compiler checks the layout.

Use the game thread. Initialize every size member. Pass valid output storage for the entire call. For ordinary int mutators, 1 means accepted, 0 means refused or unavailable. Deferred work still needs verification. Boolean queries report true/false. ID-returning functions reserve 0 for failure or absence. Count queries can exceed output capacity. Samples have [distinct result codes](SAMPLES.md). release returns void.

## [HefStatusApi](../include/hef_status.h) · ABI 1

### [Status effects](STATUS.md)

```c
HefStatusId (*register_status)(const HefStatusDef *def);
int (*apply_self)(HefStatusId id);
HefStatusId (*active_self)(void);
int (*cancel_self)(HefStatusId id);
int (*apply_target)(HefStatusId id, uint32_t entity);
```

### [Fields and self requests](FIELDS.md)

```c
HefFieldId (*place_field)(const HefFieldDef *, const float position[3]);
int (*cancel_field)(HefFieldId);
int (*self_position)(float out[3]);
int (*outline_ground)(HefFieldId);
uint32_t (*local_entity)(void);
uint64_t (*register_field)(const char *,const HefFieldDef *,unsigned flags);
HefFieldId (*place_shared)(uint64_t key,const float p[3]);
int (*at_feet)(uint64_t key);
int (*destructible)(uint64_t key,uint32_t force,uint64_t model);
int (*allow_self)(HefStatusId);
int (*request_self)(HefStatusId,int cancel);
```

### [Sample inventory](SAMPLES.md)

```c
int (*samples)(unsigned op,unsigned tier,uint32_t value,uint32_t expected,HefSamples *out);
int (*samples_persistent)(unsigned,unsigned,uint32_t,uint32_t,HefSamples*);
int (*sample_journal)(HefSampleJournal*);
int (*sample_enable)(int enabled);
```

### [Galactic War](WAR.md)

```c
int (*dispatch)(uint32_t id,uint32_t published,const char *utf8);
int (*planet_stratagem)(uint32_t id,uint32_t planet,uint32_t stratagem,uint32_t uses);
int (*planet_card)(uint32_t id,uint32_t planet,uint32_t title,uint32_t description);
int (*planet_card_text)(uint32_t id,uint32_t planet,const char *title,const char *description,uint64_t icon);
int (*planet_card_status)(uint32_t card,HefStatusId status);
```

## [HefContentApi](../include/hef_content.h) · ABI 2

### [Equipment and appearance](FILTERING.md)

```c
int (*hide)(uint64_t owner,uint32_t kind,uint32_t id,int hidden);
void (*release)(uint64_t owner);
int (*hidden)(uint32_t kind,uint32_t id);
int (*replace_weapon)(uint64_t owner,uint32_t base,uint32_t replacement);
int (*link_selected)(uint64_t owner,uint32_t selected,uint32_t target,int on);
int (*equip_replacement)(uint64_t owner,uint32_t base);
int (*link_equipped)(uint64_t owner,uint32_t slot,uint32_t item,uint32_t hidden_weapon,int on);
int (*link_equipped_pair)(uint64_t owner,uint32_t slot1,uint32_t item1,uint32_t slot2,uint32_t item2,uint32_t hidden_weapon,int on);
int (*set_rule)(uint64_t owner,uint64_t key,uint32_t target_kind,uint32_t target,const HefContentCondition *conditions,uint32_t count);
int (*remove_rule)(uint64_t owner,uint64_t key);
int (*set_condition_flag)(uint64_t owner,uint32_t key,int enabled);
int (*equipped_kits)(uint32_t out_armor_helmet_cape[3]);
uint32_t (*find_kit)(uint32_t kind,const char *fragment);
uint32_t (*find_kits)(uint32_t kind,const char *fragment,uint32_t *out,uint32_t capacity);
int (*skin_test_targets)(uint32_t out_weapon_vehicle[2]);
uint32_t (*find_skins)(uint32_t kind,const char *name,const char *collection,uint32_t *out,uint32_t capacity);
```

### [Missions and operations](MISSIONS.md)

```c
int (*hide_mission)(uint64_t owner,uint32_t mission_id,int hidden);
int (*hide_map_layout)(uint64_t owner,uint32_t layout,int hidden);
uint32_t (*mission_catalogue)(HefMissionInfo *out,uint32_t capacity);
int (*hide_operation)(uint64_t owner,uint32_t operation_id,int hidden);
uint32_t (*operation_catalogue)(HefOperationInfo *out,uint32_t capacity);
int (*set_operation_mode)(uint64_t owner,uint32_t operation_id,uint32_t mode);
int (*set_layout_fallbacks)(uint64_t owner,uint32_t source,const uint32_t *choices,uint32_t count);
int (*set_operation_fallbacks)(uint64_t owner,uint32_t source,const uint32_t *targets,uint32_t count);
```

### [Network policy and diagnostics](MULTIPLAYER.md)

```c
int (*set_sync_policy)(uint64_t owner,uint32_t policy);
uint32_t (*sync_status)(uint64_t owner);
int (*hold_remote_primary)(uint64_t owner,int hold);
```

### [Stratagem replacement](FILTERING.md)

```c
int (*replace_stratagem)(uint64_t owner,uint32_t base,uint32_t replacement);
```

## Weapon customization and armor

See [attachment registration and fallback](ATTACHMENTS.md) and [armor passive replacement](PASSIVES.md) for API calls, examples and multiplayer behavior.
