# Capacity and performance in HEF 0.1.0

These are shared ceilings across mods. HEF grows content tables as needed. A table slot is a record managed by HEF. Adding another rule uses the existing framework hooks. These numbers describe HEF storage, not HellForge's hook capacity.

| Resource | Maximum |
|---|---:|
| Status definitions / field templates / live fields | 1024 / 512 / 64 |
| Pending self requests | 8 |
| Dispatches / staged planet stratagems | 128 / 16 |
| Planet cards / mission bindings | 128 / 128 |
| Hide claims including generation filters | 4096 |
| Equipment rules including helper links / conditions per rule | 2048 / 8 |
| True condition flags / selected-stratagem links | 2048 / 1024 |
| Weapon / stratagem replacements | 512 each |
| Operation mode policies | 512 |
| Layout / operation fallback policies | 256 each, 8 choices per source |
| Synchronized owners | 128 |
| Serialized content snapshot / payload per part | 512 KiB / 984 bytes |
| Pending sample buffer / journal size limit | 64 KiB / 256 KiB |

See [content tables](../src/content_tables.inc), [wire format](../src/content_wire.inc), [status limits](../src/status_editor.h) and [war registry](../src/war.inc). A native UI can have less room than a registry. Card text updates allocate two lookup entries when the text or icon changes. Insertion fails when the retained pool already exceeds 4092 entries.

## How to stay within budget

- Register once, then update only on a change. Reuse rule keys and clear flags when false. Check return codes and undo partial setup before showing success. Use separate owners only for independently released or synchronized groups.
- Put multiple requirements in one AND rule. Eight possible inputs allow 255 nonempty subsets. Materializing every subset for eight targets would consume 2040 of the 2048 rule slots. Prefer the smallest sufficient conditions.
- A 0.25-second interval permits four pulses per second per field. At 64 fields that is 256 pulse opportunities per second before target checks. Avoid allocations, file writes and catalogue scans inside callbacks.
- Keep the overlay registered once. Queue a command from drawing and execute it on the game thread as [CFL does](../examples/content-lab/src/lab_ui.inc). Avoid rebuilding filters on each draw.
- Large synchronized configurations cost bandwidth even within table limits. HEF validates sender, version, serial, part lengths and checksum before applying a complete snapshot. The receiver allows two seconds for recent progress and treats a received snapshot older than eight seconds as stale when progress stops. Do not resend changes from a per-frame loop.
- Squad matching uses a bit per rule (up to 256 bytes of match bits). Expect roughly one-second heartbeats and a 3.5-second stale peer window. Self requests time out after five seconds. Planet binding snapshots carry up to 31 rows per part and expire after roughly four seconds. These timings are implementation details, not delivery guarantees.

[Developer guide](DEVELOPERS.md) · [Multiplayer tests](MULTIPLAYER.md)
