# Enigmo Deluxe 2.05 for Apple silicon

This port translates the Windows PE32 game into ARM64 code. The Win32 host
comes from PCRecomp. The Direct3D 8 fixed-function renderer uses Metal 4.0
shaders, render encoders, SDL2-compat and SDL3. Deployment target macOS 26.6.

## Build the wrapper

Use an Apple silicon Mac, Xcode, Python 3.11 or later and native Homebrew
SDL2-compat, SDL2_ttf, SDL3, libogg and libvorbis. Supply a PCNative checkout
with the Fizzwizzle recompiler, Anno 1602 CPU extensions and the icon tooling.
The external PCRecomp checkout must be clean and at
`7f1de8658196bfbc116b426475df9c4471bb7c93`.

```sh
export PCNATIVE_ROOT="$HOME/Documents/GitHub/PCNative"
export PCNATIVE_DEPS_ROOT=/Volumes/Swap/Recomp-Stuff/PCNative
build="$PCNATIVE_DEPS_ROOT/builds/enigmo-deluxe"
python3 -m pip install --target "$PCNATIVE_DEPS_ROOT/tools/enigmo/python" -r requirements.txt
python3 -B package.py ../work.zip "$build" "$build/Enigmo Deluxe.app"
```

Run these commands from this directory. In the PCNative checkout, substitute
`ports/enigmo-deluxe` for the working directory and supply the path to your
private work.zip. The external dependencies folder must contain
`sources/pcrecomp` and the three ARM64 runtime libraries under
`builds/enigmo-deluxe/Frameworks`. Use `libSDL2-2.0.0.dylib`,
`libSDL2_ttf-2.0.0.dylib` with FreeType linked statically, and
`libSDL3.dylib`. Their install IDs use `@rpath`, and the SDL2_ttf link
to SDL2 uses `@loader_path`. See PCNative's `ports/fizzwizzle/package_app.py`
for the library packaging helper.

The build checks the archive and PE32 image against the pinned hashes, lifts
the game, builds the native host, copies the seven localizations and signs
the app ad hoc. The launcher checks the installed files on every start. On first launch,
the wrapper uses macOS /usr/bin/curl to download the pinned work.zip over HTTPS.
Players can also select a local copy. Both paths verify the archive and each
extracted file against the bundled manifest.

To rebuild the local pack from your own installer, use 7-Zip and UPX 5.2.0
under `tools/enigmo/upx/5.2.0/bin/upx`. Pass the original installer to
`package.py` instead of work.zip. Then run `python3 -B work_pack.py BUILD OUTPUT`
and compare its manifest to `work.json`. The music tracks and AVI are excluded.

## Runtime behavior

- `work` is the verified installation. `UserData` holds the player's preferences,
  registration, saves and optional local music. Both are under
  `~/Library/Application Support/PCNative/Enigmo Deluxe/`.
- The game uses its original registration validation. No serial or player
  profile belongs in source control or the wrapper.
- The display setting selects a macOS mode for fullscreen and sizes the
  window within the usable desktop in windowed mode. Fullscreen changes use
  Core Graphics application-only transactions, restored on F11 or exit.
- The game keeps its own 4:3 coordinates. Metal scales the viewport to the
  selected internal target independently of display size. Multisampling uses
  a matching depth attachment and resolves to the presentation texture.
  Anisotropic filtering generates mipmaps for uploaded textures.
- The launcher uses the macOS language. The game language is applied after
  reading Preferences. An explicit in-game language change updates the launcher.
  The seven language indices and their dialog controls are listed in Settings.h.
  GameText.m supplies localized menu and pause strings in Mac Roman. The game
  measures those strings to place the buttons and calculate their hit areas.
  The tutorial, demo and credits screens are localized in memory during loading.
  The renderer draws translated HUD and editor labels on a copy of the original
  pixels. Changing languages with F1 refreshes the labels during gameplay.
- Campaign save and load panels start in UserData/Saves. The first save
  prompts for a filename. Later saves use the same file for that campaign.
  The level editor opens its own file dialog in UserData/Levels.
- Icon.png is the supplied app artwork. The packaging script creates the Mac
  icon set and bundles Enigmo.icns for Finder, the Dock and the launcher.

## Verification

On macOS 27.3 with an M4 Max, tests used the Metal HUD and SDL dummy audio.
The original registration rejected an invalid entry and accepted a valid one.
Offline relaunch, localized menus, level 1, mouse dragging, 7680 × 4320 with
4× MSAA and 16× filtering, and 7680 × 5760 with 2× MSAA were exercised.
The fullscreen test switched to 1728 × 1117 and restored the previous mode.
All seven language tables, pause menus and the language change during play
were checked. A new custom level was opened in the editor. The full campaign
and all hardware combinations remain untested. The legacy AVI intro is skipped. The Win32 network services are
unavailable. The PE lift contains untranslated legacy CPU-specific paths.
