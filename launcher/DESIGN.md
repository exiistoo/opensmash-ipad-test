# OpenSmash's launcher on the iPad: design

Started 2027-01-01. Base: OpenSmash 0.6.8. Nothing here has run on the iPad unless the section "State" says so.

## Choice

**(a) The real Avalonia launcher, in the same app and process as the game.** Recommended and being built.

| | (a) real launcher | (b) small UIKit launcher |
|---|---|---|
| Looks and works like the PC one | yes, same code | no, a new program |
| Later OpenSmash releases | merge a small set of changes | every new setting by hand |
| Size added to the app | tens of MB (to be measured) | under 1 MB |
| Address space and memory | must be watched (below) | no concern |
| Tools needed | .NET 10, Xcode 26 on GitHub's Mac | Xcode only |

Why (a) is realistic, from the source:
- The whole launcher is painted by one control (`Visuals/ClassicSurface`) with Skia. It uses no desktop window parts to draw.
- It already handles fingers (`Visuals/Touch.cs`, made for the Steam Deck).
- `Avalonia.iOS` 12.1.6 exists, the same version as the launcher's. Its only iOS target is `net10.0-ios26.0`, so .NET 10 and the iOS 26 SDK are needed.
- (b) cannot reuse `OpenSmash.Core` without bringing .NET along anyway, so it would rewrite those rules in Objective-C.

What would still rule (a) out: .NET failing to start beside the reserved address window, or too little memory left for the game. Both need the iPad. If so, (b) is the fallback.

## Parts

- `OpenSmash.Avalonia`, `.Core`, `.Launcher`: the released launcher built as a library (`IPAD` defined). Every change in a released file is in `port.py`, so a later release can be taken by replacing the files and running it again.
- `OpenSmash.Avalonia/IPad/`, `OpenSmash.Core/IPad.cs`: what is new.
- `OpenSmash.iPad`: the iOS program around it.
- `OpenSmash.Preview`: the same library drawn to pictures on the laptop at the iPad's size. It starts no game. `OPENSMASH_IPAD=1` makes the library behave as on the iPad.

## One app, one process

1. iPadOS loads the app. The linked `OpenSmashRuntime.framework` holds 0x7000000000 to 0x7FFFFF0000 from its constructor, **before .NET starts**.
2. .NET starts, then the launcher.
3. Play: settings are saved, the complete save is applied, the launcher's page is taken away and its clock stops.
4. The launcher calls `opensmash_play_game` on the main thread. It gets 0 and does nothing more.
5. The framework loads the runtime now, not earlier: its constructors read the settings files and the environment (rollback is decided there).
6. The game takes the screen. When it ends, the app ends. Tapping the icon opens the launcher again.

## The function the game side supplies

```c
/* OpenSmashRuntime.framework/OpenSmashRuntime, install name @rpath/OpenSmashRuntime.framework/OpenSmashRuntime.
 * Called once, on the main thread, with UIKit running.
 * documents:   the app's Documents folder, UTF-8
 * environment: NAME=VALUE lines, UTF-8, each ending in \n; may be empty
 * 0: the game starts once the caller is back in the run loop, and the process ends with it. Another number: it could not start. */
__attribute__((visibility("default")))
int opensmash_play_game(const char *documents, const char *environment);
```

`runtime/ios/play.m` (branch `ipad-runtime`, commit 5f66ac5) already has this. The launcher matches it.

## What the game side should still check or change

1. **Online words.** Done in 643cc43, says the game's session (`--online`). The launcher also passes `SSBU_NET_RELAY`, `SSBU_NET_ROOM`, `SSBU_NET_NAME`, `SSBU_NET_DIRECT` as `tools/mac/launch.sh` does, which is enough to turn rollback on.
2. **`env.txt` comes last.** `rt_ios_folder` runs after the launcher's variables are set and overwrites them. Empty it before a real test, mainly of `SSBU_*` network lines and bench switches.
3. **Tests over USB.** With the launcher in front, `--ios-test` and the bench need Play pressed. An `env.txt` line read in the launcher's `Main` could press it. Not made.
4. **SDL's window** must appear above the launcher's `UIWindow` in the same scene. Not tried.
5. **Settings that restart the game** (`settings_restart`) cannot start a process on an iPad. The app should end with a message instead.
6. **Files the launcher needs in Documents:** `config/version.ini` (else settings go to the top folder), `dump/modules/romfs.cfg`, `dump/exefs/main` (the complete save reads its version and does nothing without it).

