// SPDX-License-Identifier: GPL-3.0-or-later
using System.Runtime.InteropServices;
using Avalonia;
using Avalonia.iOS;
using CoreAnimation;
using CoreGraphics;
using Foundation;
using SafariServices;
using UIKit;

namespace OpenSmash.Apple;

static class Start
{
    // (runtime/ios/play.m) Its library has kept the game's addresses free since before this program's first line ran.
    [DllImport("@rpath/OpenSmashRuntime.framework/OpenSmashRuntime")]
    static extern int opensmash_play_game([MarshalAs(UnmanagedType.LPUTF8Str)] string documents, [MarshalAs(UnmanagedType.LPUTF8Str)] string environment);

    static void Main(string[] args)
    {
        WriteErrors();
        IPad.PlayGame = opensmash_play_game;
        IPad.Open = Open;
        OpenSmash.Launcher.PadSources.OnIPad = () => new SystemPads();
        IPad.CloseOpened = () => { opened?.DismissViewController(true, null); opened = null; Rest(); };
        WideColours();
        try { UIApplication.Main(args, null, typeof(AppDelegate)); }
        catch (Exception e) { Note("main", e.ToString()); throw; }
    }

    // Documents/log-launcher.txt, new at each start: what ended the launcher, and the first errors it met, also those it dealt with.
    static readonly object Gate = new();
    static string? log;
    static int met;
    [ThreadStatic] static bool writing;
    static void WriteErrors()
    {
        log = Path.Combine(IPad.Documents, "log-launcher.txt");
        try { File.WriteAllText(log, $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} started\n"); } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { log = null; return; }
        AppDomain.CurrentDomain.UnhandledException += (_, e) => Note("ended by", e.ExceptionObject?.ToString());
        // (an error that leaves .NET for Apple's code, as out of a start that UIKit called)
        ObjCRuntime.Runtime.MarshalManagedException += (_, e) => Note("left .NET", e.Exception.ToString());
        AppDomain.CurrentDomain.FirstChanceException += (_, e) => { if (!writing && met < 60 && !e.Exception.Message.Contains("resolv.conf") && Interlocked.Increment(ref met) <= 60) Note("met", e.Exception.GetType() + ": " + e.Exception.Message + "\n" + e.Exception.StackTrace); };
    }
    static void Note(string how, string? what)
    {
        if (log == null || writing) return;
        writing = true;
        try { lock (Gate) File.AppendAllText(log, $"{DateTime.Now:HH:mm:ss.fff} {how}: {what}\n\n"); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        finally { writing = false; }
    }

    // The launcher's colours as a wide-colour screen shows them elsewhere: its picture is called Display P3, its numbers stay as they are.
    // Without a name iOS takes them for sRGB. Avalonia draws into its view's one CAMetalLayer and never names a colour space itself; looked at
    // again each time the app is in front. (The game has a window and a layer of its own.)
    static readonly List<NSObject> watching = [];
    static void WideColours()
    {
        watching.Add(UIWindow.Notifications.ObserveDidBecomeVisible((_, e) => WideColours(e.Notification.Object as UIWindow)));
        watching.Add(UIScene.Notifications.ObserveDidActivate((_, e) => { foreach (var window in (e.Notification.Object as UIWindowScene)?.Windows ?? []) WideColours(window); }));
    }
    static void WideColours(UIWindow? window)
    {
        if (window?.RootViewController?.ViewIfLoaded is not AvaloniaView view) return;
        if (view.Layer is not CAMetalLayer layer) { Note("colours", $"{view.Layer.GetType().Name}, left as it is"); return; }
        string before = layer.ColorSpace?.Name ?? "none";
        if (before != CGColorSpaceNames.DisplayP3) { using var wide = CGColorSpace.CreateWithName(CGColorSpaceNames.DisplayP3); layer.ColorSpace = wide; }
        Note("colours", $"{layer.GetType().Name}, {layer.PixelFormat}, {layer.ColorSpace?.Name ?? "none"} (before: {before})");
    }

    // A page opens over the launcher, not in Safari: an app that is left stands still, and could not hear the answer of a sign-in.
    static SFSafariViewController? opened;
    // (the page can lead to another app, as Discord's own: for the half minute or so that iOS gives, this one goes on listening)
    static nint? awake;
    static void StayAwake() => awake ??= UIApplication.SharedApplication.BeginBackgroundTask("sign-in", Rest);
    static void Rest() { if (awake is not { } was) return; awake = null; UIApplication.SharedApplication.EndBackgroundTask(was); }
    static void Open(string what)
    {
        if (what.StartsWith("https://", StringComparison.OrdinalIgnoreCase) && NSUrl.FromString(what) is { } page)
        {
            var window = UIApplication.SharedApplication.ConnectedScenes.OfType<UIWindowScene>().SelectMany(s => s.Windows).OrderByDescending(w => w.IsKeyWindow).FirstOrDefault(w => w.RootViewController != null);
            if (window?.RootViewController is { } top)
            {
                StayAwake();
                void Show() => top.PresentViewController(opened = new SFSafariViewController(page), true, null);
                if (top.PresentedViewController is { } before) { before.DismissViewController(false, Show); return; }   // (an earlier page: only one at a time can be shown)
                Show(); return;
            }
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
