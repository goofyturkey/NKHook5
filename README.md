# NKHook5
A mod loader for Bloons TD 5 that greatly extends modding capabilities

[![Build](https://github.com/goofyturkey/NKHook5/actions/workflows/build.yml/badge.svg)](https://github.com/goofyturkey/NKHook5/actions/workflows/build.yml)
[![DevKit Android](https://github.com/goofyturkey/NKHook5/actions/workflows/devkit-android.yml/badge.svg)](https://github.com/goofyturkey/NKHook5/actions/workflows/devkit-android.yml)

NKHook5 also works with **Bloons Monkey City** (Steam version) — it detects which
game it was loaded into and adapts its signature search, patches and asset
loading accordingly.

# Supported games
| Game | Platform | Status |
| --- | --- | --- |
| Bloons TD 5 | Steam (`BTD5-Win.exe`), Kongregate (`BTD5-Kong.exe`), Kartridge | Supported |
| Bloons Monkey City | Steam (`MonkeyCity-Win.exe`) | Supported |
| Bloons Monkey City | Microsoft Store | Not supported (the store version cannot load proxy DLLs from the game folder) |

# Installing NKHook5
1. Download wininet.dll (This is the bootstrapper)
2. Download NKHook5.dll (This is the mod loader)
3. Copy wininet.dll into your game's folder
4. Copy NKHook5.dll into your game's folder
5. Create a "Mods" folder in your game's folder

The same steps apply to Bloons Monkey City — copy the files into the folder that
contains `MonkeyCity-Win.exe`.

# Mods and game compatibility
A mod's `modinfo.json` may declare which games it supports:

```json
{
  "name": "My Mod",
  "games": ["BTD5"]
}
```

Valid values are `"BTD5"` and `"BMC"`. Mods without a `games` field load in
every supported game; mods that list games are skipped (with a console warning)
when NKHook5 runs in a game that isn't listed.

# Signature overrides (NKHook5.signatures.json)
NKHook5 finds game functions by scanning the executable. If a signature can't be
found on your game build (for example a new Bloons Monkey City update), you can
supply patterns without recompiling by placing a `NKHook5.signatures.json` next
to `NKHook5.dll` (or in the game's working directory):

```json
{
  "CBloonsTD5Game_CCTOR": "55 8B EC 6A ?? 68 ?? ?? ?? ?? 64 ...",
  "CWeaponFactory_CCTOR": {
    "BMC": ["55 8B EC 6A ?? 68 ..."],
    "common": "55 8B EC 6A ?? 68 ..."
  },
  "CProjectile_VTable": "rtti:CProjectile",
  "SomeFunction": "ctor:CBloonsTD5Game",
  "SomeVirtual": "vtable:CSettingsScreen:16"
}
```

* Top-level keys must be signature names (as listed in `Signatures/Signature.h`).
* A string or list of strings is a byte pattern scanned in `.text`.
* An object scopes entries per game (`"BTD5"`, `"BMC"`, plus `"common"`/`"any"`/`"*"`).
* Prefixes: `pattern:` (explicit byte pattern), `rtti:` (class vtable),
  `ctor:` (constructor found via RTTI vtable writes), `vtable:` (virtual function
  by index).
* The value `"disable"` (or `"off"`/`"disabled"`) turns a signature off
  entirely — its patch is skipped. Handy to isolate a signature that matches
  the wrong place on a game build, per game:
  `"CApp_Init_Debugger_Patch": { "BMC": "disable" }`.

# Startup list
NKHook5 changes how Bloons TD 5 loads in a few ways, heres a list comparing vanilla to NKH5.

### Vanilla loading
```
	1. Exe is executed
	2. Windows loads necessary libraries
	3. Game execution begins
	4. Exe initializes CBloonsTD5Game
```
### NKHook5 loading
```
	1. Exe is executed
	2. Windows loads necessary libraries
	3. NKHook5 fakes being a needed library
	4. NKHook5 loads
	5. The game is detected (BTD5 / BMC)
	6. Patches are applied
	7. Game execution begins
	8. Exe starts initializing the game class (CBloonsTD5Game / BMC equivalent)
	9. NKHook5 initialization begins
	10. Mods are loaded & executed
	11. Game class continues being initialized
```
