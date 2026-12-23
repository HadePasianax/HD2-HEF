# Status effects and the editor

[Run example 1](../examples/README.md) · [Registration code](../examples/effects.inc) · [API signatures](API.md)

Start with `effects_init`. Zero-initialize a HefStatusDef, set size to sizeof the struct, choose a kind and register during mod initialization. Use a stable 3–95 byte lowercase ASCII name such as `my_mod/frost`. Use letters, digits, underscore, hyphen, dot and slash with nonempty path segments. HEF copies the name. Keep callback code and user data alive throughout the session.

| Kind | target_scale | ramp_seconds | hold_seconds |
|---|---|---|---|
| HEF_STATUS_SCALE | 0.5–1.5 times baseline XYZ | Seconds each way | Seconds at target |
| HEF_STATUS_FIRE | Native buildup 1–1000 | Supply a valid value | Native fire controls duration |
| HEF_STATUS_CUSTOM | Strength 0–1000 | Duration passed to callback | No automatic undo |

Use a ramp of 0.1–60 seconds and hold of 0–60. Register before the editor takes its catalogue snapshot for visibility under Effects. Late registration can still work in gameplay. Verify changes by logging the strength and seconds your callback receives. For fields, inspect the Ground Effects and Environmental Hazards lists separately.

| Call | Behavior |
|---|---|
| register_status | Returns a nonzero HEF ID. Identical definitions can reuse it. Treat zero as invalid or conflicting. Keep this ID separate from native game enums. |
| local_entity | Current local avatar ID or zero. Reacquire after death or transitions. |
| apply_self | Apply a registered effect to the current avatar locally. Check for 1. |
| active_self / cancel_self | Read the current scale ID (zero if none), or remove the matching scale. One scale per avatar. Switching preserves its original baseline. |
| apply_target | Invoke a CUSTOM handler for the supplied entity. Validate the target and authority in your mod. Return 1 from the handler for success and 0 to reject. |
| allow_self / request_self | Allow a specific self action at initialization on participating copies, then request with cancel=0 to apply or 1 to cancel a matching scale. Guest success means queued. The host validates the request against the sender's avatar. |

## Frostbite walkthrough

[The carrier implementation](../examples/status-lab/src/frostbite.c) illustrates what a consumer supplies beyond registration. Follow HefFrostInit, HefFrostApply and the update loop. The adapter in effects.inc translates HEF's (entity, strength, seconds, user) into the carrier's (entity, seconds, slow). Reversing these two floats compiles but gives the wrong duration.

The example registers strength 0.4 and duration 10 seconds. A [ground pulse](FIELDS.md) refreshes the effect. The consumer tracks target timers, movement and temperature changes, and uses a marked native gas application with a separate damage record. It relies on SDK mappings and native status handling. Test ordinary gas separately and verify the slowdown clears after the last pulse. This carrier has its own 128-entry target array. Other consumers can implement a simple callback without copying those hooks.

For recurring planet effects, handle [zero-second cleanup](WAR.md). A standalone callback must manage its own expiry. There is no general callback unregistration API in this ABI.
