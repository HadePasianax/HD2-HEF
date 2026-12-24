# Status Lab · dev.49

**[GNU General Public License v3.0 (GPL-3.0)](../../LICENSE)** applies to HEF, Content Filtering Lab, Status Lab and the training example. See [third-party notices](../../THIRD-PARTY-NOTICES.md) for bundled components.

[Download Status Lab dev.49 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.0/HEF-Status-Lab-0.1.0-dev.49.zip) · [Required HEF 0.1.0 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.0/HD2-HEF-0.1.0.zip)

Import both ZIPs separately in HellForge, enable both mods and restart. Skip compilation when using the downloads.

## Building from source and testing

This is the full gameplay test mod. [Build from the repository root](../README.md) and install `build/hade.hef-status-lab` alongside HEF 0.1.0. Run separately from the training mod. Both use the same native hooks. Use a test profile and start solo. These actions can kill your character, affect teammates and change saved local sample balances.

| Input | Test |
|---|---|
| Page Up / Page Down | Grow to 1.5× or shrink to 0.5× and return to baseline |
| Home / End | Self-ignite or apply Frostbite |
| Numpad 6 / 7 / 8 | Place movement-triggered wire, a stun cloud or burning ground |
| Numpad 9 | Arm the next G-16 Impact for 30 seconds. Press again to disarm. The normal explosion remains active |
| Ctrl + Alt + F7 on ship | Toggle a dispatch and visual-only card. Reopen Z and C |
| Ctrl + Alt + F6 | Toggle the sample controls and overlay. Framework tracking continues |
| Ctrl + Alt + 0 / 1 / 2 / 3 | Read balances and journal, or select common, rare or super with the controls enabled |
| Ctrl + Alt + numpad plus / minus | Add or spend one of the selected tier |

Use Num Lock for the keypad. The lab also registers Accelerated Deployment on Oslo Station automatically. Check the planet card, compare movement in and outside the mission and verify cleanup after death.

## Source walkthrough

- [lab.c](src/lab.c) connects to HEF, registers editor definitions, handles input and applies the speed modifier. Begin at connect and lab_tick.
- [frostbite.c](src/frostbite.c) implements the native carrier, damage, slowdown and cleanup. FROST_DAMAGE_NAME lets the smaller training mod reuse it under a distinct ID.
- [impact.inc](src/impact.inc) handles grenade arming and host attribution. Have a guest arm and throw one G-16. Check the field on both clients and confirm a second throw is ordinary.
- [samples.inc](src/samples.inc) separates test controls from framework persistence. Read [sample recovery](../../docs/SAMPLES.md) before using the write keys.

For new mods, start with the [smaller example](../effects.inc) and bring over only the callbacks you need.
