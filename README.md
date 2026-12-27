# Enigmo Deluxe for macOS

**Enigmo Deluxe 2.05 · Wrapper 1.0.0 · Apple silicon · macOS 26.6 or later**

Guide streams of liquid through 3D puzzles with bumpers, ramps and other tools. The Mac version runs natively on Apple silicon and uses Metal for rendering.

[Download the macOS wrapper](https://github.com/ProfDrLuigi/MacRecomp_Enigmo/releases/download/v1.0.0/Enigmo-Deluxe-macOS-arm64-1.0.0.zip) · [SHA-256](https://github.com/ProfDrLuigi/MacRecomp_Enigmo/releases/download/v1.0.0/SHA256SUMS)

## First launch

1. Unzip the release and open **Enigmo Deluxe.app**. The launcher downloads [work.zip](work.zip), checks its SHA-256 digest and installs the game under `~/Library/Application Support/PCNative/Enigmo Deluxe/work/`.
2. This repository is private. For automatic installation, use a GitHub account with read access and an existing Git login on your Mac. The launcher uses the macOS Git client to fetch the archive. You can also select a local copy of `work.zip` if the download fails.
3. Choose an internal resolution and click **Play**. Subsequent launches use the local installation and work offline.

## Full version

Google **“Enigmo Deluxe”** for information about the full version and how to obtain it. To activate the full game, enter your registered name, serial number and order number in the registration window. The game checks those details and saves the registration locally. You can also choose **Play Demo**.

## Features

- Eight internal resolutions from 640 × 480 to 2560 × 1920, with 4:3 scaling and fullscreen support.
- German or English launcher based on the macOS language. The game supports English, French, German, Spanish, Italian, Swedish and Dutch.
- Native mouse and keyboard input, game preferences, local saves and an optional Metal HUD.
- Sound effects and optional local music. To add music from your own installation, copy the original Ogg tracks into `~/Library/Application Support/PCNative/Enigmo Deluxe/UserData/Data/Audio/`.
- **Open saves** opens your local profile in Finder. Press **F1** in the game to change preferences and **F11** to toggle fullscreen.

The wrapper contains native code and runtime libraries. Game files are installed separately. Registration and save data stay in the separate `UserData` folder when the launcher replaces the `work` folder.
