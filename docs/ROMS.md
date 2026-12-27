# Compatible ROMs

No ROM is here, and none may be added or linked: this page only says which version of each game the app was made with and tested on, so that you can check your own copy.

| Game | Console | Version tested | Size | SHA-1 of the ROM |
|---|---|---|---|---|
| Pokémon Pinball | Game Boy Color | USA, Australia | 1 MB | `9402014d14969432142abfde728c6f1a10ee4dac` |
| Pokémon Pinball Generations 1.6 | Game Boy Color | a patch (IPS) for the one above | 1 MB | `9407074cc9b5a93d731a07e2d24b9ca06ecf17d7` once patched |
| Super Robot Pinball | Game Boy Color | Japan, with the English patch 1.0 | 2 MB | `4448f657c364b101df81f927d732b8d181ca55c1` once patched |
| Little Mermaid II: Pinball Frenzy | Game Boy Color | USA, five languages, the cartridge with a motor | 1 MB | `0940a1a86127cf8228a6a015035d8189218f57db` |
| Kirby's Pinball Land | Game Boy | USA, Europe | 256 KB | `06efdb138ff56cd9522dece44adadd3fae169c76` |
| Kirby's Pinball Land DX 1.1 | Game Boy Color | a patch for the one above | 256 KB | `76abff06196ab52f4cb5d3ac6f23ff811f061fe1` once patched |
| Revenge of the 'Gator | Game Boy | USA, Europe | 64 KB | `493834db1c3c7859086a1c570a4bf5e5f6dd332b` |
| Revenge of the 'Gator Gold | Game Boy Color | a patch (IPS) for the one above | 256 KB | `40f4d6511369bb682a2fb043f09ed427ac307133` once patched |
| Psycho Pinball | Mega Drive | Europe | 1.5 MB | `2ea7befb7e52334111385667030ceb647157a397` |
| Devil Crash MD | Mega Drive | Japan | 512 KB | `58d447ecd6a6af9845cdd90ac3df0b5503535117` |
| Battle Pinball | Super Nintendo | Japan | 1.25 MB | `29c0b3b20da445f715e1a8df489efc8e407ee7c1` |
| Pokémon Pinball: Ruby & Sapphire | Game Boy Advance | USA | 8 MB | `9fec81ce2c5df589e0371a0bf2f92a5fe8db730b` |

To see yours: `sha1sum file` on Linux, `shasum file` on a Mac, `certutil -hashfile file SHA1` on Windows. When the app refuses a file as its first game, it shows the start of its SHA-1.

## How strict the app is

- **Pokémon Pinball and Generations 1.6: exactly these.** They are recognised by their SHA-1. The European and Japanese versions, and other versions of Generations, are refused: the game's routines are at other addresses there.
- **Pokémon Ruby & Sapphire: the USA version**, by the code in its header (`BPPE`) and its size. The European and Japanese ones are refused.
- **The others go by the name in their header**, so a copy with another checksum (another region, another patch) starts. If its code is not where the app expects it, its table can look wrong. Only the versions above were tested.

## Files

`.gb`, `.gbc`, `.md`, `.bin`, `.gen`, `.sfc`, `.smc`, `.gba`, or a `.zip` with one of them. What the file is, is read from what is in it, not from its name. Patches are `.ips` or `.bps`, alone or in a zip, added before or after their ROM; the app keeps the original ROM and never changes your file.

## Not supported

Sonic Spinball and any game not in the table. Dragon's Revenge, Crüe Ball, Jaki Crush, Pinball Dreams and Pinball Fantasies were in version 3.7 and are put aside: the app says so when you add one ([why](GAMES.md#put-aside)).