## Packing

The launcher's build has a stand-in framework. To make the real app, in `Payload/SmashTest.app/Frameworks`: replace `OpenSmashRuntime.framework` with the one in `play.zip`, and add `ssbu_runtime.dylib` (same zip), `SDL3.framework` and `ssbu_game.dylib`. Then sign everything again, which iloader does. It keeps the bundle id `org.opensmash.ipadtest`, so it replaces the test app and keeps its Documents.

## Settings

The launcher reads and writes the PC's own files in `Documents/config`, and the save in `Documents/save`.

Shown: languages, volume, complete save, unlock all fighters, aspect ratio, render scale, frame pacing, FPS display, keyboard controls, online mode, region, relay, name, ping, input delay, private rooms, news, leaderboard.

Off, with a message or hidden: updates, builds, DLC, storage, HDR, adding mods, Arena, shader building, drivers, windows and monitors, crash reports. Also missing: controllers in the launcher's menus (touch only) and menu sounds. Controllers in the game are the runtime's and are not affected.

The complete save needs a save that the game has made. On a fresh iPad it applies from the second start on.

## Sign-in

OpenSmash's official lobbies let in only signed-in accounts. The launcher's sign-in is included, in a Safari sheet over the app.

The address and key of the account service are **not** in the public copy (`account_service.json` is blank there). For the iPad, put `launcher-ipad/on-device/config/account_service.json` in `Documents/config`. Without it the launcher works but cannot sign in. It is OpenSmash's own service, used here from an unofficial build: worth asking its makers.

## .NET settings

- **Mono, compiled ahead of time.** The launcher finds JSON types by reflection, which NativeAOT would break. Only the system's libraries are trimmed.
- Both Mono and the runtime handle crashes' signals. The runtime sets its own after Play, so the launcher must be idle by then.
- Built with .NET 10.0.405, workload set 10.0.405.2, Xcode 26.0.1.

## State

2027-01-01.

