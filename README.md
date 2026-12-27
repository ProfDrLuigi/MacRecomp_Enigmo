# Enigmo Deluxe for macOS

**Enigmo Deluxe 2.05 · Wrapper 1.1.0 · Apple silicon · macOS 26.6 or later**

Guide streams of liquid through 3D puzzles with bumpers, ramps and other tools. The Mac version runs natively on Apple silicon and uses Metal for rendering.

[Download the macOS wrapper](https://github.com/ProfDrLuigi/MacRecomp_Enigmo/releases/download/v1.1.0/Enigmo-Deluxe-macOS-arm64-1.1.0.zip) · [SHA-256](https://github.com/ProfDrLuigi/MacRecomp_Enigmo/releases/download/v1.1.0/SHA256SUMS)

## Screenshots

![Enigmo Deluxe launcher with game language, screen resolution and graphics settings](screenshots/launcher.png)

![Level 1 with a bumper placed beneath the water dispenser](screenshots/level-1.png)

*Level 1 rendered at 7680 × 4320 with 4× MSAA and 16× anisotropic filtering.*

## First launch

1. Unzip the release and open **Enigmo Deluxe.app**. The launcher downloads [work.zip](work.zip), checks its SHA-256 digest and installs the game under `~/Library/Application Support/PCNative/Enigmo Deluxe/work/`.
2. This repository is private. For automatic installation, use a GitHub account with read access and an existing Git login on your Mac. The launcher uses the macOS Git client to fetch the archive. You can also select a local copy of `work.zip` if the download fails.
3. Choose the game language and graphics settings, then click **Play**. Subsequent launches use the local installation and work offline.

## Full version

Google **“Enigmo Deluxe”** for information about the full version and how to obtain it. To activate the full game, enter your registered name, serial number and number of copies in the registration window. The game checks those details and saves the registration locally. You can also choose **Play Demo**.

## Features

- **Game language** offers Automatic, English, French, German, Spanish, Italian, Swedish and Dutch. The launcher follows the preferred macOS language independently. Automatic uses that language for the game too. The game language applies to menus, pause controls, the HUD, level editor, tutorial and in-game dialogs. Press **F1** to change it during play.
- **Screen resolution** uses the modes reported by your Mac. In fullscreen, the launcher temporarily switches the display mode. In a window, it sets the window size within the available desktop. F11 or quitting restores your previous display mode.
- **Internal resolution** offers 14 sizes, including 7680 × 4320 (8K UHD) and 7680 × 5760 (8K at 4:3). The game preserves its 4:3 proportions on widescreen displays.
- Choose the MSAA levels supported by your GPU, linear or up to 16× anisotropic filtering, and vertical sync.
- Native mouse and keyboard input, game preferences, local saves and an optional Metal HUD.
- Sound effects and optional local music. To add music from your own installation, copy the original Ogg tracks into `~/Library/Application Support/PCNative/Enigmo Deluxe/UserData/Data/Audio/`.
- **Open saves** opens the save folder in Finder once it exists. The first save prompts for a filename and defaults to `~/Library/Application Support/PCNative/Enigmo Deluxe/UserData/Saves/`. Subsequent saves reuse the same file. Choose **Continue Game** to select a saved game. Custom levels default to `UserData/Levels/` in the same profile. Press **F11** to toggle fullscreen.

The wrapper contains native code and runtime libraries. Game files are installed separately. Registration and save data stay in the separate `UserData` folder when the launcher replaces the `work` folder.

## Development

The [dev folder](dev/) contains the launcher, Metal renderer, translations and build scripts. See the [build instructions](dev/README.md).
