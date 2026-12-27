# HEF training mod

**[GNU General Public License v3.0 (GPL-3.0)](../LICENSE)** applies to HEF, Content Filtering Lab, Status Lab and the training example. See [third-party notices](../THIRD-PARTY-NOTICES.md) for bundled components.

Build from the main branch source checkout. The player release ZIP contains the framework. This separate training mod changes gameplay and registers real test equipment. Use an isolated test profile and disable other labs or mods touching the same equipment and avatar settings.

## Full lab sources

[Download Attachment Lab dev.5 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HEF-Attachment-Lab-0.1.0-dev.5.zip) · [Download Content Filtering Lab dev.61 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HEF-Content-Filtering-Lab-0.1.0-dev.61.zip) | [Download Status Lab dev.49 ZIP](https://github.com/HadePasianax/HD2-HEF/releases/download/v0.1.1/HEF-Status-Lab-0.1.0-dev.49.zip)

Install HEF 0.1.1 separately. Import the desired lab ZIP into HellForge, enable both mods and restart.

The same build command also compiles [Content Filtering Lab](content-lab/README.md) and [Status Lab](status-lab/README.md) into their own folders under build. Choose **one** example alongside HEF per test. The controls below are for the smaller training mod only.

## Run it

1. On Windows x64 install HEF 0.1.1 for SDK 20 and game build 25480438. Keep one framework copy enabled and load it first.
2. In PowerShell at the repository root run the command below with Zig 0.17.0. It builds the DLL and runs [offline purchase tests](test_purchase.c) against a fake inventory.
3. Copy the entire `build/training.hef-examples` folder into your HellForge mods directory. Enable **HEF API Examples** and restart. Check the example log for `Training copies ready` on the ship.
4. Focus the game, hold **Ctrl + Shift** and tap a top-row number. Release the number before pressing again. These are direct test shortcuts. There is no menu. Check `HEF example N accepted=1` for local acceptance, then verify the result in game.

```powershell
./examples/build.ps1 -Zig C:/path/to/zig.exe
```

| Key | On the ship | In a mission |
|---|---|---|
| 1 | Request 1.2 times normal scale with an active avatar | Same. Watch the return to baseline after four seconds |
| 2 | Toggle the training dispatch and check Z | Place an outlined Frostbite patch. Walk out and wait for expiry |
| 3 | Toggle Accelerated Deployment. Check C over Oslo Station | Place incendiary wire. Stand still, then walk through it |
| 4 | Log all three local sample counts | As host or solo place an EMS sphere. Press again before six seconds to cancel |
| 5 | Toggle Punisher Plasma / Damped Plasma | Not available |
| 6 | Toggle Orbital Precision Strike / Training Precision Strike | Not available |
| 7 | Toggle the three [equipment rules](../docs/FILTERING.md) | Not available |
| 8 | Toggle [Commando operations and layout filtering](../docs/MISSIONS.md) | Not available |
| 9 | Toggle local / squad scope for key 7 only | Not available |

For the speed test, enable 3 on each machine before dropping on Oslo Station. Compare the same route with the card off and on. For the squad test, follow the [host and guest checklist](../docs/MULTIPLAYER.md). Keys 5-9 wait for the two training copies. The [entry point](demo.c) routes each key by game state.

**Real spending is disabled by default.** Adding `-EnableSampleSpend` to the build command makes the first activation of 5 charge one common sample for a process-local pass. The debit can survive a restart even though the pass expires. A later swap failure does not refund the pass. Back up the profile first. Rebuild without the switch and recopy to return to the free version.

Before removing the training mod, restore the standard equipment, clear the toggles, close the game and disable the example. The examples use native hooks and callbacks that must remain loaded for the session.

[Developer guide](../docs/DEVELOPERS.md) | [Function reference](../docs/API.md) | [Troubleshooting](../docs/TROUBLESHOOTING.md)
