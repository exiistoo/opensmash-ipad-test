// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's controllers on an iPad, read from the system (GameController). The game reads them with SDL, which is started once it runs
// and not before, in this same process. What a pad has is named here as SDL names it there (src/joystick/apple/SDL_mfijoystick.m).
using GameController;
using OpenSmash.Launcher;

namespace OpenSmash.Apple;

sealed class SystemPads : IPadSource
{
    readonly Dictionary<IntPtr, uint> numbers = [];
    readonly Dictionary<uint, (GCController Pad, GCExtendedGamepad On, bool Letters)> here = [];
    readonly PadTriggers triggers = new();
    uint last;

    public string Problem => "";

    public IReadOnlyList<PadDevice> Pads()
    {
        var list = new List<PadDevice>(); here.Clear();
        foreach (var pad in GCController.Controllers)
        {
            if (pad.ExtendedGamepad is not { } on) continue;   // (a remote)
            IntPtr which = pad.Handle;
            if (!numbers.TryGetValue(which, out uint id)) numbers[which] = id = ++last;
            string kind = pad.ProductCategory ?? "", name = pad.VendorName ?? "", type = Type(kind, name);
            here[id] = (pad, on, type is "switchpro" or "joyconpair");
            // (the remap page writes a section for what is in the GUID's place: SDL's is not known here, and the kind of controller is one
            // that the game looks for too; for an unknown one, its name there)
            string called = kind != "" ? kind : name != "" ? name : "MFi Gamepad";
            list.Add(new PadDevice(id, called, type, type == "standard" ? called : type));
        }
        return list;
    }

    static string Type(string kind, string name) =>
        kind == "DualSense" || name.Contains("DualSense") ? "ps5" : kind == "DualShock 4" || name.Contains("DUALSHOCK") ? "ps4"
        : kind == "Xbox One" || name.Contains("Xbox") ? "xboxone" : kind == "Switch Pro Controller" ? "switchpro"
        : kind == "Nintendo Switch Joy-Con (L/R)" ? "joyconpair" : "standard";

    public ISet<string> Pressed(uint id)
    {
        var held = new HashSet<string>();
        if (!here.TryGetValue(id, out var h)) return held;
        var p = h.On;
        void If(GCControllerButtonInput? button, string control) { if (button?.IsPressed == true) held.Add(control); }
        // (the system goes by the letters, and Nintendo's have A and B, X and Y the other way round)
        If(p.ButtonA, h.Letters ? "east" : "south"); If(p.ButtonB, h.Letters ? "south" : "east");
        If(p.ButtonX, h.Letters ? "north" : "west"); If(p.ButtonY, h.Letters ? "west" : "north");
        If(p.LeftShoulder, "leftshoulder"); If(p.RightShoulder, "rightshoulder");
        If(p.LeftThumbstickButton, "leftstick"); If(p.RightThumbstickButton, "rightstick");
        If(p.ButtonMenu, "start"); If(p.ButtonOptions, "back");
        If(p.DPad.Up, "dpup"); If(p.DPad.Down, "dpdown"); If(p.DPad.Left, "dpleft"); If(p.DPad.Right, "dpright");
        if (triggers.Held(id, 4, (int)(p.LeftTrigger.Value * 32767))) held.Add("lefttrigger");
        if (triggers.Held(id, 5, (int)(p.RightTrigger.Value * 32767))) held.Add("righttrigger");
        return held;
    }

    public (int X, int Y) Stick(uint id, bool right)
    {
        if (!here.TryGetValue(id, out var h)) return (0, 0);
        var stick = right ? h.On.RightThumbstick : h.On.LeftThumbstick;
        return ((int)(stick.XAxis.Value * 32767), (int)(stick.YAxis.Value * -32767));   // (SDL: down is more)
    }

    public void Dispose() => here.Clear();
}
