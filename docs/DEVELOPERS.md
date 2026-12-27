# Developing a HellForge mod with HEF 0.1.1

Build your own Windows x64 HellForge mod using SDK 20. Add the HEF include directory to your compiler search path and list **hade.hef 0.1.1** as a requirement on your download page. Distribute your own mod separately. Players need only one copy of HEF.

## Start here

[Build and run the training mod](../examples/README.md) for a small, reversible example. For the complete test implementations, browse [Status Lab](../examples/status-lab/README.md) and [Content Filtering Lab](../examples/content-lab/README.md).

| Task | Guide |
|---|---|
| Find a signature or check a return value | [All 53 API members](API.md) |
| Register effects, implement Frostbite and expose editor settings | [Statuses](STATUS.md) |
| Place a field or destructible wire | [Ground effects and hazards](FIELDS.md) |
| Read a balance, debit once and recover safely | [Samples](SAMPLES.md) |
| Publish dispatches and apply a planet modifier | [Galactic War](WAR.md) |
| Make an overclock, hide gear or replace a strike | [Equipment](FILTERING.md) |
| Restrict missions, layouts and operations | [Map generation](MISSIONS.md) |
| Decide who controls a rule and test joining players | [Multiplayer](MULTIPLAYER.md) |
| Plan table use and network traffic | [Limits and performance](LIMITS.md) |
| Diagnose missing entries, drift and load failures | [Troubleshooting](TROUBLESHOOTING.md) |

## Integration lifecycle

Use your own manifest ID, status namespace, owner tokens, numeric records and save path. Keep identifiers stable across peers and releases. Check game build and SDK before installing native hooks. A matching HEF ABI alone cannot guarantee native mapping compatibility. Register content once during initialization, then perform game operations on the game thread. UI callbacks should only queue work.

On shutdown or disable, reverse active modifiers, remove cards and dispatches, cancel owned fields where possible, restore standard loadouts and release content owners. Keep callbacks and user data valid while registered. Restart the process when changing native-hook mods. Test a clean startup, another mod claiming the same target and a late join before shipping.

## Connecting

Include [hef_discovery.h](../include/hef_discovery.h). It locates the exports even when HellForge renames a staged DLL. The [status API](../include/hef_status.h) uses ABI 1 and the [content API](../include/hef_content.h) uses ABI 2. Each helper checks the ABI and table size. Treat NULL as unavailable and retry on a later game-thread callback. Never call a missing function pointer. Register editor definitions during initialization when possible. Late registrations can work in gameplay after the editor has already taken its startup snapshot.

## A reversible booster filter

This C example hides Hellpod Space Optimization locally. Give your mod a unique, stable nonzero owner token. Invoke the function on the game thread when your option changes. Check the return value before updating your menu.

```c
#include "hellforge_mod.h"
#include "hef_discovery.h"

static const uint64_t owner_id = UINT64_C(0x6578616d706c6501);

int set_booster_filter(int enabled) {
    const HefContentApi *c = HefFindContentApi();
    if (!c) return 0;
    return c->hide(owner_id, HEF_CONTENT_BOOSTER,
                   HF_BOOSTER_HELLPOD_SPACE_OPTIMIZATION, enabled != 0);
}

void clear_my_filters(void) {
    const HefContentApi *c = HefFindContentApi();
    if (c) c->release(owner_id);
}
```

Pass zero to remove your claim. Another owner's claim can keep the item hidden. Call release before unloading. Your mod owns its preferences and should reapply them after initialization. Test removal with the item equipped as well as unequipped.

## Content rules

- Use weapon item IDs for primaries, secondaries and throwables. Use stratagem types for stratagems and booster enum values for boosters. Use find_kits and find_skins for cosmetics. Check for ambiguous matches.
- Use set_rule with a stable rule key and one to eight conditions. All conditions must match. Multiple rules targeting the same item combine with OR. Equipped slots 1, 2 and 3 mean primary, secondary and throwable. Armor, selected stratagems and consumer flags use slot zero. Helmets, capes, skins and boosters can be hidden but cannot trigger rules.
- Register valid variants, models and inventory entries in your mod first. Call replace_weapon or replace_stratagem on the ship. Pass zero for the replacement to undo it. These calls do not exchange live mission entities. Store variant preferences in your own mod.
- Query mission_catalogue and operation_catalogue for native IDs. Check faction and difficulty before configuring layout or operation fallbacks. set_operation_mode chooses generation only, live hiding or visible but inaccessible. Reopen the map when testing cached operations.

## Multiplayer

Call set_sync_policy for each owner on every participating machine. LOCAL is the default. HOST shares host definitions with local condition evaluation. SQUAD adds whole equipment matches from individual peers. Conditions from two teammates cannot complete a single rule. The host observes pick order and breaks ties. Check sync_status before enabling dependent controls. Keep IDs consistent on every machine and test late joins, disconnections and conflicting picks. A visibility rule is a presentation feature and does not grant ownership.

## Effects and fields

```c
#include "hef_discovery.h"

HefStatusId register_example(const HefStatusApi *s) {
    if (!s) return 0;
    HefStatusDef def = {0};
    def.size = sizeof def;
    def.kind = HEF_STATUS_SCALE;
    def.name = "example/grow";
    def.target_scale = 1.2f;
    def.ramp_seconds = 1.0f;
    def.hold_seconds = 3.0f;
    return s->register_status(&def);
}
```

Keep the returned nonzero ID and call apply_self on the game thread with an active avatar. HEF IDs belong to the framework. Never pass them into native status functions. For custom effects, keep callback state alive and implement cleanup. For remote self requests, opt in with allow_self and use request_self.

A hazard is a sphere. A ground patch is a cylinder with a finite lifetime unless configured as a destructible shared field. Set the structure size, target mask, dimensions in metres, interval and one payload. Use place_field for a local instance or register_field and place_shared for a matching definition on participating machines. Keep the instance ID for cancel_field. Use outline_ground for debugging.

## Dispatches and planet effects

Use dispatch with an ID of at least 90000, a time of zero for now and UTF-8 text. Pass NULL text to remove it. Use planet_card_text for a title, description and loaded icon. Bind a registered custom status with planet_card_status for mission behavior. Apply the desired state on refresh and undo it when seconds is zero. Avoid stacking a multiplier every second. Host and guests need matching registrations.

## Samples

Check sample_journal startup and storage before spending. Read with samples and HEF_SAMPLE_READ. Supply the observed tier balance as expected when adding, setting or spending. On HEF_SAMPLE_STALE, reread and reassess the purchase. On HEF_SAMPLE_UNVERIFIED, inspect the balance before taking further action. Never blindly retry a debit. HEF journals local changes and restores them on startup. The reserved samples_persistent call returns -4. No backend save is supported. Keep rewards and purchase records in your mod and handle interrupted transactions.

## Weapon customization and armor

See [attachment registration and fallback](ATTACHMENTS.md) and [armor passive replacement](PASSIVES.md) for API calls, examples and multiplayer behavior.
