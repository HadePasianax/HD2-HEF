# Equipment filters, variants and overclocks

[Run ship keys 5–7](../examples/README.md) · [Complete implementation](../examples/filters.inc) · [API signatures](API.md)

Use separate, stable nonzero 64-bit owner tokens for independent features. The training mod groups weapon and strike mappings under WEAPONS, equipment rules under RULES and operations under MAPS. Give your mod its own values. Never derive them from a process address.

## A reversible weapon overclock

Follow `copies` → `prepare` → `select_copy`. At initialization the SDK registers a Punisher Plasma clone and Training Precision Strike. On the ship resolve the clone entity, copy the base model and set vertical recoil climb to zero. Other recoil values remain intact. SDK hf_set returns zero on success. HEF mutators generally return 1. Keep the inactive copies hidden.

To switch, remove your claim on the incoming item, change the mapping, then hide the outgoing item. Check each result. The example attempts rollback on failure. A caller should recheck the final view if another mod also manages the item.

| Call | Input and behavior |
|---|---|
| replace_weapon | Base and replacement loadout item IDs in the same slot. Supports primary, secondary and throwable. Uses the base position and queues eligible equipped changes on the ship. Zero replacement restores. |
| equip_replacement | Explicitly request this owner's current replacement for base, for example after reading a saved preference. Wait for sync first. |
| replace_stratagem | Base and replacement stratagem types. Both need valid eligible catalogue entries. Zero reverses the mapping. An open draft requires native commit support. |
| hide / hidden | Claim or remove a hide with owner, kind, ID and 1/0. Query effective visibility by kind and ID. Another owner can still hide it. |
| release | Clear the owner's mappings, claims, rules and policies, including network scope. Use individual removals to retain scope. |

Persist preferences in the consumer. On restart register copies again, resolve current IDs, reapply the mapping and equip only if the player's saved choice calls for it. No live mission entity is exchanged. Verify each direction with an already-equipped item, reopen the picker, inspect the squad draft and confirm only one strike can be chosen.

## Conditional rules

Key 7 hides Hellpod Space Optimization directly, makes selecting Supply Pack hide the Commando launcher and hides G-10 Incendiary when Torcher **and** Crisper are equipped. Switching off removes each rule separately. To make a symmetric exclusion, add the reverse direction explicitly.

| Call | Contract |
|---|---|
| link_selected | Selected stratagem type → hidden type, on=1 or off=0. An existing selection can remain removable. |
| link_equipped / link_equipped_pair | One or two (slot, item) requirements, weapon target and on/off. They share rule capacity. |
| set_rule / remove_rule | Upsert by owner and nonzero rule key with target kind, target ID and 1–8 copied conditions. Remove by owner and key. Every condition must match. Any matching rule can hide the target. |
| set_condition_flag | Set an owner-specific positive flag key to true or false. False frees the entry. |

Use HEF_CONDITION_EQUIPPED with slot 1 primary, 2 secondary or 3 throwable. Use slot 0 for STRATAGEM (type), ARMOR (body kit) and FLAG (your key). Four selected stratagems take four conditions. A rule can contain eight total. Helmets, capes, boosters and skins are targets only.

## Outfit and pattern lookup

Use HEF_CONTENT_WEAPON for loadout items, STRATAGEM for types, ARMOR/HELMET/CAPE for kit IDs, BOOSTER for the booster enum, WEAPON_SKIN for paint item IDs and VEHICLE_SKIN for unit skin IDs. Use the HEF_CONTENT_ prefix for each.

- equipped_kits writes armor, helmet and cape IDs into three integers. Check success before reading.
- find_kit accepts the kit kind and English name fragment. Zero means missing or ambiguous. find_kits returns the total match count. Reject results above your output capacity and narrow the query.
- find_skins takes kind, name, optional collection filter, output and capacity. Check the total before iterating. skin_test_targets returns a diagnostic weapon/vehicle pair from opened lists.
- Change pattern filters before opening customization. Reopen an existing list and verify unrelated textures. Confirm hidden equipped gear has a valid fallback. For boosters check the empty hexagon, Inspect and a teammate's view.

See [network scope](MULTIPLAYER.md) for the difference between a shared rule and a shared match.
