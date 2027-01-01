// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher on an iPad. There the launcher and the game are one app and one process, no other program can be started, and the game
// is made on the player's own computer. OPENSMASH_IPAD=1 makes the launcher behave so on a computer, to look at its pages.
using System;
using System.IO;

namespace OpenSmash
{
    public static class IPad
    {
        public static readonly bool On = System.OperatingSystem.IsIOS() || Environment.GetEnvironmentVariable("OPENSMASH_IPAD") == "1";

        /// <summary>the app's Documents folder, which is the game's tree (runtime/ios/main.m); on a computer OPENSMASH_IPAD_ROOT</summary>
        public static string Documents => Environment.GetEnvironmentVariable("OPENSMASH_IPAD_ROOT") is { Length: > 0 } root ? root
            : Path.Combine(Environment.GetEnvironmentVariable("HOME") ?? "", "Documents");

        /// <summary>the game's own code, made on the player's computer and put in the app there</summary>
        public static string GameLibrary => Path.Combine(AppContext.BaseDirectory, "Frameworks", "ssbu_game.dylib");

        /// <summary>the baked mods are in use (on since sign-in and whole matches have worked on the iPad; OPENSMASH_IPAD_MODS=0: off)</summary>
        public static readonly bool Mods = Environment.GetEnvironmentVariable("OPENSMASH_IPAD_MODS") != "0";
        public const string ModsTogether = "On the iPad they are all on with Modded and all off with Vanilla. To change which ones there are, make them ready on your computer and copy them here again.";
        public const string NotHere = "This part needs a computer. Do it in OpenSmash there, then copy the files to the iPad.";

        /// <summary>opens a page or a folder: the app's (OpenSmash.iPad)</summary>
        public static Action<string> Open = _ => { };

        /// <summary>takes the page that Open showed over the launcher away again, if it is still there: the app's. From the window's thread</summary>
        public static Action CloseOpened = () => { };

        /// <summary>starts the game in this process: the app's. The Documents folder and NAME=VALUE lines. 0: it starts once the launcher is back in its run loop, and the app ends with it</summary>
        public static Func<string, string, int> PlayGame;
    }

    // In this namespace, and so found before System's by all of the launcher's code: an iPad seen from a computer is no Windows either.
    public static class OperatingSystem
    {
        public static bool IsWindows() => !IPad.On && System.OperatingSystem.IsWindows();
        public static bool IsMacOS() => !IPad.On && System.OperatingSystem.IsMacOS();
        public static bool IsLinux() => !IPad.On && System.OperatingSystem.IsLinux();
        public static bool IsWindowsVersionAtLeast(int major, int minor = 0, int build = 0, int revision = 0) => !IPad.On && System.OperatingSystem.IsWindowsVersionAtLeast(major, minor, build, revision);
    }
}
