# Mission, layout and operation filtering

[Run ship key 8](../examples/README.md) · [map_filter](../examples/filters.inc) · [Full F1 controls](../examples/content-lab/src/lab.c) · [API signatures](API.md)

A mission is an objective candidate. A layout is a terrain class. An operation is a template that groups missions and can produce its own board marker. Choose the layer that matches the intended outcome.

| Goal | Calls and identifiers |
|---|---|
| Remove a particular mission from generation | mission_catalogue then hide_mission(owner, mission_id, 1). CFL's Blitz control is an example. |
| Avoid class 3 layouts | set_layout_fallbacks with ordered classes 1 and 2, then hide_map_layout(owner, 3, 1). Valid layout classes are 1–255. |
| Disable a special city marker | operation_catalogue, look for HEF_OPERATION_CITY_PRIMARY, set_operation_mode, then hide_operation with its ID. |
| Replace a Commando operation | Find HEF_OPERATION_COMMANDO, configure set_operation_fallbacks, choose live visibility and claim the source operation. This affects the whole operation. |

Supply writable catalogue arrays and capacity (up to 162 missions or 25 operations). Each call reports a total. Stop on zero or if the count exceeds capacity. Read **id** for requests. The row field is a table index. Check faction, minimum and maximum difficulty and flags on this game build. A city-primary template requires layout 3 for all weighted primary choices. A layout filter alone does not reliably control its marker.

## Cache behavior

- HEF_OPERATION_GENERATION_ONLY affects future generation. An existing board may remain unchanged.
- HEF_OPERATION_LIVE_VISIBILITY suppresses rendering and selection. Remove the claim to reveal retained entries.
- HEF_OPERATION_LIVE_INACCESSIBLE keeps the disabled marker visible and prevents selection. Test with layout filtering off to isolate the marker behavior.

The example chooses up to eight regular templates of the same faction with overlapping difficulty ranges. Native checks still determine validity at the actual difficulty. A same-owner live hide with operation fallbacks can rebuild unselected cached ship slots. Removing the claim permits the original template again. A rebuilt slot can keep its replacement until regeneration.

Supply 1–8 choices per fallback policy. Zero count clears it. Layout choices from multiple owners are considered in ascending owner order. Hidden or incompatible choices are skipped. An empty mission pool can revert to native selection and a fully excluded operation category can be empty. Avoid forcing an invalid combination. Clear hide claims with hidden=0, or release a dedicated owner.

Test a low and high difficulty with different factions. Compare the same cached board before and after toggling and then a newly generated board. Verify an operation can actually launch. Use [host policy](MULTIPLAYER.md) for a shared configuration.
