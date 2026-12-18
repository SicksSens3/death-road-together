# Team controls in Protocol 94

Everyone in the lobby needs the same build and content pack.

## Calls and map

During a mission, put the mouse over a location and press **V**. Click a wedge or use its number. The middle of the wheel previews the call under your cursor. Click the center or press V to close without sending. The game keeps running.

| Key | Call | Where teammates see it |
| --- | --- | --- |
| 1 | Greetings | A random line at your character |
| 2 | Follow Me | Your character |
| 3 | Retreat | Your character |
| 4 | Need Ammo | Your character |
| 5 | Ready | Your character |
| 6 | Weapon | Cursor position when you opened the wheel |
| 7 | Help | Your character |
| 8 | Exit | Cursor position when you opened the wheel |
| 9 | Danger | Cursor position when you opened the wheel |
| 0 | Taunt | A random line at your character |

Greetings and Taunt send immediately. The host picks a random line that the speaker has not used in their last three calls of that type. Greetings and taunts have separate histories for each player. Switching rooms or missions preserves the history. Starting a new host session clears it. Everyone sees the same line. The six lines for each type in [call_lines.h](../src/online/call_lines.h) are temporary. Taunts have no effect on zombie behavior.

**Middle-click** places a Here ping directly. Calls last five seconds. Each player can have one active call. Players in another room get the room number. **M** shows visited rooms, recent connections and crew locations. The small grid shows relative positions for your room while the map has ten rooms or fewer. Connections come from actual crossings and do not reveal unexplored rooms.

## Journal and awards

Press **J** or click the notebook. Use **1** for events, **2** for party details and **3** for the run report. Use the arrow keys or scroll wheel to move through entries. The host picks the story once for the group. Results and roster changes appear after the host observes them.

Up to 32 finished entries, totals and character appearances can follow a hosted campaign through Continue Game. Keep the host’s journal file in the mod configuration directory with the corresponding save. If the file is missing or the returning roster does not match, the game can still load without that history.

Each player gets a spotlight at the end. The report uses the last character they controlled. A player who ended up spectating keeps that character with a muted portrait and skull. **Enter** or a click advances the reveal. **Esc** goes to the report. Press **R** on the final report to replay.

Finds require a pickup and a matching inventory gain. Road distance counts forward travel while alive in road pixels. Revivals count a return by the same character. Some indirect damage, delayed rewards and scripted searches have no reliable evidence for the report.
