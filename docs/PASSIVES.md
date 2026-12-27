# Armor passive replacement

One rule changes every matching body armor kit and updates players already wearing it. Helmets, capes and unrelated armor keep their settings. The [Content Filtering Lab](../examples/content-lab/src/lab.c) uses the F1 menu to switch Advanced Filtration (13) to Engineering Kit (6).

## Using the content API

Resolve the content service on the game thread as described in the [developer guide](DEVELOPERS.md). HEF 0.1.1 extends the existing ABI 2 table. Check its size before accessing the new fields.

```c
#include "hef_content.h"
int toggle_filtration(const HefContentApi *api, uint64_t owner, int enabled) {
    if (!api || api->abi != HEF_CONTENT_ABI || api->size < sizeof *api) return 0;
    return api->replace_passive(owner, 13, 6, enabled);
}
```

Use a unique nonzero owner token. Pass 1 to enable and 0 to release the same pair. A nonzero return means the rule was accepted. Read `api->effective_passive(13)` for the winning rule. Check the HEF log for Passive scan and Passive applied to verify actual changes.

## Behavior

- The lowest owner token wins conflicts for each source. Each owner can replace its own target. HEF resolves one step and restores the original when all claims are released.
- Use existing passive IDs in the range 0 through 41. Both must resolve in the game. Integrated Explosives (17) and Adreno-Defibrillator (19) require extra packages and are excluded in either position.
- The framework checks kits and up to four applied records roughly every 300 ms. It leaves unrelated overrides alone. Reopen the Armory to refresh cached text. Deploy or reinforce to check spawn bonuses. Switching rules does not refill inventory.
- Rules last for the session. In local mode the changes affect every matching kit on that machine. For a shared rule call `api->set_sync_policy(owner, HEF_CONTENT_SYNC_HOST)` on each peer and have the host toggle it. HEF_CONTENT_SYNC_SQUAD also carries the rule. Use matching HEF versions and owner tokens throughout the lobby.
