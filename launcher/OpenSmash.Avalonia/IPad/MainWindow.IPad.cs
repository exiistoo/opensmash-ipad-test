// SPDX-License-Identifier: GPL-3.0-or-later
using OpenSmash.Core;
using OpenSmash.Launcher;

namespace OpenSmash;

// The iPad's start of the game. Nothing is built, fetched or switched there, and the game is not a program beside the launcher: its
// runtime is a library in this app, which takes the screen over for good (the app ends with the game).
public sealed partial class MainWindow
{
    /// <summary>what the launcher can do on an iPad; anything else asks Python, a build or another program for it</summary>
    static bool OnIPad(string id) => id is "close" or "min" or "max" or "play" or "play:stop" or "room:host" or "room:join" or "room:over" or "room:playing"
        or "newsagain" or "newslink" or "project:ready" or "mods:refresh" or "settings:remap" || id.StartsWith("community:");

    async Task PlayIPad()
    {
        var p = RequireProject();
        if (Surface.GameRunning || _playPreflight || Surface.HasPrompt || GameMissing(p)) return;
        _playPreflight = true; Surface.StartCanStop = false; Surface.StartingGame = true;
        bool handed = false;
        try
        {
            Surface.FinishOpening();   // (the account, whose ticket the game takes along)
            if (!Surface.ValidateSettingsForPlay()) return;
            if (Surface.OnOfficialServers && Surface.PrivatePlay == null && !await RoomsAnswered(p.Root)) return;
            var pass = AccountPassForGame(p.Root);
            await Task.WhenAny(pass, Task.Delay(NetworkPatience));
            var ticket = pass.IsCompletedSuccessfully ? pass.Result : AccountPassLater(p.Root);
            string lines = Lines(WithPrivatePlay(ticket));
            Updater.Log(p.Root, await Task.Run(() => CompleteSave.Apply(p.Root)) is { Length: > 0 } said ? said : "complete save: nothing to do");
            if (IPad.PlayGame is not { } play) { Surface.Alert("The game didn't start", "This copy of the app has no game in it."); return; }
            await Task.Delay(300);   // (the starting screen is seen)
            Surface.GivePads(); PresenceStop(); _serviceTimer?.Stop(); _healTimer?.Stop();
            Surface.GameRunning = handed = true; _closed = true;
            await Surface.LetGoOfCard();   // (the launcher's pictures go: the game needs the memory)
            Content = null;                // (and with the page off the screen, its clock stops)
            int code = play(p.Root, "dump/modules\n--status\n30\n--online\n", lines);   // (Commands.Play's words)
            // (it came back: it could not begin)
            _closed = false; Surface.GameRunning = false; Content = Surface; Surface.BackInSight();
            Surface.Alert("The game didn't start", UiLocale.Format("It stopped with code {0}. The log is log.txt in the app's folder.", code));
        }
        finally { _playPreflight = false; Surface.StartingGame = false; if (!handed) Surface.StartCanStop = true; Surface.InvalidateVisual(); }
    }

    /// <summary>NAME=VALUE lines, without those that could not be told apart again</summary>
    internal static string Lines(IReadOnlyDictionary<string, string>? values) =>
        string.Concat((values ?? new Dictionary<string, string>()).Where(v => v.Key.Length > 0 && !v.Key.Contains('=') && !(v.Key + v.Value).Any(c => c is '\n' or '\r' or '\0')).Select(v => v.Key + "=" + v.Value + "\n"));

    // (WindowsChrome.cs's, which an iPad has nothing of)
    void AskForAttention() { }
    void MinimizeWindow() { }
    sealed class LongWork : IDisposable { public void Dispose() { } }
    LongWork WorksAlone() => new();
}

// (PowerSession.cs's: Linux' desktop is told not to sleep)
static class PowerSession { public static void BeforeGame() { } }
