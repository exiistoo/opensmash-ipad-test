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
            string lines = Lines(Online(p, WithPrivatePlay(ticket)));
            Updater.Log(p.Root, await Task.Run(() => CompleteSave.Apply(p.Root)) is { Length: > 0 } said ? said : "complete save: nothing to do");
            bool modded = Surface.LaunchMode != "vanilla";
            if (IPad.Mods && !GameData(p, modded)) { Surface.Alert("The game didn't start", "The game's data could not be switched. The app's folder has its log files."); return; }
            if (IPad.PlayGame is not { } play) { Surface.Alert("The game didn't start", "This copy of the app has no game in it."); return; }
            await Task.Delay(300);   // (the starting screen is seen)
            Surface.GivePads(); PresenceStop(); _serviceTimer?.Stop(); _healTimer?.Stop();
            Surface.GameRunning = handed = true; _closed = true;
            await Surface.LetGoOfCard();   // (the launcher's pictures go: the game needs the memory)
            Content = null;                // (and with the page off the screen, its clock stops)
            int code = play(p.Root, lines);
            if (code == 0) { await Task.Delay(Timeout.Infinite); return; }   // (it starts now, and the app ends with it)
            // (it could not begin)
            _closed = false; Surface.GameRunning = false; Content = Surface; Surface.BackInSight();
            Surface.Alert("The game didn't start", UiLocale.Format("It stopped with code {0}. The app's folder has its log files.", code));
        }
        finally { _playPreflight = false; Surface.StartingGame = false; if (!handed) Surface.StartCanStop = true; Surface.InvalidateVisual(); }
    }

    // The mods (ipad_mods.py makes their files on a computer): dump/modules/romfs_mods.cfg, .layers and .bin, and their list in
    // dump/mods/ipad_mods.json. The game reads whichever map romfs.cfg is; the game's own one is kept beside it.
    static string? ModsReady(OpenSmash.Core.Project p)
    {
        if (!IPad.Mods) return null;
        try
        {
            string json = File.ReadAllText(p.PathIn("dump", "mods", "ipad_mods.json")); using var list = System.Text.Json.JsonDocument.Parse(json);
            // (a copy that was cut short would stop the game: as if there were none)
            return File.Exists(p.PathIn("dump", "modules", "romfs_mods.cfg")) && File.Exists(p.PathIn("dump", "modules", "romfs_mods.layers"))
                && new FileInfo(p.PathIn("dump", "modules", "romfs_mods.bin")) is { Exists: true } bin && bin.Length == list.RootElement.GetProperty("bytes").GetInt64() ? json : null;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or System.Text.Json.JsonException or KeyNotFoundException or InvalidOperationException or FormatException) { return null; }
    }
    string ModsOnIPad() => _project is { } p && ModsReady(p) is { } json ? json : "{}";

    /// <summary>the game's data with the mods or without: what tools/mods.py apply and vanilla do. False: it could not be written</summary>
    internal static bool GameData(OpenSmash.Core.Project p, bool modded)
    {
        string cfg = p.PathIn("dump", "modules", "romfs.cfg"), own = p.PathIn("dump", "modules", "romfs_vanilla.cfg"), listed = p.PathIn("dump", "skyline", "mods.txt");
        void Write(string to, string text) { Directory.CreateDirectory(Path.GetDirectoryName(to)!); File.WriteAllText(to + ".new", text); File.Move(to + ".new", to, true); }
        try
        {
            string now = File.ReadAllText(cfg); bool has = now.Contains("romfs_mods.layers");
            if (!has && (!File.Exists(own) || File.ReadAllText(own) != now)) Write(own, now);
            string? json = modded ? ModsReady(p) : null; string names = "";
            if (json != null) { using var list = System.Text.Json.JsonDocument.Parse(json); names = string.Concat(list.RootElement.GetProperty("mods").EnumerateArray().Select(m => m.GetProperty("name").GetString() + "\n")); }
            string want = File.ReadAllText(json != null ? p.PathIn("dump", "modules", "romfs_mods.cfg") : own);
            if (want != now) Write(cfg, want);
            // (the game counts the mods in it: with some, ARCropolis' fixes for added costumes are on)
            if (names != "" || File.Exists(listed)) Write(listed, names);
            Updater.Log(p.Root, json != null ? "the game's data: with the mods" : modded ? "the game's data: no mods here" : "the game's data: its own");
            return true;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or KeyNotFoundException or InvalidOperationException) { Updater.Log(p.Root, "the game's data: " + e.Message); return false; }
    }

    /// <summary>a newer OpenSmash is out: said once for each. It cannot be fetched here, the app for the iPad is made on a computer</summary>
    async Task NewReleaseIPad()
    {
        try
        {
            if (_project is not { } p) return;
            using var patience = new CancellationTokenSource(TimeSpan.FromSeconds(30));
            var release = await Releases.LatestAsync("stable", patience.Token);
            if (_closed || release?.Version is not { } newest || newest.CompareTo(Updater.Current) <= 0) return;
            string told = Path.Combine(p.Root, "config", "ipad_release_told.txt"), version = newest.ToString();
            if (File.Exists(told) && File.ReadAllText(told).Trim() == version) return;
            Surface.TellAfter(UiLocale.Format("OpenSmash {0} is out", version), UiLocale.Format("This app is {0}. Online play needs the same version as the other players. The new app for the iPad has to be made and installed from your computer.", Updater.Current));
            Directory.CreateDirectory(Path.GetDirectoryName(told)!); File.WriteAllText(told, version + "\n");
        }
        // (no connection, or an answer that is none: asked again at the next start)
        catch (Exception e) { if (_project != null) Updater.Log(_project.Root, "new release: " + e.GetType().Name + " " + e.Message); }
    }

    /// <summary>what tools/mac/launch.sh go_online says to the game: the lobby and its code, the name, and whether players may meet directly</summary>
    internal static Dictionary<string, string> Online(OpenSmash.Core.Project p, IReadOnlyDictionary<string, string>? told)
    {
        var all = new Dictionary<string, string>();
        string First(string file) { try { return File.ReadLines(p.ConfigFile(file)).Select(l => l.Trim()).FirstOrDefault(l => l.Length > 0 && l[0] != '#') ?? ""; } catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return ""; } }
        var server = First("online_server.txt").Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries);
        if (server.Length > 0 && !server[0].Equals("off", StringComparison.OrdinalIgnoreCase))
        {
            all["SSBU_NET_RELAY"] = server[0];
            if (server.Length > 1) all["SSBU_NET_ROOM"] = server[1];
            if (First("online_name.txt") is { Length: > 0 } name) all["SSBU_NET_NAME"] = name;
        }
        if (First("online_direct.txt").Split(' ', '\t')[0].Equals("off", StringComparison.OrdinalIgnoreCase)) all["SSBU_NET_DIRECT"] = "0";
        foreach (var entry in told ?? new Dictionary<string, string>()) all[entry.Key] = entry.Value;   // (a private room's and the account's win)
        return all;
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
