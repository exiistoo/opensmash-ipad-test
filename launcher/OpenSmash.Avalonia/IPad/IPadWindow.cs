// SPDX-License-Identifier: GPL-3.0-or-later
// What the launcher's window is on an iPad, where there are no windows: a control that fills the screen and has the members of Avalonia's
// Window that MainWindow uses. The page is kept 16:9 in the middle, as the desktop window's is.
using Avalonia;
using Avalonia.Layout;
using Avalonia.VisualTree;
using Avalonia.Controls;
using Avalonia.Controls.Platform;
using Avalonia.Input;
using Avalonia.Input.Platform;
using Avalonia.Platform;
using Avalonia.Platform.Storage;
using Avalonia.Threading;

namespace OpenSmash;

public class IPadWindow : UserControl
{
    public static readonly StyledProperty<WindowState> WindowStateProperty = AvaloniaProperty.Register<IPadWindow, WindowState>(nameof(WindowState));
    public WindowState WindowState { get => GetValue(WindowStateProperty); set { } }   // (always as it is: the whole screen)
    public string? Title { get; set; }
    public bool CanResize { get; set; }
    public WindowDecorations WindowDecorations { get; set; }
    public WindowStartupLocation WindowStartupLocation { get; set; }
    public PixelPoint Position { get; set; }
    // (the screen gives the size. MainWindow's own numbers are a desktop's)
    public new double Width { get => Bounds.Width; set { } }
    public new double Height { get => Bounds.Height; set { } }
    public new double MinWidth { get => 0; set { } }
    public new double MinHeight { get => 0; set { } }

    TopLevel? Top => TopLevel.GetTopLevel(this);
    public Avalonia.Size ClientSize => Bounds.Size;
    public double RenderScaling => Top?.RenderScaling ?? 1;
    public double DesktopScaling => RenderScaling;
    public IStorageProvider StorageProvider => Top?.StorageProvider ?? throw new InvalidOperationException("The launcher is not on screen.");
    public IClipboard? Clipboard => Top?.Clipboard;
    public bool Topmost { get; set; }
    public NoScreens Screens { get; } = new();
    public bool IsActive { get; private set; } = true;
    public IPlatformHandle? TryGetPlatformHandle() => null;

#pragma warning disable CS0067   // (a desktop window's: nothing raises them here)
    public event EventHandler? ScalingChanged, Closed;
    public event EventHandler<WindowClosingEventArgs>? Closing;
    public event EventHandler<WindowResizedEventArgs>? Resized;
#pragma warning restore CS0067
    public event EventHandler? Opened, Activated;

    public void BeginMoveDrag(PointerPressedEventArgs e) { }
    public void BeginResizeDrag(WindowEdge edge, PointerPressedEventArgs e) { }
    public void Close() { }   // (an app is left with the Home gesture)
    public void Show() => IsVisible = true;
    public void Hide() => IsVisible = false;
    public void Activate() { }

    bool _shown;
    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e)
    {
        base.OnAttachedToVisualTree(e);
        if (_shown) return;
        _shown = true;
        Dispatcher.UIThread.Post(() => { Opened?.Invoke(this, EventArgs.Empty); Activated?.Invoke(this, EventArgs.Empty); });
    }
    /// <summary>the app was left, or is in front again</summary>
    public void Front(bool yes)
    {
        if (IsActive == yes) return;
        IsActive = yes;
        if (yes && _shown) Activated?.Invoke(this, EventArgs.Empty);
    }

    protected override Avalonia.Size ArrangeOverride(Avalonia.Size final)
    {
        double w = Math.Min(final.Width, final.Height * 16 / 9), h = w * 9 / 16;
        foreach (var child in VisualChildren.OfType<Layoutable>()) child.Arrange(new Rect((final.Width - w) / 2, (final.Height - h) / 2, w, h));
        return final;
    }
}

/// <summary>the screens a desktop window could be on: none to choose from</summary>
public sealed class NoScreens
{
    public IReadOnlyList<Screen> All => [];
    public Screen? Primary => null;
    public Screen? ScreenFromWindow(IPadWindow window) => null;
#pragma warning disable CS0067
    public event EventHandler? Changed;
#pragma warning restore CS0067
}
