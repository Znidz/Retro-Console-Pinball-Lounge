# Forking this project

The source is commented throughout: each file says at its top what it is for. Start with [AGENTS.md](../AGENTS.md); [AI-PROMPTS.md](AI-PROMPTS.md) has prompts ready to paste for an AI assistant.

## The emulators inside, and what was changed in them

- **Game Boy:** Pinball NS's own.
- **Mega Drive:** [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX), in `src/md/gpgx`. Its changes: `cart_hw/yx5200.c` is an empty one, the Mega CD's processor is left out of the builds, and `sound/ym2612.c` has a silent mode.
- **Super Nintendo:** [LakeSnes](https://github.com/dinkc64/LakeSnes), in `src/sn/lakesnes`. Its changes are in [`README-changes.md`](../src/sn/lakesnes/README-changes.md).
- **Game Boy Advance:** [mGBA](https://github.com/mgba-emu/mgba), in `src/ag/mgba`. Its changes are in [`README-changes.md`](../src/ag/mgba/README-changes.md).

## If you publish a fork

- **Licences.** Genesis Plus GX is under its own licence, which does not allow selling it or using it commercially, and asks that a modified version comes with its complete source (`src/md/gpgx/LICENSE.txt`). mGBA is under the Mozilla Public License 2.0: its files keep that licence, and their source must be available with your changes (`src/ag/mgba/LICENSE.txt`). Neither Pinball NS nor this fork has a licence file for the rest of the code: ask their authors before using it beyond what GitHub's terms allow.
- **Your own identity.** Change the package name (`com.znidz.srpns`, in `platform/android/AndroidManifest.xml`, the folder and first line of `MainActivity.java`, `main_android.c` and `build_apk.sh`) so that both apps can be installed together, and use your own signing key: a base64 keystore in the secret `ANDROID_KEYSTORE_B64`, its password in `ANDROID_KEYSTORE_PASS`. Without them each build gets a throwaway key and does not install over the one before.
- **Your own leaderboard**, or none: `BOARD_SITE` in `platform/mobile/board.h` is this project's ([server/README.md](../server/README.md)).
- **No ROMs**, in the repository or in its releases.

## Building

GitHub builds the APK and the PortMaster zip at each push to `main` (`.github/workflows/android.yml`, `platform/android/build_apk.sh`, `platform/portmaster/build.sh`). For the other systems, see [README-Pinball-NS.md](../README-Pinball-NS.md).
