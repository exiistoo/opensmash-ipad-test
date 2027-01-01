// SPDX-License-Identifier: GPL-3.0-or-later
// Program.cs for an iPad: the same start without a desktop's windows. OpenSmash.iPad hosts it there, OpenSmash.Preview on a computer.
using Avalonia;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Media;
using Avalonia.Styling;
using Avalonia.Themes.Fluent;

namespace OpenSmash;

static class Program
{
    internal static string[] Arguments = [];
    internal static FontManagerOptions OwnFont => new() { DefaultFamilyName = "avares://OpenSmash.Avalonia/Assets/MPLUS1p-Medium.ttf#M PLUS 1p" };
    internal static AppBuilder Settings(AppBuilder builder) => builder.With(OwnFont).With(new SkiaOptions { MaxGpuResourceSizeBytes = 96L << 20 }).LogToTrace();
}

public sealed class App : Application
{
    /// <summary>asks nothing of the internet (OpenSmash.Preview)</summary>
    internal static bool Quiet;
    internal static MainWindow? Launcher { get; private set; }

    public override void Initialize()
    {
        Name = "OpenSmash Launcher"; RequestedThemeVariant = ThemeVariant.Dark;
        var theme = new FluentTheme();
        theme.Palettes[ThemeVariant.Dark] = new ColorPaletteResources { Accent = Color.Parse("#FF3B30") };
        Styles.Add(theme);
    }

    public override void OnFrameworkInitializationCompleted()
    {
        Core.Region.Settle();
        // (the launcher's own errors are written down beside the game's. Nothing is sent: this is not a release of OpenSmash's)
        AppDomain.CurrentDomain.UnhandledException += (_, e) => Note(e.ExceptionObject as Exception);
        Avalonia.Threading.Dispatcher.UIThread.UnhandledException += (_, e) => { Note(e.Exception); e.Handled = true; };
        if (ApplicationLifetime is ISingleViewApplicationLifetime single) single.MainView = Launcher = new MainWindow(Program.Arguments, enableBackgroundActions: !Quiet);
        if (TryGetFeature(typeof(IActivatableLifetime)) is IActivatableLifetime life)
        {
            life.Activated += (_, e) => { if (e.Kind == ActivationKind.Background) Launcher?.Front(true); };
            life.Deactivated += (_, e) => { if (e.Kind == ActivationKind.Background) Launcher?.Front(false); };
        }
        base.OnFrameworkInitializationCompleted();
    }

    static void Note(Exception? error)
    {
        try
        {
            string folder = Path.Combine(IPad.Documents, "build"); Directory.CreateDirectory(folder);
            File.AppendAllText(Path.Combine(folder, "launcher_crash.log"), $"{DateTime.Now:yyyy-MM-dd HH:mm:ss} {error}\n\n");
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }
}
