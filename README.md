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

Typical flows:

- **Roll back to 1.0**: back up the update, remove it, then reset the launch version. The app offers each next step.
- **Go back to an update you backed up**: Restore. If another update is installed, the app offers to back it up and replace it. It then offers the launch-version reset if one is needed.
- **Get an older or newer update from another console**: Receive Update.

> **Status:** this was built against ounce-devkit and compiles cleanly, but it
> has **not yet been tested on a console**. Backing up only reads from the
> console. Restore, remove and launch-version reset change system records.
> They follow sequences other Switch 2 tools use, but run them with a
> backup in hand.

Keep backups for your own consoles and games. Don't share or download them.
Restoring an update doesn't restore licenses or save data.

## Requirements

- A Switch 2 running kaiHEN (HEN protocol 6 or newer; protocol 7 recommended)
- Start kaiHEN through a game **other than** the one you want to change. The app
  refuses to modify a game that is running.

## Install

Copy `HorizonUpdateTool.nro` to `sdmc:/switch/HorizonUpdateTool/HorizonUpdateTool.nro`,
then open it from hbmenu.

The app writes these files:

```text
sdmc:/switch/HorizonUpdateTool/hut.log                     log, recreated at every start
sdmc:/switch/HorizonUpdateTool/backups/<TitleID>/v<version>_<date>/
    manifest.json      versions, sizes and SHA-256 of everything
    record.bin         the update's content-meta record, byte-for-byte
    <id>.cnmt.nca, <id>.nca ...   the update's archives
    icon.jpg
sdmc:/switch/HorizonUpdateTool/restore-journal.json        only while a restore runs
```

If a restore is interrupted, by a crash or by power loss, the app rolls it back
the next time it starts.

## Build

You need devkitPro with [ounce-devkit](https://github.com/ouncebrew/ounce-devkit)
(libounce, libkaihen) and the `switch-glm` package:

```sh
./build.sh
```

The output is `dist/switch/HorizonUpdateTool/HorizonUpdateTool.nro`.

Host tests (no console needed):

```sh
tests/run.sh
```

### How the UI runs on Switch 2

borealis's native Switch backend draws with nanovg on deko3d. libounce ships
**drako3d**, the deko3d API for the Switch 2 GPU. The build links drako3d, and
`uam2` compiles nanovg's shaders for the Switch 2 GPU (SM 8.6). See
`CMakeLists.txt` and `THIRD-PARTY.md`.

## Source layout

```text
source/core/     title discovery, NS/NCM records, backup/restore/remove, launch version, kaiHEN
source/share/    local wireless receive (vendored Local Update Tool room + wrapper)
source/ui/       borealis screens
third_party/     borealis
tests/           host tests
```

## Credits

See [THIRD-PARTY.md](THIRD-PARTY.md). Thanks to the kaiHEN and ouncebrew
developers, and to the authors of borealis, Local Update Tool, Reset Launch
Version, Game Vault and KaiDump.
