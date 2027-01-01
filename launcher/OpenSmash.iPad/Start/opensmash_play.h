/* SPDX-License-Identifier: GPL-3.0-or-later
 * Between the launcher and the game, which share one app and one process. */
#pragma once
#define SHOWN __attribute__((visibility("default")))

/* OpenSmashStart.framework has this one (start.c); the launcher calls it once, on the main thread, when Play is pressed.
 * documents:   the app's Documents folder, UTF-8
 * arguments:   the game's words, one a line, each ending in \n ("dump/modules\n--status\n30\n--online\n")
 * environment: NAME=VALUE lines, each ending in \n; may be empty
 * Returns the game's exit code if the game comes back, 99 when the app has no game; normally the process ends with the game. */
SHOWN int opensmash_play_game(const char *documents, const char *arguments, const char *environment);

/* OpenSmashRuntime.framework, THE GAME'S SIDE, has this one. The library is loaded only now, so its constructors already find the
 * settings files, the environment and the process's arguments (_NSGetArgv) as the game needs them. The addresses from 0x7000000000
 * were kept free until this moment. UIKit runs already, unless the launcher was passed by ([UIApplication sharedApplication] is nil). */
SHOWN int opensmash_game(int argc, char **argv);
