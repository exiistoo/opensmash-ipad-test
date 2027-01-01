// SPDX-License-Identifier: GPL-3.0-or-later
namespace OpenSmash.Visuals;
public sealed partial class ClassicSurface
{
    async Task NoModdedRooms()
    {
        string answer = await RoomWarn("Rooms need Vanilla", "With mods on, this iPad can't join or host a room with other players. Vanilla can, and your mods stay here for next time.", "Use Vanilla", main: true);
        if (answer == "yes") OpenRoomMenu("vanilla");
    }
}
