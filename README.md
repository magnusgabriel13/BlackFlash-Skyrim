![Black Flash for Skyrim](docs/banner.png)

# Black Flash — SKSE plugin for Skyrim SE/AE

A *Jujutsu Kaisen*-style **Black Flash** for Skyrim's melee combat. Press attack again within a tight timing window around the moment your hit lands and the strike becomes a Black Flash.

## Features

- **Black Flash:** in melee combat, press attack again within a short window around the moment the hit connects. The hit becomes a Black Flash:
  - 4x damage;
  - the enemy is frozen for 2 s (animation and AI paused);
  - black-and-red energy bursts out of the enemy, with a quick aura on the player;
  - camera shake, a "Black Flash!" message and a thunder crack.
- **Streak:** each consecutive Black Flash doubles the damage (4x, 8x, 16x, 32x...) and shows "N CONSECUTIVE BLACK FLASHES!!!". A hit that lands without a Black Flash resets the streak.
- **Death by Black Flash:**
  - **Humanoids:** the head is cut off and launched away, arms and legs are torn off and blood gushes from the wounds, leaving stains on the ground.
  - **Creatures:** they explode in blood and the body vanishes. The loot drops on the ground, or goes to the player if you set it to. Dragons stay intact so you can still absorb their soul.
- **MCM menu:** turn the mod on or off and tune the window before and after the impact in-game.

## Requirements

- Skyrim Special Edition or Anniversary Edition (1.5.97 to 1.6.x). **Does not work on VR.**
- [SKSE64](https://skse.silverlock.org/) for your game version.
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444).
- Optional, for the MCM menu: [SkyUI](https://www.nexusmods.com/skyrimspecialedition/mods/12604) and [MCM Helper](https://www.nexusmods.com/skyrimspecialedition/mods/53000). Without them the mod works normally, configured through the `.ini`.

## Installation

- **Mod Organizer 2 / Vortex:** install the zip like any other mod and enable it, including `BlackFlash.esp`. It is ESL-flagged, so it takes no load order slot, and it is only there for the MCM menu.
- **Manual:** copy `SKSE`, `MCM` and `BlackFlash.esp` into the game's `Data` folder and enable `BlackFlash.esp`.

To check that it loaded, open `Documents\My Games\Skyrim Special Edition\SKSE\BlackFlash.log`. It should contain "Black Flash loaded".

## Configuration

**In-game (MCM):** Pause menu → Mod Configuration → Black Flash. There you can turn the mod on or off and tune the window before and after the impact. Changes apply as soon as the menu closes, and MCM values take priority over the `.ini`.

**In `SKSE/Plugins/BlackFlash.ini`:** every option below. The file is read when the game starts, so restart the game after editing it.

| Option | Default | What it does |
|---|---|---|
| `bEnabled` | 1 | Turns the mod on or off (also a toggle in the MCM) |
| `fWindowBeforeMs` | 50 | How many ms **before** the impact a press still counts |
| `fWindowAfterMs` | 50 | How many ms **after** the impact a press still counts. If negative, the window ends before the impact (e.g. 125 / -25) |
| `fAntiSpamMs` | 200 | A press only counts if the previous one was at least X ms earlier |
| `fCooldown` | 0 | Minimum seconds between two Black Flashes |
| `fDamageMultiplier` | 4.0 | Damage multiplier of the 1st Black Flash |
| `fFreezeSeconds` | 2.0 | How long the enemy stays frozen |
| `bPauseAI` | 1 | Also pauses the enemy's AI while frozen |
| `bAllowBash` | 0 | Shield/bash hits count |
| `bEffectShader`, `fEffectSeconds` | 1, 2.0 | Black-and-red effect on the enemy |
| `bPlayerAura`, `fPlayerAuraSeconds` | 1, 0.6 | Quick aura on the player |
| `sFillColor`, `sEdgeColor`, `sParticleColor1..3` | black/red | Colors as RRGGBB |
| `sBaseShader`, `sCustomShader` | empty | `Plugin.esp\|0xFormID` to pick another EffectShader |
| `fCameraShakeStrength`, `fCameraShakeSeconds` | 0.6, 0.35 | Camera shake |
| `bShowNotification`, `sNotificationText` | 1, "Black Flash!" | On-screen message |
| `sSound` | `Skyrim.esm\|0x044F5C` | Impact sound (Sound Descriptor). Alternatives: `0x0AE765`, `0x10F1F1`, `0x03F20D`, `0x0A0F52` |
| `bStreak`, `fStreakDamageFactor` | 1, 2.0 | Streak, and the factor applied for each consecutive Black Flash |
| `sStreakText` | `{n} CONSECUTIVE BLACK FLASHES!!!` | Text from the 2nd in a row on (`{n}` = count) |
| `bGoreOnKill`, `fGoreBloodSeconds` | 1, 6 | Gore when a Black Flash kills |
| `fHeadLaunchSpeed` | 8 | How hard the head flies off (0 = not launched) |
| `bCreatureExplode` | 1 | Creatures explode in blood and the body vanishes (except dragons) |
| `bCreatureLootToPlayer` | 0 | 0 = loot drops on the ground; 1 = it goes to the player |
| `bZone`, `fZoneSeconds`, `fZoneWindowMultiplier` | 0, 10, 1.5 | "The Zone": after a Black Flash, the window is wider for a while |

## Known limitations

- **Only the head flies off as a loose object.** Arms and legs are removed but don't fly away, because Skyrim only exposes decapitation to plugins.
- **The invisible body of an exploded creature may reappear** if you leave the area and come back, or load a save (already without loot).
- Essential enemies don't die, so they are not dismembered.
- The extra damage is applied as direct damage. In some cases the game may not credit the kill to the player, which matters for crimes and stats.
- Only melee hits count. Bows, spells and damage over time (poisons, cloaks) don't trigger a Black Flash.

## Building

Requirements: Visual Studio 2022 (or Build Tools) with C++, Git and [xmake](https://xmake.io).

```powershell
git clone --recursive https://github.com/magnusgabriel13/BlackFlash-Skyrim.git
cd BlackFlash-Skyrim
xmake f -m releasedbg -y
xmake -y
```

The DLL ends up in `dist/SKSE/Plugins/BlackFlash.dll`. `BlackFlash.esp` (the MCM quest, no Creation Kit needed) is generated by `tools/make_esp.ps1`, and the MCM configuration lives in `dist/MCM/Config/BlackFlash`.

### Development: debug tools

The released build does not include the debug tools. To build a local version with the timing tool:

```powershell
xmake f -m releasedbg --bf_debug=y -y
xmake -y
```

Then, in `BlackFlash.ini`, set `bDebugTiming = 1` (shows on screen, for each hit, the closest press in ms and why it was rejected) and/or `bDebugLog = 1` (detailed log). To go back to the normal build, run `xmake f --bf_debug=n -y` and then `xmake -y`.

The plugin uses [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG), included as a submodule.

## Changelog

- **0.1.2:** Fixed the freeze: frozen enemies now fully stop (no movement, attacks, casting or damage) and return to the exact position and facing they had when the Black Flash landed, instead of teleporting when released.
- **0.1.1:** Added MCM toggle to enable/disable Black Flash (`bEnabled`).
- **0.1.0:** First release.

## License

GPL-3.0 (see `LICENSE`). Inspired by the Black Flash from *Jujutsu Kaisen*. The mod uses no assets from the anime: all effects, sounds and blood come from vanilla Skyrim.
