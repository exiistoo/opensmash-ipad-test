# OpenSmash on iPad: first experiments

An unofficial experiment: can [OpenSmash-Ultimate](https://github.com/OpenSmash-Ultimate/OpenSmash-Ultimate) (GPL-3.0-or-later)
run natively on an iPad? Not made or endorsed by its team.

**There is no game here**: no game files, no keys, nothing made from the game. What is here so far is a small test app that runs
OpenSmash's own memory code (from its v0.6.8, `runtime/`) with an address layout that fits iPadOS, and reports what the iPad allows.

Changed from v0.6.8 (all only for iPadOS, `RT_IOS`): `runtime/recomp.h`, `runtime/host.h`, `runtime/macos/memory.c`.
New: `runtime/ios/`, `app/`, `build.sh`.

License: GPL-3.0-or-later (`LICENSE`), as OpenSmash's.