- **Compiled for iOS:** yes, on GitHub's Mac, branch `ipad-launcher`. Releases are named `launcher-N`, about 30 MB, unsigned.
- **Do not use launcher-7** (Skia missing) **or launcher-8** (no scene declaration, so perhaps no window). Use launcher-9 or later.
- **Run on the laptop only** (`preview.sh`, drawn at 1210x834 points): Play, private room, mods, news, profile and all settings pages; settings written to the right files; the complete save applied to a copy of an iPad save, with its backup; Play and Host hand over the right variables.
- **On the iPad** (run by the game's session): launcher-12 opens, every page works by touch, and Vanilla > Play starts Smash at 60 FPS. Tapping "Sign in" ended it: interpreted code has no ready call for a pair of two references. The next build compiles everything ahead and uses an object there.
- **Not run on the iPad yet:** sign-in after that fix, a controller in the menus, the update notice, mods, Host and Join.

### Builds and next step (2027-01-01, about 04:10)

| Build | Commit | What | State |
|---|---|---|---|
| launcher-14 | f6033f6 | fix of the sign-in crash | on the iPad: Sign in opens the account page, no crash; the rest waits for the user's own sign-in |
| launcher-18 | 4787ffc | controllers in the menus, update notice, sign-in goes on listening for half a minute when its page opens another app; mods off | built 04:36, contents checked, on the iPad, all pages checked 12:35 |
| launcher-19 | 6ed4009 | the same without LLVM (`MtouchUseLlvm` false) and with iPadOS Game Mode allowed in Info.plist | built 04:53 in 14 min 27 s (launcher-18: 25 min 24 s), contents checked, handed to the game's session; not run on the iPad. How smooth the menus are without LLVM and what Game Mode gains: not measured |
| launcher-20 | 4e4297a | mods on, the Picture setting, "Show FPS" off at first as in runtime 26, and a log of how long each build step takes | built 06:46 in 14 min 27 s, contents checked, handed to the game's session with the mods' files (copied to the iPad 06:40); not run on the iPad |
| launcher-21 | cb4d83e | Modded hosts private rooms (needs runtime 31 and `dump/mods/baked.txt`); Modded > Join says first that it needs the same mods | contents checked, not installed: 22 holds it |
| launcher-22 | 3af16f3 | the pages fill the whole screen | contents checked, on the iPad, all pages checked 12:35 |
| after it | newest on `ipad-launcher-intel` | the launcher's picture is labelled Display P3 | `ci2.sh` waits |

- The crash, from the iPad's log (`runs/L12b.txt`): Mono's interpreter at `interp.c:2737` needed `gsharedvt_out_sig (intptr, ValueTuple<long,long>&, intptr)`, which cannot be compiled on the device. If the compiled build ends there too, rethink; do not vary settings. Never swap laptop-built DLLs into a compiled build.
- After the next build: check its contents (frameworks, scene manifest, commit), send its number to the game's session.
- To test on the iPad: the page opens and closes by itself, the account is still there after a restart (`config/session.dat`), Host, Join by code, the official lobby. A room by code needs no account; the lobby does.
- Committed here, for the build after run 19: the log says how long each build step takes (`-clp:PerformanceSummary`); without LLVM it still takes over 12 minutes, so look there first, then try keeping `obj/` between builds.
- **Mods are on** (`IPad.Mods`; `OPENSMASH_IPAD_MODS=0` on the laptop turns them off). Without the files of `on-device/mods` on the iPad, Modded plays as Vanilla. Vanilla is the default. Modded > Private room > Host starts the game with the mods and `SSBU_PRIVATE_PLAY`, as Vanilla's does; runtime 31 lets a friend with other skins in, and the game still compares the files that change a match. Join asks first (`ModdedJoin`): a computer's host takes the same mods alone. `dump/mods/baked.txt` holds the fingerprints of the mods' folders; `ipad_mods.py` makes it with each pack (`../mods_baked.py`).
- **The pages fill the 4:3 screen**: `ClassicSurface.PageScale` makes one unit 1/1280 of the width, so a page is taller and nothing is stretched; `IPadWindow` no longer keeps 16:9. The black foot (`StatusH`) is 62 units there instead of 48: room for the home bar. `pv.sh` runs several previews at once.
- **Colours**: `Main.cs` `WideColours` names the launcher's CAMetalLayer Display P3, pixel values unchanged; iOS took them for sRGB. Avalonia 12.1.6 (`MetalRenderTarget`) sets only the layer's device and size, never its colour space, and keeps one layer for the view's life. Each time the app comes to the front `Documents/log-launcher.txt` gets a line `colours: CAMetalLayer, BGRA8Unorm, kCGColorSpaceDisplayP3 (before: ...)`. The game's layer is its own.
- **Picture** (Settings > Display & Graphics): display.ini `picture`, "Black bars" (`fit`, the default) or "Full screen in offline fights" (`full`, runtime 28 and later for tags and fades). A `stretch` written by hand is shown and kept. The aspect ratio row is hidden: on Apple systems the game ignores it (`display_shape_locked`).

### Controllers in the menus

`OpenSmash.iPad/Pads.cs` reads Apple's GameController; the launcher's own pad code does the rest. Checked on the laptop with a made-up DualSense (`preview.sh pad:dpdown,south`): signs, moving, choosing, turning pages, the Controls page. Compare the name and type with the game's log line `[input] player N: ...` on a real one.

### Update notice

Said once for each new stable release, at the start. It does not install: the app is made and signed on a computer. The last one told is in `config/ipad_release_told.txt`.

### Mods

File mods only (skins, stages, effects), no code plugins. They are baked on a computer and are all on with Modded, all off with Vanilla.

1. On the computer: bake with `mods.py apply` in a private copy, then `ipad_mods.py` packs the result without its gaps and compares every byte.
2. Copy `on-device/mods/dump` into the app's `Documents/dump`: `modules/romfs_mods.bin`, `.layers`, `.cfg`, and `mods/ipad_mods.json`, `mods/applied.json`. Do not replace `modules/romfs.cfg`.
3. At Play the launcher makes `romfs.cfg` the one or the other (the game's own is kept as `romfs_vanilla.cfg`) and writes `dump/skyline/mods.txt`. With mods in it, the game turns ARCropolis' code fixes on. `SSBU_CODE_PATCHES=0` turns them off for a test.

A `romfs_mods.bin` of the wrong length counts as no mods. Online, a game with mods only meets one with the same mods; the iPad's fingerprint of them is made from `mods/<name>`, which is not copied, so Modded rooms with a computer will not match yet.

Two traps found in the finished app, for later updates:
- SkiaSharp's newest iOS part wants the iOS 26.2 SDK. With 26.0, NuGet silently takes the one for computers, without the native library. The project names the iOS 18 part, and the build stops if the library is missing.
- Avalonia 12 makes its window only through scenes, so `Info.plist` needs `UIApplicationSceneManifest`.
