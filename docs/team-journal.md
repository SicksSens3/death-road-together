# Team controls in Protocol 98

Everyone in the lobby needs the same build and content pack.

## Launching and joining

Open Steam and choose **Play Online Mod**. Setup creates this shortcut in the Online Mod folder and checks the game files. The shortcut name stays the same between updates. The version and protocol appear on the title screen.

- Under Multiplayer Settings, choose **Team Tools** for player patterns, the ping display, console, Steam Cloud and a local bug report. The report contains recent numeric samples and counts of known errors. Share it manually if you want help.
- Review **Host Settings** before joining. If the difference is a supported local feature selection, **Match Host and Restart** checks a temporary copy against the hostâ€™s fingerprint. The installed pack stays unchanged.
- **Lobby Options** lets the host opt in to friend drop-in. An open lobby, a vacant seat and an unclaimed living companion are required. A reserved seat belongs to the returning player.
- The logo changes the background. Hover a button or navigate with the keyboard or controller to show the selection brackets.

## Playing solo

Start a game or use Continue Game from the online mod's title screen without creating a lobby. Unlock also works on your own. These controls work in the online mod even when you play alone. The separate offline edition is unchanged.

- Use **Q** for calls, **middle-click** to mark the floor and **M** for the room map. The map shows your deployed companions. Floor markers fade after eight seconds and disappear after ten.
- Use **J** on the driving screen for the notebook. Road choices resolve normally. You can review the choice, measured changes, crew sheets and your report without a vote. The final spotlight uses your last character. Switching bodies keeps one report for you.
- On foot, press **Tab** to take control of the next available survivor. Use **G** beside a companion to hand over supplies or an eligible weapon. The prompt names the recipient. Interact beside a companion with an empty equipped gun to share matching ammo. The same proximity and inventory checks apply.
- Searches, dialogue indicators and ammo warnings use the local game. Solo calls stay on your screen. There are no remote seats to reconnect, vote, wait for or spectate. Personal progress uses the game's normal rules.

## Calls and map

In a mission or the Unlock area, point at a location and press **Q**. Click a wedge or use its number. The middle of the wheel previews the call under your cursor. Click the center or press Q to close without sending. The game keeps running.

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

Greetings and Taunt send immediately. The host picks a random line that the speaker has not used in their last three calls of that type. Greetings and taunts have separate histories for each player. Switching rooms or missions preserves the history. Starting a new host session clears it. Everyone sees the same line. There are 14 lines per category in [call_lines.h](../src/online/call_lines.h). Taunts have no effect on zombie behavior.

**Middle-click** marks the ground under your cursor. The host checks for loose weapons, ammunition and food within 14 game pixels, then for an exit at the edge of your room. Empty ground keeps the normal pin. In the online mod, you can also practice pings and the wheel in Unlock before joining a lobby. Only you see those calls. The blade, bullets, apple and arrow mark weapons, ammo, food and exits. Location pings show a small icon in your player color. It fades over the last two of its ten seconds. Check the map for pings in other rooms. Spoken calls show text for five seconds. Each player can have one active call. **M** shows visited rooms, recent connections and crew locations. The small grid shows relative positions for your room while the map has ten rooms or fewer. Connections come from actual crossings and do not reveal unexplored rooms.

## Lobby, sharing and spectating

In the lobby, hover over a character card to see the perk and trait beside the portrait. Move the pointer away to see progression again.

During a mission, stand close to a teammate and press **G**. Check the highlighted player number and choose within 4.5 seconds. **1** hands over one food, **2** hands over one medicine, and **3**, **4** or **5** hands over the weapon in your first, second or third slot. **Esc** cancels. The recipient needs a free slot for a weapon. A bound, reserved or changed weapon stays put. The host checks both characters and their distance again. For an empty gun, Interact still gives a quarter of matching ammo rounded up.

After losing your last playable survivor, **left-click (MB1)** for the next survivor or **right-click (MB2)** for the previous one. The **]** and **[** keys also work. The host and each guest can choose independently. Your own camera takes over when you regain a character.

## Journal and awards

While travelling, fuel and speed sit together on the left. Click the red book on the right or press **J**. It closes when a road event, menu or mission takes over. The journal continues recording events while closed. Use **1** for events, **2** for party details and **3** for the run report. Use the arrow keys or scroll wheel to move through entries. The host picks the story once for the group. Results and roster changes appear after the host observes them. The notebook covers 192 stops, 92 areas and 473 events. Each has ten default stories. A reported condition can replace the default with one of ten matching stories. Hunting takes priority, followed by siege or swarm, darkness and sparse streets. Each of the 89 forecast labels also has ten short lines. Unlisted encounters keep the game text. The notebook does not change the event or its choices.

Up to 32 finished entries, totals and character appearances can follow a solo or hosted campaign through Continue Game. Keep the journal file in the mod configuration directory with the corresponding save. If the file is missing or the returning roster does not match, the game can still load without that history.

Each player gets a spotlight at the end. The report uses the last character they controlled. A player who ended up spectating keeps that character with a muted portrait and skull. **Enter** or a click advances the reveal. **Esc** goes to the report. Press **R** on the final report to replay. This report opens automatically after the awards and has no notebook tabs.

The last loss shows the character and cause. The total lost under your player name covers every character you controlled. A replacement keeps your existing totals.

Finds require a pickup and a matching inventory gain. A checkmark is shared when a search finishes. Remaining supplies or uses keep the container available. Road distance counts forward travel while alive in road pixels. Revivals count a return by the same character. Some indirect damage, delayed rewards and scripted searches have no reliable evidence for the report.
