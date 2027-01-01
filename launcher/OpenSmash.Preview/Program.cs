// SPDX-License-Identifier: GPL-3.0-or-later
// OpenSmash.Preview <folder with config and dump> <folder for the pictures> [step ...]
//   shot:<name>   a picture        tap:<x>,<y>   a tap, in points of the whole screen        id:<hit>   a tap on what the page calls that
//   pad:<control>,...  presses them on a made-up controller
//   go:<page>     opens a page     wait:<ms>     hits   lists what can be tapped             size:<w>x<h>
using System.Reflection;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Threading;
using OpenSmash;

Environment.SetEnvironmentVariable("OPENSMASH_IPAD", "1");
Environment.SetEnvironmentVariable("OPENSMASH_IPAD_ROOT", Path.GetFullPath(args[0]));
string to = Path.GetFullPath(args[1]); Directory.CreateDirectory(to);
IPad.Open = what => Console.WriteLine("OPEN " + what);
IPad.PlayGame = (root, lines) => { Console.WriteLine("PLAY " + (root == IPad.Documents) + "\n" + string.Concat(lines.Split('\n').Select(l => "  " + l.Split('=')[0] + "\n"))); return 7; };
var fake = new FakePads(); OpenSmash.Launcher.PadSources.OnIPad = () => fake;
bool quiet = args.Contains("quiet");
OpenSmash.Program.Settings(AppBuilder.Configure<Shell>().UseSkia().UseHeadless(new AvaloniaHeadlessPlatformOptions { UseHeadlessDrawing = false })).SetupWithoutStarting();
var window = new Window { Width = 1210, Height = 834, WindowDecorations = WindowDecorations.None, Background = Avalonia.Media.Brushes.Black };
window.SetRenderScaling(2);
var launcher = new MainWindow([], enableBackgroundActions: !quiet);
window.Content = launcher; window.Show();
void Run(int ms) { var end = Environment.TickCount64 + ms; do { Dispatcher.UIThread.RunJobs(); AvaloniaHeadlessPlatform.ForceRenderTimerTick(); Thread.Sleep(8); } while (Environment.TickCount64 < end); }
IEnumerable<(string Id, System.Drawing.RectangleF R)> Hits()
{
    var list = (System.Collections.IEnumerable)launcher.Surface.GetType().GetField("_hits", BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(launcher.Surface)!;
    foreach (var h in list) { var t = h.GetType(); var id = t.GetField("Id") ?? t.GetField("Item1"); var r = t.GetField("R") ?? t.GetField("Item2"); object? a = id?.GetValue(h) ?? t.GetProperty("Id")!.GetValue(h), b = r?.GetValue(h) ?? t.GetProperty("R")!.GetValue(h); yield return a is string s ? (s, (System.Drawing.RectangleF)b!) : ((string)b!, (System.Drawing.RectangleF)a!); }
}
void Tap(Point p) { Console.WriteLine($"tap {p.X:0},{p.Y:0}"); window.MouseMove(p); Run(60); window.MouseDown(p, MouseButton.Left); Run(60); window.MouseUp(p, MouseButton.Left); Run(700); }
Run(2500);
foreach (string step in args.Skip(2))
{
    string[] s = step.Split(':', 2); string v = s.Length > 1 ? s[1] : "";
    switch (s[0])
    {
        case "shot": Run(100); window.CaptureRenderedFrame()!.Save(Path.Combine(to, v + ".png")); Console.WriteLine("shot " + v); break;
        case "tap": var xy = v.Split(','); Tap(new(double.Parse(xy[0]), double.Parse(xy[1]))); break;
        case "id":
            var hit = Hits().LastOrDefault(h => h.Id == v); if (hit.Id == null) { Console.WriteLine("NO HIT " + v); break; }
            Tap(launcher.Surface.TranslatePoint(new((hit.R.X + hit.R.Width / 2) / 2, (hit.R.Y + hit.R.Height / 2) / 2), window)!.Value); break;
        case "go": launcher.Surface.Navigate(v); Run(900); break;
        case "pad": fake.Here = true; Run(1200); foreach (string b in v.Split(',')) { fake.Held = [b]; Run(80); fake.Held = []; Run(450); } break;
        case "wait": Run(int.Parse(v)); break;
        case "hits": Console.WriteLine(string.Join("  ", Hits().Select(h => h.Id))); break;
        case "size": var wh = v.Split('x'); window.Width = double.Parse(wh[0]); window.Height = double.Parse(wh[1]); Run(600); break;
    }
}
Environment.Exit(0);

sealed class Shell : Application { public override void Initialize() { RequestedThemeVariant = Avalonia.Styling.ThemeVariant.Dark; Styles.Add(new Avalonia.Themes.Fluent.FluentTheme()); } }

sealed class FakePads : OpenSmash.Launcher.IPadSource
{
    public bool Here; public HashSet<string> Held = [];
    public string Problem => "";
    public IReadOnlyList<OpenSmash.Launcher.PadDevice> Pads() => Here ? [new(1, "DualSense", "ps5", "ps5")] : [];
    public ISet<string> Pressed(uint id) => new HashSet<string>(Held);
    public void Dispose() { }
}
