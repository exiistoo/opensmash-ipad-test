// SPDX-License-Identifier: GPL-3.0-or-later
namespace OpenSmash.Visuals;
public sealed partial class ClassicSurface
{
    // (a computer's host refuses other mods than its own, and says so only in the game, after its start)
    async Task ModdedJoin()
    {
        string answer = await RoomWarn("Joining needs the same mods", "Your friend's game only lets you in if it has the same mods as this iPad. If it doesn't, host the room from here, or join with Vanilla.", "Join", "Use Vanilla", main: true);
        if (answer == "yes") OpenRoomCode(); else if (answer == "mid") OpenRoomMenu("vanilla");
    }
}
