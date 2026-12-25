# MT2 Waves

The water of MMORPG Tycoon 2 moves: waves, sun sparkles and foam that rolls onto the shore.

> 🛟 **Need help or found a bug?** Get support at [support.doodesch.de/mmorpgtycoon2-waves](https://support.doodesch.de/mmorpgtycoon2-waves).

> The sea moves right after a world is loaded, also with Radiance and Environment installed. The new wave look is brand new in 0.3.0, and the effects with Environment are young too. Tell me if something looks off.

![The same coast without and with Waves](listing/before-after.jpg)

![The water in motion, with Radiance in the same world](listing/film.webp)

## What it does

- A swell with crests in several sizes runs across the sea. Long waves travel faster than short ones.
- Fine ripples run over it, and the sun sparkles on the crests.
- The water is clear over the sand and deep blue in the troughs.
- Foam rolls onto the shore. With more wind, it also breaks on the high crests.
- Small waves fade out when you zoom away, so distant water stays calm.

The mod changes only the water the game already draws. It adds no extra drawing pass.

## Together with other mods

Waves works on its own.

| Also installed | What happens |
| --- | --- |
| Radiance | Reflections move with the waves |
| Environment | Waves run with the wind, rain draws rings, storms bring white crests, clouds dim the sparkles |

## Install

Requires Windows x64, MMORPG Tycoon 2 build 26719430 on Steam, [MT2 Mod Framework](https://www.nexusmods.com/mmorpgtycoon2/mods/25) 0.8.0 or later and a graphics driver with OpenGL 4.1.

1. Install MT2 Mod Framework.
2. Download Waves from [Nexus Mods](https://www.nexusmods.com/mmorpgtycoon2/mods/38) and install the ZIP with the [Vortex extension](https://www.nexusmods.com/site/mods/2465), or put the folder `doodesch.waves` into `mods` in your Framework profile.
3. Start the game and load a world.

## Settings

Change them in the in-game Mods window. They apply at once.

| Setting | Default | Meaning |
| --- | --- | --- |
| Wave height | 1 | 0 keeps the water of the game |
| Wave speed | 1 | |
| Sun sparkles on the water | on | |
| Foam rolls onto the shore | on | |

## Co-op and saves

The mod changes only your own picture. Other players do not need it. It writes nothing into your saves.

## Build

```powershell
cmake -S . -B build -A x64 -DMT2FW_SOURCE=<MT2 Mod Framework source>
cmake --build build --config Release
python tools/package_mod.py
```

## License

See [LICENSE.md](LICENSE.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Unofficial mod, not affiliated with VectorStorm.
