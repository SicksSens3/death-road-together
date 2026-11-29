# Playing Death Road Together

*A DRtC Online mod: online co-op for Death Road to Canada, for 2 to 4 players, each on their own PC.*

## Step by step, with pictures

**1. Download.** On the [latest release](https://github.com/SicksSens3/death-road-together/releases/latest), download the zip and unzip it, or download `SDL2.dll`, `install.ps1` and `install.bat` into one new folder.

**2. Install.** Close the game, then **double-click `install.bat`**. It downloads the newest version from GitHub by itself (keep `install.bat` and `install.ps1`; to update later, just double-click it again). It finds the game through Steam and says **Installed**, and the window stays open so you can read it. (Right-clicking `install.ps1` and choosing "Run with PowerShell" often does nothing on a downloaded file, because Windows blocks it.)

![The installer finding the game and installing](docs/guide/2_installer.png)

**3. Check the game's folder (optional).** In Steam, right-click the game and choose Manage > Browse local files. You'll see the mod's `SDL2.dll`, the game's own one kept as `SDL2_real.dll`, and the settings file `death_road_together.ini`:

![The game folder after installing](docs/guide/3_game_folder.png)

**4. The leader: start the game from Steam.** The Death Road Together lobby opens, with you as LEADER 1. Bring friends in, in either of these ways:
- press **INVITE FRIENDS**, pick a friend, and press **INVITE**;
- press **COPY CODE** and send the number.

If the friend isn't on your Steam friends list, turn **OPEN LOBBY: ON** first.

![The leader's lobby](docs/guide/4_lobby_leader.png)

**5. Friends: start the game from Steam too,** and join in one of these ways:
- accept the Steam invite;
- right-click the leader in your Steam friends list and choose **Join Game**;
- paste the code into **JOIN CODE** (Ctrl+V) and press **JOIN**.

Your name shows as BUDDY 2 to 4 in your color, and the lobby says to wait for the leader:

![A friend's lobby after joining](docs/guide/5_lobby_joined.png)

**6. The leader presses START GAME.** Everyone's game boots together. The leader picks in the game's own menus (new game, save slot); everyone picks their own character.

**7. Events are voted on.** When the text has finished, move up and down to choose. Your spray tag follows you, see-through:

![Players choosing: see-through tags](docs/guide/6_vote_choosing.png)

Press **A** to lock your vote in (the tag goes solid). Press **B** to take it back. When everyone has locked in, the most votes win, and a tie rolls a d20 for each tied choice:

![Everyone locked in](docs/guide/7_vote_locked_in.png)

(The lobby pictures come from a test with stand-in names; yours show your Steam names.)

## Before you start (everyone)

- **You need your own copy of Death Road to Canada on Steam.** The mod includes and downloads nothing from the game.
- **Everyone needs the same game version.** Let Steam update the game, and don't use beta branches. The lobby refuses a player whose game is different.
- **Everyone needs the same mod version.** Use the files from the same release. The lobby says so if they differ.
- **Windows only, for now.**
- **Steam running and online.** Players connect through Steam, so no port forwarding and no IP addresses.

## Installing (everyone, once)

1. Open the latest **release** on the repository page, under "Releases".
2. Download `SDL2.dll` and `install.ps1` into the **same folder**, for example a new folder on your Desktop.
3. Close Death Road to Canada if it's running.
4. Double-click **`install.bat`**.
   - It finds the game through Steam, including other Steam library drives, and says `Installed.`
   - If it says it can't find the game, use **Updating, removing, and running it by hand** below.
   - If Windows says running scripts is disabled, open PowerShell in that folder and run:
     ```
     powershell -ExecutionPolicy Bypass -File install.ps1
     ```
5. Done. In the game's folder you'll now see:
   - `SDL2.dll`: the mod;
   - `SDL2_real.dll`: the game's original, kept;
   - `death_road_together.ini`: the mod's settings.

## Playing together

1. **Everyone starts Death Road to Canada from Steam.** The **Death Road Together lobby** opens before the game.
2. **The leader** is whoever will host. Everyone starts from the leader's save.
3. **Get your friends into the leader's lobby.** Any of these works:
   - **Invite:** the leader presses **INVITE FRIENDS**, picks a friend in **FRIENDS ONLINE**, and presses **SEND INVITE**. The friend accepts the invite in Steam chat. If their game isn't running, Steam starts it and joins.
   - **Join from Steam:** in the Steam friends list, right-click the leader and choose **Join Game**.
   - **Join code:** the leader presses **COPY CODE** and sends the number (Discord, chat). The friend pastes it into **JOIN CODE** and presses **JOIN**.
   - **OPEN LOBBY: ON** lets anyone playing the game join, not just friends. Leave it **OFF** unless you mean it.
4. Everyone's name shows in the slots (LEADER 1, BUDDY 2-4).
5. **The leader presses START GAME.**
   - Everyone's perk and trait unlocks are combined. Anything unlocked by any player can be picked by everyone.
   - Everyone plays with the leader's **game settings** for the session. Different settings change how the game plays, so the games would drift apart. Your own settings come back when you play offline.
   - The rest of the leader's save (stats, gameplay and map settings, custom characters) goes to everyone.
   - Everyone's game boots.
   - The usual game then runs for all of you, with one controller per player.
6. Play. Each player controls their own character with their own keyboard or controller.

**Your own save is safe.** During co-op, the game saves into a session folder (`dr_together_session` in the game's folder), never into your own save. Progress made in co-op doesn't go into your own save, for now.

**PLAY OFFLINE** in the lobby starts the normal single-player game.

## Controls

Each player uses their own keyboard and mouse (or a controller), on their own PC, for their own character. The host is P1, the next player P2, and so on.

| Keys / mouse | Does |
|---|---|
| WASD or arrow keys | move |
| J, Z, Space, or left click | attack |
| K, X, E, Enter, or right click | use, pick up, talk, confirm |
| L, C, Q, or Backspace | swap weapons, back |
| Esc or P | pause |
| Tab | the controller's Back button |

**Voting on events:** a bar at the top of the screen says what to do. Move up and down to choose, press **Space or Enter** to lock in, and **Backspace** to change your mind. After 20 seconds, whoever hasn't locked in votes for whatever they're pointing at.

## How it works

Every player runs the whole game. Each frame, every player's controls travel to everyone through Steam. Every copy applies them on the same frame, so all copies play out exactly the same, like a board game where everyone moves the same pieces.

Some consequences:
- **The slowest connection sets the pace.** If someone's connection stalls, everyone's game waits for them.
- **Controls have a few frames of delay**, about 1/20 of a second. That gives the network time to deliver them.
- **Everyone must start from the same save,** which is why the leader's save goes to everyone.

## When something goes wrong

Every player has a log at `<game folder>\death_road_together.log`. When reporting a problem, send that file. Lines to look for:

| In the log | Meaning |
|---|---|
| `net: DESYNC with player k at frame n` | The games stopped matching. Please report it, with everyone's logs. |
| `net: frame n waiting for player(s) [k]` | Waiting for that player's controls: their connection, or their game is still loading. |
| `steam: SteamAPI_Init failed` | Steam isn't running or isn't logged in. Start Steam first. |
| `lobby: Couldn't join that lobby` | Wrong code, the lobby is full (4 players), or the game already started. |

Common fixes:
- **The lobby doesn't open, and the game starts as usual:** the mod isn't installed. Look in the game's folder (Steam: right-click the game > Manage > Browse local files):
  - no `SDL2_real.dll`: run `install.bat` again and read what it says;
  - `SDL2_real.dll` there, but no lobby: send `death_road_together.log` from that folder (it's only there if the mod loaded).
- **"a different version" in the lobby:** someone's game updated and the others' didn't. Restart Steam on every PC to update.
- **An invite does nothing:** use the join code instead.
- **The game froze for everyone:** someone's game closed or their connection dropped. A run can't continue without everyone yet.

## Updating, removing, and running it by hand

- **Update:** when a new version is out, the lobby shows **UPDATE TO vX**. Press it: the game closes, updates (the download is checked against GitHub's SHA-256), and starts again through Steam. Or double-click `install.bat` again. It always downloads the newest release from GitHub (checking its SHA-256) and installs it, so you never have to download files by hand again. Everyone has to be on the same version, because the lobby checks.
- **Remove:** double-click `uninstall.bat`, or run
  ```
  powershell -ExecutionPolicy Bypass -File install.ps1 -Uninstall
  ```
  Steam's "Verify integrity of game files" also puts the original back.
- **If the installer can't find the game,** give it the folder. In Steam, right-click the game and pick Manage > Browse local files to find it. Then run:
  ```
  powershell -ExecutionPolicy Bypass -File install.ps1 -GameDir "D:\SteamLibrary\steamapps\common\DeathRoadToCanada"
  ```
- **By hand:**
  1. In the game's folder, rename `SDL2.dll` to `SDL2_real.dll`.
  2. Copy the mod's `SDL2.dll` in.
  3. Create `death_road_together.ini` containing `online = steam`.

## Settings (`death_road_together.ini`)

| Setting | Meaning |
|---|---|
| `online = steam` | Show the lobby and play online (the default after installing). |
| `volume = 50` | The game's master volume, in percent. |
| `input_delay = 4` | Frames of control delay (default 4 online, about 1/15 s). The **leader's** value is used for everyone. Raise it if games wait a lot on a slow connection. |

## Known limits (work in progress)

- Everyone stays on one screen, as in the normal game. Splitting up into different rooms is planned.
- Perks and traits are combined across players. Limiting them to the player who unlocked them is planned. Custom characters come from the leader.
- **The game's own menus** (new game, save slots, quit...) are picked by the leader only. **Web links** in the game (store page, socials) don't open during co-op.
- **Event choices are voted on** (in-game events only). Once the text has finished, move your vote up and down and press A to lock it in (B takes it back). Your stamp, in your color, shows on your pick. When everyone has locked in, the most votes win, and a tie rolls a d20 for each tied choice.
  - Your vote shows as a **spray-paint tag** in your color on the choice: see-through while you're choosing, solid once you lock in.
  - Colors are the game's own: P1 gold, P2 purple, P3 cyan, P4 green. To change them, put `player_colors = #ffba1b, #c218ff, #07ecff, #3aff8a` in `death_road_together.ini` (P1 first).
- If a player leaves or crashes, the run can't continue.
