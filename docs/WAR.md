# Dispatches and planetary effects

[Run ship keys 2 and 3](../examples/README.md) · [bulletin, deployment and apply_haste](../examples/effects.inc) · [API signatures](API.md)

Allocate stable IDs of at least 90000. Coordinate ranges with other mods. These records use numeric keys without content owner tokens. Calls return 1 for an accepted registry change and 0 on failure. Native lists rebuild separately.

| Call | Inputs and cleanup |
|---|---|
| dispatch | ID, publication time in war seconds (0 uses now), UTF-8 message of 1–1023 bytes. Use newline for line breaks. NULL text removes the entry. |
| planet_card | ID, planet, native title and description localization keys. Remove with title 0. |
| planet_card_text | ID, planet, nonempty UTF-8 title and description up to 160 and 1024 bytes respectively, loaded GUI icon hash. NULL title removes it. Both card APIs accept planet 0–65535 or UINT32_MAX for all. |
| planet_card_status | Bind a registered CUSTOM status to a card. Pass status 0 to unbind before deleting the card. |
| planet_stratagem | Stage ID, planet 0–65535, stratagem type and uses 0–255. Type 0 removes. Treat this as experimental. Acceptance alone cannot confirm a playable grant. |

## Accelerated Deployment

1. `bulletin` toggles record 984521. Open Z to check the message. Use fixed IDs so changes update the intended record.
2. `deployment` registers card 984522 on Oslo Station (106). Open C with the planet selected. Reselect the planet to rebuild the list. A card alone is visual.
3. The consumer installs its avatar-settings hook and registers `hef_examples/haste` with strength 1.5 and duration 3. Binding failure removes the new card. Every participant needs matching registrations.
4. During the mission HEF refreshes the local callback about once a second. The example renews a three-second deadline and scales a copy of the original movement values. Multiplying a previously scaled value on every refresh would grow the speed exponentially.
5. On death, removal or mission exit, seconds=0 clears the matching avatar. Check respawn and another planet for residual speed. Disable with the same key on the ship.

Publish text on changes. HEF retains string storage for native lookups. Rewriting a countdown each frame can exhaust it. The periodic host snapshots cover mission bindings. Arrange any separate dispatch publication or card UI state in your own mod.
