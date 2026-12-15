# Horizon Update Tool

A Switch 2 homebrew toolkit for **game updates**, for consoles running kaiHEN.
Its interface uses borealis, so it looks like the console's own System Settings.

| Tool | What it does |
| --- | --- |
| **Back up update** | Copies a game's installed update to the microSD card. The update's archives stay encrypted, exactly as installed. Its content-meta record is kept byte-for-byte, and every file is hashed (SHA-256) and read back. The base game and DLC are never backed up. |
| **Restore update** | Installs a backed-up update to the microSD card and registers it with the system. Every file is checked before anything changes. Each archive is read back after it is installed. If a step fails, everything the restore created is rolled back. |
| **Remove update** | Removes an installed update and leaves the base game and save data. You can back it up first in the same step. |
| **Reset launch version** | Resets the launch version the system recorded for a game to v0 (1.0.0). Without this, the anti-downgrade check refuses to start a game older than the newest version you have played. |
| **Receive update from a nearby console** | Hosts a "Match Version With Local Users" room. Another console joins it from the game's Software Update menu, and this console's system receives, verifies and installs that console's update. It also works for older updates. |
## Install

Copy `HorizonUpdateTool.nro` to `sdmc:/switch/HorizonUpdateTool/HorizonUpdateTool.nro`,
then open it from hbmenu.

## Build

You need devkitPro with [ounce-devkit](https://github.com/ouncebrew/ounce-devkit)
(libounce, libkaihen) and the `switch-glm` package:

```sh
./build.sh
```

The output is `dist/switch/HorizonUpdateTool/HorizonUpdateTool.nro`.

## Credits

See [THIRD-PARTY.md](THIRD-PARTY.md). Thanks to the authors of borealis, Local Update Tool, and Game Vault.
