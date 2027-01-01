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

What would rule (a) out: .NET failing to start beside the reserved address window, or too little memory left for the game. Both need the iPad. If so, (b) is the fallback.

## Parts

- `OpenSmash.Avalonia`: the released launcher, built as a library (`IPAD` defined). Changes are small and marked `iPad`.
- `OpenSmash.Avalonia/IPad/`: everything new. `IPad.cs` (the switch and folders), `IPadWindow.cs` (stands in for a desktop window), `IPadGame.cs` (the hand-over).
- `OpenSmash.iPad`: the iOS program around it.
- `OpenSmash.Preview`: the same library drawn to pictures on the laptop, at the iPad's size. It starts no game.

`OPENSMASH_IPAD=1` makes the library behave as on the iPad when it runs on the laptop.

## One process

An app may call `UIApplicationMain` once. The launcher's .NET program is the app's main program and calls it. The game's runtime becomes a library inside the app, and Play calls it.

1. iPadOS loads the app. The runtime library's constructor reserves the stacks at 0x7000000000 and the window from 0x7100000000 **before .NET starts**.
2. .NET starts, then Avalonia, then the launcher.
3. Play: settings are saved, the complete save is applied, the launcher's view is taken away.
4. The launcher calls `opensmash_play_game` on the main thread and never draws again.
5. When the game ends, the app ends. Tapping the icon opens the launcher again. An app cannot restart itself, and the runtime is not made to start twice.

## The function the game side supplies

```c
/* In the runtime library, exported. Called once, on the main thread, with UIKit already running.
 * documents:   the app's Documents folder, UTF-8, no slash at the end
 * environment: NAME=VALUE lines, UTF-8, each ending in \n (the lobby ticket's file, private room, shaders ...); may be empty
 * Returns the game's exit code if the game comes back; normally the process ends instead. */
__attribute__((visibility("default")))
int opensmash_play_game(const char *documents, const char *environment);
```

## .NET settings

- **Mono with ahead-of-time compilation**, the normal way for .NET on iOS. No code is made at run time. The launcher finds JSON types by reflection, which NativeAOT would break without changing many files. Trimming is limited to the SDK's own libraries for the same reason.
- Mono's garbage collector grows in small blocks. NativeAOT's reserves address space up front, which is the scarce thing here. This is from general knowledge of the two, not measured; `rt_ios_space` before and after the launcher will show it.
- Both Mono and the runtime handle SIGSEGV. The runtime sets its handlers in `ssbu_main`, so after Play they replace Mono's. The launcher must be idle by then: timers stopped, pad thread stopped, no downloads running.
