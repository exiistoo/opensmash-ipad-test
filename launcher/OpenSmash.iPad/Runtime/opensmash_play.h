/* SPDX-License-Identifier: GPL-3.0-or-later
 * What the launcher asks of the game's runtime, a framework in the same app: OpenSmashRuntime.framework. */
#pragma once
/* Called once, on the main thread, with UIKit already running (so no SDL_RunApp: SDL_SetMainReady, then ssbu_main).
 * documents:   the app's Documents folder, UTF-8
 * environment: NAME=VALUE lines, UTF-8, each ending in \n; may be empty
 * Returns the game's exit code if the game comes back; normally the process ends with the game. */
__attribute__((visibility("default"))) int opensmash_play_game(const char *documents, const char *environment);
