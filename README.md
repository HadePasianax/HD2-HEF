# Helldivers Extension Framework (HEF)

**[GNU General Public License v3.0 (GPL-3.0)](LICENSE)** applies to HEF, Content Filtering Lab, Status Lab and the training example. See [third-party notices](THIRD-PARTY-NOTICES.md) for bundled components.

[Weapon attachments](docs/ATTACHMENTS.md) and [armor passive replacement](docs/PASSIVES.md) are available to mod authors in this release.

HEF 0.1.1 gives HellForge mods a shared way to add effects, update the Galactic War interface, work with local samples and change which items or missions players can select.

**[Download HEF 0.1.1](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HD2-HEF-0.1.1.zip)** · [Developer guide](docs/DEVELOPERS.md) · [Report an issue](https://github.com/HadePasianax/HD2-HEF/issues)

## For players

1. Use HellForge with SDK 20 support and game build 25480438. HEF checks the game build at startup.
2. Import the release ZIP through HellForge and enable **Helldivers Extension Framework**. For manual installation, extract it into a single folder under HellForge's `mods` directory. The manifest and `hef.dll` belong together at the top of that folder.
3. Enable the mod that requires HEF and restart the game. Remove older HEF copies before updating. Back up custom settings first.

HEF alone has no test menu; refer to the example lab mods. Neither testing lab is required. If another mod specifically requires Explosives Library, keep that dependency.

## What mods can do

| Feature | Example |
| --- | --- |
| Status effects and editor support | Register a timed effect and expose its settings in the HellForge editor. |
| Ground effects and hazards | Leave a temporary patch at an impact site or place a hazard that reacts to movement. |
| Dispatches and planet effects | Publish a message under Z or show a planet modifier under C and apply it during missions. |
| Local sample inventory | Check the player's balance and spend samples on a mod upgrade. |
| Equipment and operation filters | Swap a weapon variant, hide a conflicting stratagem or restrict mission layouts. |
| Passives | Swap an armor passive for another globally. |
| Attachment handling | Expands the add_attachment function within Hellforge to render the attachments in the customization menu. |

## Multiplayer

Use matching HEF and gameplay mod versions on all participating machines. Each mod chooses its filtering policy. Local rules only affect your machine. Host rules share definitions. Squad rules can also react to teammates' choices. The host resolves conflicting picks in the order it observes them and wins ties. Network delay can affect close selections.

## Local data and removal

HEF tracks local samples by default and restores saved balances into the native session inventory. It does not edit the HellForge backend or teammates' accounts. The default folder is `userdata/environment/Local/Hade/HEF/default` under HellForge. Keep `sample-state.json` and `sample-journal.jsonl` together when backing up. Close the game first. For multiple profiles, choose a distinct `storage_slot` in `hef.ini` before starting each profile. Use lowercase letters, digits, underscores or hyphens.

To uninstall, switch back to standard equipment, close the game and disable dependent mods before removing HEF. Local balances stop being restored when HEF is disabled. Keep your backup for later use.

## Troubleshooting

Check the latest session's `game/mod-hade.hef.log` for `Helldivers Extension Framework 0.1.1`. If missing, check the mod loader log for duplicate copies or a build mismatch. For filtering problems, set `content=1` under `[diagnostics]` in `hef.ini` and restart. Restore it to zero after testing. Report the versions, host or guest role, exact steps, and relevant log lines with account IDs and local paths removed.

## For mod developers

Start with [the developer guide](docs/DEVELOPERS.md), [all 53 API calls](docs/API.md) or [the runnable training mod](examples/README.md). The source tree includes two full development labs.

- [Attachment Lab](examples/attachment-lab/README.md) demonstrates optics, grips, muzzles, magazines and automatic fallback.
- [Content Filtering Lab](examples/content-lab/README.md) demonstrates a reusable F1 overlay, weapon and stratagem replacement, selection persistence, outfit, booster and pattern filters, mission rules, armor passive replacement and squad synchronization.
- [Status Lab](examples/status-lab/README.md) demonstrates Frostbite, incendiary wire, grenade impacts, sample controls, dispatches and a planet-specific movement bonus.

[Download Attachment Lab dev.5 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HEF-Attachment-Lab-0.1.0-dev.5.zip) · [Download Content Filtering Lab dev.61 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HEF-Content-Filtering-Lab-0.1.0-dev.61.zip) · [Download Status Lab dev.49 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HEF-Status-Lab-0.1.0-dev.49.zip)

Install HEF 0.1.1 separately. Import the desired lab ZIP into HellForge, enable both mods and restart.

The labs are optional developer tools. They can alter loadouts, sample balances and mission gameplay. Keep them out of regular player installations.

## Building and licensing

From the source root on Windows, run `./scripts/build.ps1 -Zig C:/path/to/zig.exe` in PowerShell. The release uses Zig 0.17.0 targeting Windows x64 and the included SDK 20 headers. Run `./examples/build.ps1` with the same Zig path, then `python scripts/package.py` to create all four ZIPs in `dist`.

See [LICENSE](LICENSE) and [third-party notices](THIRD-PARTY-NOTICES.md) for the GPL-3.0 framework, Explosives Library attribution and bundled SDK terms.

## AI Disclosure
ChatGPT 6.3 Astra and 6.1 Sol were used in the development, research, testing, and documentation for HEF
