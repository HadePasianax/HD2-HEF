# Weapon attachments

HEF 0.1.1 lets mods offer additional optics, underbarrels, muzzles and magazines in the Armory. Each managed slot has a default. For example, disabling a drum magazine while it is equipped selects the standard magazine and leaves the optic alone.

## Register a weapon

In hellforge_mod_init, use SDK 20 add_weapon and then add_attachment for each option. Use stable names and a donor with matching slots and mounting points. Keep the returned item IDs. The [Attachment Lab source](../examples/attachment-lab/src/lab.c) registers two optical setups and a Liberator with three managed slots.

Include `hef_attachments.h`. On the game thread resolve `hef_get_attachment_api` from the loaded framework and request HEF_ATTACH_ABI (2). Check the pointer and table size before calling configure_slots. Retry after the catalogue loads and reapply the same plan after entity reload. Use one unique nonzero owner token per consumer. Conflicting plans for one weapon are refused.

## Configure and toggle a magazine

This example takes the IDs returned by the SDK. The mask keeps inherited categories visible.

```c
#include "hef_attachments.h"
int setup_magazines(const HefAttachmentApi *api, uint64_t owner,
                    uint32_t weapon, uint32_t standard, uint32_t drum) {
    if (!api || api->abi != HEF_ATTACH_ABI || api->size < sizeof *api) return 0;
    HefAttachmentPlan plan = {.size=sizeof plan, .weapon=weapon,
        .slots=0x3fe, .count=2, .added={standard, drum}};
    uint32_t defaults[10] = {[HEF_MAGAZINE]=standard};
    return api->configure_slots(owner, &plan, defaults);
}
```

Call `api->available(owner, weapon, drum, 0)` to hide the drum and pass 1 to show it again. Check for a nonzero result. Reopen customization to refresh the list. On the ship outside loadout editing, HEF checks the active configuration every half second. Other configurations are checked when activated. Restoring availability leaves the fallback equipped.

## Slot rules and limits

- Use HEF_SLOT_BIT with underbarrel (1), optic (2), pattern (3), muzzle (4) or magazine (5). Paint uses native pattern handling. Leave unmanaged defaults zero.
- Supply one added default per managed slot. Defaults cannot be hidden. For optics alone, configure accepts default_optic. excluded_paths filters inherited optic resource hashes.
- HEF supports 128 configured weapons and 16 added items per weapon. Keep the picker within 64 cards. Missing catalogue children prevent the custom list from being applied.
- SDK 20 copies the base attachment’s behavior. Custom model units are supported for optics, muzzles and magazines. Added items have no HEF level gate.

Visibility is local. The game shares equipped loadouts. Use matching weapon and attachment definitions on each peer. Save your mod’s visibility preferences separately. Check the HEF log for Attachments configured, Attachments list and Attachments fallback.
