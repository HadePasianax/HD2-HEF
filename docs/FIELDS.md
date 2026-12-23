# Ground effects and environmental hazards

[Run mission keys 2–4](../examples/README.md) · [Field definitions and ignition](../examples/effects.inc) · [API signatures](API.md)

Choose a cylinder for contact with terrain and a sphere for a cloud. Coordinates are world metres with Z up. Zero-initialize HefFieldDef and set size. Use finite values.

| Member | Contract |
|---|---|
| kind, radius | HEF_GROUND or HEF_HAZARD, radius above 0 through 100 m |
| half_height | Ground only, above 0 through 10 m on each side of the center |
| interval, lifetime | Pulse every 0.25–60 s for up to 3600 s. Zero lifetime requires a hazard or a destructible registered ground field |
| targets | HEF_PLAYERS and/or HEF_OTHER_RECEIVERS. For custom callbacks use HEF_LOCAL_PLAYER instead of HEF_PLAYERS to affect each local avatar. It can be combined with OTHER_RECEIVERS |
| payload | Set either native_status 1–71 with buildup above 0 through 1000, or custom_status from a registered CUSTOM handler. Keep the unused ID zero |

## Local EMS and shared ice

1. In `stun_cloud`, self_position writes three floats and returns 1 with a valid avatar. place_field returns an instance ID or zero. Save the ID for cancel_field. A local ground instance can use outline_ground for debugging. The EMS sphere uses native medium stun, radius 5 m, half-second pulses and a six-second lifetime.
2. For ice, register_field takes a unique namespaced name, definition and flags. Save its nonzero template key. Duplicate registration can fail. Placement also validates dimensions. The example uses a 3 m radius, ±1 m height, 8 s lifetime and 0.5 s interval.
3. Use place_shared on the host with a validated position such as an impact point. It returns an instance ID. For a guest-triggered placement use HEF_FEET and at_feet instead. The host determines position from the requester. Check for acceptance and observe the replica on each client.
4. HEF_OUTLINE shows the debug boundary. HEF_TOGGLE allows repeated requests to toggle the requester's field. Keep keys distinct from instance IDs. Send cancel_field the instance ID.

## Incendiary wire

The wire uses HEF_MOVING, HEF_COIL and HEF_FEET with a 2 m radius, ±0.65 m height and 0.25 s pulses. The movement test uses horizontal displacement above 0.04 m and below 4 m between samples. Adjust the interval with that threshold in mind. Remaining still prevents new ignition pulses. Existing fire can continue.

Call destructible after registration and before placement. Supply the template key, demolition threshold (1–255, here 10) and a native model hash. The coil gives a debug representation even when the model resource is unavailable. Test movement, standing still and demolition separately. Place shared fields after guests join because active field history is not replayed. See [network behavior](MULTIPLAYER.md).
