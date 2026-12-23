# Diagnosing an HEF integration

Start with one framework and one consumer on a test profile. Enable content diagnostics in Mod Options when available, or set `content=1` under `[diagnostics]` in hef.ini and restart. Reproduce once and return it to 0. Inspect the same session on both machines. Begin with `game/mod-hade.hef.log` inside the session logs and the consumer's own log.

| Symptom | First check | Next step |
|---|---|---|
| Consumer declines to load | Loader log, framework startup banner, SDK 20 and build 25480438 | Remove duplicate providers, load HEF first and verify table size and ABI. The training mod needs both APIs at initialization. |
| No response to a shortcut | Foreground window, game state, correct example | Ctrl + Shift numbers belong to training. F1 belongs to CFL. For keys 5–9 look for Training copies ready. |
| Effect works but editor entry missing | Registration occurred after startup snapshot | Move registration earlier and restart. Check name uniqueness and return ID. |
| Field accepted but no damage | Guest request vs host placement, position, targets, callback return | Test on flat terrain as host. Compare the outline with root height, then check native immunity and duration. |
| Card visible but no speed change | Check planet, status binding and avatar ID | Log refresh and zero-second cleanup. Confirm both clients registered the same IDs. A visual-only card has no modifier. |
| Native sample value changes on restart | Check the profile slot and Sample startup READY | Check storage, startup and pending. On checkpoint failure preserve both files. Never compensate with a second debit without reconciling. |
| Hidden item reappears or another stays hidden | Check owner, effective hidden result and sync_status | Remove the matching claim or rule. Check other owners and reopen the native list. |
| Variant has no preview or falls back | Verify the clone's model, type, slot, eligibility and startup order | Compare [model setup](../examples/content-lab/src/lab_models.inc). Test a fresh draft and an equipped draft. |
| Booster appears equipped remotely | Compare Inspect, teammate view and effect after drop | Check for Content booster picker presentation hook ready. Capture both players' steps and roles. |
| City remains on the board | Check operation ID, mode and whether the slot was cached | Compare live and generation-only modes with the layout filter off. |
| Guest never synchronizes | Check owner tokens, opt-in on both ends and Content sync serial/bytes lines | On status 4 reduce configuration. Compare session versions and retry with a single rule. |

For a [bug report](https://github.com/HadePasianax/HD2-HEF/issues), include HEF, consumer and game versions, host/guest roles, the smallest sequence that reproduces it, expected and actual behavior and relevant timestamped lines. Redact account IDs, session identifiers and local paths. Avoid posting entire profiles or dumps publicly.

[Developer guide](DEVELOPERS.md) · [Training mod](../examples/README.md)
