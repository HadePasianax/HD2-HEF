# Multiplayer authority and verification

[Run keys 7 and 9](../examples/README.md) · [Full squad example](../examples/content-lab/src/lab.c) · [API signatures](API.md)

## Choose scope per owner

Call set_sync_policy(owner, policy) on **every** participating copy with the same stable owner token and matching content IDs. Default is local. Check its return value. Reapply policy on startup and after release. A mod can always request host control on its own copies. HEF cannot enforce installation on another client.

| Policy | Who defines the filters? | Whose choices trigger rules? |
|---|---|---|
| HEF_CONTENT_SYNC_LOCAL | Each client | That client |
| HEF_CONTENT_SYNC_HOST | Host shares configuration, including flags | Each client evaluates its own equipment |
| HEF_CONTENT_SYNC_SQUAD | Host shares configuration | A complete equipment or armor match from a participating player can affect others |

One player must satisfy the entire rule. A Torcher on one player and a Crisper on another do not complete the pair. For competing picks, the first observed by the host wins. The host is sampled first on ties. Timing is determined by observation, so latency matters. A directional picker link still checks local selection. A synchronized replacement requires eligible items registered on each machine.

Read sync_status(owner) before enabling dependent controls. 0 means local, 1 authority, 2 waiting, 3 synchronized and 4 capacity failure. On 2 wait for the host snapshot. On 4 reduce configuration and check logs. On disconnect or a host change, recheck role and status. Keep guest preferences separate from the currently projected configuration.

hold_remote_primary is local diagnostics for one owner. With hold=1 it can retain an equipped primary affected by a remote conflict for inspection. Return it to 0 for normal fallback testing.

## Other subsystems

| Feature | HEF handles | Consumer handles |
|---|---|---|
| Self requests | Routes allowed actions and checks the sender's avatar | Register consistently, allow only intended effects and handle rejection |
| Shared fields | Host placement and cancellation events, local avatar replicas | Register templates everywhere. Validate impact origin and attribution. Arrange any late-join replay needed |
| Planet statuses | Host refresh snapshots and local avatar callbacks | Matching cards and status IDs, idempotent behavior and cleanup |
| Samples | Local observation and restoration | Local purchase records and any separate gameplay authorization |
| Equipment | Filter snapshots, matching and native selection updates where supported | SDK content, assets, preferences, menu state and stable IDs |

## Two-player acceptance test

1. Start both clients with matching HEF and training builds. With key 9 untouched, press 7 on the host. HSO should disappear locally. Turn 7 back off.
2. Press 9 once on each client. Confirm authority on the host and synchronization on the guest. The example logs status when toggled. A first log of 2 is normal. Use CFL's F1 sync display for ongoing diagnostics during a separate CFL run.
3. Press 7 on the host. Check HSO on both. Equip Torcher and Crisper together on the guest. Confirm G-10 is filtered for the host. Remove one and check recovery.
4. Rejoin with host rules still on. Opt in again on a fresh process. Confirm the guest receives existing claims. Turn 7 off and on again without pressing 9. Verify both machines still follow the host.
5. In CFL test opposite picks in both orders, then simultaneous selection. Check the losing player's fallback, teammate model and Inspect. Disconnect the matching peer and verify stale restrictions clear. Repeat after changing host.
6. For HOST-only evaluation, change the training key 9 policy constant in [demo.c](../examples/demo.c) from SQUAD to HOST on both builds. The unconditional HSO claim should travel. A guest's equipment pair should now affect only that guest.
