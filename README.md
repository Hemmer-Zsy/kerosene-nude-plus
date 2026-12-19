# Nude Plus · Body details for all NPCs

[简体中文](README.zh-CN.md) · [Compatibility](docs/compatibility.md) · [Settings](settings/README.md) · [Troubleshooting](docs/troubleshooting.md)

Jason and Lucia have their own nude models. [Kerosene 0.14](https://github.com/ACDevkit/Kerosene/releases/tag/v0.14.0-alpha) also lets you undress any NPC. Some NPC outfits omit body parts normally covered by clothing.

Nude Plus fills those gaps when you use **Take Off Everything** or **Stay Undressed**. It works on the NPC selected in Kerosene. No model swap or modified host is required.

## Matching and restoration

The [addon](src/addon.cpp) uses the `Ped` passed by Kerosene. It checks the character’s build, skin tone, upper and lower body materials, worn items and variants. It preserves existing nipples, areolas, genitals and pubic hair, filling only missing slots with parts from the game. Unsupported body types are skipped.

Head and face accessories, jewelry, watches and nail art stay on. Clothing and equipment, including holsters, body armor and bags, come off where the underlying body is available. Tan lines are left alone.

## Installation

GTA VI, offline story mode, Xbox Series 1.0.2.1. Tested on Windows x64 with stock Kerosene 0.14.0-alpha (LARP), ViceHook 0.20.0 and VODKA 0.8.1. The addon checks the [host binary](docs/compatibility.md) on startup.

1. Back up your saves and close the game.
2. Download `Nude-Plus-1.0.zip` from **Releases → v1.0 → Assets**. Copy `mods/KeroseneNudePlus.asi` next to `Kerosene.asi` in the active profile.
3. In free roam, select an NPC in **NPC Inspector → Clothing** and choose **Take Off Everything**.

## Wardrobe controls

| Target | Kerosene menu |
| --- | --- |
| Selected NPC | **NPC Inspector → Clothing** |
| Last spawned NPC | **Peds → Spawner → Clothing** |
| Current character | **Wardrobe** |

**Stay Undressed** is set per NPC. **Put Clothes Back** turns it off, restores the saved outfit and its variants, and removes added parts in one step. If only Kerosene has a record, Kerosene handles the restore.

### Current character

**Addons → Nude Plus** shows the source of each detail and the size controls available for the current skeleton. The three shortcuts share the current character’s wardrobe settings. The menu uses Kerosene’s language setting (nine languages).

[![Nude Plus menu in English and Chinese](screenshots/menu.png)](screenshots/menu.png)

[Offline preview](screenshots/README.md) using a sample Jason profile. **100%** is the original size. See [profile settings](settings/README.md).

## Test coverage

**Catalog.** All 2,540 model keys, names and body codes matched the original data. The catalog includes animals. The 2,180 entries with standard male or female codes still require runtime checks.

| Matching data | Records |
| --- | ---: |
| Skin entries used for male color calibration | 126 |
| Upper and lower body material mappings | 325 |
| Original head, skin and body combinations | 461 |
| Female head IDs used to estimate skin tone when needed | 613 |

**In game.** Tests used nine models on temporary, hidden characters. All 42 restores used one submission each. The first change observed by the script matched the saved outfit in every case. [Results by model](docs/validation.md) include sampling limits.

## Updates and removal

Use **Put Clothes Back** for each affected character before switching models, reloading or quitting. Outfit records are temporary. With the game closed, replace the ASI to update or remove it to uninstall. Preferences are stored in `mods/Kerosene/addons/previewplus.nudeplus/`.

Disable the addon in **Settings → Advanced → Addon Settings**. Updates are manual. See [local data](docs/privacy.md) and [recovery steps](docs/troubleshooting.md).

## Build

Use PowerShell 7, LLVM, MSVC x64 libraries and the Windows 10 SDK. Adjust the paths for your toolchain.

```powershell
.\build.ps1 -Sdk 'D:\toolchain\winsysroot' -Bin 'D:\toolchain\llvm\bin'
```

[Build script](build.ps1) · [Offline tests](tests/README.md)

## License and credits

Maintainer: [@Hemmer-Zsy](https://github.com/Hemmer-Zsy)  
Copyright (c) 2026 Hemmer-Zsy and Nude Plus contributors  
License: GPL-3.0-or-later

[GPL v3](LICENSE) · [Contributors](CREDITS.txt) · [Third-party notices](LICENSES.txt)

Independent project. No affiliation with Rockstar Games or Take-Two Interactive. No game files included.
