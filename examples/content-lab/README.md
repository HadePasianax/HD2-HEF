# Content Filtering Lab · dev.61

**[GNU General Public License v3.0 (GPL-3.0)](../../LICENSE)** applies to HEF, Content Filtering Lab, Status Lab and the training example. See [third-party notices](../../THIRD-PARTY-NOTICES.md) for bundled components.

[Download Content Filtering Lab dev.61 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HEF-Content-Filtering-Lab-0.1.0-dev.61.zip) · [Required HEF 0.1.1 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HD2-HEF-0.1.1.zip)

Import both ZIPs separately in HellForge, enable both mods and restart. Skip compilation when using the downloads.

## Building from source and testing

This is the full F1 test mod for HEF 0.1.1. [Build from the repository root](../README.md) and install only `build/hade.hef-content-lab` alongside HEF for this test. Keep a backup of your loadout. This lab registers new items and installs conditional rules automatically. F1 opens the menu on the ship.

## Read the code in this order

1. [lab.c](src/lab.c) registers test weapons and a strike in hellforge_mod_init. Follow tick for initialization, automatic rules and deferred actions. Follow choose for each F1 command.
2. [lab_models.inc](src/lab_models.inc) handles model setup. Check both the Armory preview and the weapon in a mission.
3. [lab_ui.inc](src/lab_ui.inc) registers one overlay and queues commands for the game thread. Reopening the menu reuses that registration.
4. [persistence.inc](src/persistence.inc) uses redirected LOCALAPPDATA under `Hade/CFL/content-selections.ini`. Variant preference belongs to this mod. Forks need their own storage path, registration names and owner tokens.

## Smoke test

- Cycle Standard → A → B → Standard on Punisher Plasma. Relaunch on a variant and check restoration. Try Peacemaker, G-12 and Precision Strike while equipped in a draft. Check both swap directions and duplicates.
- Toggle Hellpod Space Optimization after equipping it. Inspect the empty slot locally and from another player. Try the outfit and both skin controls before opening customization.
- Check Talon/Scythe, Sapper/Double-Edged Sickle and the three fire items. Repeat with [squad scope](../../docs/MULTIPLAYER.md) and a late join.
- Compare [layout, city and Commando filters](../../docs/MISSIONS.md) separately. Check generation and live modes on the same board.

Restore Standard and turn off replacements before disabling CFL. Close the game before changing its saved preferences.

## Armor passive replacement

Equip Advanced Filtration armor. Use F1 on the ship to switch Advanced Filtration to Engineering Kit. Reopen the Armory and check grenade capacity on deployment. Toggle it off to restore the original passive. In co-op enable squad filtering on both machines and use the host’s toggle.
