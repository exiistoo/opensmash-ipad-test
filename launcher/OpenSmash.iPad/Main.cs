// SPDX-License-Identifier: GPL-3.0-or-later
using System.Runtime.InteropServices;
using Avalonia;
using Avalonia.iOS;
using Foundation;
using SafariServices;
using UIKit;

namespace OpenSmash.Apple;

static class Start
{
    // (Start/opensmash_play.h) Its library has kept the game's addresses free since before this program's first line ran.
    [DllImport("@rpath/OpenSmashStart.framework/OpenSmashStart")]
    static extern int opensmash_play_game([MarshalAs(UnmanagedType.LPUTF8Str)] string documents, [MarshalAs(UnmanagedType.LPUTF8Str)] string arguments, [MarshalAs(UnmanagedType.LPUTF8Str)] string environment);

    static void Main(string[] args)
    {
        // (the game's own tests and measurements, started over USB: past the launcher. The game then starts UIKit itself)
        if (args.Contains("--straight") || args.Contains("--ios-test")) { Environment.Exit(opensmash_play_game(IPad.Documents, string.Concat(args.Where(a => a != "--straight").Select(a => a + "\n")), "")); return; }
        IPad.PlayGame = opensmash_play_game;
        IPad.Open = Open;
        UIApplication.Main(args, null, typeof(AppDelegate));
    }

    // A page opens over the launcher, not in Safari: an app that is left stands still, and could not hear the answer of a sign-in.
    static void Open(string what)
    {
        if (what.StartsWith("https://", StringComparison.OrdinalIgnoreCase) && NSUrl.FromString(what) is { } page)
        {
            var window = UIApplication.SharedApplication.ConnectedScenes.OfType<UIWindowScene>().SelectMany(s => s.Windows).FirstOrDefault(w => w.IsKeyWindow);
            if (window?.RootViewController is { } top) { top.PresentViewController(new SFSafariViewController(page), true, null); return; }
        }
        // (a folder of the app's: in Files)
        var url = Path.IsPathRooted(what) ? NSUrl.FromString("shareddocuments://" + Uri.EscapeDataString(what).Replace("%2F", "/")) : NSUrl.FromString(what);
        if (url != null) UIApplication.SharedApplication.OpenUrl(url, new UIApplicationOpenUrlOptions(), null);
    }
}

[Register("AppDelegate")]
public sealed class AppDelegate : AvaloniaAppDelegate<App>
{
    protected override AppBuilder CustomizeAppBuilder(AppBuilder builder) => OpenSmash.Program.Settings(base.CustomizeAppBuilder(builder));
}
