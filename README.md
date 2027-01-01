# OpenSmash on iPad: an experiment

An unofficial experiment: can [OpenSmash-Ultimate](https://github.com/OpenSmash-Ultimate/OpenSmash-Ultimate) (GPL-3.0-or-later)
run natively on an iPad? Not made or endorsed by its team.

**There is no game here**: no game files, no keys, nothing made from the game. This is OpenSmash's runtime (its v0.6.8) built as an iPad
app. Without a game it only tests itself: memory layout, window and Metal. A player's own copy of the game is turned into a library on
their own computer (`tools/ios/build_game.py`, in a full OpenSmash source tree) and is never shared.

Changed from v0.6.8 (all only for iPadOS, `RT_IOS` or `TARGET_OS_IPHONE`): `runtime/recomp.h`, `host.h`, `host.c`, `gpu_menu.c`,
`gpu_news.c`, `macos/memory.c`, `macos/platform.c`, `macos/gpu_metal.m`. New: `runtime/ios/`, `tools/ios/`, `app/`.

Build, on a Mac with Xcode: `python3 tools/ios/build_runtime.py --sdl <SDL3.xcframework>`.

License: GPL-3.0-or-later (`LICENSE`, `NOTICE.md`), as OpenSmash's; `third_party/` has each part's own.
