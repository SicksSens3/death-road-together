> Archived notes. The original field simulator did not implement the requested network delays. See NEXT.md for current testing.

# Where we left off

## Field and run reports | Protocol 98

The host resolves a middle click against visible loose pickups in the sender's room, then real exit edges. Keep closed container contents private. AmmoPin and FoodPin are display-only values in the existing atlas. Reject those values in guest requests. Only the new field build requires Protocol 98. The notebook and dashboard also work separately on Protocol 97.

Keep the raw allocation counter for kill credit. Generations zero and one are distinct. Score the outgoing life before binding replacements and refresh the final roster before sending awards. A remaining stack or charge prevents a premature searched check. Keep indirect damage without ownership evidence unattributed. Spectator easing lasts 190 ms within a room. Clear it for arrivals, repairs, long jumps, scene changes and player control. A missing target must never display as player five.

Recheck the native finale, simultaneous losses and replacements on two PCs. Local tests jump to the ending sequences on temporary saves. For offline checks use DRTC_TEST_CONTEXT_PING with loose pickups, DRTC_TEST_TEAM_WATCH with at least two remaining targets, DRTC_TEST_FINDS for search observations and DRTC_TEST_FAIR_COMBAT with the host damage log. Ordinary travel and end credits share the same screens. Theme four belongs to the credits.

The first lookup in an incident takes priority over downstream errors. The launcher recognizes lt and .overlap_id@ and records hashes for the two additional weapon scripts. Keep the helper pin and launcher synchronized. A spontaneous startup failure with evidence collected before the compiler resets remains outstanding. The synthetic cases only verify the recorder.

Local test results on Protocol 98

- Four game processes in the original local test agreed on 26 directly observed kills. The host recorded zero and guests recorded 22, one and three. In a separate four-seat test all copies received ammo, food and weapon icons. Both spectators cycled forward and back.
- In the original local run a restarted guest reclaimed the original seat, pickup total, two notebook entries and search mark on a fridge without the usual openable flag. The adjacent untouched fridge remained clear.
- A fresh host continued a Protocol 97 save. In staged end sequences, both seats took replacements and finished with two deaths each and no revivals. Both clients showed Road Awards for victory and defeat. Keep separate-PC and full campaign testing open.

## Road dashboard | Protocol 97

Centre the fuel and speed dials around the original fuel position. The book and its click target take the original speed position. At 1024 by 576 the original dial centres are 99 and 925 at y 512. The two native captions are separate controls at y 544. Move the dials and captions together for the local road draw, then restore the layout. For guests, use drroad::Dashboard to place the replicated gauges. No change to vehicle data, save format or network packets.

## Road-only notebook | Protocol 97

The red book now occupies the original speedometer slot. Use the icon or J while driving. Both go through journal::on_road. Hosts and solo games use the native travel screens. Guests use the title renderer, so require the live road state and exclude any replicated mission. Leaving the road dismisses the book. Entries still record while it is closed. Keep field input, waiting banners, awards and the separate final report independent.

The opening and sheet turns use a local clock. The paper fold clips the outgoing sheet only and restores the previous scissor state. Keep the click target aligned with the art using drnotebook::Button. No wire or save format change. For disposable simulated Steam tests, DRTC_TEST_ROAD_BOOK exercises the icon, keyboard, tab turns, vote and field gates.

## Notebook catalog | Protocol 97

The host now chooses from all 48 batches. The 757 IDs include 192 stops, 92 areas and 473 events. There are 37,620 stories. Keep the 89 existing forecast sets and the 1,260 outcome entries, including Arq's entries. Use a shared P97 build for online play. The packed vote note now carries a 16-bit ID. A saved journal still holds rendered text.

To refresh the tables run `python tools/import_notebook.py <writing-folder> <Story-catalog.csv> <deathforth-directory>` before building. The importer checks batch order and resolves 760 definitions, including three with two source files. Keep the generated script recipe and both headers together. Sync tags named definitions only in the generated copy. A named map can wrap the generic city panel. Preserve the map ID and the panel forecast. Confirmed NPC conversations and direct camp visits use the single-page history channel.

Local checks cover every story, rejected ID and condition combinations, the high-ID vote round trip and two simulated Steam seats. The horse encounter and gas station siege exercised real script paths. A live two-PC session and individual playthroughs of every encounter remain unverified.

## Integrated team build | Protocol 96

The journal and progression branches now include the P87 and P88 follower, lighting, admission, team tools, menu, input and match-copy work through 2d38df2. Keep the three groups of controls separate. Menu operations 151 and 153 through 157 cover team tools and host review. Label 20 is for host details. Retain the progression commands and world preview, including the reservation checks for a reconnect. Location pings use the journal timer and a single colored marker. Keep the Q wheel and the right-stick gesture.

Keep the shortcut named Play Online Mod. Target the package's verified overlay/steam-entry.exe with --online. No separate per-version wrapper. Use a fresh build before committing the production overlay and build again to check reproducibility. Tests use disposable copies and simulated Steam. Never commit a profile or a ZIP.

Startup diagnostics include the isolated lookup controls from 7dd2053. The error callback runs after compile state resets, so use the evidence recorded before lookup. The intermittent startup issue still needs a spontaneous example.

## P95 ping display

Here, Weapon, Exit and Danger show just the player-colored icon on the ground and local map. Keep their names on the wheel. Only spoken calls show text in the field and call list. Successful handoffs keep the green text and its shadow without a backing panel. The transfer prompt and errors retain their panels. Timing and packets are unchanged.

## Solo play in the online build | Protocol 95

Start, Continue and Unlock now collect journal data without a lobby. The native player controls the P1 report. AI companions appear on the map and can receive handoffs. Keep them out of the Steam roster, player totals and votes. The local team reads the game's current character, active bodies and riding crew. Observe native dialogue choices without taking over the event. A host alone can also record choices without opening a vote.

Solo saves carry the optional journal reference only. A missing companion file leaves normal Continue available. Keep the game-save and game-load recipe changes together. Everyone testing together needs the same refreshed scripts. No wire changes.

Fake Steam tests covered native solo startup with a buddy, road choices, the map, floor pings, a searched fridge, a counted pickup, food and weapon transfers, a three-round handoff from nine, switching characters twice and a staged victory. A fresh process restored three pages and the previous road distance and displayed a staged defeat. Recheck full campaigns, real Steam, rare companions and unusual scripted inventory changes. See [controls](docs/team-journal.md).

## P95 controls and Unlock

Q opens and closes the team wheel. When spectating, left-click follows the next living survivor and right-click follows the previous one. Brackets still work. Keep notebook and wheel clicks ahead of spectator input. Release events still reach the mouse handler to clear held buttons.

Unlock from the online title can run before a lobby exists. In that case use the local player and camera for calls and middle-click floor pings. Keep signals local and clear them on leaving town. Shared sessions continue to use the host's mission and room checks. No packet changes.

For a fake Steam bench set DRTC_TEST_TEAM_TOWN on both copies and DRTC_TEST_HOST_TOWN=2500 on the host after admission. For solo use DRTC_TEST_TEAM_TOWN and DRTC_TEST_SOLO_TOWN without a host. The checks queue SDL events for Q and middle-click, compare floor positions and check expiry. DRTC_TEST_TEAM_WATCH queues left and right clicks after a death. Three-seat checks saw P2 to P3 to P2 for the host and P1 to P3 to P1 for a guest. Physical mouse input on separate PCs remains to test.

## Team playtest | Protocol 95 draft

Everyone in the run needs P95. See [team controls](docs/team-journal.md). Location pins last 10 seconds with a smooth fade over the last two. This is a playtest estimate. Speech still lasts five seconds. Relative time travels only with a changed journal snapshot. The host validates all G transfers and camera requests against the sending seat, mission and live actors. Keep weapon transfers on the native slot callback with both reservations checked. Lobby cards show the picked perk and trait on hover.

The second notebook batch adds 160 original scenes at 16 more stops with the host's forecast. Greetings and Taunt have 14 lines each, pending the author's own list. Search checks now account for partial stacks, refills and exhausted scripted prompts. Count dialogue loot only with evidence of a gain and a completed search. Keep unobserved environmental kills and silent results unattributed.

Tested with simulated Steam. A guest relaunched into a held seat with the original two finds. Fresh host processes loaded Continue with the checkpoint and replayed the completed entry. In separate three-seat tests the host watched P2, P3, P2 and a fallen guest watched P1, P3, P1. Still check Steam with separate PCs, a full run to Canada and a full loss with replacements. No release yet.

## Later features requested by Moki

- Multiplayer achievements come after the current gameplay and reliability work.
- Add Outfit and Character Creator under Extra.
- Add a Saloon building in the Unlock area.
- Explore an Unlock-area multiplayer hub for up to 30 people. Keep regular runs at four players. Assess a separate host, including Oracle Cloud Always Free if available and suitable. No hosting decision or provisioning yet.

## Console-free Play shortcuts | Protocol 94 draft

Setup creates Play Online and Play Vanilla links targeting the GUI launcher inside overlay. Both modes check the same six helper hashes and keep the launcher alive through profile sync. Steam still starts prog.exe with installed mode and lobby invites. Keep the two batch files for diagnostics and compatibility with the existing updater file list. Rebuild the package before testing setup.

## Play shortcuts | Protocol 94 draft

The two Play batch files return after starting a background PowerShell process. Keep the wait in Launch Online.ps1 so the profile lock, diagnostics and Steam Cloud sync last through game exit. Normal play and vanilla -Windowed show errors in a dialog. Other vanilla switches keep synchronous output for diagnostics. The installed Steam entry already runs without a console.

## Compact menu colors | Protocol 94 draft

Keep the 75% wheel, 84% award layout and translucent backgrounds. The wheel uses its original blue shading, silver edges, white text and player-colored focus. Road Awards uses the original bright yellow title again.

## Compact team menus | Protocol 94 draft

The wheel and its mouse hit test share a 75% centered layout. Mouse coordinates follow the same rounded edges as the rendered wedges. Road Awards uses 84% scale for the entire reveal including the spotlight. The field panels and call backgrounds are translucent. The notebook keeps its original scale and paper. The host bench clicks inside the old center dead zone while the guest uses the number key.

## One-step Greetings and Taunt | Protocol 94 draft

The wheel sends a category on the first click or number key. After room and cooldown checks the host samples a line from the remaining choices and publishes the same ID to all players. The host keeps the last three accepted lines per player and category across missions and held-seat reconnects. A new host session starts with empty history. Keep at least four distinct entries per list in call_lines.h. Six placeholders per category leave three options after the history fills. See [Team controls](docs/team-journal.md).

## Field calls, campaign history and character awards | Protocol 93 draft

The call wheel now uses the game's cursor colors and current crew portrait. Its radial bevel follows the clickable wedge boundaries. The phrase picker, map and award screen use the stock blue fill and eight-piece frame. Use the independent gameplay renderer in journal_game.h for these panels so they never read the title screen's control tree. Keep the paper journal colors separate. This is a display change within Protocol 93.

See [Team controls](docs/team-journal.md). The wheel uses one pixel grid for rendering and hit testing. Greetings (1) and Taunt (0) open local lists in call_lines.h. Help (7) sends immediately. Middle mouse still pings a location. M shows visited rooms and nearby positions. The host checks each call against the sender's room and mission. Only the selected ID travels. Keep the phrase lists in sync on every client.

The host keeps each seat's last controlled appearance across deaths and sends the lineup before the final report. The roll spotlight advances once per player. Campaign companions restore history, totals and appearances by returning player. They are optional and local to the host. Keep testing Continue after a full host restart, real Steam recovery and a full campaign with replacements.

The first 16 story stops and 89 forecast labels now use the supplied variants. Other stops keep their game text. Observe late results only while the same event remains open. The tracker checks secondary hits and retired searches. Environmental damage and silent scripts still need observable attribution.

## Rare character notebook entries | Protocol 92 draft

The host selects a joining or leaving story from outcome_rare_text.h for 38 rare characters. There are 940 new entries. Nine characters have 20 choices per outcome and the other 29 have ten. Keep the original 320 general and personality entries for fallback. When a confirmed replacement removes one survivor and recruits another, identify the departing survivor before the choice and the incoming survivor after it.

Use native character identity even if the player changes the display name. Separate characters can share a writing file. Keep Omentum's trainer stories on Arq (124) as the author requested. Brck (125) uses the general entries. Check Arq and Samedi's native metadata when only the body or head identifies them. An outfit alone is insufficient. Use the same P92 history message for the text chosen by the host. No new network fields are needed.

CrewEntry and the on-foot HUD send just the appearance prefix. For special characters restore the display-only rare flag and required health and slot fields before validation. Otherwise a guest can accept the history entry and disconnect on the next roster update. Never use these portraits for unlocks. Both players need the updated build. Verified A Lovely Horse with two simulated Steam clients. The same story stayed visible on both sides as the next event opened, without a disconnect.

## Confirmed character outcomes | Protocol 92 draft

The host snapshots the four active slots and four extra riders when a shared vote resolves or a private NPC choice executes. The post-choice roster, character IDs, identity seeds, health and team status determine whether anyone joined or left. Recruitment and rescue handlers in build.py supply context. A candidate alone never writes a page. Require a dead subject reported by a rescue handler and the same identity still dead at resolution for a failure. Skip unresolved cases. Party rotation, lost player connections and deaths do not count as departures.

Use the game's six combined personality checks for ordinary survivors. Pick among the matching personalities first and then among ten entries. The host sends the finished page through the existing P92 journal history channel. Guests and returning readers see the same text. The real event title remains red. Use the teal choice color for the separate status line with no dash, then the darker gold for the story. The 320 outcome lines in outcome_text.h are separate from stop and forecast previews.

Rebuild the script recipe along with the DLL on both copies. In a disposable two-copy bench with simulated Steam, set DRTC_TEST_OUTCOMES to open the captured page and log numeric IDs only. Check each side of a replacement separately. Unmarked events, transitions outside a captured choice, and changes after a choice has finished may have no outcome entry. A missed page is preferable to an invented rescue or hire.

## Notebook lettering | Protocol 92 draft

Keep the black notebook text shadows. Use the plain map sign font at 0x474bb0 for both layers. Round the line anchor once, draw one black copy down and right by a whole pixel offset scaled to the page, then draw the colored letters at the anchor. The standard menu label adds its own shadow. The sign font bypasses the menu slider, so use the page scale directly for both layers.

Keep the original darker gold (#D99B2B) on cream (#FFEDBE), including the selected tab. Keep red titles, teal choices and outcomes, gold rings (#FFC554), ring shadows and the separate HUD styles. Check Events, Crew and Report at 70% and 130% with the same viewport. At 1024 by 576, the visible shadow should match the lettering shifted one pixel down and right, excluding pixels covered by the foreground.

## Rejoining the event journal | Protocol 92 draft

Use matching P92 builds on every seat. After a returning guest passes the run and recovery checks, the host sends the current notebook, newest first. Up to 32 pages stay in host memory for this run only. An active vote uses its normal snapshot. History fills missing entries and choices without replaying actions, duplicating events or moving the reader off a retained page. It cannot restore a closed host's notebook.

Start measuring when the host applies the winning choice. The notebook lists immediate changes in food, fuel, meds, bullets, rifle ammo, shells and HP for the same character. Ignore cancelled choices and changes during voting. A delayed effect can still fall outside the observation window. Keep authored stories separate from measured outcomes.

For a disposable two-copy test with simulated Steam, interrupt the guest after several votes and relaunch during the seat hold. With DRTC_TEST_FAIR_RESTART, confirm the recovered page count and choices. Separately use DRTC_TEST_FINDS to verify the same guest's two finds and only the opened fridge checked after a restart. Real Steam on separate PCs and a complete victory run still need testing.

## Notebook contrast and story references | Protocol 91 draft

Render only the original dark notebook text in the binding rings' gold (#FFC554) with the original black shadow. Keep the cream paper, binding, tab colors, red headings, teal results, font sizes and positions as in 09a423a. This is a display change only. All three tabs were inspected in a two-copy bench. The item badges, mission HUD and network layout are unchanged.

The event history stores a temporary choice prompt number. Future authored pages need the host's stable encounter or selected stop and actual forecast. Two stops can share a title and a single stop can have different picker and panel names. Resolve the chosen stop separately from the route selection page. Preserve original text for an ambiguous match, never infer actual rewards from a story, and keep host outcomes separate.

## Run reports and shared searches | Protocol 91 draft

Use matching P91 builds on every seat. The journal snapshot now includes the current playing state and the name of the last character lost. Count a revival only after observing zero health and a living return with the same native character ID and seed. A replacement preserves the seat's losses. Observe death before ownership changes and freeze totals at the ending. A zombie label requires a lethal change during that zombie's update. Burning is the victim's observed condition. Keep the field or road context when there is no more specific evidence.

Count a find when a world pickup or container is consumed during that player's update and the matching inventory increases. One stack counts once. Moving items in a pack, changing loadouts and receiving ammo from teammates cannot create a find on their own. Indirect kills and scripted grants without a matching world transition can be missing. Road pixels are shared by living passengers across consecutive driving samples. Ignore resets, menus, walking and backwards motion.

The P90 list of positions has been retired. PropSearched rides on the reliable actor image, keyed by mission, object and generation. This also supplies current state on a fresh view. Check the actual opening, depleted contents, charges and retired interactions in every resident room. A cancelled or partial search stays available. A fresh generation or restock loses the check. Scripts with no observable change remain unmarked. A returning guest refreshes Steam lobby data during the existing preview window in case the host had yet to advertise the hold.

For regression testing, compare guest and host after a guest searches a stocked container and picks up a loose stack. In a disposable two-copy bench with fake Steam, set DRTC_TEST_FINDS on both seats to exercise guest Use and open the report. The host can use DRTC_TEST_GUEST_DROPS for the two pickups. Run combat separately with DRTC_TEST_FAIR_COMBAT to compare journal changes against the existing damage trace. Verify the same two finds on the guest row only. Try an inventory grant and gear swap separately. Rejoin during the hold and compare totals and marks after the fade. On a real Steam pair, also check full-run victory, defeat and character reassignment.

## Team journal and held seats | Protocol 90 draft

Press J or click the notebook during a session. Tabs 1-3 show the last 32 event pages, the eight-member roster and the four player totals. Use arrows, the wheel or Page Up and Page Down. Event results contain the host's chosen label and observed fuel and health changes. The journal stays in memory and does not pause the host.

A fresh guest process can rejoin a Steam friend through the existing reserved-seat path. A short-lived local hint in the per-account recovery INI names the previous owner, lobby, slot, run and time. The host advertises the seat's run number during recovery. The guest rechecks that marker and the lobby metadata and still needs Steam admission, the host handshake, the same Run and the recovery barrier. Let the title fade finish before switching to the replica. Jumping straight from startup can leave a black filter over the resumed scene. The default host hold is 120 seconds. Keep existing custom wait settings.

Both Use paths run on the host. Ammo indices are 4 through 6. Share only carried ammo for an empty equipped gun, rounding up. No input payload specifies a quantity. The searched mark requires a native openable prop to switch from closed to open near a survivor. The prop generation and mission epoch prevent carryover. New observers get the current marks in small batches.

Scoring counts directly observed lethal melee and shot damage, new weapon IDs and carried supply increases. A return to life counts for the same character. Distance uses the road renderer's game pixels and passengers share the trip. Source information can be absent. Preserve the field or road context in that case. Do not attribute a kill to the nearest player.

## Fair progression | Protocol 89 draft

The lobby uses 56 active shop fields. The two inactive positions stay reserved. Fourteen starter perks and the initial wallet count, so a new profile starts at 15. Only the host lends. Statue cosmetics can be borrowed without changing the guest's statue level. Shared results use local upgrade tiers, local wallet space and a fractional catch-up bonus. Choose practice or normal play before the countdown.

The native custom writer also serializes working slot 1. Keep the old working image around each save. Calling the slot resolver during output can change the active bank. Locked characters belong in online-locked-v1.dat and never enter stock slots until all their parts are owned. The file also tracks which recruits still need extraction and records original custom characters once.

This needs the companion maker, wardrobe and recruitment changes in the feature workspace. Build both from source for testing. No generated binaries are included in this change. Protocols 87 and 88 were reserved for separate development. Coordinate protocol numbers with other open branches before integration.

## Match Host and Restart | Protocol 88

The local all-in-one pack lacked modular.df. The launcher now recreates the stock feature loader for a compatible core in the temporary copy. It first tries the existing assets. A second fingerprint check can omit the fixed r46 files belonging to disabled options. The actual staged files must still match the complete host digest. No download or change to the original pack. Missing required assets still need a compatible local pack.

Run tests/feature_match.ps1 for the staging and rejection checks. Both an r46 host without Vehicle Seats and a five-feature host matched independently prepared copies. In match119 two muted fake-Steam games used a real pack difference. DRTC_TEST_JOIN_DETAILS and DRTC_TEST_MATCH_CLICK in the bench queued SDL clicks on MATCH HOST AND RESTART and CONTINUE in 16:9 windows. The guest exited normally, the isolated harness passed its request to New-OnlineMatchCopy and the restarted guest joined the original host. This covers the local restart with a test harness. The account and Cloud steps in the real Steam launcher remain untested.

The local Steam Play launcher and private ZIP include the new helper pin. Protocol 88 is unchanged. The build passed 70,742 checks, 100,000 malformed packets, 20,000 structured hostile payloads, 3,952 generated records and 107 tool tests. Next check the reverse pack direction, cancellation and concurrent inventory moves in isolated copies.

## Title lighting and resize | Protocol 88

The EXIT board, posts and outlines take the full foreground light even on hover. Both players passed all five road themes in daylight, sunset and night. DRTC_TEST_TITLE_RESIZE queues mouse motion, press and release in the isolated game window. On two fake-Steam copies the old spot left the seed alone and the new logo changed it at 1024x576, 1280x720, 1920x1080, 2560x1440 and back to 1024x576. START GAME and EXIT passed centre hit tests. These were resized windows. Exclusive fullscreen and physical controllers remain unverified.

## Menu navigation | Protocol 88

The local moki/p88-menu-focus branch uses native button bounds for mouse hover and the active selection for keyboard or controller navigation. The pointer and click handlers stay native. The field HUD keeps seat rings, explicit calls, loot history and connection status. Protocol 88 is unchanged.

Two muted fake-Steam windows passed DRTC_TEST_MENU_FOCUS at 1024x576. The test queues SDL events and supplies native focus for the keyboard and pad steps. Both showed brackets on hover and focused controls, then cleared them over empty space. Both entered the UNLOCKS town. The build passed 70,742 checks and 107 tool tests. Physical pad navigation still needs a hardware check.

## Title logo click target | Protocol 88

The local moki/p88-logo-hitbox branch keeps the logo and its native button together above START GAME. The scenery renderer still sees the original road placement. Both muted fake-Steam clients passed DRTC_TEST_LOGO_HIT at 1024x576. The logo changed the background, the old area was clear and START GAME retained its own target. The Steam Play cache and local test copies match their respective builds. Real Steam and fullscreen mouse input remain untested for this change.

## Local team tools and lobby review | Protocol 88

The local branch moki/team-tools builds against Protocol 88. Both players must update. The source commit excludes generated overlays. Use build.py before running from source. Keep the test ZIP private.

- Host Settings lists mode, day, rule flags, known feature switches, seats and voting. Admission still checks the complete fingerprint and reviews upgrades. A match request gives the Windows launcher only the selection, digest and lobby number. It stages an isolated copy using local files and rejects a different final fingerprint. No remote code or friend secret enters the launcher.
- Team Tools in Multiplayer Settings controls patterned seat identifiers. A middle click marks the map. Hold and gesture for five fixed calls. Right-stick press and tilt is the gamepad alternative. The host checks the sender, epoch, room, point and cooldown. The latest call wins. Loot uses a white marker.
- The connection display reports each guest's latency to the host. The waiting indicator checks focus and message gaps. Inventory history retains four recent sampled equipment changes. It cannot reliably distinguish drops from breaks or show actions between samples. Copy Bug Report creates a new ZIP with up to 120 recent numeric samples and counts from fixed error categories. It never includes the raw player log.
- Added Steam status and Join Game handling, a local last-lobby link for eligible Steam friends, What's New, and opt-in friend drop-in. Open the lobby and turn on Friend Drop-In before the run. A bot and a free seat are required. Waits, votes and locked panels restrict joins.
- Offline grid search, F1 favourites, feature defaults and verified backup and restore live in the separate offline project. Launch Modded handles backup requests after a clean exit. It preserves the previous profile on restore.

### Evidence and follow-up

The production and road bench builds ran 70,728 checks, 100,000 malformed packets, 20,000 structured hostile payloads and 3,952 generated records across 68 types. The production build also ran 107 tool tests. Local fake-Steam runs use separate profiles and muted audio. In late106 two players started and a third took over a live companion during the mission. In mismatch107 a simulated feature difference blocked joining until it was resolved. A forced P2 disconnect produced recovery holds of 5,156 and 5,171 ms. The four-seat mismatch108 run produced all three guest ping records. Screenshot conversion failed after shutdown on the last P3 bitmap, 54 bytes short. The recorder now renames a partial file only after close. In mismatch109 all four clients completed the test with zero critical markers, all three guests received the call, all four diagnostic ZIPs passed inspection, and all 262 captured PNGs passed verification. The simulated missing Vehicle Seats marker was cleared by the harness. Separate launcher checks reproduced the desired fingerprint from a temporary modular fixture, rejected an incorrect digest and verified the source was unchanged. The later match119 run above covers the local UI restart.

Verify the real Steam presence display, join callbacks, account-scoped crash rejoin and the complete click-to-relaunch route. Exercise physical controller models, actual clipboard paste, concurrent item movement, and restores interrupted at each filesystem step. A real Steam session remains separate from the local evidence.

## Local follow-up | Survivor takeover, doors and guest death rendering | Protocol 87

When a player dies the host keeps every living player in place, reserves explicitly assigned followers for their owners first, then fills vacancies with free companions before taking another available NPC. Only controllable bodies qualify in a mission. Empty seats spectate. A simultaneous P1 and P2 death handed #4 to P1 and #3 to P2 in both protocol builds. The isolated checks also exercised the Status portrait and Follow control, reconnect countdown, lagged P3, repeated fallback and all four seats occupied. A character change now retires pending attack feedback.

In the garage a living follower kept circling the correct doorway after the other players left. The host now retries the native action after 30 ticks apart only for an aligned follower within 10 pixels of its open target tile leading directly to its assigned player. No teleport or automatic unlocking. Two retests got both followers through rooms 1–6 and back to 5 with 17 successful retries. The short detour into room 7 ended before the bots caught up. The second timer expired with P2's bot approaching the next door. In a longer run both followers reached the exit after six successful retries. Both copies reached MISSION SUMMARY without an OH NO vote. Road display sequence 59 agreed on hash, 100 gas and all four portrait slots.

Protocol 87 sends native human death state separately from lying and falling. Keep host and guests on the same build. The new scratch character and cached path use zero health for this pose. An outdoor death gave 1,272 host and 1,270 guest death samples including the early tilt. All 192 post-death guest look records agreed with a nearby host record. A loose hat was not isolated.

P2 closed five upgrade menus across two runs using simulated Escape. Setup invoked a nearby NPC through the dialogue handler. Exercise physical input and walk-up separately. Four players under 450 ms simulated RTT recorded 105 selections, 105 callbacks, 82 positive losses and 23 zero requests. All 28 tracked guest actions closed. No visible actor sample gap over 36 ms in these logs. Keep the obstruction probe for a run with filtered targets. This does not rule out a longer intermittent stall.

The isolated production build passed 70,619 checks, 100,000 malformed packets, 20,000 structured hostile payloads, 3,920 generated records across 66 message types and 107 Python tests. All nine overlay hashes and six startup helper hashes matched. Four binaries had zero matches for the selected privacy and bench strings. Two temporary 27-file packages matched byte for byte. Rebuild the tracked distribution from the reviewed branch before shipping. No release. Keep the original pre-lobby // failure and call trace from owner95a for separate analysis. Next cover doors with active enemies and reversals, mid-combat takeover after reconnect, and a natural upgrade-vendor approach.


## Local follow-up | Zombo Town, companion vehicles and incident evidence | Protocol 86

Upgrade choices now bind native Escape, with a local first-choice check while text is printing. All 18 timed SDL Escape presses in Zombo Town reached the correct screen, including confirmations that offered a purchase. The funded balance stayed at 10. Vendor scripts were invoked directly. Still exercise the remote walk-up and physical Back paths.

The follower target could be correct yet its rider stayed seated for 3 to 6 seconds until the leader returned. Host recovery rechecks a live owner and car ready for interaction, then uses native leave and nearby enter after a short wait. Five fresh tests recorded 19 NPC exits in 172–203 ms and 14 boardings in 219–1,375 ms. All 78 sampled guest visibility windows agreed. A rider still approaching after reassignment had one second before its owner exited again. Keep the reach check. Four humans exited independently. Further checks should cover assignment through the status UI, owner reconnect and split rooms.

A fresh three-seat launch failed before lobby creation on the comment word // in trader-camp-shared.df line 1116. Preserve the failed owner95a bench. All 1,797 before and after file records were identical. The 600 files on the failed host matched a successful launch. The incident watcher and endurance report now identify this failure without exposing raw traces. Root cause still open. Continue testing in fresh profiles.

Compact vehicle retest matched 1,494 aligned shadows. The hat run matched 523 appearance samples and 32 skull draws without isolating a detached hat. In a four-seat 450 ms round-trip run, all 73 applications reached damage. The other 19 selections all had an obstacle flag. Check distance and one pending P4 action before adjusting hit logic. The six-minute run reached game over after roughly two active minutes. No shared 50 ms sampler gap.

Isolated production passed 70,559 checks plus packet tests, 106 Python tests, incident checks and repeat packaging. Rebuild the tracked overlay and launcher together before distribution. The helper pin changed. No protocol change or release.


## Post-2.8.0 | Local only, Protocol 86

On the local follow-up stack through moki/tail-lamp, the driver keeps the same action through arrival menu changes. Press age no longer counts the road as a receive gap. Reject retired mission inputs and still reject genuinely stale presses. After P1 died the other two players reached the next playable mission. All 41 P2 presses there reached host polling in sequence. Both garage exits and sewer traversal reached matching summaries. Four-way competing equipment releases preserved the items. The lagged roster swap cleared all holds.

Four-seat B2 (450 ms round trip, 35 ms jitter each way, 10% loss) drew 14332/14332 received smoke and 3030/3030 short effects after bounded recovery. Six debris observations came after the last selection. Keep them in the gross totals. All 35 selected contacts reached damage, with 19 health losses and 16 zero requests. Three P4 selections on an earlier run had no application. New QAswingGate evidence records obstacle presence only, never override the native decision. No shared 50 ms gap in four separate B2 runs. The additional A1 four-player crowd repeat drew all 10537 received effects and had 8/8 callbacks, with no 50 ms shared gap. Both live runs were before the final compact beam correction.

The vehicle lighting sender now uses the watched room, samples beams reaching the map before the car centre, and derives rear position from the actual vehicle. A compact spare exposed overlap between red and warm lights at a half-tile boundary. The corrected fitting code reproduced all 48 measured samples from five vehicles offline. Retest a compact car live after that last correction. Camera-aligned spectator samples matched 986/986 shadows and averaged 0.203 RGB error in the rainy follow-up stop. Still verify loose headwear after detachment and additional lighting transitions.

The isolated production build passed 70486 checks, 100000 malformed and 20000 structured payloads, plus 104 Python tests. All nine hashes matched. Regenerate the tracked overlay before any future push. Follow up with longer uninterrupted play, especially the shared stall, contact evidence, real Steam, physical controllers, sound, and Cloud switching and migration. External tests remain unverified. No new release.

Published 2026-12-16 | Both v2.8.0 tags are live, Protocol 86. Production main ff7d234 and DR2C Online df0f08f passed CI. Mirror PR #3 needs one independent approval. Both public ZIPs matched and an isolated 2.7.0 update from the production URL passed. Four-seat B2 at 450 ms RTT had 21/21 callbacks, zero unmatched short effects and 661/7993 smoke identities without a matched draw. Trace burst selection before widening smoke playback.

## 2.8.0 | Protocol 86

Everyone must update together. Changes since 2.7.0 include shared equipment and roster handling, player colours, departure and recovery safeguards, presentation fixes and host-guest admission hardening. The release candidate includes the full local stack through 152f32b. The active shop viewer mask now controls icon suppression. A saved idle conversation is not busy. Keep unrelated icons in a separate bounded bank. In the four-seat muted repeat all three observers received all three clears and drew 9 of 9 changes each. Compare shop icons while the world is visible, since a local NPC panel replaces it.

Use a disposable profile with tests/two_copies.ps1 -IsolateSeats -EnableDEP to exercise optional per-process DEP. All four seats reported it enabled and completed the trader test. Leave it opt-in pending wider compatibility testing. Keep the four gameplay seats separate from Steam admission capacity. Codes last ten minutes with three failed proofs per account and twelve overall per minute. The built-in trust prompt warns before submitting a code. Real Steam lobby exhaustion, profile switching and controller and audio checks need live coverage.

Production tests ran 70,367 checks including generated records for all 66 message types, plus the existing 100,000 malformed and 20,000 structured cases. Verify the exact packaged ZIP and CI rebuild before publishing. The earlier shadow, smoke, high latency and physical device follow-ups remain open.

## P86 | Invisible props, wall patterns and crowd retest

The .invisible word used by time-zomber in zombies.df sets the byte at +0x13. Native _game_draw_things checks that byte before either pass, even for fully opaque objects. Byte +0x14 independently skips the shadow pass. The guest drew the spawner sprite as a white disc. Apply the same invisible-or-zero-opacity rule to scenery, visible prop telemetry and spare-car fallback. Keep the host timers and the flame-only path intact. Never blacklist an atlas ID. If a prop with only .noshadow differs, measure it separately before changing the wire format.

The original sewer capture had nine distinct trigger IDs drawn on the guest. Use DRTC_TEST_PROP_PATH and compare the host prop-invisible records with guest P rows. The bench now averages 4 by 4 blocks for burst capture. Sampling just one pixel could make wall grilles disappear as the camera moved. The first-view palette repeat covered 4,800 garage and sewer frames with zero alternating sequences or missing guest lighting samples.

The four-seat A1 repeat had 18 selected contacts, 18 damage callbacks and 18 health losses. No repeat positive pair. One other overlap had a different target at query end. All 327 eligible cues drew. Four smoke identities across 24,057 guest effect observations had no matched draw. No short effect was missed. No shared 50 ms event gap overlapped all seats. The slowest input echo took 219.66 ms. Preserve higher-latency testing, detached hats and the remaining external checks.

## P86 | Split-room flicker, first light and trader reports

Reproduced the strobe on BOTH screens. During indoor splits, the native map reset wrote gloom 5 and scripted weather restored 0.9 on alternating draws. A garage diagnostic had 158 host transitions and 108 guest transitions. Bridge short resets during scripted splits and reunions, with an epoch reset and hard tick limit. Restore native state after rendering. Send the same light to guests. Prime the palette after a terrain head before the dictionary and door links. One extra first-view sample can race the first scene on the existing terrain lane. Only a matching visible scene can use it, for at most 750 ms. It grants no terrain or interaction authority. Protocol remains 86.

Use DRTC_TEST_BURST_MS on muted fake Steam copies with animation logs, then run tools/frame_audit.py on the shot folder. Review each seat, gaps and QAlight records. The garage and lagged sewer controls showed 13 repeating sequences across 4,789 frames. A first retest showed zero across 4,786, with no missing tints on door entry. The first 3 to 4 mission draws still lacked tint, which prompted the additional first-view sample. Check both arrival and split again on new maps. An intermediate run also caught a short guest rollback. The host ack stayed at 1516 until just after the 1518 crossing lease expired. Allow one 125 ms grace for a fresh near-door approach with a small ack deficit on short leases. Keep silence, reversal, rejection and death handling.

In the unprotected garage and sewer routes both actors crossed six rooms and reached the next mission. Guest controls use ordinary network input after scripted setup. A controlled blue head covering stayed blue through death. Continue detached hat, shadow, spectator and contact checks. No evidence here for changing damage rules or closing the historical crowd stall. Hardware audio, physical controllers, Cloud switching and existing account migration remain external. Capture script faults on recurrence.

Apply local resident cosmetic defaults to game-owned appearance, roster, resume and event paths. Custom choices and received characters retain strict validation. In three-seat camp tests the two unrelated vendors disappeared during host dialogue. Refresh only current live, idle traders with matching identity and recent reports. Both guests kept both icons in the repeat. Test other shop types and longer sessions. No stable release qualification yet.

## P86 | Trader reports, model changes and guest navigation

Local tests only. Keep Protocol 86. The native trader script clears a symbol when approached. Forward that clear for the same room and actor lifetime, and reject old reports per actor. Normalize unsupported local NPC parts before encoding. The incoming validators remain strict. The catalog order is head, hair, hat, glasses, beard, torso and legs. The save calls the beard facetype. Use that order in the Current Run preview too.

With DRTC_TEST_NPC_LOG and DRTC_TEST_LOOK_LOG enabled on both muted test copies, use tools/look_audit.py with the two animation CSVs and guest seat. Inspect trader_no_draw and trader_long_gap_us separately. Refresh gaps during NPC dialogue need context. After a model change with a retained beard, the control lost trader 12 for 33.595 s despite continued receipts. The patched copy drew it through the end. Resident-look mask 16 indicates an unused beard removed before sending. It explains expected differences in raw part samples. In two more trials 22/22 icon changes drew and four clears arrived, including a 300 ms simulated round trip with jitter and loss. This cannot identify every original screenshot's cause.

The trail harness drove the guest through ordinary network inputs. With bench health protection, both players traversed the sewer ladder, the garage return and the spare-car route. Both boarded the spare and entered another mission. Repeat without protection. The unprotected sewer and garage trials lost players. In two four-seat trials 122/122 selected targets reached callbacks. 29 requested zero damage. No shared 50 ms gap recurred. The restored LEAVING vote covered the camera. All three guests resumed after it closed. Review the final press near death, the historical wall contact and performance traces before changing damage decisions.

Guest actors and blood now sample the local light grid. Still compare detached headwear and stationary spectator scenery, in particular final pixels near vehicle and wall shadows. Verify controller, audio, Cloud switching and migration on hardware. Capture any script fault on recurrence. Stable release remains unqualified.

## P86 | Guest death skulls and contact evidence

All players need Protocol 86. The native death report uses a single 0xE7 glyph. The old floating-text filter discarded it. Preserve the exact label, reject combinations with counts or other text and keep the existing room, generation, size and transport checks. Muted two-seat bench runs matched 9/9 skull events at the trader camp and 34/34 at the Rest Stop through host queue, guest receipt and draw. Paired trader frames show the skull on both screens. These events include repeat labels.

In a fake Steam bench with animation logging, enable DRTC_TEST_LOOK_LOG on both copies. Run python tools/look_audit.py HOST_CSV GUEST_CSV SEAT with the assigned guest number on the same machine. All 1,265 time-matched appearance samples from these two sessions agreed on parts and tints. This checks character inputs. Still isolate loose headwear and compare final pixels during death and spectator changes.

Contact tracing now records known queries even outside rewind eligibility and separates already-dead targets. No change to live damage decisions. Four earlier unpaired damage records involved dead targets and one requested zero damage. In a five-minute four-seat crowd run on P85, 58 of 59 selections reached a damage callback. A wall was closer on the remaining swing. Check obstruction in a controlled replay before changing hit behaviour. No simultaneous 50 ms four-client gap recurred. A repeat reconnect during LEAVING retained the ballot and resumed all three guest inputs after the vote closed. A covered camera still needs separate evidence.

Keep the incident capture on recurrence, with four-player testing open. Next compare the final shaded surfaces and detached hats, exercise independent garage and sewer routes, and verify physical controls, audio and real Steam Cloud switching before a stable release.

## P85 | Guest scenery, four seats and input evidence

Keep testing locally. Protocol and Steam transport unchanged. The guest now draws the native displaced silhouette before coloured scenery, preserves tint for non-ember props and lights uncentred floor items per corner. In the trader camp, 18 paired scenery identities matched on sampled shadow colour and alpha. The guest projection was also sampling rotated props in the opposite direction. Use python tools/shade_audit.py with host and guest animation CSVs and optional start and stop times in microseconds to compare the same view. A garage replay with P1 spectating P2 matched RGBA on 1,335 aligned shadow samples and averaged 0.171/255 absolute RGB error on 1,470 surface samples. These are submitted colours, not final pixels. In the fake Steam bench enable DRTC_TEST_ANIM_LOG and DRTC_TEST_SHADE_LOG on both copies. QAshade S/T is the host/guest shadow pair and H/G is the colour pair. Match epoch, room, object, generation and sprite. Discard earlier traces that conflated the two passes.

For QA contact attribution run python tools/contact_audit.py on the host animation CSV. Across four combat trials, 84 of 89 overlapping action-target pairs were selected and all 84 had a subsequent application and damage callback. Five were unselected. Four callbacks had no matching probe and five crowd rows lacked attribution. No repeated positive action-target pair on living targets. The shared crowd stall did not recur. Future combat and crowd endurance runs record an independent clock and flag common event gaps at 100 ms. A gap alone cannot establish cause.

A pending guest press now expires after two simulation ticks, allowing up to six ticks during short native melee freezes with a 100 ms limit instead of two render updates. Recovery analysis distinguishes a pre-hold rejection from a fresh press and reports vehicle context for expired presses. Do not replay attacks after disembarkation or score a rejection as accepted. Use -LastSeatDelayMs 3200 with -IsolateSeats for staggered joins. The last full D4 reached summary before the cut. In a controlled Rest Stop repeat with P1 spectating, all three guests resumed. All 228 post-hold presses were evaluated once. Repeat the unmodified pilot before scoring it.

Four seats agreed on the contested equipment, roster and host trunk move checks. The three-seat driver stayed put until P1 returned and departed 1.109 s later at simulated 300 ms RTT with jitter and loss. For paired garage and sewer route fixtures add DRTC_TEST_ROUTE_PAIR on the host to DRTC_TEST_ROUTE. It supplies companion axes and Use locally. Both living players completed the garage return-to-car route and sewer ladder and entered another mission. Still check independent navigation, alternate car and long runs.

Next isolate white headwear at death, compare stationary lighting across walls and props, investigate input around vehicle exits and obtain an independent clock trace if the crowd pause returns. Physical controllers, listening tests and real Cloud account switches remain external. Continue capturing any script fault on recurrence. Stable qualification is incomplete.

## P85 | Four-player testing and local incident reports

Continue two-, three- and four-player testing. Investigate the historical compiler failures only if there is new evidence. Preserve the first failing bench directory before retrying. Keep the incomplete-script disconnect guard. Stable release still needs gameplay and package qualification.

On a normal launch the launcher checks fresh log data every five seconds and at process exit, including errors before the DLL binds. Check OnlineDiagnostics under the affected profile's DR2C save directory. Look for an unfinished reload, missing required word, empty tables, native errors, exit code and file hashes. An abnormal exit alone does not establish a script fault. Compare against the preserved local evidence. Never post raw logs or profiles. Exercise the recorder with tests/script_incidents.ps1 on Windows PowerShell.

A 42-second muted four-client fake Steam check with 25 ms simulated delay reached the trader camp on all four seats without critical markers. The lower EXIT sign and click target moved down three scene pixels. Next run the P4 admission and reconnect repeats, then contested trunk and roster actions. This short check does not qualify those cases. An isolated deliberate boot rejection verified the live incident report. The previous and new production title runs both passed without recording an incident.

## P85 | Guest rendering, effect timing and profile defaults

Upgrade all players together. The 72-byte actor carries bounded prop colour, opacity, dimensions, shading mode and parked wheel state. Keep the location vehicle and its boarding authority separate from parked art. Preserve all seven native loot glyphs, the green trader label and signed pickup counts. Use the local display scale for grain, even on repeat draws. Keep rain above the death tint. Equip drag icons follow the native pivot. The title sign is slightly larger, four game pixels lower and has longer posts behind the moving foreground.

Muted local test evidence spans multiple builds. P2 collected 13 then 7 fuel and reached 20. The new three-player campaign continued from a natural P1 death through summary, road and another playable location. Only living seats confirmed. The previous test driver had attempted the disabled P1 button. At simulated 300 ms RTT with jitter and loss, first displayed effects in the later combat sample had median receive-to-draw time of 0.36 ms. All 47 first displays over 200 ms were already late on receipt. All 192 guest presses reached evaluation. 49 had active cooldowns and 143 were accepted. 36 positive callbacks reduced health with no repeated positive action-target pair. Different maps limit timing comparisons.

Persistent host grants and shop imports default off. Trusted guests can explicitly select ReceiveRewards=1 under [Progress] in config/multiplayer.ini. Omit private status lines from logs. Synthetic profile separation, owner-only replay and one-time legacy import checked locally.

Keep stable on hold. Capture any recurrence of the historical compiler failures. Check white headwear, local prop shading, effect order at multiple frame caps, anti-flicker at different display scales, garage and sewer routes, ranged attribution for every guest, controller drags, interrupted install recovery and real Steam account changes. The archived crowd stall affected every process concurrently. Collect system timing before assigning cause.

## P84 | Repeatable indoor door pilot

Two random openings gave zero traversals. The parking deck also blocked the walkers on wrecks. Start the doors scenario at the native House on the Road region with normal locks. This affects the test setup only. At 300 ms simulated RTT, 30 ms jitter each way and 5 percent loss, two four-seat runs recorded 436 and 122 crossings. In the second run, P3 reversed into the old room twice within 500 ms. A shared LEAVING vote interrupted one preview and spectator handoff interrupted the other. Neither lease expired. Keep those transitions and two view changes in the first run separate from generic lag rollbacks. Room effect and individual hit attribution remain open.

## P84 | Vehicle view and seat count

The guest now bridges nearby switches between a survivor, a rider and the shared native camera. Keep mouse aim aligned while disembarking. Do not smooth the first frame, different rooms or actors, a long gap or an unrelated teleport. No transport, simulation or protocol change. Three local seats measured a 62.75 pixel target switch as 2.54 and 2.98 pixels on the transition frame. The seated count was 20 game pixels low. The corrected text measured at display row 314 on all three views. P1 then died outside, both survivors departed and all screens reached the summary. Continuing from that summary remains open.

Across 27 isolated pilot attempts on several P84 revisions, all 81 final guest road hashes, gas and portrait masks agreed. Three prior runs blocked a living P1 from being left behind and departed 1063 to 1156 ms after reboarding. A four-seat OH NO run kept the ballot, waited through the host's five second countdown and matched 42 actors on P2. The LEAVING recovery retained identities and resumed control after the ballot closed. Generic recovery timing does not cover the hidden world while a ballot is open.

Keep stable on hold. Capture startup failures if they recur. Check early press rejection reasons, fuel pickup and death handoff. Verify the exact garage wall, zoom, character panels, physical controllers, Cloud account ownership and real upgrades separately.

## P84 | Correct the trader test positions

The four-seat trader pilot placed its two players using the wrong coordinates, so the real proximity check declined both conversations. Only the road-bench helper changed. Select a trader in the same room, place the bench hero at the checked world coordinates, then verify the existing production admission conditions. Two different sessions stayed open while 90 native ticks elapsed. P2 picked and left without closing P1's session or starting a shared vote. No change to player dialogue, production scripts or the protocol.

The four-seat trip also reached three mission epochs. All six stop states and 24 equipment rows agreed and all guests drew rain. The separate recovery pilot restored control and the same identity on all three guests. There were two unresolved attack presses including one just before death. No duplicate application. Record those separately from reconnect timing and keep the release on hold.

## P84 | Sustained guest acceleration under jitter

The trader-camp car pilot put only P1 and P2 in the vehicle. All four copies correctly named both absent survivors and the guest Stay votes blocked departure. The corrected pilot starts everyone aboard at a Rest Stop. P1 gets out while P2 holds the driver action, then P1 returns. P3 and P4 remain passengers.

Under 50 ms simulated RTT, 225 ms jitter per way and 5 percent loss, the previous host ran acceleration only as packets arrived. It took 18,891 ms from reboarding to driveout. The host now samples the most recent accelerator on native ticks with an 84 ms expiry. A release, stale input, interruption or change of mission, rider or vehicle clears the sample. Boarding, exit, ignition and horn are never repeated by this path. Existing live menu checks, the P1 requirement, Stay suppression and per-seat tick guard still apply. No protocol change. The same impairment profile and seed gave one departure 1,156 ms after reboarding. This is a paired observation, not a general latency bound. The bench build passed 60,727 native checks and both packet suites. 85 tooling tests passed.

The next checks are release at the threshold, multiple drivers, short repeat gaps after Stay, interrupted input during rejoin and the remaining pilot cases. Stable stays on hold. Real Steam account and controller tests are still open.

## P84 | Guest lighting over walls and cars

A guest terrain flush after layer 3 called the final batch renderer. That consumed film grain for the frame before objects and the top wall layer. Dark wrecks were about ten grayscale levels lower on three spectators at Yall-Mart. Use the intermediate batch mode for terrain. Apply native film grain once after the world with a temporary seed from the guest tick. Restore the original seed. This respects the game's effect setting and does not advance gameplay randomness.

Four local seats in a fresh Yall-Mart parking area agreed on all 21 road labels and four rows. The parked vertical offset was 0.22 game pixels across the host and each guest. The dry-rain-dry sequence was visible to all four. Mean brightness on three wreck rectangles differed by at most 0.89 levels over nine samples. Dark pixel variation was 2.33 host vs 2.38 guests. Recheck the original garage, other zooms and personal effect settings separately. The bench build passed 60,714 checks plus the packet suites.

The earlier high-lag trial at 450 ms RTT had 33 direct calls, ten HP reductions and no duplicate losses flagged. P3 still needs controlled target verification. Median effect delay was 279 ms with nominal one-way transit of 225 ms. All 8 states and 32 rows matched. Keep stable publication on hold. Physical controllers, genuine Cloud switching, historical startup failures and full four-seat qualification remain open.

## P84 | Four-player inventory and road redraws

The owner reopened isolated four-player qualification. Keep stable publication on hold. The earlier startup failures are unexplained. Preserve copies on the first diagnostic. The earlier stack is now in 14 draft PRs through #148. No stable distribution.

On the Gear tab the ping columns overlapped the tabs and title scenery showed pink through guest panels. Skip ping drawing in the inventory state and skip title scenery there for guests in a party. The 300 ms RTT, 30 ms jitter four-seat repeat showed clean headings and matching dark backgrounds. All four logs agreed on the reordered roster and four equipment rows. Each guest received every road update. P2 skipped drawing two and P3 skipped one. No shared sequence disagreed. The prior destination race also showed receipt before a panel covered the HUD. There is no receipt trace for the older garage capture, so its cause remains open. Bench build passed 60,714 checks and both packet suites.

## P84 | Optional local profile import

Launch Online.ps1 -ImportLegacyProfile copies only eligible durable progression from the previous online Profile directory to the active verified account, then returns before gameplay or Cloud transfer. Invoke only for the known owner of that old profile. Normal launch does not infer ownership. An existing Cloud base, account progress, pending restore, mismatched claim or changed active account blocks import. Preferences, journals and other local files are excluded. The source stays in place. A prior account claim cannot be reused by a second account.

Synthetic directories passed the account, corruption, replay and conflict checks. A separate import test covered five files, unchanged originals, preserved preferences, wrong active account, second import and another account. Still test the real Steam identity probe and real Cloud conflict flow manually on an approved backup. No real installation or save used.

## P84 | Interrupted installation

Setup and launch still refuse an installation with update.pending. Update Online.ps1 now accepts -Recover as a separate operation. It does not contact GitHub, start the game or touch unlisted profile data. Under the cache lock it verifies the entire known list of previous and proposed file digests before restoring any file. Replaced files are restored atomically. A file added by the interrupted install is removed only if its digest still matches. A failed setup leaves the record for a retry. Old ID-only markers cannot establish the previous file inventory and require a verified reinstall.

The isolated updater fixture passed. A child process exited inside setup after file replacement. Recovery rejected an exclusive lock, an invalid marker, an altered backup and an unexpected destination. After a simulated setup failure the retry restored the old set, removed the single new file and left an unlisted save intact. This was a process interruption on synthetic files, not a power cut or a real Steam installation test.

## P84 | Rain contrast

Two dry-rain-dry controls using the game's weather setting showed a guest rain contrast near twice the host's. The 99.5th percentile positive change over the same upper building rectangle was 84 vs 165 and 81 vs 167. Halve the opacity of the local mission particle pass. A new control measured 91 vs 87 and all 17 paired road labels matched. This comparison includes world motion. It does not claim identical drops or road rain timing. Road bench 60,714 checks and both packet sets passed.

The red can was present on both screens in the archived garage sequence and moved in world space. The native loot magnet attracts loose supplies toward survivors. No evidence of a guest-only duplicate. The earlier host seq 33 appeared at the panel switch. A host backdrop-only publication and a guest visible label draw are different events. The original capture has no receipt trace. Compare receipts on the new build.

## P84 | Corner lighting for guest props

The native prop plotter shades four different corners using the sprite dimensions, facing, rotation, world anchor and the local light grid. The replica used one ambient sample at the centre. Guest cars, their wheels and ordinary props now use four samples with interpolated static and dynamic light from the received room. No new network data. This does not change wall art, the viewing player's own camera or effects with special colour rules.

60,714 checks and both hostile packet sets passed. The three dry, wet and dry Rest Stop samples match the placement of the car and building. The four-seat missing passenger test at 300 ms RTT with 5 percent loss and 30 ms jitter kept the ballot, P2's vote, and all other votes across the P2 reconnect. Host held for 5766 ms including the five-second countdown. P2 matched 38 actors after the vote. All 20 road labels, two stop snapshots and eight slots agreed. Only the intended disconnect was logged. The sewer test reached the ladder too late to measure the spectator in its next room. Recheck that separately. The rain streaks remained too bright on the guest.

## P84 | Shared car view and four-client pilot

The owner cleared isolated four-client tests. Stable publication remains on hold. The first 180 s A1 trial at 0206b4f admitted all four (fourth boot +39516 ms). All ten stop states and 40 inventory rows matched on all four copies. All 55 paired supply labels agreed. One host publication was not drawn by any guest. No critical markers. This is one trial only and does not resolve the historical startup faults.

Use the existing validated arrival camera throughout the shared ride when P1 and the guest occupy the same car. The fast wheel stream remains drive-in only. At the Rest Stop the gap between median car offsets fell from 62.71 px to 0.07 px for P2 and P3. P2 held drive with P1 outside. Driveout was blocked until P1 returned, then committed once. All 51 labels matched. A P2 disconnect during OH NO kept the same Stay vote through the five-second countdown. The test now sets native weather on a fake host instead of inventing guest rain, records validated HUD receipts separately from draws and selects Drive even with the extra arrival option. The road bench passed 60,696 checks plus both hostile packet sets. No wire changes.

## P84 | Passenger count colours

Use the existing guest occupancy counts for a white, spaced count and red INSIDE CAR text, changing the words to lime at full occupancy. Suppress an empty count. Keep USE TO GET IN separate. No wire change. The final road bench passed 60,692 checks, 100,000 malformed packets and 20,000 structured cases.

Two muted local Rest Stop pairs at 25 ms each way confirmed the red and lime states. During the longer interval P2 died outside and spectated. P1 showed 1 / 1. During the shorter interval the host logged a single P2 exit and re-entry 656 ms apart. Both screens showed 2 / 2, 1 / 2 and 2 / 2 again. P2 selected LET'S BOOGIE first and had FLOOR IT after reboarding. Five isolated taps reached the host without a committed departure. See the private P84 regroup report.

Next exercise sustained guest drive input with P1 outside and aboard, a Stay vote and a reconnect during the warning. Review the unpaired road label and spectator vehicle lighting. Repeat production and package checks on the final source. No release.

## P84 | Initial guest car action

While the survivor stays in the arrival car, preserve the initial LET'S BOOGIE option in the guest menu after the drive-in animation ends. Only the guest interaction hint changes. Actual motion, camera, boarding, departure gates and Protocol 84 are unchanged. A later boarding starts with the ordinary driving options.

The road bench passed 60,512 checks, 100,000 malformed packets and 20,000 structured hostile payloads. A two-seat passive Rest Stop arrival now showed LET'S BOOGIE for both players at three samples. In an active test P2 chose that first option. P1 observed one P2 exit, then one re-entry 500 ms later. Both views went from 2/2 to 1/2 and back. Only P2's menu changed to FLOOR IT. Two later automated taps reached the host as car-go. They did not commit a departure. Guest occupancy text was white in both states. Check native label colours next. No real Steam or four-seat test.

## P84 | Stay, roll-off and garage vehicle controls

The isolated road bench has stay, split and spare settings for DRTC_TEST_EXIT_CHOICES. Use matching settings on two fake Steam seats with the garage route. After a Stay result the host supplies P2 movement through normal movement and collision checks, so this does not measure client input latency. DRTC_TEST_ROUTE_VITALITY=1 protects the living pair during the first mission only. Do not schedule mission-local words after the road transition. The preserved split-a diagnostic identified the expired test word qa-topup. This does not explain the older startup incidents.

Two clients saw Stay win 18 to 5 and reunited through five crossings. Both boarded at the next stop with original items. In a separate garage run both saw the spare car ballot and missing guest warning. Just GO left P2 spectating with no P2 gear in the party or trunk. The final host road label lacked a guest sample, though all 20 paired labels and the next stop matched. The successful approach selected the actual native car. The added reach fallback did not fire. See the private P84 qualification report. The guest defaulted to FLOOR IT on a passive Rest Stop arrival while P1 saw LET'S BOOGIE. Investigate before release.

## P84 | Mission summary and split exits

The campaign bench could submit the one-choice summary before the button test ran. With fake Steam and DRTC_TEST_SUMMARY_OK the dedicated driver now owns that ballot. Set the value to observe for a 3,000 ms wait after the choice becomes drawable. Production timing and protocol are unchanged. For the garage walk-out, replace the direct guest vote with DRTC_TEST_VOTE_CLICKS=1250:1 on the guest. Both exit and Just GO are index 1 here. The sewer ladder uses index 0 for the first question.

Two-seat controls used 25 ms each way and kept the living guest in room 1 healthy for the approach. The ladder and two garage walk-outs showed the correct missing name. The next stops retained P1 equipment and P2 spectated. All 48 sampled road labels matched across three runs. The garage button control recorded the guest picks in host tallies after 47 and 62 ms. The two Rest Stop arrivals logged one boarding each. House on the Road began on foot. No four-seat or release credit. See the private P84 exit report.

Next test Stay, regroup and depart together, then a split vote and the garage spare car. The earlier pre-ladder health loss remains a separate investigation.

## Local P84 qualification | stable publication on hold

This stack follows the P78 trunk work. It is local only. See the local Shared-drag comparison sheets and review drafts. A guest sees P1's pre-mission Equip selection but cannot edit the trunk. In mission Gear each participant may request a hold. The host resolves conflicting grabs and checks the revision again at drop. The last observed P83 simultaneous drop with 150 ms one-way lag, 30 ms jitter and two distinct items had one refusal, two matching final views and conserved stacks. The P84 three-seat run also shows the native fallback on all three screens.

The shipped title test called a word whose binding disappeared from the merged baseline. Restored a read-only observer for the existing local test script. Both production smoke and title checks passed on fresh fake Steam copies. This identifies the cause of that specific test error only. The historical built-in word failures, fourth join panel and scripted end-of-stop incident remain unresolved. Preserve the original diagnostics on any recurrence. The local four-player checklist is now 192 rows including 17 new shared UI cases. Nine network scenarios still require three fresh repeats each.

### Open work and evidence needed

- **Departure and missing players.** Track P2 health, location, removal reason and seat through departure and the first road frame. Prior agreement at summary does not distinguish death from loss of control. Repeat all car, edge, indoor, ladder, both garage and Zombo Town paths with missing, dead, late and multiple absent players. Include Stay, Just GO, ties, simultaneous exits and switching vehicles.
- **Combat and presentation.** Attribute damage and ammo once per hit under loss. Confirm attack history on new guest draws, unmarked frames, recovery, short effects older than 200 ms, order, direction cues, hit pause, camera shake, rain, doors and spectator lighting. The simulator does not provide realistic queue growth. Test peers under asymmetric congestion.
- **Inventory and control.** Complete timed release, range, death, ballot, disconnect and transition cases on live menus. Verify physical pointer and controller drags, conflicting independent moves, trunk checkpoint and trash, same pickups, last resources, thrown furniture and default actions. Prove selection, camera, prediction, vote, equipment, leader and spectator continuity across reordered passenger rows, recruits, pets and death. Check all ID-bearing screens and track text-only views separately.
- **Recovery and campaign.** Test each transition with reconnect, skip, timeout, new join, host drop and five-second resume. Include NPC trades during interruption, full-run rewards and replay, a natural Canada ending, both defeat options, save, resume, changing account and slot reuse. Local recovery tests have no real Cloud coverage.
- **Platform.** No release credit for short, muted same-PC tests. Repeat extended memory and frame pacing runs, audio, controllers, focus and resolutions on matching private candidates. Verify the real Steam route manually. Test profile migration, installation, update, interrupted rollback, uninstall and provenance from a clean staging area. Do not migrate a shared journal automatically. Review generated package hashes before distribution.

## Title smoke and spectator follow-up

A controlled single-process title test failed on the absent test word dr-qa-title. The earlier merged baseline removed its registration. A read-only local smoke observer now verifies the title controls. Fresh production smoke and title scripts passed. This specific QA error does not explain the historical VM lookup failures.

The P84 natural sewer route reached the ladder, summary and following stop. P2 went from five health to one and the roster entry cleared 219 ms before selection. The guest switched to spectator, so no living-missing credit. At the next stop the left vehicle area was about five grayscale levels darker for the spectator while a nearby floor patch differed by under one. Inspect the watched actor and vehicle lighting separately. The test forced road rain. Do not credit natural weather.

## Protocol 84 | Native Gear fallback

A three-seat P83 run showed two empty slots marked Kung Fu on the host and NONE on both guests. Projection omitted the native default action. It now carries a separately validated ID that cannot enter the movable item grid. A forced P84 repeat showed the correct labels on all three seats. The guests saw the same committed order after 171 and 187 ms with 150 ms one-way delay and 30 ms jitter. The holder and both observers retained their own equipment.

## Per-guest traffic pressure

Connection setup checks both three-lane and two-lane results. A failed fallback closes cleanly. Per-peer queue pressure temporarily defers optional room previews, leaving control and combat records in their existing lanes. Test under asymmetric real queues before claiming a latency benefit. The P83 muted three-seat run with 150 ms each way and 30 ms jitter retained all distinct items. Both guests saw the reordered team 188 ms after the host. A native fallback label was absent from projected Gear.

## Zombie attack history

In 159 archived labels outside the original analysis, 8,662 of 8,665 occurrences of the 4,3,2,?,0 pattern ended with a hidden 1. Three were 0. Only infer that visual tick with recent same-generation history and an ordinary two-tick gap. Exact observations and the committed scene win. This improves a narrow ambiguous case. It is not an overall animation agreement score. Validate in new live captures.

## NPC actions through recovery

The command barrier now includes NPC choices. The host ends safe dialogue sessions as recovery starts, and verifies seat, live actor, NPC type, room and range before running the native choice. Native handlers still own resource checks. Exercise an interrupted trade and the last shared supply with a third seat before crediting gameplay.

## Protocol 83 | Guest progression

Award, Collect and StatGain carry the host run and monotonically increasing grant number. A guest keeps the ledger through a held reconnect, suppresses replay, bounds gains and validates characters. Set ReceiveRewards=0 under [Progress] in config/multiplayer.ini to decline persistent host grants and shop imports. An active session does not independently prove the player earned a reward. Verify natural rewards, reconnect and full application restart before release. Rolling back a saved game does not restore this in-memory ledger.

## Update transaction

Only stable numeric tags and the production repository asset are accepted. The updater verifies digest, exact file set and size, version and helper and overlay hashes. It shares the launcher lock, preserves a backup, rolls back copy and setup errors and refuses busy or interrupted installs. Setup no longer terminates another launcher to steal its lock. Synthetic tests passed clean and polluted ZIPs, collision, read-only, mid-copy rollback, setup rollback and success. A power loss leaves a pending marker and a backup for manual recovery. Direct-install rollback, independently signed provenance, interrupted writes and offline installation still need qualification.

## Production controls

The shipping DLL and probe now use an environment allowlist. The build rejects test, fake-network, automation and update override markers. The dedicated test build retains them. The real Steam probe no longer offers simulated traffic. Both production targets passed marker checks. Verify pinned local launcher smoke scripts separately. No real Steam or local installation tests.

## Account recovery and historical startup evidence

Profile and Cloud staging roots now use the same per-account digest. The local Steam identity check can work offline with an initialized client. A missing identity stops ordinary launch. No legacy profile, pending restore or local character library is silently assigned to a new account. Plan an owner-confirmed migration before release. Disposable PowerShell checks passed account isolation, interrupted restore, copied and damaged journals, rollback copy, preferences and disabled sync. Genuine Cloud, offline account detection and direct-install paths remain unverified.

No crash-cause patch. The preserved logs show nested local compilation at two failures and ordinary lookups at two others. Matching on-disk scripts after failure do not explain the in-memory state. No evidence attributes this to concurrent edits. Keep failure capture enabled. The fourth-join panel and scripted departure fault remain independent investigations.

## Release package boundary

tools/package.py rejects unknown paths, links, duplicate manifest keys, private markers, missing inputs and hash mismatches. It stages only 25 mod files plus two licenses and verifies the final ZIP before replacement. Seven tests cover synthetic contamination and clean packaging. The tracked tree matched the expected set. Always package after the production build, before restoring the four generated files. This is a preventative change for future archives.

## Protocol 82 | Invite privacy

A 130-bit random code expires ten minutes after creation. The guest sends a challenge proof bound to the lobby, content, both identities and connection nonce. No secret is logged or put in member data. The individual Steam friend list replaces an overlay that did not identify the invitee. Access still depends on authenticated Steam membership. Fresh code joined and stale code was refused after refresh on separate muted two-copy trials. The first stale trial missed its file clipboard and was discarded. Repeat on real Steam and recheck explicit single-use grants and reconnect after final tightening.

## Protocol 81 | Player colours

Native portrait cards and projected ballot icons resolve a single crew id before drawing the ring-colour pip. Unknown owners and AI are left blank. The three-seat muted roster-colors run reordered 1/2/3 to 2/1/3. All three replicas kept their owners and distinct loadouts at deployment. Comparison sheets cover the roster, an event, Equip, Loot, Status and Gear. The guest Equip grid has no native portrait row. Text-only menus cannot infer an owner from names. Passenger, recruit, missing-person, end summary, spectator, AI and controller coverage remains open. No four-player qualification.

## Protocol 80 | Road order on a separate local branch

The vehicle feature wraps the stock driving and road-pause portrait handlers. Its local drag path has no network reservation. The old online ROAD ROSTER page was a text projection refreshed on crew changes. The host published CrewEntry by team position, with ownership resolved by character ID.

Protocol 80 adds a revisioned road order and shared card holds. Tab opens the full order, including passengers. The host only calls the installed seat swap word after checking both IDs, held target, scene, membership, duplicates, ownership and the proposed permutation. No human-owned survivor may end up at index four or later. The mod does not issue a separate leader command. The native vehicle rule remains responsible for leader changes involving a passenger.

Two-seat guest-driven swaps at zero delay and at 150 ms each way with jitter preserved the character/owner mapping and equipment through field deployment. The same-card race produced a visible refusal. The first paused roster kept its old lower portrait row despite the correct transmitted order. Rebuilding the native popup after commit corrected that display. See the local Shared-drag QA evidence. Physical pointer input over the vehicle feature, controller navigation, full passenger layouts, concurrent moves, immediate scene changes, reconnect, leadership, prediction, doors, death and spectator handoff still need independent checks. No four-seat or release credit.

## Protocol 79 | Shared equipment selection

Start from the P78 trunk checkpoint work. On Equip the host is still the only writer. Guests on the stop screen get a read-only 14-cell view. They can see the moving item and the original slot remains occupied until the native drop. There is no guest trunk operation and Trash is outside the projection. In mission Gear either player can pick up an accessible item, but a swap must involve their own survivor. A selection is predicted locally. The host accepts one holder per slot and checks both ends at commit. A losing claim clears the native selection and plays the rejection cue. Ten seconds of silence expires a remote hold.

Two muted copies in p79-race-sync-a and p79-race-sync-lag-a selected separate items and dropped onto P1's same empty slot on the same local clock millisecond. Both sent revision 1. The host saw P1 at 1 and P2 at 3. P2 kept its item and saw the refusal. Both reported the same slots and quantities in the first changed view. Test profiles were zero delay or 150 ms each way with 30 ms jitter and no loss. The earlier staggered race was not simultaneous. The guest trunk view and refusal images are private QA sheets. Production and bench builds passed 60,258 checks plus 100,000 malformed and 20,000 structured packets.

Still required before qualification: verify physical mouse and controller cursor paths, differing resolutions, each forced release condition, a guest winning, the four-player scenarios on the final protocol and real audio. Do not claim two writers in the trunk or real Steam coverage.

## Protocol 78 baseline | Who can move equipment?

On the road P1 alone operates native Equip. P2 still sees the location while P1 picks equipment. P2 cannot send a trunk move. Two players cannot race for one trunk item or destination on this build. There is no losing request or refusal to measure. The host saves a position hint, never a second copy of the inventory.

In the two-seat muted baseline p78-base-a the four occupied cells were 1 (94 x1), 2 (95 x2), 3 (43 x1) and 4 (103 x2). P1 moved the first two to 14 and 9 through the real buttons. Both totals and the untouched cells matched. See the private QA folder Shared-drag/A-trunk-proof.json. No four-seat or simultaneous trunk credit.

Mission Gear is different. Either player can ask to exchange a slot involving their survivor. The host processes requests in order, resamples gear, checks deployment, room, distance (32 units), revision, slots and locks, then invokes the native swap. NPC destinations also carry an explicit character ID. Human destinations use the seat and revision. After a successful swap, the second request against the old revision gets Changed. The host publishes changed views on a 100 ms schedule. This baseline does not show other players' drags. A status field alone does not prove the loser saw feedback.

## Protocol 78 | Shared Equip trunk

The host adds a versioned comment to the existing shared checkpoint after the P1 seat record. On Continue, op 53 runs after the native loader. Restore the 14 usable trunk cells only if the loaded item and quantity records are exactly the same multiset as the hint. Preserve empty positions and whole stacks. Never touch cell 15 (Trash), character loadouts, solo saves or the network format. This follows the game's checkpoint schedule. It does not force an extra save when the player closes Equip.

Review 40 used separate two-copy muted games for save and resume. The native Equip buttons moved a stack of two from position 2 to 9 and an item from 1 to 14. After Continue the next Equip screen and checkpoint had the same layout. Bench-only controls explicitly requested a native checkpoint for this comparison. These narrow cases did not exercise mission exit. Production passed 56,487 native checks and the malformed and structured packet suites.

Do not release yet. Review the local QA safety report and four-player checklist first.

## Protocol 78 | Generated exits, reconnect and vehicle lighting

Review 38 on the local rear-lamp branch includes b8c74da. No distribution. Preserve every profile, VM diagnostic, launch manifest and log before retrying any new fault. No evidence identifies another writer.

The local QA report P78-generated-routes.md covers 14 muted fake Steam games across 31 fresh profiles. No script or native fault was flagged. Pre/post digests matched for all 599 indexed files per profile. This does not exclude transient writes. The owner skipped the real two-PC session. Real Steam and sound remain unverified.

- Three 180-second D5 retained LEAVING votes at 300 ms simulated RTT, 5% loss, 30 ms jitter per way. The same survivor returned. All 525 post-recovery presses reached host evaluation exactly once. Run C cut off before the final guest acknowledgement. Add a quiet tail and distinguish retained voting from scene-first recovery in the grader.
- Generated garage and sewer exits reached by normal movement using bench steering and protected health. Review 37 visited eight garage rooms and backtracked. Review 35 used the ladder in the fifth room. Both named missing P2 and matched eight shared road labels. The garage spare car is separate.
- Three-seat reviews 33 and 36 kept item 94 and removed 95 and 43 after one departure. Review 38 matched all 16 roster rows and seven road updates per guest. Between the two-person warning and summary the roster changed from 7 to 5, P2 was spectating and only P3 was listed as left behind. Trace P2's health and removal reason during the drive-off before classifying it.
- Garage 34 displayed 2 instead of 1 at tick 1036. Garage 37 displayed 5 instead of 0 at tick 725. Both had endpoints 2 then 0. Two ticks before the left endpoint the transmitted phase was 4 versus 14. Evaluate that earlier sample on held-out traces with matching generation and tick spacing. Do not tune wall-clock delay on this evidence.
- The host now sends a validated warm vehicle emitter and a second verified red lamp when present through the existing cosmetic budget. The final three-seat trial delivered 79 of 79 lighting messages per guest. An offline replay of the old spectator capture fitted both lamps on 321 of 333 probes. Still verify a live low-light spectator, camera movement and congested recovery. Synthetic road rain overrides the transmitted weather in these fixtures.

Production build and nine digests verified locally. The separate bench walker and logged attack brackets are test-only. Earlier notes below remain historical.

## Protocol 78 | controlled physical exits

Two-seat sewer and garage checks used the native ladder and walk-out zone placed in the entry room. P2 walked through a real door. P1 used the native target after the split. Both clients showed the warning naming P2, then reached the same next mission with P2 spectating. The sewer run kept P1 item 28 and did not transfer P2 item 10. Neither participant started with equipment in the final garage run. The queued startcheck grant of eight food and two flashlights accounts for the repeated trunk delta. The game confirmed flashlight ID 103.

Keep natural traversal, a garage run with a unique P2 item, full D5 ballot repetitions, P3 inventory and the remaining attack phase discrepancies open. Capture bracket ticks before tuning a countdown. Check the spectator car lighting on arrival. The subsequent bench-only walker changes do not replace the review-23 production package.

## Protocol 78 | guarded qualification and reconnect lighting

No write history identifies another agent. The isolated launcher records per-seat inputs before boot and preserves a failed sandbox. The five review-21 through review-23 controls had 599 identical files per seat including 589 scripts and no changes at final comparison. This cannot exclude temporary edits.

At 300 ms simulated RTT, 5% loss and 30 ms jitter each way, review-22 passed its control checks but lost the guest night tint during reconnect. Review-23 retains only validated lighting for the same mission, room, dimensions and seat until replacement, invalidation or 10 s. Both captures stayed dark. Host tick 1681 held for five seconds, 13 of 13 presses evaluated once. Camp control only. Keep D5 and older ballot evidence separate.

Review-22 walked P1 to the indoor exit after P2 crossed to room 3. Both confirmed GO, the guest spectated and their item did not transfer to P1 or the trunk. Three-seat Rest Stop GO passed the 2-1 choice and spectator checks. No complete matrix credit. Local production review ZIP under build/menu-release-23 only. Scheduled runs stay on their original build.

## Protocol 78 | title EXIT size adjustment

Final sign scale 1.4, down 20% from 1.75. Kept the raised placement and right margin. The board hit area scales with the sprite. Both isolated copies loaded the new test DLL. All 42 captured frames retained the full EXIT lettering. Production output is staged in build/menu-release-20. Earlier size notes below describe the prior version.

## Protocol 78 | larger title EXIT and reconnect vote evidence

The title sign uses 1.75 scale instead of 1.25. The eight-unit right gutter stays fixed. The sign sits ten road units higher so the tallest bushes leave its lettering visible. The fallback draw path and normal layer share the scale, center offset and hover settings. The stationary click target covers the board. No wire changes.

The first title check used the prior production DLL. Supply -Dll explicitly when testing an alternate build. Two fresh muted copies with the new DLL showed the complete lettering in 43 frames at 1024 by 576. Geometry checks cover five window sizes. A physical click and controller navigation remain untested. Both builds passed 56,277 native checks, 100,000 malformed and 20,000 structured inputs. Production was staged separately and generated tracked files were restored.

D5 with host-only DRTC_TEST_VOTE_EDGE confirmed the host declined one input during LEAVING. The guest sent it about 120 ms after the host opened the ballot and 192 ms before the guest logged the prompt. No prediction opened for that press. On reconnect the guest kept the ballot through the countdown. The host saw both changes and the first scene match followed prompt dismissal by 15 ms. The older recovery criterion still requires a match before countdown. Do not treat this as a full recovery pass. Keep input IDs separate across reconnect. Earlier traces without a host disposition remain inconclusive.

Next check physical exit triggers and trunk accounting. No release or real Steam run.

## Protocol 78 follow-up | split exits and the next stop

Local work on moki/p78-exit-coverage follows the two qualification pushes. The player build and protocol are unchanged. Keep distribution on hold.

Three muted two-seat games at 50 ms simulated RTT without loss or jitter covered an indoor exit, the sewer ladder and walking out of the garage. Both seats chose departure then Just GO! with P2 in a second room. The guest warning named P2 on screen. Both summaries listed P2. All shared post-summary road labels matched (8 indoor, 6 sewer, 7 garage). On the next mission only P1 deployed, P2 spectated, seven supply counters agreed and P2's three former equipment slots were empty on both copies. The initial baseline reached a location panel without deploying. Keep it separate.

These are partial S001c/d/e controls. DRTC_TEST_INDOOR_SPLIT takes 1, sewer or garage. In the fake Steam road bench, open the matching map and doors and let the guest walker cross. The host calls the native choice after 120 ms apart. DRTC_TEST_EXIT_CHOICES selects the relevant timed answers, DRTC_TEST_NEXT_STOP rearms the road driver and DRTC_TEST_STOP_TRACE records inventory and view changes. Keep the summary and guest vote drivers enabled. The standard trip check now recognizes The Way Out as well as LEAVING and requires a later MISSION SUMMARY on each seat. No physical host approach or trunk accounting was tested.

Keep the sewer and garage position-based attack flags for review. All 16 and 29 lost matches respectively agreed with the sampled host tick. No gameplay adjustment follows from these traces.

The isolated launcher stops on any native ERROR or RISKY CODE. The collector classifies up to 32 frames of the first failure without exporting raw stack text. An archived workbench failure on line 270 was in a file load. A deliberately broken control showed a nested local read. The older missing-word failures remain unexplained. Preserve failed profiles.

Next verify physical approaches, account for the departed inventory across the trunk and roster, and isolate the first rejected input near the reconnect vote lock. The owner waived the two-PC session. Steam relay and real audio remain untested.

## Protocol 78 review | reconnect during a vote and split-room departure

The guest keeps the native timed ballot during a reconnect only when the restored run, ballot, participation, icon, question and choices still match. All incoming parts are still validated. Fresh marks and the host deadline decide the result. A new or changed ballot takes the normal display path. The pause notice has space above the question.

In two muted local games at 300 ms simulated RTT with 5% loss and 30 ms jitter each way, a returning guest with and without an existing vote clicked both choices after the five-second countdown. Host marks followed the four clicks by 172 to 203 ms. The first scene match followed vote dismissal by 16 and 47 ms. These are focused ballot checks. The standard recovery proof requires a world match before the countdown and stays unverified for this situation. One early action was rejected near ballot opening. Check that boundary separately.

The opt-in DRTC_TEST_INDOOR_SPLIT bench waits for two distinct living actors in rooms 1 and 2 or deeper for at least 120 ms, then opens the normal indoor exit choice. It runs only in the instrumented host with fake Steam. The game computes absentees. The missing guest was named on both screens and listed in the summary. This exercises the choice handler without a physical host approach to the exit.

The follow-up above covers spectator ownership, equipped slots and raw supplies on the next mission. No public release or real Steam testing in this review.

## Split-room garage spare | local P78 review

A guest on a different floor could have no native interaction cursor even beside the spare car. Keep existing selections and resident lookup first. On an unmounted guest Use with no carried object, check only nearby same-room scripted vehicles with the native activity and reach test. Never take the current mission vehicle through this path. No wire change.

The diagnostic placed the stock spare on a second floor and kept the host alive. Verify normal spawned placement and the absent-guest path separately.

## Protocol 78 paced entry and converging diagonals

A delayed C3 start had 30 commands outstanding on native input tick 12. Removing the replay limit at once displaced the target by 17 px. Keep pacing long queues for up to 36 input ticks, with the original 12-tick limit on short queues. This changes how quickly the guest catches up after a confirmed input lock. All commands still go to the host.

On a diagonal approach, allow a delayed host anchor outside the tile when the local survivor is aligned and both samples support the same approach within 24 lateral pixels. Preserve the shorter preview range, ordinary host traversal and current protocol. Ignore a zero-frame replica in the bench room marker during ballot recovery.

Use local qualification data per build. Recheck different room layouts and crowd contact. Investigate a new loader error if it recurs. Do not distribute these review builds.

## Protocol 78 guest door previews, local review only

C3 observed one switch with no P2 at the last death and two other wrong destinations on long diagonal approaches. Retire previews when the authoritative living mask reaches zero. Keep the existing spectator transition with a living teammate. Defer extended diagonal camera switches over 250 ms RTT until within ten pixels and aligned with the door. Input intent and host authority remain unchanged. This can make some high-latency approaches wait for the host. The test build traces candidate geometry.

Keep C3 under review. A real death during an active lease, wrong-door choices in crowds, and garage spare seating remain separate checks. No change to the protocol or released build.

## Protocol 78 held presses, local review only

B3 reproduced an early rejection while the guest held an attack with two cooldown ticks left. The native action began two ticks later. Wait only for a continuous press on the same survivor and item, with six or fewer ticks remaining. Do not generate input. Reject an expired or superseded press. Wire format unchanged.

The muted two-seat 50 ms control linked 19 positive HP reductions to unique starts with no duplicate loss. The longer separate game captured six delayed starts including a two-tick wait with damage. Keep replacement during an active press and the initial pre-control edge separate. Only the test build emits native action links and supports a stable setup loadout. Do not credit these controls as full qualification.

## P78 readiness and recovery grading

- Report every stock window and identify transition predictions separately. The original check ignored natural exhaustion after a refill. The three B4 traces had 87 empty presses and no local shot predictions.
- Record restoration of progress and fresh control independently of complete press evaluation. Keep the overall gate strict. A recovery camera step over threshold remains visible even with a missing input. Replaying the mixed D5 trace now reports both issues, whereas the camp control passes.
- Local only. Review-5 bench and production both passed 56,075 native checks, 100,000 malformed and 20,000 structured payloads. 70 Python tests passed. Native VM errors are redacted and flagged even when the process exits normally. Real Steam, audio, and four-way qualification remain open.

## P78 zombie timing under sparse updates

- C4 recorded 80 active samples beyond one tick, 69 around the start of an attack, plus 93 trailing active poses on idle ticks. Reapply only bounded zombie pose rules from 6bae370, d184196, d243f13, b557343 and cdae042 with their tests and markers. Do not change motion buffering, transport or player input.
- Validate against the committed tick and neighboring poses. Preserve ambiguity when no samples support a phase. The 85 second indoor diagnostic had 6,757 exact of 6,758 active poses. The remaining one was within one tick. Different scenes are independent evidence.

## P78 final death camera, local candidate

- A2 guest camera missed 61 frames before the fade. Keep the last associated dead survivor visible for at most 64 simulation ticks after the team dies. Never refresh the deadline from a dead body. Reject a changed epoch, identity, generation, room outside the map range, or a living party.
- Restores the bounded bridge from 15f9b3c with extra boundary checks. No packet changes. Run the two-copy A2 terminal check separately from steady motion.

## Host quit presentation

The generic title popup was not discernible in the captured return transition. Show HOST ENDED SESSION in the existing title card and retain the local save details. The P2 screenshot at t32 showed the notice and t42 showed the normal header again. A2 on the preceding bench had zero exit votes, 10084 matched attack draws all exact and two uncovered active draws. Two short effect events need review. Preserve timing and coverage findings separately.

## Pilot A2 validity

The first 120-second trace included six full LEAVING votes totaling 90.093 seconds. Its timing cannot qualify movement. In fake Steam bench mode start the A2 walk away from the entrance and anchor the loop to mission entry. Flag any LEAVING interruption on that case. Do not count an incomplete trace or adjust production interpolation to hide a driver error.

## Host departure during LEAVING

On explicit host closure during an active run the guest went straight to the title with only a generic log entry. Reuse the deferred title notice after leaving the session. Keep lost connections on the existing recovery path.

## Protocol 78 map edge with a passenger

At the edge the original handler clears the vehicle and schedules its loss as soon as the second question opens. Defer both operations to confirmed co-op departure. Preserve the stock solo path. Two muted copies chose Leave and then Stay with P2 seated. The saved vehicle was present before, during and after the second vote. No new boarding, exit or road transition. The test stages the position and invokes the edge prompt, so walking to the trigger needs separate coverage.

## Protocol 78 review 6 of 6, trader panel

Keep title scenery behind the title screen when a guest opens a trader panel. Check concurrent conversations and guest-only trade views in disposable play.

## Protocol 78 review 5 of 6, furniture

Refresh nearby moving obstacles in the guest collision view. Track the carrier and flight on the host timeline and distinguish a throw from an attack cue. Verify with a real in-game pickup, release and impact in separate rooms.

## Protocol 78 review 4 of 6, reconnect view

Hold a complete guest scene through recovery. Clear pre-resume movement when fresh control returns. Check the five-second countdown and the original seat, survivor and progress before crediting recovery.

## Protocol 78 review 3 of 6, vote input

Discard pending presses when a mission vote opens. Wait for the host to resume input before showing speculative local actions. Supporting prediction checks cover blocked input, native collision during transitions and movement around corners. Confirm the first actual input after a long pause.

## Protocol 78 review 2 of 6, script loader

The first nip and drop errors in preserved diagnostics arose inside nested evaluation by the local read and write compiler. Emit the same instructions directly. Other failures occurred outside that stack. Stop transport on incomplete registration or reload. Keep startup and fourth-seat admission under separate review.

## Protocol 78 review 1 of 6, pilot measurement

Use a new isolated sandbox per run. Verify the ready marker on every seat, record the case and seed, and retain the first failure. The separate send-clock fake transport is opt-in. Only use test clipboard files and muted disposable profiles. A successful launch alone gives no mission credit.

## 2.7.1 car hotfix candidate, Protocol 78

Update every seat together. A guest driver must wait for a living P1 to board the same vehicle. The group gets the missing survivor vote before driveout. Stay requires a break in drive commands to prevent an immediate second warning. A spectating host has no boarding requirement. The existing car menu and vote messages carry the change. Reject older sessions to prevent updated guests joining unsafe hosts.

The instrumented two-seat wait and two- and three-seat Just GO trials reached their intended outcomes on disposable copies. Validate a fresh drive after regrouping, four-seat admission and the updater separately. Startup script lookup failures remain under investigation. Real Steam and audio were skipped.

## 2.7.0 release preparation - Protocol 77

All players must update together. Production and instrumented builds passed 55,096 checks each. The first four-seat endurance session passed. Verify the rest of the run separately. Real two-PC Steam and audio testing remain open. Severe jitter can still produce noticeable corrections. Keep the 2.6.0 update test on disposable copies.

## Local integration - Protocol 77

### December 13 local candidate

- Keep the earlier P76 endurance outputs and failed profiles intact. The third run completed 17 sessions (3,420 credited seconds) before a host interpreter lookup for drop failed in charmisc.df. This preceded online initialization. Matching copies and a successful repeat with the old module do not establish why it happens. The disposable launcher now locks each sandbox, hashes selected files and waits for each Steam-ready marker. Stop on a critical finding. Never auto-retry or count a failed launch as a mission.
- P77 sends zombie countdowns on the movement tick, attaches carried props by actor identity and seeds moving effects with bounded velocity. Observe the 704-byte limit. Actor motion has 54 slots, FX has 23 per part. Do not mix protocol versions. Local input replay uses recent contacts and swing state. Corrections received together use the previous batch as a reference. Early cues, camera damping and the interaction ring are cosmetic. The host decides damage and ownership.
- Matched replay on the P76 recording produced 99.18% exact and 99.65% within one tick. Same PC with muted fake Steam, 50 ms crowd after the movement change reached 1.11 px P95 correction. The four-seat jitter profile still reached 5.11 px with up to 4.58 px of smoothing offset at render. The position-fitted attack estimate can worsen despite correct sampled poses. Preserve both measures and check independent visual timing. Don't infer damage from pressed, predicted or accepted swings.
- Trial runs included 144 confirmed reversals without rollback, a five-second resume, 420 matched moving furniture points and stock changes for ranged cues. Short effects around room changes still need inspection. The final burst selector also covers a complete, partial, partial triple observed in the four-seat trace. Keep the two-tick rescue limit per draw. Review the new endurance output in build/endurance77 separately from the synthetic replay. Real relay, independent machines, cold starts and audible feedback are outstanding. Local only.

## Local integration - Protocol 76

### Isolated startup and timestamp checks

- Work locally on Protocol 76. Preserve the two previous failed profiles and reports in latency-audit76/soak8 and recheck/soakFixed. The second run finished 32 sessions then stopped on attempt 33 at 6,120 credited seconds. This host reported a missing nip inside the workbench load before online initialization. Script hashes matched the other copies. No repeated native fault. Do not assume this is a bad source line, cache race or network fault.
- Tests in latency-audit76/lab reached Steam readiness on five single starts and twenty starts each sharing or separating the game cache. The negative test blocked an incomplete VM before run start. Require the ends of the mandatory overlays and stop online input after a bad load. The endurance harness gives each seat its own game and config, checks launch markers and waits for initialization before timing. Preserve any new failing sandbox. The first native error category is in sessions.json. Never credit or retry a critical stop.
- In the old session 31 the host applied input 2944 on receipt. Its survivor drifted outside the tile while the walker held straight forward. The guest now defers risky delayed previews without changing native inputs, hitboxes or host validation. The test walker recenters. The rerun confirmed 84 with zero rollbacks. DOR telemetry pairs native position and applied input using the same monotonic clock as the animation trace.
- Use tools/latency_trace.py --paired and inspect both pose and actor results. The pose join uses the tick sampled for the feet with the same epoch, room, actor and generation. The fitted delay is a separate time estimate that can select an older tick. Preserve both metrics. Only continuous swings with a matching serial get the extra one-tick correction. In two four-seat runs, exact matches on 44,949 active sampled ticks changed from 11,060 to 39,573. Within one tick stayed unchanged. Position-fitted timing varied and regressed in the high-loss reversals.
- Recover a complete immediate predecessor even if the nonempty selected successor is partial. First draws use only a fresh, consecutive burst in the current room buffer or a validated destination prefix. Do not extend the two-tick bound. Original gross unseen totals include samples cut off at trace end. Check the breakdown before calling a missing sprite a defect.
- Replayed 168 conditions twice. All 128,978 received effects displayed without a duplicate, timeout or invariant violation. This does not model real Steam. Local verification still needs a full uninterrupted test run, cold real-client loads, real relay queues and audio. No release.

### Endurance interruption and local retest

- Preserve latency-audit76/soak8 and its original profiles. Session 32 failed before gameplay at 5,940 credited seconds. The host script lookup failed in weapondef.df on line 6251. The host had zero unlock definitions, the guest did not join and the timed test start ran anyway. Six access faults followed. Identical copied script hashes do not explain the initial lookup failure.
- Require the party, status and shop definitions before startup or VM rebinding. The endurance driver waits for the full ready roster before starting its clock and cancels after 35 seconds. Injecting a partial boot or blocking the join prevented the scripted start without access faults. Multiple normal reruns with the same settings loaded both players. Never auto-retry a critical finding.
- Use separate recheck profiles. The text and Markdown status files refresh between sessions. An optional --report-copy accepts a new local text file. A locked viewer must not interrupt session data. Native script errors are retained as categories. Explicit input seats avoid mistaking spectated survivors for participants. Older traces use the first seat. All nine missing analyses recovered.
- Limit the extra countdown adjustment to 150 ms after committing a view. The correction no longer depends on the previous room clock. Give a slow door up to 1.3 seconds only on advancing input acknowledgments near the doorway. A silent peer still has at most one second. A third packet in a delivery burst can now preserve a second skipped transient within two ticks, never through a received clear or across rooms.
- Matched four-player camp dialogue, furniture and the indoor walk-out through the vote and summary on reruns. Replay repeated 168 conditions with 128,978 effects shown, zero duplicate flags or door timeouts. The replay is a looped recording with synthetic delivery, not an eight-hour playtest. Check real relay, audio, intermittent startup and guest transitions independently. High-loss door timeouts, entry timing and brief missed effects remain under review. Local only.

### Repeated local playback and game sessions

- Run tools/replay_matrix.py with a host animation CSV, --zig, --seconds 600 and --out. It extracts one continuous actor, builds the standalone C++ driver, repeats all 168 conditions and checks identical outputs. The 3,487 tick recording produced 7,660,840 active samples. Within one tick went from 96.75% to 96.82%, with all gains in the varying-delay group (83.84% to 84.32%). These are 28 simulated hours per pass with a looped track, separate from wall time.
- Trigger an extra countdown correction only for consistent observations of a single swing. Present eligible unseen transients from a bounded receive burst while the clear is still pending. Do not cross an already selected clear. Brief local cues require current equipment, matching ownership and an unacknowledged eligible press. A cue never applies damage or confirms a hit.
- Four-player stress at 150 ms each way plus jitter and loss confirmed 84/85 predictions. The remaining view changed after 129 ms during survivor death. QA now records explicit spectator and epoch reasons. A separate rapid-return pilot confirmed 245 crossings with no rollback. Two final predictions were pending at shutdown. On entry, 2,560/2,798 within one tick became 2,582, but exact alignment fell from 1,528 to 1,505. Continue tracking both. In the first two tests 827/2,271 drawn effect sequences were over 200 ms old at receipt.
- tools/endurance.py uses only prepared, isolated build subdirectories with a fake DLL and a test clipboard. Set --root to the fixed Rest Stop sandbox, --tour to the normal-location sandbox and --out to a fresh sibling of the first sandbox. Use --plan combat,trader for a pilot or --seconds 28800 for a rotating session run. The STOP file ends the run after a session. Check status.md and sessions.json for incomplete scenarios, slow draws, rollback and damage flags. Only count completed seconds. Never infer real relay or audio performance from these runs.
- In the isolated attack pilot the host accepted ten ranged damage events yet the motion permission bit stayed off. The native primary lookup uses definition +0x140. The previously consulted secondary lookup (+0x141) can be zero for every shot. Use the same primary check as native ranged selection. QA logs press-state on the guest and ranged-ready on the host. Carrying an object must not produce a ranged flash. Check combat with loaded, empty and reloaded inventory before extending prediction further.
- Hidden game pilots restored a 43-actor mission with a five-second countdown on both copies. Use a direct road-context camp visit in the trader scenario. The indirect event swap sometimes selects a random mission. Compare moving J rows by mission, room, object and generation. A fitted trajectory delay is descriptive, not a network measurement. The normal walk-out reached the next mission. The car pilot with a held guest command in the camp reached the road and next vote. Slow repeated picks at the Rest Stop did not. Validate held input by host command and subsequent guest rain and panel markers. The scripted guest pick log is absent on the real button path.
- Keep this local. Real relay behavior, high-refresh display, audio, cold doors, a long uninterrupted campaign and independent verification of the death handoff remain open.

### Guest body and effect review

- The 24 unexplained updates from verify75, verify150 and wind break down into 11 camera changes, 12 newer selections and one update never selected within the 40 ms age bound. Old traces lacked individual event IDs. New QA logs pair received W rows to Y draws and compare z-body against the unchanged reference calculation on each live frame. Run python -B tools/latency_trace.py build/playtest74-mxk0j721/latency-audit76/bodyCap 2 --paired with same-clock logs.
- Sample the zombie's actual movement tick. Correct only a two-to-five tick lag by one tick on a fresh matching swing. The first trial also adjusted one-tick differences and hurt overall agreement. In the stricter four-player bodyCap stress run, 1,924 of 2,318 active entry samples were within one tick before correction, 1,981 after. Later live samples went from 20,224 to 20,284 of 22,768. Capped 30 FPS still lagged the other intervals.
- Rescue only new short-lived sprites from a skipped complete predecessor, without crossing a clear or room boundary. Remember recent identities after retirement. 78 first appearances recovered in bodyCap. 40 other short events were missed during delivery bursts outside transitions. Of 1,242 drawn sequences, 1,191 were already over 200 ms on arrival. Preserve the bounded buffer, single relay and original wire format.
- One view_changed rollback followed loss of the controlled survivor in bodyCap. Hold an already displayed preview camera for up to 50 ms across the living-mask to spectator gap, without drawing the retired player, enabling input or extending the lease. Keep the live rollback log for diagnosis. Real relay, audio and repeated natural spectator transitions still need independent verification.
- A later heavy run had two timeouts on 610 and 671 ms leases. DoorTiming uses recent crossing RTTs for noisy links above 250 ms only. It adds at most 150 ms to the initial budget, keeps the one-second cap and resets with the mission. Final budgetCap at 150 ms each way plus jitter and loss confirmed 104 of 104 predictions. No hard snaps. The exact death case has deterministic coverage only.
- In budgetCap the original and new clocks scored 1,827 and 1,937 of 2,298 within one tick in the first 150 ms. Later agreement went from 92.92% to 92.86%. All 10,401 effect draws paired. 80 recoveries were first appearances. Of 1,117 accepted transient identities, 294 were unseen during room changes and 46 others in bursts, 40 associated with clears. Do not replay through a clear. Local only.

### Guest latency follow-up, local review only

- Keep the wire format, lanes, relay and host decisions unchanged. A warm door can carry a healthy delay estimate for up to 100 ms of the next room, never old pose history. Preview attacks follow a matching action serial within one tick of the source. New transient effects have a bounded motion-clock check. Local directional windup ends on acknowledgment. Door prompts and effects require matching destination data.
- Reproduced a 63 ms flip when an old-room ack arrived 587 ms into a 687 ms crossing and confirmation took 651 ms. Keep the delayed lease to its original deadline while still heading toward the exit. Turning back still cancels. Final warm runs verify75, verify150 and wind confirmed 37, 46 and 120 crossings respectively with no rollback or hard snap. Tile and zombie first-draw P95 at most 1 ms. This excludes cold loads.
- First 150 ms live attack agreement within one tick rose from 59.1% to 76.0% in the 75 ms each-way sample but fell from 72.0% to 65.4% with 150 ms, jitter and loss. Later scores also varied. Different encounters, few distinct actions and alignment sensitivity prevent a general speedup claim. Compare identical action traces before releasing.
- Run python -B tools/latency_trace.py build/playtest74-mxk0j721/latency-audit76/verify150 2 for same-clock QA. Of 121 drawn sequences, 119 already exceeded 200 ms on receipt. Median receipt to draw was 15.7 ms. No wrong-layer or stale-room flags. Separate superseded and off-room updates from missing effects. Do not increase the rewind bound or add network polls on these results alone.
- Pending checks include real two-PC relay queues and audio, high refresh and cold doors, contact timing against moving targets at walls, prompt handoffs and extended campaigns. These changes are local only.

### Earlier recovery checks

All players need the same build. The local integration branch retains its original p73 name.

- Guests try the next authenticated connection on the first recovery tick instead of idling for a second. Failed attempts back off from 250 ms to 2 seconds. Keep the same owner, access, membership, pack, run, input barrier and snapshot checks. The guest stays paused across Ready.
- The new host-only ResumeInFive recovery record uses the existing five-byte reliable format and current hold generation. After a restored connection clears the barrier, the host sends the countdown and keeps simulation and ballot timers paused for five seconds. Guests wait for Continue. Another drop starts a fresh generation. Ordinary scene repairs and initial joins do not start this countdown.
- Title buttons check capacity, allocation and existing cards during reconstruction. DRTC_TEST_TITLE_RETRY deliberately interrupts setup after three cards on fake Steam. The old intermittent host error at admission remains unconfirmed. Runs 79 and 80 reproduced the separate native diagnostic fault after a forced summary with both direct and queued triggers. The harness now rejects those shortcuts before launch. Use DRTC_TEST_WALK_OUT or the normal car menu for mission exits.
- Scrolling uses a bounded transit estimate and resets on large trip jumps. Attack corrections retain the interrupted swing instead of treating a large same-serial correction as a fresh attack. A gap over 250 ms clears the old arm. Compare timing by scenario, and keep the time spent in an intentional vote or countdown separate from network stalls.

- Four muted fake-Steam clients in run 83 logged three countdown starts and two completions. A second disconnect canceled the first. Each finished host timer lasted exactly 5,000 ms including one during a vote. Run 85 measured 594 ms before the timer, then another 5,000 ms. The returning guest confirmed the same scene.
- Run 85 measured 70,721 / 73,807 host-active zombie samples within one tick and 39,880 exact. All 580,016 effect draws paired and none exceeded 175.4 ms. No duplicate loss was detected in 58 direct calls. Four-player correction peaked at 13.44 px.
- Run 86 at 150 ms delay, 60 ms jitter and 5% loss in each direction confirmed all 43 warm crossings. No rollback. Tile and zombie first draws took 0 to 1 ms. Attack timing was worse than the arrival estimate in this scenario (1,959 vs 2,112 within one tick out of 2,350). Of 2,799 effect draws, 2,790 exceeded 200 ms. Separate room churn from transport delay before retuning the clock. Measure per-sequence receive times and compare steady play against a matched route.
- Local review only. See `build/playtest74-mxk0j721/p76-recovery.md` for the test matrix, offline upgrade, known native fault, residual timing risks and next playtest. Two-PC relay, real sound, extended campaigns and the intermittent lobby error remain unverified.

## Local integration - Protocol 75

### Local follow-up on guest timing and campaign saves

- The host coalesces redundant unheld movement samples in a burst. Turn, held and repeated sequence boundaries stay in order. Guest correction can shorten to 65 ms on repeated moving errors. Recent stamped motion allows a wider reliable-scene time window and a smaller buffer under moderate jitter. Packet layout and lanes are unchanged.
- The QA monitor now reports input echo times on one guest clock, send gaps of at least 250 ms and vote mixer acceptance. Send gaps can include intentional holds. Use `-MeasureResources` with screenshots for process samples and `-ResumeSlot` with both disposable bench-slot0 files for a host reload. The opt-in fake Steam walk-out test moves the guest and selects Yes through the leaving ballot. The spectator label now has its own row.
- Run 71 recovered twice under four-player stress. All 145,395 FX draws paired, none over 200 ms. On 851 host-active samples, attack timing was within one tick 725 times with stamped playback vs 635 at estimated arrival. Exact agreement was 318. Input stopped for 1.53 to 1.62 seconds around the first disconnect. This remains visible. No hard snaps or duplicate direct damage were flagged.
- Run 72 reached a normal on-foot exit, returned through the summary and advanced to the next mission. Run 73 resumed that host checkpoint with fresh profiles and both peers saw the same event. This covers part of a campaign. Further evidence is in `build/playtest74-mxk0j721/p75-validation.md`.
- Runs 74 and 76 confirmed 176 completed Rest Stop crossings. The high-RTT guest now samples a fresh nonempty FX burst if a delivery gap left no usable delayed sample. The host submits a completed capture before presenting the window. The pump fallback uses the same sequence guard.
- In run 75, 242 of 552,387 effect draws exceeded 200 ms. In the final four-player run 77, all 583,475 draws paired and the maximum age was 177.2 ms. Attack timing was within one tick on 92,495/99,026 active samples and exact on 45,764. Reconnect still interrupted sending for up to 1,677 ms. No duplicate HP loss was detected in 50 observed calls. This is local QA evidence. Real relay and sound, longer sessions, swing boundaries, cold rooms and both older crash causes remain open.

### Protocol 75 playback and interactions

Both peers must use the same build. The branch name still ends in p73. This checkout remains local for review.

- Player and actor motion flush after native world updates. Nearby actors use host simulation timestamps and a smoothed clock. Up to 12 nearby movers can update every step. Wider updates target 30 Hz. Ordinary moving props use position only. The arrival car keeps its own track.
- Four input samples share each datagram. The host primes one tick, limits storage to five steps including arrivals in a burst, and polls once per native step. Door and attack edges bypass the wait. Only the original press counters can produce new presses. Prediction applies mild resistance into nearby zombies and reads the host's carrying flag. This is an approximation.
- Text, pain glyphs and fire smoke use bounded 200 ms repeat windows on lane 2. Each event plays at most once per connection and event type. Missing that window can still lose an effect. Reliable actor deltas suppress only recently streamed pose changes and refresh after 350 to 450 ms. Scene checks hash the reliable baseline, including poses left unchanged.
- Guest melee and projectile queries first use live geometry. After a miss, the host may try a historical overlap on the same living zombie, bounded to 20 samples, 200 ms and 32 px. Native targeting, room, geometry, wall guards and damage still apply. This cannot recover an actor outside the native candidate set. Verify moving targets and wall edges on two PCs.
- Run `python tools/session_monitor.py --watch 5 <profile-log-folder>` against disposable logs. To read archived bench pairs use `--pair <capture-folder>`. Set `DRTC_TEST_NET_LOG=1`, `DRTC_TEST_ANIM_LOG=1` and `DRTC_TEST_DOOR_LOG=1` only for test clients. Logs can grow quickly. The monitor reports cumulative counters for the files it reads. Use fresh logs. An absent counter may mean a feature was never exercised. A query is a collision test, not a whole attack or a confirmed damage event.

### Protocol 75 playback and interactions

- Both sides must update together. Frames, actor deltas, player motion, mission input, combat effects, road motion and vote marks changed. Keep the single Steam connection and its current lanes. Host simulation still decides collisions, damage, boarding, mission changes and vote outcomes.
- Host attack stamps carry the start tick and serial across scene updates. The guest clocks zombie attacks against actor motion, keeps its own swing moving through acknowledgements and accepts a later confirmed hit pause. Ranged windup is visual only. In new QA traces `z-phase` compares an arrival estimate and the displayed countdown at the same playout time. The Protocol 74 entry below describes older traces.
- Effect IDs feed bounded local emitters with host corrections and brief motion and fade between samples. Guest weather uses seeded steps and stops advancing after 12 missing host ticks. Up to four adjacent entry windows can be ready at once. Car and edge hints use host eligibility and a local anchor. Throw arcs interpolate between samples and ground contact uses reliable deltas. Dialogue pages publish by complete revision and votes refresh remaining time and participant mask.
- Fake Steam run 57 switched rendering from about 60 to 30 and back with four players, a guest reconnect, 80 ms delay, 30 ms jitter and 12% simulated loss each way. Within one tick on host-active zombie samples, 18,609/21,542 became 20,063/21,542. Exact matches were 9,688/21,542. Zero displayed rewinds, hard snaps or stale-room draws. All 218,183 matched FX draws were under 200 ms. Guest P2 had nine direct damage calls and no detected duplicate loss. Run 51 confirmed 69/69 door crossings. In run 58 both tracked props landed within 0.17 px after flight.
- In run 63 a guest recovered once during combat and once during a dangerous trader ballot. The view stayed visible after eliminating the return through title during an in-mission reconnect. Simulation held at tick 1812 across the ballot probes. The new attack clock matched within one tick on 5,456/6,576 host-active samples (83.0%, arrival estimate 73.1%). Of 140,955 timed effect draws the maximum was 193.5 ms. Another 422 P4 draws were beyond the last recorded host frame. See the local report for limits on these comparisons.
- MissionInput now carries a validated held start or drive action in one additional byte (88 bytes with its unreliable header). Engine state 3 means cranking. Reject stale choices. Apply a held choice at most once per native update per seat. A trip through the title during reconnection could obscure the restored mission. Reuse the guest renderer when rebuilding the scene and keep the vote deadline paused through recovery.
- Final build runs 65 and 67 returned to the road and the next event after scripted boarding, first with a disconnect then under lag. Run 66 restored combat and a dangerous vote after two disconnects. Attack timing was weaker in this smaller sample (74.2% within one tick vs 67.5% arrival). Across runs 57, 63 and 66 the pooled rate was 89.6% vs 82.2%. None of 483,081 timed effect draws exceeded 200 ms. Another 1,269 post-trace draws could not be timed. See `build/playtest74-mxk0j721/protocol75-report.md` and `replay75.py` in that folder.
- Keep testing attack boundaries, large correction tails, real two-PC relay timing, audio and full unassisted mission completion. The intermittent older lobby panel and forced-end fault below still lack confirmed causes. Local evidence and repeatable analysis are in the disposable bench folder in the ignored build directory.

### Protocol 74 guest playback and crash checks

- In the local fake-Steam QA build, use `tests/two_copies.ps1 -FailOnCrash` with a disposable root. In addition to premature exits and missing logs it checks native error panels and access faults that return to the pump. `DRTC_TEST_CONFIRM_JOIN=1` on guests forces the unlock confirmation path. An intermittent host RISKY CODE panel appeared during four-player admission in run 38. It did not recur on repeated joins. A separate scripted end-mission command led to a fault in the native diagnostic routine in run 40. Avoid treating a live window or a forced mission end as proof of success. If the lobby failure recurs, preserve the diagnostics and use the first error to guide the fix.
- Road rain now uses a bounded guest-only pool. The passenger HUD can use active team slots when gauge widgets are present without the known portrait handler. Gameplay skips the title car's extra horizontal translation. Run 46 verified a car-menu exit after scripted placement, two portraits, matched horizontal framing and a 1.1 s recovery into the same ballot. Forced rain went only to the guest. Scrolling, bounce and text positions can differ.
- One delay per render grows by at most a quarter of elapsed time. High RTT trims the FX buffer by up to 9 ms. In runs 43 and 44 (four-player crowd and two-player Rest Stop, 80 ms lag, 30 ms jitter, 12% loss per direction), 181 raw delay reversals became zero. All 66 logged door crossings confirmed. None of 412,367 matched FX draws exceeded 200 ms. 39 direct melee and projectile calls had no detected duplicate HP loss. Run 47 had two tracked chairs land within 0.18 px.
- In new QA traces the first `z-phase` value after actor ID uses the raw delay on the current attack timeline. The second is displayed. Older captures compared attack arrival estimates. Within one tick on host-active samples, 16,191/19,143 became 16,315/19,143. Exact matches were 6,616/19,143. Next investigate a validated host attack start tick and serial per actor instead of inferring timing from scene receipt. No protocol change here. Still need real two-PC gameplay and audio, end-to-end completion and confirmation of the intermittent crash cause.

### Protocol 74 follow-up for damage, effects and mission exits

All work is local. No packet layout, transport, relay or lane changes. Use the production overlay for inspection. Only disposable QA clients built with `--road-bench` instrument direct damage.

* The guest keeps the arm angle with the attack it belongs to, including the previous swing during a restart. The correction for an older motion sample fades out by two ticks instead of jumping at one tick. Compare the original and displayed countdown on the same guest frames with the `z-phase` rows. The earlier `z-count` rows were from a different comparison.
* CombatFx accounts for the capture frame before playback, buffers up to 17 ms and expires a sample after 40 ms since receipt or 34 ms beyond its target. This can skip an effect during a stall. The frame sequence in F rows lets the analyzer distinguish repeated sprites. Only use raw capture-to-draw ages when both processes share a clock.
* A waiting door prediction can get one extra reply window of at most 200 ms when the host reports the player at the door after acknowledging the input. The total is capped at one second. Refusal, reversal and session cancellation still apply. The boarding prompt counts roster seats and allows only as many unseated riders as fielded companions.
* For QA use `DRTC_TEST_ANIM_LOG=1` with `DRTC_TEST_HIT_LOG=1` for host D rows, and `DRTC_TEST_PROP_PATH=1` on both clients for J rows. Session monitor reports direct HP loss, repeated calls and repeated losses per attack and target. The last 4,096 keys include epoch, room, seat, attack type, source, action serial, target and generation. The monitor also counts native error panels. Run `python -m unittest tools.test_playtest` to check the parser.

The earlier Rest Stop fixture gave 84.8% within one tick. Across five subsequent simulated-lag runs, on matched active samples, the previous clock scored 6,860/7,695 and the revised one scored 6,955/7,695. Exact agreement with the revised clock was 3,450/7,695. Two camp runs regressed by 11 and 16 near matches. The final code keeps the earlier estimate for a measured RTT of two ticks or less. Local fixture 33 had 137/141 within one tick on both clocks. These are fitted measurements. Frame-perfect agreement remains open.

Run 29 confirmed 55/55 door crossings. Runs 29, 31 and 35 had 155,715 matched effect draws with zero ages above 200 ms and peak 194.3 ms. Ten damage fixtures through run 35 had 80 direct guest calls on zombies, 73 HP reductions, 199 HP lost and no duplicates. In run 29 the extra historical shot overlap was a different candidate from the zombie that took damage. Four tracked chairs include one that ended in midair. Inspect the local report and script in `build/playtest74-mxk0j721/verification.md` and `replay-verification.py`. Two-PC Steam checks remain open.

A guest could enter a loop of native DEATH ERROR panels on leaving a location. Run 33 traced the access violation to the native rain update reading layer zero before the title draw supplied the parallax pointer. The guest now temporarily binds the validated first layer for the update and restores the original pointer. Force the transmitted road weather in a disposable bench with `DRTC_TEST_ROAD_RAIN=1` on both clients. This does not change host weather. Run 34 used the native car menu and both clients reached the same next vote with rain active on the guest. The lagged scripted return in run 35 also had no native error panels or access violations. The guest HUD at the transition still needs a visual check, including portrait timing.

### Zombie attack timing and health checks on December 11, 2026

The reliable frame header now timestamps zombie attack poses. The guest observes them only after a complete, validated scene. A fresh actor-motion timestamp can shift that estimate earlier by up to one tick. Keep the preceding swing for the delayed display when a zombie restarts at 60 before its last countdown ends. Empty and expired clocks return zero before integer conversion. Protocol 74 is unchanged.

With both clocks evaluated on the same guest frames, the Rest Stop stress run improved from 855 to 2,048 of 2,415 host-active samples within one tick. The no-added-delay camp improved from 918 to 922 of 935. The test DLL logs `z-count` with actor ID, old count and displayed count when animation logging is enabled. See `build/playtest74-mxk0j721/zombie-timing.md` and its replay script. Idle samples can hide differences.

For test-only target health, enable both `DRTC_TEST_HIT_LOG` and `DRTC_TEST_ANIM_LOG`. The monitor separates same-query HP decreases from successful overlap observations. Some callbacks only select a target. In the stress run, 23 of 32 shot candidates lost health on the next contiguous tick despite unchanged HP at query return. Do not count unchanged candidates as misses. To establish damage attribution, correlate the selected target with the native damage event, including wall-edge and historical-overlap cases on two PCs. Natural car exits and real Steam checks are still open.

### Follow-up local playtest on December 11, 2026

World-edge EXIT and LEAVE AREA are now local to each controlled survivor. Native exit arrows were classified as bursts and replicated through CombatFx. Host and guest now share edge detection and prompt rendering. A spectator sees neither prompt. Door signs remain native. Attached survivors skip walking prediction. A local swing can follow the same actor generation and weapon through speculative doors. Cosmetic hit pause uses the rendered positions across the bounded actor list, including crowded rooms with more than 96 targets.

The local archives under `build/playtest74-mxk0j721` include `playtest-report.md`. Compare `rest-stop/04-exits` with `rest-stop/07-exit-fix` and `rest-stop/10-exits`. In `rest-stop/08b-doors-fix`, 70 guest-first room changes matched the host in order, with 69 guest confirmations before teardown, no rollback or recovery and 25/25 swing starts matched. The comparison found no stale-room effects among 9,061 matched FX. Attack countdown agreement for zombies was only 84% with artificial lag, jitter and loss. Check those timing outliers and actual health changes on both PCs. One extra historical shot overlap is not proof of a damage event.

The road-bench-only host flag `DRTC_TEST_RENDER_30=1` under fake Steam logs host-render events. It paces renders for 15 seconds after 12 seconds of normal rendering. The safe-camp run measured 29.99 FPS at 59.97 simulation ticks/s versus about 60 FPS normally. Compare natural mission exits, hit registration and real Steam performance before publishing.

### Local verification on December 11, 2026

Production and road-bench builds passed 54,630 checks plus 100,000 malformed packets and 20,000 structured hostile payloads each. Both bundles matched all nine overlay hashes and six startup helpers. Binary scans of both DLL and probe pairs found zero matches for the local username, Windows profile paths, debug-symbol paths, Steam account number patterns and IPv4 literals.

The local Rest Stop capture `build/bench-integrated/p74-stress` used muted fake Steam, 80 ms delay per direction, up to 30 ms jitter and 12% unreliable loss. The fake transport ping display does not include this artificial delay.

| Observation | Result |
| --- | --- |
| Guest-first crossings | 61 of 61 confirmed, median confirmation 250 ms, no logged rollbacks or recovery holds |
| Movement | 171 earlier input steps queued from repeated history. 2,375 reconciliation samples, 95th percentile 4.06 px, maximum 24.03 px and zero recorded hard snaps |
| Reliable actor traffic | 1,697 pose-only records omitted, 13,078 actor records sent. The 11.5% share is a record count in a door-heavy run, not a bandwidth saving estimate |
| Combat | 164 shot queries and 17 melee queries, rewind capped at 200 ms. No additional historical overlap was recorded |
| Visual comparison | 6,337 matched combat effects. Median timing 2.8 ms ahead of the body. Zero reported layer mismatches or stale-room effects. Some host effects went unmatched. Position error reached 80.06 px at the 90th percentile |
| Moving zombies | Median measured delay 149.5 ms across 16 tracks. This is one fixture without a matched previous-version control |

The first prototype triggered 28 recovery holds because the host hashed unsent actor positions. Comparing the actual reliable baseline fixed that regression. Keep this check enabled. For local replay use `python tools/session_monitor.py --pair build/bench-integrated/p74-stress`.

Before release, run a real two-PC test covering the guest hitting moving targets and wall edges, crowd movement with heavy objects, motion at 30 FPS, rapid doorway reversals, reconnect, and the dedicated fire-smoke message. Check visual outliers against video. The final bench saw text and glyph messages but no dedicated fire-smoke packets. Do not infer perfect parity or count every query as a separate strike.

## Guest motion latency and location prompts

Steady teammate motion now targets about 25 ms of local playout buffering after eight arrival observations, with more buffering when packets arrive unevenly. The non-player minimum is also 25 ms. A no-added-delay Yall-Mart fixture aligned moving zombies at a median 61.5 ms host-to-guest offset, and all 42 local swings submitted a frame. With 150 ms of simulated delay each way, up to 60 ms jitter and 10 percent unreliable loss, the final local fixture measured a 264 ms median moving-zombie offset. The sessions used different scripted paths and random seeds.

Guests see the deployed-party count over a nearby car, the boarding hint by a stopped car, and an exit hint by the exit marker. The Yall-Mart fixture captured `2/2 IN CAR`, `USE TO GET IN` after disembarking, and `LEAVE AREA` at the left edge. The fixture used the bench exit-marker override and moved P2 to a separate position to exercise the exit hint. A real two-PC Steam session remains open.

## Road text and combat effects (Protocols 71–72)

Native road text positions and the rainbow palette phase now follow the host. In the Canada credits, the three paired message rows began at x 74, 75 and 75 on both 1024×576 captures, within one pixel vertically. Their individual colour samples may differ with playout time.

The guest submits the host’s selected gun-flash, bullet-trail, swing and scripted blast sprites. The shared-room Yall-Mart fixture exercised all four groups and matched all 12 sprite and layer combinations. The combat snapshots are limited to the host’s displayed room and ride the cosmetic lane. Off-camera rooms and native cropped debris draws need separate coverage.

## On-foot road travel and the Canada victory screen (Protocol 70)

The host's road HUD now distinguishes an on-foot party from an unknown vehicle, carries the special walker's appearance and records which crew portraits the game actually displayed. The guest uses the native walking draw with the host's crew IDs and trip phase, and keeps the shared road scenery behind the victory panel. The host drives the ending and its timing.

The Protocol 69 Canada capture showed a Mountie walking on snow on the host while the guest still drew its title car. The guest also reverted to its title backdrop at victory. The fixture enters the stock Canada border, simulates a guest reconnect, and advances the native epilogue and ending. Remaining endurance coverage includes a complete unassisted campaign and a real two-PC Steam mission.

## Guest reconnect and Canada epilogue coverage

The fake-Steam bench can interrupt P2 with `-HostEval "60000:!disconnect-p2"`. The game's own reserved-seat recovery restored the same mission. In the Canada border fixture the guest's scene checksum matched frame 422 with 96 actors in room 0. Both copies showed the victory panel after the fixture advanced from the border through the native epilogue. The pre-victory screenshots exposed an additional difference: the host showed the Mountie walking on snow while the guest showed a vehicle. This check skipped the full length of the border fight and epilogue.

## Host and guest animation audit follow-up (Protocol 69)

- Protocols 63–69 bring native pet poses, firearm and chainsaw poses, animated item frames, hit shudder, head motion, zombie steps and car arrival wheels onto the guest view. Equipped items also carry their original unsigned sprite-frame offset, including script-driven frames on thrown weapons before release. Guessing that offset from a weapon's type produced the wrong held grenade and Molotov.
- In the paired Rest Stop and Yall-Mart captures, all four changing props used the same sprite sets, and both dogs turned away and attacked. Across 15 moving zombies, leg-frame agreement rose from 33.8% to 93.4%. All 10 fall starts matched. The arrival car changed wheel frame 38 times on each copy in 2.5 seconds. All 147 guest draws with a comparable native tick chose the same wheel. Short visibility gaps still affect frame counts.
- Two launched chairs retained their rotation. At the Canada border, 80 airborne guest draws put furniture above its ground point; 79 matched the transmitted quarter-pixel altitude exactly. The host spectated while the guest remained in the battle. The fixtures used muted local game copies and disposable saves with 150 ms delay each way, up to 60 ms jitter and 10% simulated unreliable loss.
- Pistol and shotgun firing previously showed the same two equipped sprite IDs on both seats while the guest omitted their brass. The guest now renders native casing variants, velocities and spin. A shared-room replay received and drew all 14 pistol casings exactly once. A separate mixed-weapon run exercised shotgun brass. The comparator's `--expect-casings` flag checks emission, receipt and first draw by sequence, variant and room.
- `tools/anim_compare.py` groups measurements by mission, room, actor slot, generation and pet bank. It can require changing pet/item frames, weapon cycles or a specific held weapon sprite. The original Protocol 68 logs fail both held-sprite checks for grenade (weapon 76, sprite 5807) and Molotov (weapon 88, sprite 5881).
- On Protocol 69 both copies selected grenade sprite 5807, Molotov sprite 5881, pistol sprites 6153/6154 and shotgun sprites 6151/6152. All 12 ejections (nine pistol and three shotgun) had exactly one matching first draw on the guest. The comparison aligned moving actors within a median 0.23 game pixels. The fixture set the two throwable frames explicitly after the Protocol 68 captures reproduced the error during normal use.
- The native sampler recorded 24 melee swoosh particle observations, 31 gun-particle observations and 311 shatter/debris observations near P2. These counts include repeat observations. They identify separate effects for a future paired render check. On the first live Rest Stop interior draw, the host and guest logged the same four zombies and survivor.
- The two-PC Steam invite and mission remains open. The older `2.6.1-moki1` package uses Protocol 62. Presence of held weapon sprites does not establish parity for every projectile, muzzle flash, explosion or melee trail. The native particle dump can distinguish casings, swooshes, gun effects and shatter debris; it samples only particles near players.

## Pet turns and bite poses (Protocol 63)

The guest draws the host pet's front/back view, expression and bite tilt. In the muted Rest Stop bench with jitter and loss, pet 40 faced away on 439 host ticks and 442 guest draws. Pet 45 faced away on 925 samples on both copies. Both guest pets now changed expression and entered their attack countdown.

**2.6.0 (Protocol 48)** includes the Current Run card, fire smoke and embers, and the guest and road fixes
below. The shared player-ring baseline is one game pixel higher. The supplied wall screenshots aligned
after a 16-pixel horizontal and 35-pixel vertical camera shift. Their brightness differs with the
camera-relative lighting. The real two-PC Steam check is deferred for this release.

**Released 2.5.0 (Protocol 43, `p43`), 2026-12-09:** tag `v2.5.0` at 3d204d9 (main through #74), Online-Mod.zip sha256 32e1a960...8859030136 (GitHub lists the digest). Checked before release: build and protocol tests, a 2.4.1 install updated to 2.5.0 with `Update Online.ps1` (update.log ends in "setup done", `--verify-helpers` exits 0), and the release DLL in a two-copy lobby. Not yet checked: a real two-PC session on 2.5.0 (see the "Not checked" lines below). Everyone needs 2.5.0 to play together.

## Protocol 62 playtest handoff

- The released `2.6.0` direct install upgraded to `2.6.1-moki1` through
  the normal updater in a disposable copy. The update was served over
  loopback with Windows PowerShell's stock modules. Setup completed,
  the installed DLL matched the candidate hash, the launcher accepted
  its helpers, and the test settings and profile marker were preserved.
  A separate run rejected a wrong SHA-256 before any installed files
  were replaced.
- Four muted copies entered Rest Stop with 150 ms base delay, up to
  60 ms jitter, and 10% simulated loss on unreliable sends. One guest
  crossed a door 71 times with zero flip-backs while the other seats
  stayed outdoors. Cached tiles and zombies appeared on the first
  guest render in 0–2 ms. Host confirmations took 425–641 ms.
- Gas Station Siege ran through its stock timer. The muted bench protected
  the survivors, positioned them by an exit and operated the native
  confirmation buttons. Both copies saw `PHEW!`, the escape vote, the
  mission summary and the next road event. One run also verified that the
  guest could vote to leave a survivor behind and then spectate the next
  road event.
- The Yall-Mart armed bench recorded the same four fallen zombie IDs on
  both copies. This covers the standing-corpse symptom in issue #24.
- The local matching Steam test package is `2.6.1-moki1` (Protocol 62).
  The archive hashes and extracted launcher's helper verification passed.
  The real two-PC Steam invite and mission check remains pending.

## Guest wheel animation under jitter (Protocol 62)

- The existing arrival motion now repeats up to 16 recent native wheel ticks.
  The guest plays these ticks on a steady clock and keeps the scene pose as a
  fallback for missing samples. The arrival camera and car position still
  share their scene playout time.
- Rest Stop at 150 ms delay each way with up to 60 ms jitter showed 38 wheel
  changes on the guest in the first 2.5 seconds, up from 28 with Protocol 60.
  Both runs showed 44 on the host. The camera still started with the car
  about 280 game pixels left of center.

## Siege defeat backdrop (Protocol 61)

- The reliable defeat result carries whether the host still has the native
  siege caption. This also covers a frozen guest view whose last scene has
  an earlier caption state.
- Verified both defeat paths at 150 ms simulated delay in each direction.
  The guest drew the caption when the host kept it and left it off when
  the native particle had expired.
- In the Gas Station bench the stock slippery-ice effect knocked down a
  moving P2 twice while still alive. The host held native state 10 for 60
  ticks per fall. The guest drew the same state and recovered after both.
  The fixture triggered ice and supplied input. The fall came from the
  game's speed check.

## Guest location car arrival (Protocol 60)

- Issue #99 reproduced at Rest Stop. The native camera framed the parking lot
  while the car started about 280 game pixels left of center. The old guest
  camera followed the rider, so the car was centered immediately.
- The guest now draws from the native camera while riding in the arriving car.
  The scene window is centered there and the camera plays on the same timeline
  as the car. The existing per-tick player motion also carries the moving car's
  wheel frame. The ground camera returns to the survivor after they get out.
- At 150 ms simulated delay each way, the car began 280 pixels left of center
  on both copies. The first 2.5 seconds showed 42 host and 30 guest wheel
  changes. The original guest showed 16. Compare `car-view` rows in
  `DRTC_TEST_ANIM_LOG` for screen-relative offsets and wheel frames.

## Guest siege HUD (Protocol 59)

- The guest now draws the game's flashing `SIEGE!` label from the host's active
  siege message. The Gas Station Siege bench showed the label on both copies
  with 150 ms of simulated delay each way. Both copies showed `PHEW!` after the
  scripted end. A follow-up run with the stock siege timer reached defeat on
  both copies. Protocol 61 also mirrors the caption on the frozen defeat screen.
  The Protocol 62 bench follow-up above also covers the native escape vote.

## Protocol 58 playtest follow-up

- Dooring at Rest Stop with 150 ms in both directions and up to 60 ms jitter per copy
  completed 60 host-confirmed crossings without a flip-back. Each predicted room
  drew its cached tiles and any cached zombies on the first render, within 0–1 ms
  of the prediction. The host scene confirmed in 398–550 ms.
- The Yall-Mart storefront sign appeared on both copies. The machete and pistol
  were exercised in the same run.
- Both copies played the Gas Station Siege and reached defeat. Protocol 59
  restores the guest's flashing siege label.
- The guest's own survivor reached native lying state 10 at 90 degrees on both
  copies after two explicit P2 stun and lie-down commands. One run of the stock
  team-filter script also knocked P2 down. The original equality-filter script
  did not produce a knockdown in that fixture. Protocol 61 also verifies
  knockdowns caused by the stock ice movement hazard.
- The older Rest Stop fixture had 129 distinct car positions on the host and
  128 on the guest across 2.4 seconds. Protocol 60 fixes the camera mismatch
  found with screen-relative measurements.
- A real two-PC Steam session remains pending. Both copies need matching builds
  from the candidate under test.

## Guest ranged recoil

Guest animation now uses the game's ranged-weapon classifier. The guest's own firing
pose follows the confirmed host swing instead of depending on a local melee or ranged
prediction starting on the same input edge. Melee hit prediction keeps its own timeline.
The recoil pose retains the existing approximation. No protocol change.

The Yall-Mart bench showed the sign on both copies and exercised an equipped machete and
pistol. Before the fix the host consumed pistol ammo while the guest's recoil stayed still.
The patched guest rendered recoil on successive host shots.

## Third pet bank on guests (Protocol 58)

Mission actors, crew portraits and event pictures now accept the third native pet bank.
The host sends the effective body index after applying the same wrapping rule as the
native renderer. Guests continue to validate the received index against the installed
sprite bank. In the muted Rest Stop bench, both third-bank animals appeared on both
screens with their native foot offsets. Both players need Protocol 58.

## Actor draw order (Protocol 57)

Guests sort by the native signed draw-layer byte, then by world Y within a layer. This
keeps a resident or pet on the same side of an overlapping actor or prop as on the host.
In the muted Rest Stop bench, two overlapping residents had layers +2 and -2 and were
5 game pixels apart vertically. The higher-layer resident drew first on every sampled
guest frame. Both players need Protocol 57.

## Guest collision with furniture (Protocol 56)

Own movement prediction now uses the physical boxes of grounded rectangular props that
block people, together with the survivor's native collision radius. It checks those boxes
during step replay and when drawing the correction blend. The host still resolves pushes
and sends new positions for moving objects. Circular obstacles and the mission car use the
existing authority corrections.

Muted Rest Stop bench at 150 ms each way. Without the change, the guest came within 6.8
game pixels of a stationary hospital machine's center while the host stayed about 14.5
pixels away. With the fix, the closest approach was about 15.8 pixels on the guest and
14.2 on the host. Both players need Protocol 56.

## Guest melee camera shake

When the host reports the local guest's melee contact pause, the guest shakes its scene
once for that acknowledged swing. It uses the game's two-pixel strength and .8 decay
on the world camera. The HUD stays anchored. The shake waits for host confirmation, so
a predicted hit can remain quiet if the host records a miss. No protocol change.

## Remote melee hit pause (Protocol 55)

A landed melee strike freezes the host's swing at countdown 4 for five ticks. Player motion
carries whether the freeze occurred. The committed actor carries the remaining freeze for
residents and when a teammate is drawn from a scene. Each holds the swing on its existing
render timeline. The guest's own prediction keeps its existing local hit check.

In a muted three-copy Rest Stop bench with 150 ms each way, the observing guest held
15 of 16 sustained host pauses for a median of 83 ms, matching the host's median.
Protocol tests also cover the resident's remaining freeze, resumption, and next unpaused
swing. Both players need Protocol 55.

## Guest road scenery (Protocol 54)

The guest road uses the host's parallax tile slots, offsets, theme, and trip position.
The existing reliable lane sends changed layers and the existing unreliable lane carries
small position samples. The guest replaces the parallax input only during the title road's
draw. Its menu scenery and the car renderer keep using their own data.

Muted two-copy bench, 150 ms each way and up to 60 ms jitter, covered the opening road
and its event panels. The guest applied all eight layers, matched captured host layout
digests, and kept scrolling under the panels. At the same wall-clock time its trip sample
was typically 23 road pixels behind the host. The separate guest car drive-in issue remains
open (#99). Both players need Protocol 54.

## Guest rain at locations (Protocol 53)

The host publishes the current outdoor precipitation with room tint. The guest draws rain
streaks and ground splashes locally using the game's sprites and the received tile collision.
Indoor rooms carry zero rain. Road-backed events also advance the road's existing rain effect.

Rest Stop bench with 150 ms each way and forced heavy rain: the baseline guest had no streaks
or splashes outdoors, while the patched guest drew both. The host and guest use independent
cosmetic particle placement. Both players need Protocol 53.

## First-frame door previews

The location stream gives priority to the occupied room and nearby linked rooms. It publishes
ready links before streaming unrelated rooms, and a partially received destination scene can
fill its missing rows from its cached terrain. The host's committed actor scene already carries
actors in other rooms. The guest draws those in the destination on entry, replaces them with
fresher actors as the authority arrives, and draws its own predicted survivor once.

A delayed source-room motion sample can report the host still approaching the door after it
accepted newer input. A guest still pressing toward the door defers that position-only refusal
until the end of its lease. A direction change still cancels promptly.

Rest Stop bench, 150 ms in both directions and up to 60 ms jitter per copy: the first predicted
draw already showed the destination tiles and its zombies. Unbuilt rooms still require the
host to generate them. No protocol change.

## Pets on guests (Protocol 52)

A team dog was missing on guests. The host did send it (a resident with its pet bank 0x96 and body 0xbc), but the
guest's stand-in character for the draw was all zeros apart from those two, and the pet draw (0x489c60) reads more
of the character: it multiplies the body by floats 0xfc-0x108 (1,1,1,1 on the host; 0 drew it with no alpha) and
moves it by the foot offset, floats 0x124 and 0x128 (`.footoff.x/.y`: 0,6 for a dog, cat or rat; a moose 4,18).
The host now sends the foot offset in the pet's `aim_angle`, which a pet's draw never reads (`encode_pet_foot`),
and the guest sets both (`apply_pet`). The state 11 the guest gives a pet only stops a flag in that draw.

Bench (`endgame_bench.ps1 -Seconds 90`, host evals at 30 s `char-gen dup .doggify .recruit` and at 56 s
`new-veryferaldog`, both `DRTC_TEST_ANIM_LOG=1`): before (pet1, pet4), the host's team dog and a feral husky beside
the survivors weren't on the guest's screen though the guest logged them at the host's place; after (pet7), the
white team dog and the yellow feral dog are on both screens through the fight. Protocol 58 adds bank 3 (see above).

## Downed and dead survivors on guests (Protocol 51)

A survivor, resident or pet that is knocked down (the game's stun and `.thing_liedown`, state 0x23a 10), falling
or dead used to stand on guests: the host sent no body tilt for people, only for zombies. The host now sends it in
the survivor pose byte when out of the car (`encode_body`: bit 7 lying, bits 1-6 the tilt 0x44 in 3-degree steps),
while lying or tilted 30 degrees or more; the guest draws that tilt (the human draw 0x461a10 turns the body by
0x44), no lunge, and state 10 while lying. Swing tilts under 30 still come from the guest's own swing.

Bench (`endgame_bench.ps1 -Seconds 100 -KillAt 85000`, a host eval at 60 s: `60 player .character@ .thing@
.stun! player .character@ .thing@ .thing_liedown`, both `DRTC_TEST_ANIM_LOG=1`): before, the host's survivor lay
at -90 with state 10 while the guest drew it at 0, standing, also as a dead body (kind 4). After, the guest draws
-90 and state 10 at the same place, and the death roll to 90 as the host does; screenshots show the body lying
beside the car on both. A teammate resident knocked down at the same time fell (to -80) on both screens alike.

**Guest-controlled survivor knockdown, retested on Protocol 58.** Two explicit P2 stun
and lie-down actions produced state 10 on both copies, as did one attempt through the game's
`team-stack-except` helper. The earlier script using `=` did not reliably trigger the state
in the fixture. The Protocol 61 ice bench also verified a gameplay-triggered fall.

## Hit pause on the guest's own swing (Protocol 50)

When a punch lands, the game holds the swing 5 ticks. A guest's own swing now runs the game's hit test itself, at
the tick the host's does, and holds the same way. Props send their hit box for it, which is the protocol change.
On the two-copy bench every guest swing matched the host's. Details under "Hit pause, own swing" below. Both
players need Protocol 50 for this build.

## Title lobby controls (Protocol 49)

START GAME opens the host's native mode picker. Confirming a mode starts the five-second
countdown for everyone and then opens the game's run setup. Ready-up is removed. The host
sends one byte for the remaining seconds. INVITE FRIENDS is on the left, with OPEN LOBBY on
the right. Guests use that same right-hand slot to leave.

The left column and logo sit slightly lower than stock, with the original row height and spacing.
The title car sits a little farther right between the menu and the Current Run card.
The two-copy bench checked the actual mode choice, the countdown on both screens, and leaving
as a guest. Both players need Protocol 49 for this build.

## Current Run on the title screen

The title logo uses the stock widget and fits the space above the main button column. The lobby
keeps its evenly spaced cards and actions. A translucent card on the right reads the newest
local checkpoint from the game's three save slots. It reads selected numbers from the save and
uses native portraits and item sprites for the crew and supplies.

The title road's renderer uses the logo widget's original bounds to place its car. The logo now
moves only when drawn, which puts the car back between the menu column and the right-hand card.
The taller card extends down onto the shoulder of the road. Its backdrop stays inside the
beveled frame, and the heading uses the same tinted fill sprite as the native controls.
The two-copy bench checked a populated checkpoint (three humans, a dog, and food, gas, and
meds) alongside the empty state.

## Dropped ember color (Protocol 48)

A successful fire roll at timer zero can spawn a world ember (type 3, subtype 4) when a zombie
or prop has mass above 1. The two-copy ember-baseline run showed that the existing actor stream
already carries the drop and its position. The guest now also draws it unlit with the host's
orange tint. The actor's upper byte carries only the randomized green. The ember-p48 bench
matched all three drops by actor ID, generation and color, plus all four smoke bursts.

## Fire smoke drift (Protocol 47)

The stock smoke loop adds one quarter of the actor's horizontal velocity to each puff's X and Y
velocity. The host records that term with the smoke event, in signed 1/256 pixel-per-tick units.
The guest applies it after each puff's initial delay. The two-copy drift-p47 bench paired 16 host
and guest bursts, including both directions from the burning car-wreck fixture.

## Fire damage smoke on guests (Protocol 46, PR #83)

When a thing is burning and its timer reaches 120, 90, 60, 30 or 0, the host's game rolls against its
flammability. A successful roll creates three grey puffs, then damages the thing. The pain glyph 0x92
also comes from grapples. Using it to trigger smoke produced five guest bursts for one host burst
in the smoke3 bench.

The host records the first puff at the native particle call 0x456ee2. It sends a validated, 21-byte
FireSmoke event to the guests viewing that room with the mission epoch, actor ID and generation,
spread and world position. The guest starts three staggered puffs from the matching actor's drawn
position, with the event's world position as a fallback. In the native view the puffs use sprite
11271 at this build's atlas base. They are grey (RGB 0.2), rise for 90 ticks, and fade in and out.

Bench: smoke4 paired one host burst with one guest burst, 15 ms apart and within 0.3 px. After
the queue lifecycle changes, smoke5 paired all 52 bursts across nine actors, with no
packet refusals. The guest used the matching drawn actor for all 52. Host-to-guest log gaps were
0–16 ms on loopback, and the largest difference from the host origin was about 4.3 px.
The native particle dump confirmed sprite 11271 with the plain draw routine 0x41f810. Screenshots
show grey puffs rising near the exit on both screens. Use endgame_bench.ps1 with -KillAt 900000,
-AllAt 900000, and -ExtraEval '53000:100 player .flammability! 400 player .burning!' on disposable
copies. Enable DRTC_TEST_FIRE_LOG on both copies and DRTC_TEST_PARTICLE_DUMP on the host.

Protocols 47 and 48 cover the puff velocity and dropped ember color above. Real two-PC Steam
verification is pending.

## The purple strip under the guest's road (owner, 2026-12-09, `moki/guest-road-bushes`, no protocol change)

The owner: "On the road, the guests screens road has a patch where the bushes should be missing." The guest's road
showed a purple strip across the bottom, under the bushes and under the event panels, where the host's is dark.
- **Cause.** The guest draws the road with the online runtime's title road (a copy of the host's road screen,
  0xab1d10). Where the host reads the car count (`mov eax,[0xa102f8]`, 0x4349d3), the copy calls its own helper
  (0xab26b0), which first calls the runtime's title hook in mode 1. That hook draws the title scene's purple ground
  (background) across the bottom, before the front bushes. On the title, the black bushes cover it (with the front
  bushes skipped, 15-22 purple rows showed on the title too); on the guest's road the host's road line puts the
  bushes higher, so the black no longer covered it and the background showed through (the owner: "the black wasn't
  covering it"). Found by skipping calls in the copy one at a time and in groups (every road layer, the particles,
  the cars, the clear) until only that hook was left.
- **Fix** (`title_patches` in run_ui.h, applied only while a guest draws its road, code bytes checked first): that
  call becomes the host's `mov eax,[0xa102f8]`, so that ground isn't drawn and the screen there stays dark, as
  the host's road (which has no such ground) is. Two more spots put back to the host's while there: the front bushes
  at the line + 0x30 (the copy had + 0x35) and the sky drawn by the host's routine at line - 0x26 (the copy stretched
  it from height 0).

Bench (L1, 2 copies, 44 s, screenshots every 2 s): before, 31-40 rows of the guest's bottom strip were purple on every
road and panel frame; after, 0-2 (the bushes' own pixels). The road, the supplies row, the gauges and the panels
match the host's frames. Not checked: other window sizes (the bench can't make one: moving a copy's window to another
size from outside left its picture at 1024 x 576; the game draws at the size its own settings give), so check a
taller and a wider window in the two-PC test. The title screen itself is untouched (the patches come off after the
guest's draw).

## Changing a vote (owner, 2026-12-09: "buttons blacked out on guest after vote", `moki/vote-change`)

- **Cause.** A click on a choice starts the game's own "chosen" flash (0xa61830 counts down from 0xa61814, then the
  panel closes). While it's non-zero, each choice's per-frame update (event 5, 0x432cd1) disables the button (+0xbe:
  the game's input skips it, drawn black) and marks the clicked one chosen (+0xbc). `capture()` takes the click as a
  vote and clears the countdown, but the disabled flags stayed, so after a first pick no other choice could be clicked.
- **Now.** `reopen_choices()` clears +0xbe on a voter's choices right after each captured click (host and guest), so
  picks can change until the vote is decided. The chosen mark stays, as the current pick's highlight.
- **Test.** `DRTC_TEST_VOTE_CLICKS="ms:choice,..."` (per copy) clicks choices that long after a timed vote's choices
  show, unless the button is disabled (logged), and the host logs its tally (`test: marks`). Bench, guest
  `1000:0,2000:1,2500:2`, host `1500:1,2200:2`: with the fix both changed twice (host tally 0 0 -> ... -> 2 2); without
  it the guest's second and third clicks found their buttons disabled. (Key presses posted to the copies didn't reach
  the vote, and posted mouse clicks weren't reliable.)

## 3 second countdown once everyone has voted (owner, 2026-12-09, `moki/vote-countdown`, no protocol change)

- **Before.** A timed vote ended the moment everyone picked the same choice, and waited out its whole timer
  (15 s by default) when the picks were split.
- **Now.** Once every voter has picked, the vote is decided 3 seconds later (`drvote::SettleMs`), or at its own
  deadline if that's sooner. A big gold 3, 2, 1 and "EVERYONE VOTED" show in the bottom of the event's text box, just
  above the choices, on every screen (spectators too). Picks can still change during the count. A tie then rolls the
  d20s as before. Host-choice and first-choice votes (dialogues, the admin menus) are decided at once, as before.
- **How.** The host's `Ballot::settle` brings the deadline forward the first tick everyone has picked. A guest
  starts its own count when the host's `VoteMarks` first show every voter picked (`drvote::all_picked`), capped at
  the vote's own timer from when it opened, so nothing new goes on the wire.
- **Bench** (`endgame_bench.ps1`, `2:DRTC_TEST_GUEST_VOTE=1`, 250 ms shots): the first event ("Embarking on the
  Death Road") split 1-1. Both screens counted 3, 2, 1 (about a second each), then rolled the dice and went to the same
  place. The host's frames trailed the guest's by ~1.25 s throughout, the host's own dice too: capture lag of the
  host window, not the count.
- **A guest whose survivor dies during the vote** (`moki/dead-voter-countdown`, no protocol change): the host stops
  counting that guest, but the guest's countdown waited for every voter it got when the vote opened, so its screen
  showed no countdown while the host's did. The guest now counts only the voters the host's LivingSeats still has
  alive. Bench (`endgame_bench.ps1 -ExtraEval '37000:0 value dr-qa-n : dr-qa-k dr-qa-n 1 = if .kill else drop then
  dr-qa-n 1 + to dr-qa-n ; '' dr-qa-k foreach-team-char' -HostEnv DRTC_QA_ROAD_PICK_MS=9000`: the game's `.kill` on
  the second team member, the guest's, during the opening location vote): the host picked, and both screens counted
  (host 3, guest 2 a second later in the shots) and went to the same location. Still needs a real two-PC test with lag.

## Flames on burning things (Moki, 2026-12-09, `moki/guest-flames`, Protocol 43)

Guests showed no fire. Everyone needs the new build (Protocol 43).
- **What the host's game does.** While a thing's burn timer (int `0x68`) is above 0, `_game_update_things` (0x456de1)
  calls `_thing_burn_effect` (0x450730) every tick, and once more when its size `0xac` or `0xb0` is over 16. It makes
  one particle a tick: an ember while bit 1 of (id x 0x1e240 + its tick count `0x74`) is set, else a flame or a lick
  (50/50), each from `_flame_base` (0x44e1f0). Each one is additive, lives 15 ticks (an ember 0-15 more), moves at
  half the thing's speed and 0.5-1.5 px a tick up, spreads +-rnd^2 w across and +-rnd h up from the thing's feet
  (w, h = `0xac`, `0xb0`, at least half its sprite), is coloured (1, 0.1-0.3, 0.01) with green and blue times the
  flammability (int8 `0x6d` / 100), fades in over 4 ticks and out over 10. A flame narrows 0.98 and grows 1.02 a
  tick. The sound and the two dynamic lights it adds are not played on guests (their light is the host's tint).
- **Wire.** `Actor` grew from 28 to 31 bytes (`Actors` 253): `fire` (0, or 1 + the flammability 0..126 and bit 7
  for two a tick), `fire_w`, `fire_h` (the spread in whole pixels, worked out by the host). A burning thing the game
  draws invisible (a fire patch, things.df `burnpatch`, alpha 0) was never sent; it is now, as a prop with pose
  `FireOnly` and visual 0, and the guest draws only its flames.
- **Guest** (`fire.h`, `fire_source`/`fire_advance`/`draw_fire` in mission_game.h): each native tick (`0x530320`)
  it makes the particles where it draws each burning body, with that body's drawn speed, on its own random numbers,
  steps them as `_flame_update` does, and draws them after the blood in the air (particle layer 0). Test switch
  `DRTC_TEST_FIRE_LOG` logs the host's burning things and the guest's sources and particles once a second.

Bench (L2, 2 copies, `endgame_bench.ps1 -ExtraEval '56000:400 player .burning!|62000:600 24 burnpatch player
lt-to-thing'`, screenshots every 250 ms): the host's survivor burned (flammability 25: fire 26, spread 5,5), the
fire spread to the other survivor and a zombie, and the patch came as `FireOnly` (fire 229, 24,24). The guest drew
1-4 sources with 20-60 particles, and the flames in its pictures match the host's in shape, colour and size. No
packets refused. Not checked yet: a burning thing running (the flames trail at half its speed), and a fire seen
at 150 ms lag; check both in the two-PC test.

## Hurt flashes, sweat, the car's shake and the exit arrows (Moki, 2026-12-08, `moki/p33-anim`, Protocol 33)

What the owner saw missing on P2. Everyone needs the new build (Protocol 33).
- **Hurt flash.** Every thing's int8 `0x190` steps one tick toward 0 (the generic update at 0x456a5d, the sign from
  0x41d0a0). A hit sets it positive on a survivor or resident (30, 20, 15...), negative on the car (-30, -10, -15...);
  the swing's own -8 is negative too. Actors carry it in a new `flash` byte (survivors 0..64, the car -64..64). The
  guest counts it down locally from the host's value (`Countdown::follow`) and puts it in the draw model's `0x190`,
  over the swing's flash.
- **Tiredness and sweat.** `fatigue` (new byte, the survivor's `0x278`, 0..65; above 59 tired) goes into the model's
  `0x278` for the tired look. Sweat is a blood drop (0x466d69 calls `_game_blood_drop`) that the game then makes white,
  raises 4, moves 4 to the facing side, throws up 0.5 more and gives the sweat sprite (`*0x86c938 + 0x9b`, state -1).
  The host forwarded it as a red blood drop, so guests saw blood fall off tired survivors. It is now a blood event of
  kind `Sweat` (its `red` byte holds the facing) and lands as the game's faint cyan splat for 30 ticks (0x4c0970), with
  no stain. The drop hooks now also hand back the particle the native returns, which their callers use.
- **The car.** Its draw (0x4bc180) sits it 8 up and, while it moves, bounces the wheels (8 + 3|a|k) and the body
  (another (-0.5..0.5)k) and turns it by `0x44 + 3·a·k·h`: k = s/(s+1) with s the squared speed, h = `0x190`/2,
  a = r·k - 0.5 from its random seeded per tick. The car record now sends its angle (seat, like a zombie's tilt), speed
  (aim_angle, hundredths of a px per tick) and flash, and the guest draws the same shake (`car_shake`).
- **Exit arrows (and the clock's colon).** The guest drew the EXIT marker's bob, and blinked the clock's colon, from the
  game's update counter `0x7cba40`, which never moves on a guest (it doesn't run the game's update; one value for a
  whole bench run). Both now use the frame counter `0x530320` (`guest_tick()`), which advances at 60 Hz there.
- **Actors** grew from 26 to 28 bytes (`Actors` 229 bytes, under the 672-byte body limit).

Bench (L2, 3 copies, 130 s, guests walking and swinging; frames with the effect, host / each guest):

| | 0 ms | 150 ms (30, 2%) |
|---|---|---|
| survivors' hurt flash | 60 / 59 | 60, 9, 60 / 57-59, 10, 60 |
| residents' hurt flash | 1077, 31 / 977-980, 28 | 652, 700 / 521-536, 572-587 |
| tired survivors | 4980, 3454 / 4934-4939, 3254-3256 | 4132, 1985 / 3996-4008, 1833-1835 |
| car damage flash | 654 / 561-563 | 414 / 318-324 |
| guest clock (`tick` column, guest) | frozen at one value -> 60 Hz | 60 Hz |

Not checked yet:
- **Screenshots:** the bench's pictures were white because it captured covered OpenGL windows from outside
  (PrintWindow). Each copy now saves its own frame (`DRTC_TEST_SHOT`, set by `two_copies.ps1 -Shots`), so the pictures
  work while you use the PC. A bench run at Yall-Mart (2026-12-08) showed the car the same on host and guest apart from
  the missing wheels and the white disc below; the guest's camera sits higher than the host's, so compare pictures by
  the car, not by the screen position. The 8 px lift itself is still best checked side by side in the two-PC test.
- One 150 ms run with the host's fatigue set by script every 2.5 s had the host's game stop for exactly 15 s every
  ~17 s, the first stop before any of those scripts ran. The same build ran clean at 0 ms with the scripts and at
  150 ms without them. Not reproduced; watch for it.
- Car damage while moving is rare on the bench (the car turned on 7-10 frames), so the turn is checked mostly by
  `tests/protocol_test.cpp`.

## Guest animations: played on the guest (Moki, 2026-12-08, `moki/guest-anim-local`, still Protocol 32)

Built on main (PR A is #37). New `src/online/guest_anim.h`. The guest plays the game's own animation
rules on the same delayed timeline as each body. The rules are ported from the game, never called, because the
native update functions also run hit checks, movement, particles and sounds. The host stays authoritative and
nothing feeds back.
- **Teammates.** `RemotePlayerInterp` now keeps facing, legs, weapon and the swing bit with each position it plays
  back. It also records when each swing started, so the swing starts where the body is.
- **Swings (own, teammates, residents).** `_human_do_swing_anim` (0x464c00) pose maths: tilt `0x44`, arm `0x15c`,
  spin `0x21c`, `0x220`/`0x224`, lunge `0x24c`/`0x250`, the -8 flash on `0x190`. After the swing, the arm eases back
  to rest (0x459c90) over the cooldown. This includes fists: punches are drawn now, and an unarmed survivor's arm
  rests at the game's -45/+45 instead of 0.
- **Zombies.**
  - Legs `0x152` and flop `0x239` are stepped locally with `_zombie_update`'s rules. The host's turn bit stays in
    `0x153`.
  - The attack (59 ticks) and hit flash are counted down at frame rate, on the zombie's drawn timeline.
  - The attack's opening flash (-5..0, never sent) is derived from the attack's start.
  - Tilt and arm are read from the scene that matches the drawn time.

3 copies, 120 s each (L2 bench, as the baseline below). Each cell gives before → after; both guests agree:

| | 0 ms | 150 ms (30, 2%) | 250 ms (30, 2%) |
|---|---|---|---|
| zombie legs: guest leg changes / host's | 0.03 → 0.97 | 0.02 → 0.95 | 0.03 → 1.00 |
| zombie attacks drawn / host | 245/409 → 204/204 | 113/205 → 389/389 | 60/142 → 270/272 |
| zombie attack starts vs its body | -15 → -2 ms | -24 → +11 ms | -39 → +10 ms |
| zombie hit flash: frames drawn / native | 3/9 → 9/9 | 3/9 → 8/9 | 3/9 → 8/9 |
| zombie fall starts vs its body | -31 → +21 ms | -34 → +26 ms | -48 → +26 ms |
| teammate swings drawn | 0/41 → 9/9 | 23/23 → 47/47 | 16/40 → 20/22 |
| teammate swing starts vs its body | — → +16 ms | -39 → +12 ms | -42 → +6 ms |
| teammate swing: frames drawn / native ticks | — → 14/19 | 3/19 → 14/14 | 3/14 → 13/14 |
| own punches drawn | 0/109 → all | 5/90 → all | 17/78 → all |
| own swing: press to first frame | — → 0.3 ms | 16 → 0.3 ms | 17 → 0.4 ms |

These guest rows now match the host's values. Leg frames and flop are drawn from a local random roll, like the
game's own, so they match only by chance (about 33%).

- **Which way survivors look.** The game turns a survivor's back to the camera when their aim is within 60° of
  straight up (0x461d40 sets `0x153` from `0x164`; angle 0 is up). The guest never set `0x153` for survivors, so
  the host always faced the camera on the guest's screen (the owner saw this in a test). It now uses the same rule
  on the aim it draws with. `turn153` match on the bench: players 0% -> 26%, residents 0% -> 45-60%.
- **The look itself (`moki/host-look`, still p32).** The owner still saw the host looking another way. The host
  sent `0x158` (where a survivor walks) as the aim, but the draw reads `0x164`, which 0x461e30 turns toward a locked
  target (`0x1ec`, at `0x1f0`/`0x1f4`) and holds while an attack recovers. The draw never reads `0x158`. The host
  now sends `0x164` in the same aim field (same range, so 2.4.x guests just draw the right look). Bench, 150 ms:
  look `aim164` 0% -> 99.8%, `turn153` 26% -> 100% (residents 100%), teammate swing direction error 91-121° -> 0°.
  `arm158` now matches 26% (the guest writes the look there too; nothing draws it). `tests/two_copies.ps1 -Primary`
  puts the copies on the main monitor to watch a test.

Still open:
- **Seen by the owner on P2 (2026-12-08):**
  - Bouncing arrows, car damage, P1 being hurt, sweat and tiredness: done in Protocol 33 (the section above).
  - All three players see different cars on the road: each guest still shows its own title screen's car (item 3
    of "Still needed" below).
  - Guest car wheels and the white disc on its roof: fixed in #42 (no protocol change).
    - Wheels: the guest drew sprites centred (`_main_sprite_batch_plot_centered` 0x47c460); the game draws things
      at the sprite's own offset (+0x14, +0x16; `_main_sprite_batch_plot` 0x47a720). The wheel sprite's offset is
      (1, 19), so centred it sat hidden under the body. The car's wheels and body now use the game's way. Other
      props: fixed on `moki/guest-props-placed` (below).
  - **Props and floor weapons where the host draws them (`moki/guest-props-placed`, no protocol change):**
    - `_item_draw` (0x46eae0) moves an item by its sprite's offset (+0x14 times `_flipx`, +0x16) and by
      +0x24c/+0x250, then plots it placed (offset again). The guest drew items centred. Wrecked cars carry +0x250
      of 3.5-6.5 px, so on guests they sat that far low. The guest now makes the same moves; the host adds
      +0x24c/+0x250 to the prop's x and z.
    - A weapon lying on the floor (sub 2, 0x46ebd0) is turned to 0x44 - 90 * `_flipx` and moved by +0x16; the
      guest drew it upright. The host now sends that angle in `upper` (256ths of a turn) and `pose` bits
      (LyingWeapon, WeaponCentred), both unused for props before (see mission_wire.h).
    - Bench: the parking lot's wrecks, the furniture of a house and weapons dropped next to the player
      (`weapon_drop_bench.ps1`, git-ignored: `N weapon player lt-to-thing`) line up with the host's screen within a
      pixel after matching the two cameras.
    - Still different, seen in those benches: a burning survivor's flames showed only on the host (Protocol 43 plays them); the guest lights
      props by its own ambient tint, so edges of wrecks are a little darker than the host's.
    - Disc: an invisible item (sprite 11231, alpha 0 at float 0xcc) rides 30 px above the car and moves with it.
      `_game_draw_things` multiplies the colour by that alpha, so the host never shows it, but it was sent and the
      guest drew it plainly. Props with no alpha, or inside another thing (word 0x54, which `_game_sort_things`
      0x44af10 leaves out), are no longer sent. Checked by log (the item isn't sent any more, the others are) and
      by bench screenshots: the guest's car has both wheels and nothing on its roof, like the host's.
    - The crown the host shows above the leader is something else and isn't sent: the guest shows no leader crown.
  - **Exit arrows (owner, 2026-12-08):** they bounced on the guest, but the up arrow was missing. Fixed on
    `moki/guest-exit-arrows` (no protocol change). `_exit_draw` (0x45a5f0) turns the arrow to
    `_calc_angle_to_point(+0x2c, -+0x30)`, the particle's own offset as it shows on screen: (6dx, 4dy). The guest
    used (dx, -dy), the same for a side exit but turned around for a top or bottom one, so that arrow pointed back
    into its EXIT text (drawn over it). Checked in screenshots with `DRTC_TEST_EXIT_EDGE=0` and `=2`: the arrow sits
    above the text pointing up, and below it pointing down.
  - **Vote tag before the choices (owner, 2026-12-08):** a voter's paint tag showed under the event text while it
    was still typing, before any choice was there (host and guest). Fixed on `moki/vote-tag-wait` (no protocol
    change): `_cyoa_btn_choice` (0x4329e0) draws a choice only once the text has finished typing and while two other
    screen states are clear; the tags now follow the same test (addresses read from those instructions). Bench, 1 s
    screenshots of the opening event: no tag while it types, the host's tag with the choices once they show.
  - **Last survivor alive (owner, 2026-12-08):** when the run was lost, the host got the game's YOU HAVE DIED screen
    (the dead body in red and the Death Road to Canada logo), but a guest got the "YOU HAVE DIED / Nothing going on
    here." panel over the road. Fixed on `moki/guest-game-over` (no protocol change):
    - The host keeps each guest's view on the body it last followed while the game's death fade runs (`0x9d62a4` > 0,
      the countdown `_game_update_things` starts once the whole team is dead), sent as that seat's player; it used to
      end the view as soon as nobody was alive. A guest whose own body that is (LivingSeats says its seat is dead)
      doesn't predict or control it.
    - The host sends the result (Activity 4) before ending the views (same ordered stream). A guest showing a location
      then keeps the view (a MissionEnd waits until it leaves the screen) and switches to `_game_over_state`
      (0x4d13f0), whose render draws the state it came from, the view. The guest's render then adds `_base_render`'s
      red tint as a multiply pass (r × (0.5 + 0.5t), g and b × t, t = `0x9d62a4`/300; the screen sets it to 1).
    - Its button is relabelled QUIT TO MAIN MENU as on the host; on a guest it also sends ReturnLobby (as the defeat
      panel's `dr-return-party` does). `DRTC_TEST_GUEST_QUIT=<ms>` (tests only) presses it.
    - Bench (`endgame_bench.ps1`, host or guest last alive): both screens show the same screen over the same room;
      the test quit takes the guest to the title, still in the party, and the host returns the party to the lobby.
    - The fade before the screen (2026-12-09, `moki/guest-death-fade`, Protocol 44): once the whole team is dead the
      game's `game-over` word (0x493aa0) sets 0x9d62a4 to 300; `_game_update_things` counts it down a tick and shows
      the screen at 0 (0x456671). Meanwhile the world draw (0x44bc74) multiplies the world's colour (0x4d1110..18) by
      (0.5 + 0.5 f/300, f/300, f/300). The guest never had the counter, so its view stayed bright until the screen.
      The host now sends Activity 7 the tick its counter goes above 0 (in a run, before any result); the guest counts
      its own 300 at 60 a second from then and puts the same multiply pass over its view (the clock and HUD over it,
      as on the host). It may arrive while the guest still shows the road (its location view follows); it lapses
      after 10 s with no game-over screen. Bench (`endgame_bench.ps1`, defaults, 1 s shots): both screens go from the
      room's colours to dark red over ~4 s, then the game-over screen (the host's shots trail by ~1 s, as before).
  - **Vote panels differed (owner, 2026-12-08):** fixed on `moki/vote-panel-match` (no protocol change).
    - Text: `_wrap_text_ex` (0x4762c0) ends a line at `\r` as at `\n`, and the event scripts have Windows line ends,
      so the host's `\r\n` is two breaks (its paragraph gap). The guest's copy dropped the `\r`; the host now sends
      it as `\n` and both screens break the same. (Tabs after it don't matter: the wrap skips a line's leading spaces.)
    - The host's panel had no "Vote within N seconds." (only guests got that line). Both now add the same footer
      (`vote_footer`); the host's goes on the end of the native text and the panel is laid out again.
    - Ping row: the host showed "P2 1 ms" and the guest "P1 1 ms", which read as the wrong player. Each screen now
      starts with who it is ("P1 HOST", or the guest's "P2") and labels the guest's ping "HOST".
    - Bench host's vote: the road bench driver (`DRTC_QA_ROAD_AUTOPICK`, bench build only) voted the moment the
      choices showed. It now waits `DRTC_QA_ROAD_PICK_MS` (default 4000) or until every guest has voted.
    - Checked in bench screenshots of the opening events: same lines and footer on both.
    - The event portrait: guests see it too since Protocol 35 (see "Event picture for guests" below).
    - Still different: the guest's text types a little faster than the host's.
  - **Player rings, no crown, lobby plates (owner, 2026-12-08):** on `moki/player-rings` (no protocol change).
    - Crown: `_human_update` (0x465d23) makes the team leader the leader again when the leader it sees isn't the
      team leader's character, and `_human_leader_report` (0x45d170) shows the crown (glyph 0x94, a 30-tick report)
      with a sound. `with_owner` makes each guest's survivor the leader while it updates, so the host's survivor got
      the crown again every tick. Online, the report's three callers are skipped.
    - Rings: each player's survivor stands on a 19 x 9 pixel ellipse in that player's colour (`_cursor_colour`
      0x4319c0, the game's colour for player N: P1 yellow, P2 magenta). The host draws them just before the things
      (`_base_render` 0x44be9b -> `_game_draw_things`); the guest before its sorted actors. Not in a car, not dead.
    - Lobby: the paint splats on the cards are gone. While a lobby is open, an occupied seat's frame is in its player's
      colour (see the next entry).
    - Bench: `town_bench.ps1` (git-ignored; `DRTC_TEST_HOST_TOWN=<ms>` makes the host press UNLOCKS) puts both in
      the unlock area: both screens show the same two rings under the survivors' feet and the same plates.
  - **Rings, seat frames, ping labels (owner, 2026-12-08):** on `moki/rings-plates` (no protocol change).
    - Rings: a survivor's position is ~6 pixels above its soles, so the ring's centre moves down that much
      (`RingDrop`); the survivor stands in the middle of it on both screens.
    - Seat frames replace the plate outline (owner: "not a lazy overlay"). `_main_btn_frame_draw_ex` (0x47a950)
      plots the fill, sets the frame grey (0.5, white under the cursor) and plots 8 frame pieces; those 8 calls go
      to `seat_frame_plot`, which turns the grey into the seat's colour (halfway to white under the cursor) while
      `card()` draws an occupied seat's card or plate in a lobby. Out of a lobby and for empty seats: grey.
    - Ping: "YOU P1" then "P2 40 ms" (by the guest's seat, from its id) on the host; "YOU P2" then "40 ms" on a guest.
      The old "P2 · HOST 1 ms" on the guest read as the wrong name next to the number.
      The owner then read the host's "YOU P1  P2 1 ms" the same way (2026-12-09, `moki/host-ping-label`): with one
      guest the host now shows "YOU P1  1 ms" like the guest; the "P2"/"P3" names stay only with two or more guests.
    - Guests' event portrait: done in Protocol 35 (next entries).
    - SicksSens3's 2026-11-30 lobby work removed by #14 (2.0.0 baseline): see the next entry.
  - **Road messages like the host's (2026-12-09):** on `moki/road-message-icons` (Protocol 36, RoadHud lines).
    - The host's message lines are `_btn_blurb` buttons over `_charblurbs` records (0x110 bytes from 0x8ce8f8 by the
      button's +4): character id +0, typed label +4, whole text +0x7c, types-in flag +0xf8, slide counter +0xfc,
      head bob +0x100, icon +0x108. The line's picture is its +0xe8: `_draw_double` 0x4b6a50 (icon and face),
      `_draw_event_icon` 0x4b5150 (icon), `_draw_character_head` 0x4b6a10 (face). The text's colour is the icon's
      (`_game_icon_clr_turtle` 0x456020) or, with no icon, the character's (`_char_text_clr` 0x4b6b10, by slot id).
    - Each Line now carries the icon, the character id, the whole text and the types-in flag; the HUD the line
      height. The guest fills that character's slot (same id, so the same colour) and a blurb record for the
      moment it draws, calls the game's picture handler and colour routines, then puts both back.
    - Animation, on the guest's own frame count (`_mad_ticks`): a new line slides in from the right over 15 frames
      (+0x18 = screen width * t^4 - 32 * scale * t * sin(30 T deg), t = T/15), the rows rise from a line height
      below ((G/15)^5), and a typing line shows a blinking cursor (0xe7/0xe8), then a character a frame. Values
      read from `_btn_blurb` / `_team_update_blurbs`.
    - The records are packed now: a padding byte the host left unset made guests reject the HUD.
    - Bench: same faces, icons, colours and text positions (the best-matched host/guest pair lines up to the
      pixel); the guest's per-frame log shows the slide (960 px to 0, an 11 px overshoot) and the rise.
  - **Event picture for guests (2026-12-09):** on `moki/event-portrait` (Protocol 35, VoteIcon).
    - The game's event scripts set the picture beside an event's text (cyoa-set-char-icon / cyoa-set-image-icon);
      the event's layout (`_layout_more`, 0x43351c) puts it on the text button: draw handler at +0xe8
      (`_draw_character` 0x433360 or `_draw_event_card` 0x433140), the character's slot or card sprite at +0x114.
      The globals the setters write (0xa61834 / 0xa61844) no longer hold it by the time the ballot opens, so the
      host reads the button. The layout comes a frame or so after the ballot opens: the host sends VoteIcon once the
      event's title button (action 0x432e90, made in the same layout) is there, or "no picture" after a second.
    - VoteIcon (`drvote::Icon`): a character's look (checked like a seat's), a pet body (bank 1-2), or a card
      (a sprite of the installed content, with its colour), plus the icon hint. Host to guests only; resent on
      reconnect. The guest shows an event once it has the text and the picture, and draws it with the game's own
      setters (a character in spare slot 236, kept and put back when the event closes).
    - Bench (`endgame_bench.ps1 -KillAt 99000 -AllAt 99500`): the run's opening event shows the same survivor
      beside the same indented text on both screens; the next event (no picture) shows and votes as before.
      A location event (Hotel in Quiet Town) shows the same survivor on both too. Not seen in a bench yet: a card
      picture or a pet's. Each ballot opened with no buttons on screen and was laid out ~160 ms later.
    - Seen once (not from this): after the host's OK on a location event, the forecast seemed to be added to the
      same event after the ballot, so a guest went on without it. Not so on 2.6.0 (2026-12-09, bench forecast1,
      `DRTC_TEST_VOTE_LOG`): every location event (`locationlogic.df` `zforecast`, called in the event's own body
      before its choices: the hotels, cities, stores, cabins) has the forecast in its text when its ballot opens,
      and the guest's panel shows SWARM SIZE, AGGRESSION and CURRENT TIME as the host's does (Quiet Factory). The
      guest's copy is 6 bytes shorter (297 vs 291: bytes `clean` drops); the colours and lines match.
    - `DRTC_TEST_VOTE_LOG` (tests only, either side): logs the event panel whenever it changes: modal, title, text
      length and its last 60 bytes, choice count, the chosen countdown, the host's ballot or the guest's prompt.
  - **GAME MODE, READY UP, MODS restored (owner, 2026-12-08):** #51 (Protocol 34). GAME MODE was taken out in #52
    (owner, 2026-12-09: "I do not like game mode change") and put back the same day at the owner's request
    (`moki/game-mode-back`, no protocol change).
    - GAME MODE (was START GAME): the game's own modes (`gamedef{ modedefs }`: count 0x7d1980, 0x138-byte entries
      from 0x7ceda0, +0x130 locked, marked " (LOCKED)"), the pick in 0xa3f6b8 (the setup screen starts with it).
      Alone, picking starts the run; in a lobby the host's pick only sets it ("Game mode: X. Ready up to start.");
      a guest's click says the host picks. party.df `dr-mode-screen`; script ops 60 (pick n), 61 (count), 62 (ready
      toggle), labels 9 (mode n), 10 (the picked one).
    - Bench when put back (L1, `town_bench.ps1 -TownAt 0`, host evals `dr-mode-screen`, `1 60 dr-party-action
      drop`, then `0 62 dr-party-action drop` on both): GAME MODE on both titles, the host's panel lists the modes
      (locked ones marked), "Game mode: Familiar Characters Mode. Ready up to start.", READY on both cards, the
      5 s countdown, then the host's setup screens and "HOST IS SETTING UP THE RUN" on the guest.
    - Alone (`two_copies.ps1 -NoHost`, host evals `dr-mode-screen`, `1 60 dr-party-action drop`, then `!close`):
      "Starting: Familiar Characters Mode" and the game's setup screen (New Game / Custom Characters) a moment
      later. The run starts only once the panel is closed (a real click closes it; an eval of the pick alone, or
      `dr-close` from an eval, leaves it open). Not checked: a guest pressing GAME MODE (it only says the host
      picks) and the setup's own mode list starting on the pick (keys sent to an unfocused copy didn't press
      through setup); click through both in the two-PC test.
    - READY UP (`ready_up.h`): a fourth button in the lobby row (READY UP / READY!), READY on a ready player's
      card; everyone ready -> 5 s countdown with EVERYONE'S READY on every screen -> the host's START GAME path
      (the game's setup screens; guests get "host is setting up"). Guests send ReadyUp (1 byte), the host
      ReadyState (mask <= 15, seconds <= 5), both checked; Protocol 34 (33 was never released).
    - Button order (owner, 2026-12-09, `moki/lobby-button-order`, no protocol change): with READY UP showing, the row
      is READY UP, OPEN LOBBY, INVITE FRIENDS, LEAVE LOBBY (ready up where invite friends was, invite friends where
      leave lobby was, leave lobby where ready up was). Without it (no lobby, or in a run) the old order stays.
      Checked in bench shots of the host's and a guest's lobby.
    - MODS: EXTRA says "Mod menus, community links, and game credits." and has MODS: "Installed mod menus." with
      CHEATS, or "No mod menus are enabled." (CHEATS moved there from EXTRA).
    - Bench: `town_bench.ps1 -TownAt 0 -P1Eval ... -P2Eval ...` (DRTC_TEST_EVAL; "!close" closes the open panel).
      The bench copy (`zombie-corpse-bench`) loads its own `Online Mod/overlay` scripts: copy the built overlay
      and `overlay-manifest.json` there first, or script changes don't show.
    - Later (owner): FRIEND CODES (INVITE, COPY / REFRESH / JOIN WITH FRIEND CODE), LEAVE THE PARTY, clearer
      join errors (Steam's refusal reason: "it no longer exists", "needs an invite or friend", "you blocked
      them"), RESTART RUN when everyone's down. Sick's versions: efc4bfc, d695008, 539ab91, 77e8965.
    - Not restored: bots in buddy seats (REMOVE BOT).
  - **Pickup prompt (owner's bench, 2026-12-08):** the host shows the name of the item at the survivor's feet
    (e.g. "Spatula"); a guest standing on one shows nothing.
    - Found (2026-12-09): it is a float text, not HUD or script. `_human_update` calls `_check_for_weapon`
      (0x45e830) for every survivor. When a player's survivor (slots 0x9e20e8..0x9e20f4) stands still on a weapon,
      it does two things: `_thing_show_icon` (0x45a8d0), and `_thing_report_ex` (0x44f8c0), which goes through
      `_float_text_ex` (0x44f720). That makes a particle with update `_game_update_float_text` (0x446e50), hung on
      the weapon's +0x88. So the host makes the label for a guest's survivor too.
    - Guests get no particles but blood from the world mirror, so no float text reaches them: pickup names, the
      `_human_report_*` lines (health, ammo, fuel), `_human_say`, `_thing_say`.
    - Done for the pickup prompt (2026-12-09, `moki/float-text`, Protocol 41), without a new message: a lying
      weapon's actor now carries its weapon type (`weapon`, 1..1025, only when `_check_for_weapon` would offer it:
      bytes 0x11 and 0xe0 and word 0x25e clear), and the guest works the prompt out itself each frame
      (`pickup::draw` in mission_game.h), as the game does: a weapon 10 px or less across, 10 above to 15 below a
      player's survivor gets the hand icon (sprite particles base + 0x33 turned 180, 16 up, bobbing 2 + 2 sin(16 ticks));
      while the survivor stands still, the weapon's name (weapon info +0, 15 ticks, renewed each tick) over it, 20 up,
      rising 16 (10/(10+t))^3 as it runs out once the survivor moves off; both in the player's cursor colour
      (`_cursor_colour` 0x4319c0). The name goes through the game's own float text draw (0x44a520) on a local
      particle, so the shadow, outline and font are the game's. Bench (`54000:: qa-drop WEAPON_BASESWORD weapon
      .thing@ lt-to-thing ; ' qa-drop foreach-team-char`): "Bonesword" and the arrow over it on both screens.
    - Still different: the game skips the name while that survivor has its own float text (human +0x88, e.g. a
      "BUAF!" in a fight) and reads its movement (0x16c/0x170) rather than its feet; the guest shows the name then.
    - The other lines over things (2026-12-09, `moki/float-texts`, Protocol 42, `float_text.h`): the host hooks the
      16 callers of `_thing_report_ex` but the pickup prompt (`_thing_report`, `_thing_say`, health x2, fuel, ammo,
      the weapon switched to x2, `_human_do_anim` x4, the four thing-report script words) and, at its next send tick
      (`send_floats`, once the caller has coloured it), sends FloatText to each guest whose published room has the
      thing: actor id and generation, room, the line (printable ASCII, at most 47; the game's colour codes dropped),
      instant or typed, its ticks, its colour, and its lift (20, or a survivor's head sprite's +0xe). The same line on
      the same thing within 10 ticks isn't sent again. The guest keeps one per thing, draws it over its replica with
      the game's float text draw, typed a letter every other tick and rising as 0x446e50 does. Bench (`.report` on
      every team member from a host eval): both lines on both screens, typed in, over each survivor's head.
      The EXIT marker draws over the lines on the host (seen 2026-12-09 in a real top exit: "KHAA[EXIT]AAN!!"). #63
      wrongly moved the guest's marker under them, guessing it was an older particle; `moki/exit-over-lines` puts it
      back after the lines, as before #63.
    - **Varied lines (owner, 2026-12-09, `moki/varied-lines`, no protocol change):** survivors drawing from the same
      pool shouldn't say the same thing. The shared pools are a dying survivor's last words
      (`random-death-phrase`, `mission{ }` in mission-events-human.df), a bitten survivor's shield-of-hope lines
      (`shieldofhope-phrase`) and a wrestler's slam names (`slamname`, `statmod{ }` in charstatmods.df). The
      fencer/Carl/Lnk/anime sayings belong to one special character each, and the cold-steel and stamp sayings
      already deal from shuffle bags. Script edits rename each pick word `<word>-pick` and define `<word>` as
      `['] <word>-pick dr-varied` (base.df, after `rndpicks`): pick again, up to 8 times, while `dr-line-fresh?`
      says the line was said lately. `dr-line-fresh?` is a defer (`drop 1` offline). The DLL binds it to a native
      (`line_vary.h`) that, on the host of an online party only, remembers the last 8 lines for 60 s; on a guest or
      solo it accepts every line, so the game picks as before. Bench (`DRTC_TEST_LINE_LOG=1` on the host; top-level
      evals need `mission{ }` / `statmod{ }` around those words): both survivors' last words differ on both
      screens; 60 death lines then 30 slam names in a row, 80 picked again, none repeated within 8.
    - The other float texts (looked up 2026-12-09, by scanning every `call` in .text):
      - `_game_float_text` (0x44f7d0) has two callers only: `_human_say` (0x45b3a0) and `_human_float_angst`.
      - `_human_say` and `_thing_message` (0x44f820) have no direct callers: nothing to send unless a pointer to
        them turns up.
      - `_human_float_angst` (0x45be10; from `_game_update_things` 0x457481, `_human_grapple` 0x45d869 and
        `_human_do_grappled` 0x45f915, each after `_chara_ugh`) throws a single font glyph (0x92, or 0x93 in a grapple)
        off the survivor: 30 ticks, 8 px up, a random push across (`_frnd` ±0.5) and 0.5 up, in red (1, 0.25, 0.25 at
        +0x84..+0x8c). It isn't over a thing and its letter isn't printable ASCII, so FloatText doesn't carry it.
        Done on `moki/guest-pain-glyph` (Protocol 45, 2026-12-09): the three calls go through `host_angst`, which
        notes the survivor, glyph and push from the particle it returns (+0x14/+0x18 where, +0x20 the push); the host
        sends a `PainGlyph` record (21 bytes) to the guests in that room. The guest throws it from where it draws the
        survivor that frame (feet less 8 px; the host's point if it isn't drawn) and moves it as 0x41ed20 does: the
        push across and 0.625 up a tick (0x44f720 starts it at -0.125; the angst adds -0.5), 30 ticks, in
        (1, 0.25, 0.25). The game update caller (0x457481) is the burn tick: three flames, 1 hurt, the glyph.
        Bench (`endgame_bench.ps1 -KillAt 90000 -AllAt 90000 -ExtraEval '53000:400 player .burning!'`, both sides
        `DRTC_TEST_GLYPH_LOG=1`): 30-odd glyphs (0x92 burning, 0x93 grappled), each started within 0.3 px of the
        host's point. Checked again with `DRTC_TEST_GLYPH_HOLD=1` on both sides (tests only: each glyph stays 5 s,
        still, where its path ends): the guest draws the same red `!` above the survivor's head as the host. In
        play each glyph lasts half a second and starts mid-body. The owner's screenshot of that run (2026-12-09)
        also showed a white figure over the survivor and a red ring on the host, yellow on the guest. Found with
        `DRTC_TEST_PARTICLE_DUMP=1` (host, tests only: the live particles within 48 px of each player's survivor, twice
        a second; pool 1024 x 0xe8 at 0x6e3de0, live while +0xd4 is set, sprite +0x78, draw +0xd8, timer +0xbc, rgb
        +0x84):
        - the white figure is the game's **exit hint**: in `_human_update` (0x4674xx-0x467718) a survivor within 24 px
          of a room edge that can be left (the room's edge flags, bytes +0x44..+0x4b) gets a particle each tick
          (0x45a8d0, draw 0x45a5f0), sprite base + 0x72 + (tick >> 4 & 1) (11341/11342, so it blinks), 16 px from the
          survivor toward that edge, bobbing 4 px. The guest already draws the hint for its own survivor in
          `draw_room_exit`, using the shown room's exit edges and its survivor's position. Each player sees their
          own hint.
        - the dark smoke puffs are a fire damage effect, including the last burn tick when the fire goes out.
          Protocol 46 sends the burst (see above).
        - the ring's yellow/orange blink stays in phase on host and guest (zoomed glyph7 frames).
        - a white dog near the car (a team follower, glyph7 only) wasn't drawn on the guest: drawn with no
          alpha and no foot offset; fixed with Protocol 52 (see "Pets on guests").
        Not drawn on the guest: the host's light at the
        point (+0x58/+0x64 ask the draw to multiply by it; it is 1 in a lit room).
      - The other `_float_text_ex` (0x44f720) callers are the editor's preview and buttons: not in a run.
  - **Burning things:** done in Protocol 43 (`moki/guest-flames`, the section at the top).
    - Bench: the `fire`, `flames` and `try2burn` script words (`_word_fire` 0x4a4470, `_word_flames` 0x4a4440,
      `_word_try2burn` 0x4a43b0) can set a survivor alight from a host eval.
  - **Exit arrow, real check:** the owner saw a top-exit arrow pointing down. That matches the bug before #43 and the
    forced bottom-edge test (`DRTC_TEST_EXIT_EDGE=2` while standing at the top). Since #43 the guest turns the arrow
    with the same arguments as `_exit_draw`. Check a real top exit in the two-PC test (an open map, e.g. the unlock
    area, not random bench locations).
  - **Host's idle animation (owner, 2026-12-08):** the guest didn't see the host's player breathe. Fixed on
    `moki/guest-idle-anim` (no protocol change). The survivor draw computes the breathing in `_human_breath`
    (0x45c600): -0.5 + 0.5 sin of ticks * (1 + character +0x13c) * 5 (x2 when tired) + 123 * the thing's word `+0x7c`,
    on the update counter `0x7cba40`, which never moves on a guest (the same cause as the exit arrows before p33). The
    guest now draws survivors with that counter set to its own 60 Hz clock and puts it back after (this also moves
    `_human_skin_colour` 0x45c898, the only other reader in the draw). `+0x7c` is a random word per thing on the host
    (only the breathing reads it in the draw) and isn't sent, so the guest gives each body its own fixed one.
    Bench (3 copies, guests still): the guests' counter stayed at one value all run (1365, 1268); the host's survivors
    breathe 0.84 times a second, and both guests now draw the host's survivor at 0.83 over the same range (-1..0).
    The anim log has a `breath` event per survivor on both sides. Breathing phase is the guest's own, not the host's.
  - **Car idle bounce missing on guests (owner, 2026-12-08):** a parked car with its engine running bounces on the
    host, not on the guest. The guest copies only the shake at 0x4bc180, which is zero when the car isn't moving
    (k = s/(s+1)). 0x4bc180 starts mid-function: read the code before it (and the car's update) for what moves
    an idling car, e.g. the engine state the anim log calls `engine208`.
    - Checked (2026-12-09): 0x4bc180 is the car's draw case in `_item_vehicle_action` (0x4bba60). The guest
      already ports it exactly: `car_shake` (k = s/(s+1)), and `car_wheel_frame` (int((5 vx + odometer 0x228) x 20)
      mod 20 <= 9, which also picks the body's sprite).
    - So an idle bounce has to come from an input the guest gets rounded: the angle 0x44 is sent in whole degrees,
      the speed in hundredths (`encode_car_speed`).
    - Found (2026-12-09, `moki/flash-shake`, no protocol change): the bounce isn't in the car's draw but in
      `_game_draw_things` (0x44b030), which moves every thing by its int8 0x190 before drawing it: above 0, across by
      2 sin(60 x 0x190 degrees) (a hurt survivor, resident or zombie shakes every tick); below 0, by the same along
      the thing's (0x194, 0x198), or up when that is (0, 0). Only the script word `shudderxy` writes 0x194/0x198, and
      no script uses it on the car, so the car goes up and down. Its shudder comes from car-logic.df: -3 every 4 ticks
      while the engine revs (car-go), -30 when it starts, -2 per start attempt, +2 on a honk. The guest had none of
      this; `flash_shake` now applies it to the car (both signs) and to survivors, residents and zombies (above 0).
      Not applied: a survivor's swing flash (-8) and a zombie's attack opening (-5..-1), which move along a vector the
      guest doesn't get. Bench (`62000:60 player .shudder!`): the host's survivor on the guest's frames went 330, 337,
      334, 337 px (+-1.7 game px at 2x) for a second, then back to 334. The car isn't benched: the bench's location
      (the Rail Yard) has no car (`mission.vehicle@ .pos!` moved nothing); check a parked, revving car in the
      two-PC test.
  - Bench notes: the bench's fake Steam passes `SteamAPI_Init` to the real DLL, so Steam must be running ("Steam is
    not initialized" otherwise). `DRTC_TEST_ZOMBIE_LOG=1` logs each prop once on both sides (sprite, offsets, tint,
    scale); the host's autopick picks a random location, so rerun until the guest's log has a `step 1`/`2` car line.
- **Hit pause** for teammates and residents: carries the host's contact freeze as of Protocol 55 (see above).
- **Residents and pets** have their draw layer with Protocol 57, their hit flash with Protocol 33, and their falls with Protocol 51.
- **Zombie falls** were 5-9 of 27 frames: the tilt only arrives at the scene rate. Since `moki/zombie-fall-blend`
  (2026-12-09, no protocol change) the guest blends the tilt between the two scenes either side of its drawn time
  (`ActorAnimClock::tilt_at`; scenes over 250 ms apart are not blended). Bench (`endgame_bench.ps1 -Seconds 130
  -KillAt 900000 -AllAt 900000`, guest `DRTC_TEST_GUEST_WALK=1500`, `DRTC_TEST_GUEST_MELEE=1`, both
  `DRTC_TEST_ANIM_LOG=1`, then `anim_compare.py`): 5 of 5 falls drawn, 16 poses of 27 ticks (median), starting
  3 ms from the body. A script `.kill` on zombies doesn't make them fall (no tilt logged): bench falls need hits.
- **Hit pause, found (2026-12-09):** a landed swing sets the attacker's freeze byte `0x27e` to 5 (0x465482, after
  `_human_attack_hit` 0x4649a0 returns a hit at countdown 4); `_game_update_things` (0x456b69) skips a thing's
  update while it counts down, so the swing countdown 0x22c stops for 5 ticks. The hit test is the sweep 0x460260,
  which hands each thing near the swing to the callback 0x459d90 (via 0x44d580). The player's own hit also shakes
  the screen (0x448650 with 2.0, 0.8). For the guest's own swing it would have to run that test on the zombies it
  draws; the host's word comes too late (the hit lands 10 ticks in).
- **Hit pause, own swing (2026-12-10, `moki/hit-pause`, Protocol 50):** the guest runs the game's hit test
  (`guestanim::swing_lands`) on its own melee swing at countdown 4 and holds the drawn swing (and its predicted
  cooldown) 5 ticks on a strike, as the host's freeze byte does. The test, from the disassembly and checked against
  the host's own sweep (`DRTC_TEST_HIT_LOG`, tests only: each survivor's last sweep, its centre, radius, walls
  and the thing it took): reach `_weapon_reach` 0x4bea30 (16 unarmed), h = reach/2, centre = attacker +
  (reach - h) along 0x164 (0x41d370, 0 up the screen); a thing with half size w = 0xac, hh = 0xb0 is taken when
  hh is 0 and it is within h + w of the centre, else within h + w across and h + hh up and down (0x447b30); walls
  at 8 px steps toward 1.5 x (reach - h) (0x47d930 and `_is_pos_solid`). A wall strike pauses too (0x464a8b).
  - Zombies are 6 px (0xac, 0xb0 0). About a third of the host's holds were props (furniture: 16 x 12), so
    Protocol 50 sends an ordinary prop's box in seat (half width, half pixels) and aim_angle (half height, tenths)
    when the sweep's callback (0x459d90) would take it: layer byte 0xb, words 0xa, 0x54 and 0x202, bytes 0x279 and
    0x27a all clear. The guest tests zombies where the newest scene has them (the host's test runs a round trip
    later, strikes land 15-18 px out with reach 22-24), props where they are drawn.
  - Bench (`endgame_bench.ps1 -Seconds 130 -KillAt 900000 -AllAt 900000`, guest `DRTC_TEST_GUEST_WALK=1500`,
    `DRTC_TEST_GUEST_MELEE=1`, both `DRTC_TEST_ANIM_LOG=1`, host `DRTC_TEST_HIT_LOG=1`): 36 of 36 guest
    swings matched the host's (8 held: 5 zombies, 3 props); the guest's held swings drew 303-332 ms, the host's
    304-331, plain ones ~235 on both.
  - Left out: weapons whose window spans countdown 3 too (weapon byte 0xfc: a second test), the weapon's random
    miss (float 0xb8), a wrecked car's draw offset (x is sent moved by +0x24c), and the host's screen shake on its
    own hit (0x448650 with 2.0, 0.8; the guest has no screen shake yet).
- **Armed melee and ranged** were exercised in the Yall-Mart bench (see guest ranged recoil above). The predicted
  melee cooldown still uses the approximate values below. Both weapons await the real two-PC check.
- No real two-PC Steam test yet (no testers available). Don't ship before one.

## Guest animations: measured (Moki, 2026-12-08, `moki/anim-measure`, no protocol change)

New test switch `DRTC_TEST_ANIM_LOG` (`src/online/anim_log.h`) and `tools/anim_compare.py` (see AGENTS.md, Testing).
Baseline on main (p32), 3 copies (host + 2 walking, swinging guests), 120 s each, guest copies with fake lag. The logs
line up to within 0.2 px of where each body is drawn. Each guest's figures (both guests agree):

| | 0 ms | 150 ms (30 jitter, 2% loss) | 250 ms (30, 2%) |
|---|---|---|---|
| body drawn behind the host | 50 ms | 250 ms | 350 ms |
| zombie legs: guest leg changes / host's | 0.03 | 0.02 | 0.03 |
| zombie leg frame (0x152) matches the host | 35% | 31% | 32% |
| zombie flop (0x239) values never drawn | 95% | 95% | 95% |
| zombie attacks drawn / host | 245/409 | 113/205 | 60/142 |
| zombie attack starts vs its body | -15 ms | -24 ms | -39 ms |
| zombie hit flash: frames drawn / native | 3/9 | 3/9 | 3/9 |
| zombie fall: frames drawn / native ticks | 5/27 | 5/27 | 7.5/61 |
| teammate swing starts vs its body | (unarmed) | -39 ms | -42 ms |
| teammate swing: frames drawn / native ticks | (unarmed) | 3/19 | 3/14 |
| teammate swing direction error (0x164) | (unarmed) | 126° | 122° |
| resident/pet hit flashes drawn | 0/27 | 0/42 | 0/17 |
| guest's own swing: press to first frame | (unarmed) | 16 ms | 17 ms |

What this means (each one checked against the raw rows):
- **Zombie legs barely move on guests.** p32 sends `t[0x153]&1` (the turn byte) as the step; the native leg frame
  `0x152` changes ~30x more often. The flop `0x239` is almost never drawn.
- **Short animations are cut down and early.** Hit flashes show 3 of 9 frames, falls 5 of 27, teammate swings 3 of
  14-19; zombie attacks are missed 40-58% of the time. Everything that comes from the newest packet starts
  15-50 ms *before* the drawn body gets there (the body is played back late, the animation is not).
- **Teammates swing the wrong way.** The host sends `0x158` (the walking direction on the bench: 0/90/180/270) and the
  guest writes it into `0x158`, `0x15c` and `0x164`; the native swing reads `0x164`, which on the host is a different
  angle. The guest's swing shape is its own sine on `0x218`/`0x21c`, not `_human_do_swing_anim` (0x464c00).
- **Punches are never drawn**: with no weapon the guest draws no swing at all, for teammates and for its own survivor
  (0 of 109 own punches, 0 of 41 teammate punches in the 0 ms run).
- **Residents and pets never flash when hit**, and `turn153`/`state23a` never match for them (p32 doesn't send them).
- What works: facing (~100%), zombie turn (99.7%), zombie arm direction (0.5° error), survivor walk-cycle rate
  (~1.0), the guest's own swing (one frame after the press, when armed), body positions.

Bench note: building `tests/fake_steam` with zig instead of llvm-mingw works, but zig's linker writes the `.def`
forwarders as `_steam_api_real.X`, so the game exits with 0xc0000135 (DLL not found). Rewrite them to
`steam_api_real.X` in the built DLL (or use llvm-mingw as `build.sh` does).

## For Moki: what we did 2026-12-05/06, and what's still needed

**Live then: 2.4.1 (Protocol 32, `p32`); now 2.5.0 (`p43`), see the top.** Main is p43, so **the next protocol bump is 44.** Pull main before starting.

Done and released (2.1.0 -> 2.4.1), all built on your 0.6.0-preview.1 (P29 stage 1):
- 2.1.0: your P29 stage 1 + guests no longer draw survivors inside the car.
- 2.2.0 (p30): guests get in/out of the car on their own (Use near the car; their own car menu; players no longer
  follow the leader in/out, bots still do).
- 2.3.0 (p31): guest zombies fall dead / attack (arms) / flash when hit (zombie-only Actor fields: tilt, attack
  timer, arm angle, flash, wobble bits); guest draws things depth-sorted by y; car wheels on the guest; our own
  1.3.x vote art back (spray tags + d20; please keep it, not the lettered tags); lobby tags on the card's 3/4 line;
  dialog/vote text keeps the font's picture glyphs (bytes 128-255); guest road view at the host's height without
  title menus; a "HOST IS SETTING UP THE RUN" screen with character pick while the host is in the start menus.
- 2.4.0 (p32): guests see the host's road HUD (RoadHud message): fuel/speed gauges (the game's own 0x4b15b0 /
  0x4b13d0), supplies row, road messages, portraits with health hearts and morale faces (0x4b1bb0, drawn from
  char slot 255).
- 2.4.1: fix for a ghost copy of the vote buttons on the guest's road vote.
- Tested: P2 picks up weapons (Use), food/gas (automatic), switches weapons, doors, car.
- Bench tools (see AGENTS.md): bad connection (`DRTC_FAKE_LAG_MS`/`JITTER_MS`/`LOSS_PCT`), door round-trip walker
  (`DRTC_TEST_GUEST_DOOR`) + timings (`DRTC_TEST_DOOR_LOG`), item drops/logs, zombie/HUD field logs, guest votes.

Still needed:
1. **Your door code, on lag** (found with your P2 checklist at 150 ms lag): after each guest-first crossing the
   guest's view flips back to the source room for ~120 ms (log: guest-first 0->1 at +0, host moves P2 at +220,
   guest view 1->0 "host scene" at +300, back to 1 at +420) -- looks like the speculative lease ends before
   `replica.shown` reaches the destination. In that window the destination also shows terrain only: no zombies, no car.
   Confirmed on Protocol 52 with 150 ms in both directions (door10): 31 of 32 authoritative
   crossings flickered back to the source at about 300 ms, then returned on the host's destination
   scene. The guest now sizes the pending lease from the existing heartbeat round trip plus time
   for the host to apply the input and reply, bounded to 300–1,000 ms. Acknowledged refusals and
   confirmed rooms still settle through the existing motion and scene handlers. No wire change.
   The pinned Rest Stop run (door17, 150 ms each way) confirmed 46 crossings in 283–433 ms without
   flipping back after a host crossing. One prediction returned to the source when the host never
   crossed. The door log now shows the lease duration and the reason a prediction ends.
   - The door code has had rounds since this note (speculative leases, chained returns, `expire_speculation`).
   - The view-lag harness that forced rapid returns (`tests/view_lag_qa.h`, `DRTC_QA_RAPID_RETURN`) exists only in
     the pre-shared-checkout backup, not in this repo.
   - `endgame_bench.ps1` with `DRTC_TEST_GUEST_DOOR` walked the guest to the hotel's exit (the leave vote), not
     through a door. The walker now leaves the door the survivors arrived by alone (within 64 px of where the
     guest's survivor first stood outside the car), prefers sites flagged `DoorEnterable`, waits while in the car,
     and logs each new target ("test: door walk target ... enterable ... sites ...").
   - The 1 ms ping with `2:DRTC_FAKE_LAG_MS=150` says nothing: the fake Steam's `GetConnectionRealTimeStatus`
     always reports a ping of 1. The lag itself is applied to every received message.
   - Forcing a location: host evals `21000:cyoa{ ' inner5-cyoa cyoa! }|25000:cyoa{ ' inner5-cyoa cyoa! }` (House on
     the Road; the second covers the game's intro racing the first) gave an indoor start in 2 of 3 runs. There the
     nearest inside doors in the guest's window weren't enterable (a closed door, `can_enter_link`), so the guest
     pressed against the wall and never crossed (bench door6), and the house's zombies ended the run by ~95 s.
     Next: a location whose start room has an open passage (link type 15) in reach, or a walker that opens doors
     the way a player does.
2. **Not yet tested** from your list: signs at a parking lot/store vs the host, and a siege.
3. **Guest road view, car and scenery:** the car is the host's now (Protocol 37, below); the scenery is still the
   title road's own. Findings:
   the road scene is one 0xfb8-byte block (*0x79db80 == *0x79db84, mostly zeros, no pointers), plus globals
   (0x79db64-0x79db7c, 0x86c93c/40, 0xa102f8-0xa10344 car block: variant = 0xa102fc&3, 0x9d6280.. tint/fog).
   Scenery layers: 0x434430 (register args: eax = layer, edx = y; order 3,4,5,0,6,1,7) and ground 0x4343f0.
   Copying the block + globals and calling the whole road renderer 0x434800 on a guest showed the host's
   scenery once, then crashed the guest -- don't call 0x434800 on a guest. Plan: draw only the layers + the car
   sprites from host-sent data.
   - The guest's road no longer jumps (2026-12-09, `moki/road-drift`): the raise (0.47 of the window height) only
     applied on the title screens outside panels, while the guest's event screen (0x4d1344) draws the same scenery
     unraised, so the road dropped under every event panel and vote and jumped back after. Now the raise wraps the
     scenery's own call (`_game_title_render` from 0x47c85a) and draws its batched sprites (0x47c7d0) inside it, and
     under a panel or vote the guest draws no scenery: black, as the host's screen is.
   - The host's car (2026-12-09, `moki/road-car`, Protocol 37): the road on the title is the online runtime's
     title road (0x4512c0 jumps to its code in `.drmod`, 0xab2d00), which copies its own picks into the road
     globals and runs a copy of the road renderer: car type 0xab0c80 -> 0xa102f8 (1-30, rnd 30 + 1), variant
     0xab0c84 -> 0xa102fc (0-3), theme 0xab0c88 -> 0x9d62ac (0-4), light row *0xab0c8c of a nine-scale table at
     0xab1ca0 -> 0x9d62d0, lit flag 0x9d62b4 = 1. RoadHud now carries the host's car type, variant & 3 and its
     nine scales (all 1.0 while the host's 0x9d62b4 is clear: the road screen skips them then, and copying the
     zeros made the guest's car a black shape). The guest puts them in the title road's picks for the moment it
     draws (code bytes checked first), then puts its own back. Bench: same car model and frame on both drives.
   - Scenery next: the title road builds its own layer block (0xab0ca0, 0xfb8 bytes, via [0xab0b80](0xab0c80,
     mode)) from its theme; the host's block (*0x79db80) changes as it drives (250-300 non-zero bytes), so
     matching it means sending it (chunked) or setting the theme and regenerating (mode 4 after a pick?).
   - Road height (2026-12-09, moki/road-match, Protocol 38): the 0.47 raise is gone. The title road is a copy of
     the road screen with three framing changes (x1.05 zoom at 0xab2e73, line max(scaled_h - 150, 0) at 0xab1d68/73,
     no cap of 32: nops at 0xab1d99); the guest points those instructions at the host's constants (0x4d44d0 .5,
     0x4d44f0 80, the cap's bytes from 0x434889) for the moment it draws, so the road is the host's height at any
     window size (bench: same car line on both drives at 640x427). Another runtime keeps the old 0.47 raise.
   - Backdrop (Protocol 38): RoadHud.backdrop is 1 while the host renders a road screen (also behind its road
     panels: the event screen draws the road under them) and goes 0 300 ms after it stops (a location). Under a
     panel the guest draws the road only while it's 1, so a location event no longer shows road scenery behind it.
   - Event pictures (same branch): the card's colour and hint were read 16 bytes off (0xa61838/0xa61848; the runtime's
     prog.exe keeps them at 0xa61848/0xa61858), so a card picture reached guests black. Now read from the setters.
   - Scenery set (same branch, Protocol 38 theme): each layer of the road block (*0x79db80 on the host, 0xab0ca0 for the
     title road; eight layers of 0x190 bytes: sixteen 0x18-byte tiles {sprite, x, y, angle, flags}, sprite base +0x180,
     theme stride +0x184, parallax factor +0x18c) draws sprite = tile + base + theme 0x9d62ac x stride
     (_draw_road_layer 0x434430). Both blocks have the same bases and strides, so the guest takes the host's theme
     into the title road's pick (0xab0c88) and its scenery is the host's kind (bench: the purple city on both). The
     tiles' order and the trip position stay the guest's own; matching those needs the host's tiles (~70 non-zero
     dwords) and trip position (0x79db70) sent, and the title road's clock offset (0xab2ca0) set to follow it.
   - Rain (2026-12-09, moki/road-rain, Protocol 39): RoadHud.weather is the host's 0x9d62b0 x 1000 (±10000; a drizzle
     under 0.0005 sends ±1, never 0). The title road clears the weather with an immediate (0xab2e1d); the guest
     writes the host's there for the moment it draws, so the road darkens as the host's does. The road's drops are
     its own (spawn 0x435170, layer 4, update 0x435510 reads speed 0xa10308 and car 0xa102f8; 15 a frame from
     weather 1, ceil(15w) from 1/15, else one-in-int((2-w)x5)) and the copy had nops where the road screen draws
     particle layers 3 and 4 (0xab1eb6, 0xab2389); the guest puts the two calls to _particles_draw_ex back while it
     draws, spawns by the host's rule once per game frame with its own seed and the host's speed and car, and runs
     _particles_update (0x41f140; the title doesn't) until 180 frames after the rain stops. (The layer-0 drops
     0x445d30 belong to locations, not the road.) Bench (forced `4.0 weather!`): streaks on both copies, both drives.
     The event screen (0x4d1344) also shows the guest's HUD now while the host's road shows under it.
   - The host's road moves under event panels (2026-12-09, moki/road-moves-under-events, no protocol change): the
     event screens' update (0x433890) didn't run the road's, so the host's scenery, rain and car stood still under
     every panel while the guest's (the title road) kept moving. In a shared run the host now runs the road update's
     scenery stretch (0x4358c0 to 0x435816, entered through a stub with the update's frame; 0x435816 jumps to its
     epilogue for that call) and _particles_update after each event-screen tick. Locations still pause under panels.
     Bench (20 s vote, forced rain): the host's road edge changes every second under the panel; rain falls on both.
   - Road flash between panels (2026-12-09, moki/vote-gap, Protocol 40): the guest closed its panel at VoteClose and
     showed the road until the next VoteOpen (a follow-up page) or the location (the host's loadout screen 0x4d14fc
     and fade) while the host still showed its panel. RoadHud.away is 1 while the host's state isn't a road screen
     (0x4d1364/0x4d1374), sent the moment it changes (host_road_backdrop). After a VoteClose on the road while the
     host is away, the guest keeps its panel up (eventvote::lingering, the picture's slot still held) until the host
     is back on its road, the next page replaces it (_cyoa_start over an open panel, as the host's game does), the
     location starts (activity 1), or a minute passes. Bench: panel to panel and panel to location with no road in
     between on the guest; a road event still goes back to the road with the host. (The host's own game shows its
     road for a moment between a location vote and its next page; the guest does too.)
   - Still different: the tiles' order and trip position.
4. Road message lines: done in Protocol 36 (faces, icons, colours, slide-in, scroll, typing; see "Road messages" above).
5. Animations stage 2 is yours; the zombie fields above are already in (p31), so build on them.

**2.4.0 RELEASED 2026-12-06** (Protocol 32; zip sha256 9d05eb6a...): guests see the host's road HUD (RoadHud:
gauges via 0x4b15b0/0x4b13d0, supplies row, road messages, portraits via 0x4b1bb0 from char slot 255 with effective
morale). Also on main: bad-connection fake Steam, door walker/logs (#31). Moki's P2 test results sent (door flicker on
lag, no zombies/car in the guest-first window). NEXT: the host's car and scenery on the guest's road (the title's
attract scene picks its own); message line icons/slide-in. Moki: main is p32, his next bump is 33.

**2.3.0 RELEASED 2026-12-06** (Protocol 31; zip sha256 50d12e43...): guest zombie animations, car wheels,
depth-sorted guest draw, our vote art back, lobby tags on the card's 3/4 line, dialog picture glyphs, guest road
at the host's height without title menus, start waiting screen with character pick (#25, #26, #28). Tested: build
tests, bench screenshots for each, update 2.2.0 -> 2.3.0 on install_test, --verify-helpers, fresh install from the
live release. NEXT: the full road view for guests (see the plan below): 1 portrait row, 2 gauges + supplies,
3 road messages, 4 the host's car and scenery. Moki: main is p31; his next bump is 32.

**IN PROGRESS 2026-12-05 (main, unreleased; 2.3.0 packaged but not published: the release was blocked
pending the owner's OK).** Merged since 2.2.0: #25 guest animations (Protocol 31: zombies fall dead/attack/flash
via zombie-only fields, depth-sorted guest draw, car wheels), our 1.3.x vote art back (not DR2C-Online's
lettered tags), item/vote test switches; #26 lobby tag on the card's 3/4 line, dialog picture glyphs (bytes
128-255) kept, guest road: title menus hidden + scenery raised to the host's driving line (0.47).
NEXT, owner's picks: (1) a full road view for P2 = the host's car + scenery + HUD (portrait row with names,
fuel/speed gauges, road messages). Findings: a guest on the road stays in the title state (0x4d147c); calling
the road renderer 0x434800 there hangs/blacks the guest (it reads run-only globals: 0x4d44c0-0x4d4538,
0x9d62b0-0x9d62f0, 0xa102f8-0xa10344, 0x79db64-0x79db84, 0x86c93c/40). The title's background is its own
attract simulation (title render 0x47c7f0 -> 0x41f280 world draw, 0x475770 widgets). Plan: host sends a
RoadView message (car sprite/variant, scroll, time of day/region, fuel, speed, party portraits = seat
characters, recent road message lines with icons) and the guest draws it itself. (2) Start: P2 gets a waiting
screen ("host is setting up the run") with the option to pick their own character, while the host goes
through the start menus.

**2.2.0 RELEASED 2026-12-05** (#22, Protocol 30; zip sha256 27d674aa...): guests get in and out of the car
on their own (Use near the car; own car menu; players no longer follow the leader in/out). Tested: build tests,
bench (parking lot: 5 out/in cycles), update 2.1.0 -> 2.2.0 on install_test, --verify-helpers, fresh install from
the live release. Not yet tried by a real player on keyboard/controller. Moki told to use Protocol 31 next.
Owner's real game: fixed on 2026-12-05 (a Dec 1 edit to deathforth/events/common/UVULA.df failed the launcher's
content check; the edit is saved as Online Mod/UVULA.df.edited-dec1), now on 2.1.0 (NEW UPDATE offers 2.2.0).

**2.1.0 RELEASED 2026-12-05** (#16; zip sha256 621f512e...): DR2C-Online 0.6.0-preview.1 (Protocol 29 stage 1,
his 8387eca) plus our fix: guests no longer draw survivors inside the car (pose bit 0 on kind 1/4). Tested: build
tests, three road-bench runs to a location, update 2.0.0 -> 2.1.0 on install_test, --verify-helpers, fresh
install from the live release, a 2.0.0 copy shows NEW UPDATE. Known on the guest (sent to Moki, his stage 2):
dead zombies drawn standing, car without wheels / zombies over its roof, camera not clamped to the map edge.
Guests still have no car menu (1.3.x re-add list). P2 pickup not verified on the bench: needs a real play test.

**2.0.0 RELEASED 2026-12-05** (#14; zip sha256 f5b588bf...; the three usual assets). New baseline:
Faceshots/DR2C-Online 0.5.0 (Protocol 28, VersionText "27"), used with Faceshots' written permission
(their LICENSE at acc10bf; ours ships it as LICENSE-DR2C-Online.md), plus DRT's updater, version label, launcher
lock fixes and bench switches. Tested: two-copy bench to a location; install_test updated 1.3.x -> 2.0.0 by
Update Online.ps1 (file:// and the live release), --verify-helpers exit 0, install.ps1 fresh install from the
live release. Owner's PC: still 1.3.x (NEW UPDATE offers 2.0.0).
Next: re-add 1.3.x features one at a time, each tested (GAME MODE, bots in buddy seats, ready-up start, JOIN
WITH FRIEND CODE, per-player car menu, EXTRA's CHECK FOR UPDATES); swap AGENTS.md's "Test every step" text for
Moki's wording when he sends it; add the other contributor (branch + PR, owner approval). Moki's main is now at
8387eca (Protocol 29 stage 1 preview, "resume paused roads" in the bench) and he's on stage 2 (animations):
bring it in once it's stable. The lockstep repo port is planned but not started.

**2026-11-30 evening: v1.0.0 RELEASED** (github.com/SicksSens3/death-road-together/releases/tag/v1.0.0):
Online-Mod.zip, install.ps1, Install-Death-Road-Together.cmd (the one download: it fetches install.ps1 from
the newest release). Tested against real GitHub: the .cmd alone installed 1.0.0 on the owner's PC
(checksum OK, setup verified); an older copy saw v1.0.0 and showed the pulsing NEW UPDATE button.
Next releases: bump the version in `tools/package.py <version>`, `gh release create vX.Y.Z` with the same
three files (asset names without spaces). Owner's PC is on 1.0.0.
**1.1.0 released 2026-11-30** (protocol 20: guests draw the host's real world, particles, labels, clock,
faster controls; zip sha256 64d966ff...; test-installed into install_test first). Owner's PC: still 1.0.0
(NEW UPDATE will offer 1.1.0).
**1.2.0 released 2026-11-30** (protocol 21: per-player car menu, personal leaving, get in with use, guests
see the host's camera in the car, RESTART RUN, smoothing, clock; zip sha256 6b9deb06...; test-installed into
install_test first). Owner's PC: 1.0.0 (NEW UPDATE offers 1.2.0).
**1.3.0 released 2026-12-01** (protocol 22: moki's complete particle frames, version label, bots in buddy
seats, GAME MODE, ready-up starts (the host then confirms the game's own New Game / slot / START: a scripted
start, cyoa{ start-the-actual-game-here }, made the invite screen's buttons fire every half second), the bot
seat fix for guests). Not yet verified: the picked mode preselected on the setup screen, bots fighting in a
location, a guest's GET OUT from their car menu. The update check now logs why it found nothing (a release
is briefly incomplete right after publishing).

Guest view, round 2 (after 1.0.0, on main, not released yet):
- (particles / blood on guests, protocol 19, are already in 1.0.0)
- white blob = an NPC inside the car: things inside vehicles / invisible / unseen aren't streamed any more
  (players' survivors always are); NPC looks are resent every 3 s; a look not yet known isn't drawn.
- Still open on the guest's view: a lamp's light glow drawn as a solid grey circle; the EXIT sign; some
  items (a blue pickup) missing; dead zombies' poses (unconfirmed). Probes: DRTC_TEST_THINGS=1 (host: things
  near P1 with type/sprite/itemtype/action icons), DRTC_TEST_NEAR_LOG=1 (guest: streamed actors near its
  survivor), DRTC_TEST_PARTICLES=1. Locations are random per run, so a probe run may not show the case.

**2026-11-30 (afternoon), done and tested on the bench (screenshots shown to the owner):**
- Inviting: INVITE FRIENDS -> INVITE (Steam overlay; friends who join a private lobby are admitted),
  COPY FRIEND CODE / REFRESH FRIEND CODE (DRT-<lobby base36>-<secret>; the joiner's secret goes in its lobby
  member data "drt-code", the host admits matching members; the lobby becomes Invisible = joinable by ID),
  JOIN WITH FRIEND CODE (JOIN A FRIEND, multiplayer settings). src/online/invite_code.h; party actions 70-73.
- Each lobby card shows its player's vote tag; faded until READY UP (4th button in the lobby row) makes it
  solid. Everyone ready (2+): 5 s countdown on every screen, then the host's game goes on as START GAME
  (enter_run). src/online/ready_up.h, protocol 18 (ReadyUp guest->host, ReadyState host->guests).
- NEW UPDATE: its own pulsing (blue<->gold) button in the title's bottom-right corner, in no menu.
- install.ps1 / "Install Death Road Together.cmd": one-click install and update (tested: old -> new, update).
- Next: guest blood/decals (particles, notes below), item labels and the EXIT sign on the guest's view;
  then the two-PC test; then the first release (the installer needs one).

**2026-11-30: the guest draws the host's real world (protocol 20, src/online/world_mirror.h).** The host
sends its THING table (0x9632e0), characters ([0x4d1424]) and maps/tiles (0x86dbc0) as word diffs
(Type::World, reliable, 12 KB per 50 ms budget, a cursor carries on; pauses while >48 KB is queued). The
guest keeps copies, writes them into its own game when changed, and calls the game's own world draw
(0x44bc20) with the current map (0x9d6294) and camera (0xa10340/44) on its own survivor. Script handler
fields are cleared, map tileset pointers must be in the game image, unknown thing kinds dropped, invalid
looks blanked. Bench: the guest's screen matches the host's (EXIT sign, items, bodies, blood, cars,
lighting) outside and inside; ~116 KB/s. DRTC_TEST_NO_WORLD=1 goes back to the old sketch renderer.
Particles (same module, TagParticle): the host sends each new ring slot once (slot key = index + frame
made); the guest copies it into its own ring and runs the game's particle update (0x41f140) each frame.
Handlers: +0xd4 / +0xd8 only from the game's own list (every address the code stores there), +0xb4/+0xd0
must be 0. Floating text is a particle (draw 0x44a520) pointing into the text ring 0x7ccd80 (8 KB,
0x44e030), mirrored as TagText before the particles. Bench: blood bursts and hit splashes match
pixel for pixel; ~60 particles/s (2000/s in rain), none dropped. Speech text confirmed (same words, same
place). A survivor inside a vehicle: its own map byte goes stale, so the guest's camera and room come from
the vehicle (.inside_id). DRTC_TEST_SAY=text: the host's survivor says it every 4 s (tests).
Round 3 fixes: particles that die on the host die on the guest too (TagKill); one born and gone
within a send (a label redrawn every frame, like "2 / 2 INSIDE CAR") still goes but lives 3 frames
there, so copies don't pile up into a smear; each thing's current label (+0x88) is the guest's own (the
last label it got for that thing), so older labels don't kill newer ones; the screen fade counters
(0x9d629c, 0x9d62a4) go along (TagFade); a guest on the road sees the road (lobby, PAUSE ROAD, ROAD
ROSTER, LEAVE LOBBY), not the main menu or NEW UPDATE. Calling the whole mission draw (0x44c020) on the
guest is wrong: its tail draws the guest's own title buttons. Test logs: DRTC_TEST_TEXT_LOG (guest live
texts), DRTC_TEST_STRING_LOG (host: particles pointing at strings outside the text ring: none seen).
Seen once, not reproduced: a death quip on the host but not the guest.
Bandwidth: was ~125 KB/s, 85 of it tiles: a tile's +0x84..+0xb0 (12 small decaying floats, ~1e-4, an AI
scent/noise field, not drawn) changed on ~1300 tiles/s. Not sent now: 25-40 KB/s a guest (things ~17,
particles 2-12). The host logs a breakdown every 5 s ("world bytes/s", busiest thing/tile words).
The guest's clock: drawn by us like 0x44c020 does (the host's 0x9e20fc time and its two flags go with
TagFade; the clock glyphs: digits -0x6d, A 0xce, P 0xcf, L (leaf) 0xd6, space 0xc1, colon 0xcd/0xc1 by
0x7cba40&0x40; centred at width/2+8, 11; one pass then two additive glow passes at 0.9x and 1.05x).
Identical to the host's on the bench. (Calling all of 0x44c020 as the mission screen draws the guest's
cursor and a selection frame: not used.) "2 / 2 INSIDE CAR" on the guest: clean now (confirmed).
DRTC_TEST_GUEST_WALK=ms walks the guest in a square: its own camera follows it, the exit vote works.
Responsiveness: the guest's controls go every frame (was every 55 ms; the host gives MissionInput its own
allowance, 90/s, apart from the 29/s rate), the world 30 times a second (was 20). Bandwidth then: indoors
~30-45 KB/s; a rainy outdoor stop ~88 KB/s (things 36, rain particles 30, text 4). It wasn't rain: the
cost was floating text, ~210/s (labels the game makes every frame, 120/s, and other text, 90/s). A label
(update 0x446e50) now goes only when its text/colour changes or every 8 frames; one replaced by the
next the same frame needs no kill; on the guest a new label for a thing ends its old one (as the game
does). Next to cut: thing words +0x74/+0x40 (change every frame; counters?).
After 1.1.0 (main): AI navigation fields (+0x1f0..+0x1fc) not sent; the guest's own survivor is the
"followed player" (0x9e20e8[0x9e223c]) while it draws (a try for the exit hint; not yet seen on screen);
DRTC_TEST_KILL_GUEST=ms (host): the guest's survivor's health to 0: the guest then spectates the host's
world correctly (tested). Thing kinds dropped on the guest: none seen (logged if any).
Smoothing (guest): the world comes ~30 times a second, the screen draws 60. Each thing now glides from
where it was shown to the newest update's place over the time between updates (timed by TagFade, one per
send; jumps of 48+ px snap); the camera follows the glided survivor. Measured (3 copies, two walking
guests, one with DRTC_TEST_NO_SMOOTH): the shown position changes on ~196 of 301 frames vs ~104 without,
i.e. every frame the survivor actually moves (it's stuck on walls a third of the time). Costs ~1/30 s.
The followed-player change did NOT bring the red EXIT arrow (rail yard, seen again on the host only).
Guests get out of the car: the game's GET OUT / LET'S BOOGIE menu (car-logic.df car-get-out) acts on
"player" (the host's survivor) only, so the host now runs "<id> #thing .inside_id@ #thing <id> #thing .leave"
when a guest in a vehicle presses any action button (tested: "P2 got out", 1 / 2 INSIDE CAR). In a car
the guest's camera stays on its survivor's own place (as the host's does); only the room is the car's.
Left: as the car drives in, the guest shows the car on black for a moment.
Protocol 21 (main, not released): the car's mini menu (minimenu.df, car-logic.df) is everyone's: a guest
in the car navigates it (up/down) and picks (any action) with player swapped to its survivor ("player" =
the followed-player slot 0x9e20e8[0x9e223c], mission_game.h as_player); helper words dr-car-nav /
dr-car-act guard menucount/menuticks, so nothing happens before the car has stopped (no getting out
early). A guest pressing use within 40 px of the location's car gets in ("mission.vehicle@ cyoa-car" as
that guest). In the car, the guest's camera is the host's camera (0xa10340, now in TagFade, 29 bytes).
The world draw runs as the mission screen (particle layer -1 goes at the camera only then). NOT YET SEEN
in a car location on the bench (two runs were indoor); the owner tests it as the guest.
The arrival fade on the host (black) isn't the guest's: a screen transition (0xa11050/0xa11054,
drawn by 0x44c790 in the main loop), not mirrored yet.
Everyone dead: the host's game-over (0x4d13f0) has RESTART RUN above QUIT TO MAIN MENU (an action button
placed from the QUIT button's geometry: +16/+20 place, +0x20/+0x24 size). RESTART RUN: back to the lobby
(quit-to-title), 1.5 s later enter_run, 0.8 s later "cyoa{ start-the-actual-game-here }" (same save slot,
past New Game / slot). Guests' game-over panel: "Everyone is down. The host can restart the run or end it."
and LEAVE THE PARTY (op 74: only them; they no longer send the whole party back). Tested twice in a row on
the bench (DRTC_TEST_KILL_GUEST / DRTC_TEST_KILL_HOST / DRTC_TEST_RESTART): the new run starts for both and
the guest gets the new world. One dead player spectates (tested before). Bench note: two_copies copies only
the DLL; after changing overlay scripts, sync the test "Online Mod" from target/online/stage (package.py).
Car menu, per player (replaces the shared one): the host keeps the game's own menu; each guest in the car
has its own (drawn at the bottom like the game's: " ITEM "), items as car-menu-setup builds them
(LET'S BOOGIE while arriving / until the guest has been out once, START THE CAR or FLOOR IT!, HONK, GET
OUT), only while |car vel.x| <= 1 (not during the drive-in). A pick goes as MenuCommand CarMenu (target =
word: car-get-out / car-start / car-go / car-honk) and runs on the host as that guest (as_player). Leaving
is personal: tested, the host leaving left the guest in the car ("P1 left the vehicle", no P2 line). The
follower logic (0x4694a0, a follower gets in/out with its leader) is skipped for players' survivors
(follow_car_stub; it never fired for them anyway: 0 skips) so only bots follow. Tested: a guest's pick
runs ("P2 car menu: car-go"). GET OUT by a guest not seen on the bench (five runs without a car stop).
Test switches: DRTC_TEST_CAR_PICK=ms (guest picks GET OUT), host log "Pn is in / left the vehicle".
Small gaps left: the red EXIT arrow (not in 0x44bc20; not 0x475770 = UI dialogs; maybe 0x44bbe0's
struct at 0x7cc320: no, a UI control; not the layer -3 pass 0x44c790 either: a screen transition); a faint figure outside the room drawn on the host only.
Missing on the guest (the HUD layer, 0x44c020 after the world draw): the red EXIT arrow pointing the way
out, "2 / 2 INSIDE CAR", LET'S BOOGIE, the clock.
Next: the guest's HUD; drop the old tile-row stream once this has been on a real
two-PC test; cut bandwidth (send rate, skip far rooms). Bench windows now go on the secondary monitor.

**2026-11-30: the merged online version is the new main.** The old Death Road Together code (Rust proxy
SDL2.dll, lockstep, our host-authoritative rebuild, the old installer and guide) is kept privately in
github.com/SicksSens3/death-road-together-legacy (main = the old main, tag `legacy-final`; it also has the
merge-the online base branch). In this repo the merged project now sits at the root: what the notes below call
`online/src`, `online/tools`, `online/tests` is now `src`, `tools`, `tests`. Note: the root .gitignore is a
whitelist (the online base's): new files must be added to it or they are silently not committed.


## The merge with the online base (branch merge-the online base, started 2026-11-30)

The owner chose to merge, with the online base's OK: his mod is the base, our best parts go into it. His tree is
under `online/` (his LICENSE kept). Build: `online/tools/build_dll.sh` (Zig 0.14.1 in ~/tools, Steamworks
headers rlabrecque/SteamworksSDK@df2baab in ~/tools/steamworks) -> `target/online/dr_online.dll`; it runs
his protocol tests first.

**Tested on the owner's PC (2026-11-30), in test copies only (the online base_test/, fresh profiles):**
- His launcher accepts the owner's game (same prog.exe as his: sha256 aba4ff1b...; one script, UVULA.df, is
  newer in his build and doesn't block it). His DLL builds from source with our toolchain.
- His smoke test: the online parts pass (native callbacks bound, pack ID); it stops at "Vehicle capacities"
  (his vehicle-seats feature). His title test stops at a rare-portrait check (his rare feature). Not online.
- Steam's modern networking on the owner's account: authentication and relay both current (100).
- His title-screen lobby renders (LEADER 1 + BUDDY 2-4, INVITE FRIENDS, OPEN LOBBY).
- The merged package (`target/online/DR2C-Online-merged-test.zip`, version 0.4.29+drt.1) installs through
  his own launcher (manifest hash updated).

**How his works:** host-only simulation; the guest's game has no map loader/AI/RNG and draws what the host
sends for its seat (tile sprite rows around it + actor records), so rooms and cameras are per player.
ISteamNetworkingSockets (relay, authenticated) with fixed, validated records; private lobby; invites grant
access; Steam friends only. Loaded by his patched prog.exe + `r5-bridge.dll` (his feature pack's closed
runtime, copied as dr_rare_unlocks.dll), which calls dr_online_start/tick/key/stop.

**Night of 2026-11-30, summary (the owner was asleep; nothing published, the Steam install untouched):**
- Test bench: 2-4 copies on one PC as fake Steam users; autopilot plays from the title into a location.
- Guest sound and guest lighting (protocols 16-17), the UPDATE button (tested end to end against a local fake release), no
  hairline gaps in the guest's streamed tiles, the d20 tie-break.
- Test package: `target/online/Online-Mod.zip` (0.4.29+drt.1, sha256 fb85b847ae...), installs through
  his launcher. For the two-PC test both players need it (protocol 17).
- To publish (owner's call): a GitHub release on SicksSens3/death-road-together with that zip as
  `Online-Mod.zip`; later builds then reach players through UPDATE.

**Merged so far:**
1. The d20 tie-break: any tie for the most votes -> the host rolls a d20 per tied choice (ties at the top
   reroll), sends VoteRoll (protocol 15, so everyone needs the merged build), everyone sees our dice
   animation on the tied buttons (his sprite pipeline). Tests in tests/protocol_test.cpp.
   `DRTC_TEST_DICE=1` opens his EXTRA menu after 8 s and loops a fake roll-off (for screenshots).

**Test bench (2026-11-30): two to four copies on one PC.** `online/tests/fake_steam` (build.sh) makes a
test-only steam_api.dll: DRTC_FAKE_STEAM=1..4 gives each copy its own fake Steam user; lobbies in shared
memory, invites like Steam's, the modern sockets over local UDP (big buffers: Steam's reliable messages
never drop); all else forwards to the real DLL (steam_api_real.dll). `online/tests/two_copies.ps1`:
fresh profiles, `-SkipTutorial`, `-Autoplay` (the host votes for choice 1 and goes through panels by
itself), `-HostEval "ms:words|..."` (`!road`, `!close`, `!pick N` too), `-Shots` screenshots. Test-only
switches in the DLL: DRTC_TEST_HOST, DRTC_TEST_EVAL, DRTC_TEST_AUTOPLAY, DRTC_TEST_KEEP_FOCUS (a focus
loss pauses the game: side-by-side windows), DRTC_TEST_DICE.
- Results: lobby + invite + upgrade check + join; the trip starts for both; road events and votes show
  on both (the host's paint mark on the guest's screen); both enter the location (screen 0x4d1400).
- Run: `-Seconds 140 -SkipTutorial -Autoplay -HostEval "14000:0 saveslot! cyoa{ start-the-actual-game-here }"`
- Native finds: screen 0x4d14fc = pre-mission gear check (`to-pre-mission`), 0x4d1400 = mission,
  0x4d1344 = event menu, 0x4d14ec = road popups (0x87b164: 0x4b4420 pause, 0x4b4640, 0x4b4530).
- **Guest view gaps seen (his README's "effects parity"), side by side with the host:** no lighting
  (the room's night tint / light cone), no blood or decals, no item labels ("Metal Pipe"), no EXIT sign;
  thin horizontal lines between streamed tile rows; a white dot (a missing sprite?). Actors track.

**Next, in order:**
2. Guest view parity: lighting, decals, labels (the bench shows them side by side).
   - LIGHTING: WORKS (2026-11-30, src/online/light_sync.h, protocol 17 `Light`): the host sends the block
     0x9d62b0..0x9d6360 when it changes (<= 4/s); the guest copies it, puts the light centre (0xa10340/44)
     on its own survivor and lights each streamed tile and prop with the game's 0x44acb0(x, y) (light at a
     point times the draw colour) and 0x449c70 (time-of-day tint). Bench: the guest's room now has the
     host's tone and falloff. Per tile, so the gradient is blockier than the host's (per-vertex later).
     light_mode (0x9d62cc) only marks the special dark events; normal lighting runs at mode 0.
     Debug: DRTC_TEST_LIGHT_LOG=1 logs the guest's light state every 5 s.
   - Decals/blood (next): particles are a ring of 1024 at 0x6e3de0, 0xe8 bytes each (struct 6 fields:
     +0x14 pos, +0x20 vel, +0x2c accel, +0x38 angle, +0x40 scale, +0x60 draw order, +0x70 frames,
     +0x84 colour, +0xc8/+0xcc fades, +0xe4 layer; +0xd4 nonzero = in use); the next index at 0x6e3dd0
     (allocation around 0x41efc0; 0x41ed60 compares draw order). Plan like sound: the host sends each new
     particle's starting state; the guest puts it in its own ring and runs the game's particle update and
     draw inside its replica render (find those functions and the camera globals they use).
   - Lighting findings: scripts set it with light_mode! (0x9d62cc), gloom_lighting! (radius, float
     0x9d62c0), 0x9d62b0 (another float), tint_near!/tint_far! (0x499490/0x4994d0 -> 0x46fd70: stores the
     new RGB and keeps the previous one for a fade), tint_tile_near!/far!, tint_thing_near!/far!; the whole
     block is 0x9d62b0..0x9d6360 (lighting.df: dbright, scarydark, toodark...). The mission renderer reads
     it around 0x449b60-0x44a490 (per tile/thing tint by distance). Plan: the host sends the block (176
     bytes) when it changes; the guest tints each streamed tile/actor by its distance from its own
     survivor the same way (needs the exact formula from 0x449b..).
   - FIXED: hairline gaps between streamed tile rows (fractional scale: each tile now spans exactly from
     its whole-pixel edge to the next, mission_game.h render()).
   - Open: faint grey lines along some building/sidewalk tile edges on the guest only (outdoor maps).
     `DRTC_TEST_SKIP_LAYERS=<bitmask>` skips streamed tile layers on a guest (layer 4 = top overlay,
     e.g. fences); `-Env "2:NAME=value;3:..."` sets variables per copy. Locations are random per run.
   - A 4-player session (-Players 4) on one PC works: all three guests join and enter the location.
3. Two-PC test of the merged build (the owner + Ryan or the online base), both on 0.4.29+drt.1.
4. DONE (2026-11-30): the UPDATE button (src/online/update.h, "Online Mod/Update Online.ps1").
   - At start a background WinHTTP check of GitHub's latest release (SicksSens3/death-road-together):
     needs an asset named `Online-Mod.zip` with GitHub's `digest` (sha256). Newer than
     overlay-manifest.json's "version" (digit groups compared) -> UPDATE in the title's action row
     (outside a lobby). Click -> Update Online.ps1 (hidden PowerShell, leaves the game's job) + SDL_QUIT
     (at the title the game quits at once). The script waits, downloads, checks SHA-256, installs the
     mod files (keeps config/*.ini, Profile, GameCache, backups, install record), reruns Setup Online.ps1
     and starts steam://rungameid/252610. Failures: update.log + a message box.
   - Releases: `python online/tools/package.py <version>` -> target/online/Online-Mod.zip; tag e.g.
     `online-0.4.29-drt.2`. NOT PUBLISHED YET (the owner decides).
   - Tested end to end with a local fake release (DRTC_UPDATE_API=http://127.0.0.1:8765/latest.json,
     DRTC_UPDATE_NO_RESTART=1, test command `!update`): 0.4.29+drt.1 -> drt.2 installed.
   - Lesson: PowerShell started with DETACHED_PROCESS never ran; CREATE_NO_WINDOW works.
5. Guest sound: WORKS (2026-11-30, src/online/sound_sync.h, protocol 16 `Sound`). Voices: array 0x6a8180,
   0xa8 each, count at 0x4d1050; +0 generator (0 = free), +0xc start frame, +0x14 priority, +0x18 = -1
   releases; 0x4090b0(generator, priority) starts one (0x408e10 picks the slot). The host sends each new
   voice (slot, generator, bytes 0x10..0xa8, after the script set them; max 60/s) and each release/end;
   the guest starts it with 0x4090b0 (its own fresh playback state) and releases it with the host's.
   Only the 26 synth generators (0x4aa000-0x4af000, from every 0x4090b0 call site) are accepted.
   Sound counts in the guests' world budget (the ~29/s limiter for other messages disconnected them).
   Bench: host sent 1160, guest played 1159, no disconnect. Not done: volume by the guest's own distance;
   sampled sounds (generators 0x404310, 0x4047d0, 0x446150, 0x4bb300 are left out). Listen in a real test.
   Old notes: effects are synthesized "voices" (fields .voice.pitch/.duty/.vol/.flo/
   .fhi/.q/.k/.ex; struct 3 in docs/re/struct_fields.txt), built by `sfx{ <preset> ... }` in the scripts
   (presets: crunch, zombie, bite, glass, thump, ...); only music uses SDL_mixer. Plan: find the native
   that starts a voice, capture each new voice's parameters on the host, send them, start the same voice
   on the guests (muting the guest's own sim sounds). (His README: guest audio missing, a repeating ring in Zombo Town): the host sends play-sound
   records, the guest plays them and mutes its own.
6. Packaging: his GameCache copy + patched exe + closed bridge, or our SDL2.dll proxy calling his DLL on the
   stock game (no closed parts). Decide with the online base.
Our own lockstep/host-authoritative code (src/) stays as reference.

## The direction now: host-authoritative, like the online base (the owner decided 2026-11-29)

**One PC (the host) runs the real game. The guests' games become screens and controllers:**
- they show the room around their own survivor;
- they send their inputs to the host;
- they keep their own menus and settings.

This is what allows separate rooms and cameras, per-player menus, and no lockstep desyncs. Lockstep (everything below) stays in the repo as the fallback and test harness.

**Plan, in order:**
1. **Read the world on the host: DONE (2026-11-29).**
   - THINGs live at `0x9632e0 + id * 0x304` (ids 1-599; `.id` u16 @0 is nonzero when in use, `.typeid` @2 (1 = a person), `.mapid` @4 = room/map, `.pos` f32 @0x2c).
   - `dump_things = 1` logs them. In a bot run: 77 in use over maps 0-5; the two survivors (#1, #2, type 1) walked across map 0 and then entered map 5 (a building).
   - Below: the original notes for this step.
   - The native struct field table has been extracted into `docs/re/struct_fields.txt` (from the `0x490020(name, offset, type, struct)` calls). THING = struct 1: `.pos` at 0x2c, `.vel` 0x38, `.angle` 0x44, `.spriteid` 0xd8, `.roomid`, `.aim_angle` 0x164, `.hitpoints` 0x254, and so on.
   - To find next: where the THING array lives, and its count (the scripts' `things`, `things-in-xyrad`); then the camera, rooms and the map.
2. **Snapshots: first test PASSED (2026-11-29).** `mirror.rs`: the host sends every thing in use (id, map, pos, vel, angle; 31 bytes each, 40 per UDP packet) every 6 frames; the guest overwrites its own.
   - Test: two local copies, identical until frame 2400, then the guest's bots re-seed (`bot_reseed = 2400:999`). Without snapshots the guest's survivors drifted by 50-300 px. With snapshots they stayed within 1 px of the host's (44,737 updates, 0 missing).
   - Not tested yet: things created or removed on one side only (here both worlds still had the same things); the guest's own AI fighting the snapshots between updates; different maps.
   - Next: send thing creation/removal (full records for new ids; clear ids the host no longer has), then switch off the guest's own simulation of things (AI and spawning).
   - The original note for this step: **Snapshots.** Host to guest at about 10 per second (the online base's rate): the things in the guest's room (id, position, sprite, angle, animation), plus the guest survivor's state.
2b. **The whole thing table, created and removed things included: PASSED (2026-11-29).** `mirror.rs` v2:
   - the host sends all 599 slots as word changes every 2 frames, plus 20 full slots per send in rotation (everything refreshed each second, so lost packets heal); about 35 KB/s;
   - the guest keeps the host's table (the "shadow") and writes it over its own every frame, so its own AI and spawning can't drift;
   - two words are pointers into each game's own memory: `.cyoa` (0x94) and `.events` (0x98) (found by diffing two identical runs' tables). Copying them crashed the guest (the game shows a crash as "DEATH ERROR: RISKY CODE"; it's SIGSEGV). The guest keeps its own (or 0 for a thing it doesn't have);
   - test: the guest's bots re-seeded at frame 2400; table hashes matched at 60 of 60 checks over 60 s, no crash, survivors within 1 px, same picture on both screens;
   - `probe::install_crash_log()` logs any access violation (where, registers, code on the stack); run_test.ps1 now saves each copy's console to `runs/<run>.out`.
   - Still open: the game's other state (event menus, party, inventory, car, the map itself) isn't mirrored; the guest still runs its own sim for a frame between overwrites (things it spawns flash for a frame).
2c. **Guest input: WORKS (2026-11-29).** The guest sends its player's pad (`mirror_me`, default 1 = P2) every frame; the host's input stream uses it for that player instead of anything else (`mirror::input`). Test: 2,037 pads received in 34 s, the host applied the guest's sticks and buttons ~4 frames later; tables still matched at every check.
2d. **Over the session's connection, with a switch: WORKS (2026-11-29).** `mirror = on` with net (UDP or Steam): mirror packets ride the session (net.rs `MIRROR` = 3); the host announces a switch frame with its inputs (a u32 after the entries); from it lockstep stops waiting and the desync check stops, the host's table is copied, the guest's pad plays its player. Test (net = udp, two copies, switch at 2404): 39 of 39 table checks match, survivors at the same spots.
   - Problem seen: the guest's own game still opens event menus from its own sim ("EXITING ZOMBO TOWN"), and the lockstep vote then waits there. Events must come from the host only (step 5).

**The owner's flow (2026-11-29), replaces "lockstep through the menus":**
- everyone starts the game normally; the title screen has our lobby (the online base-style slots, INVITE, and the UPDATE button like the lobby window has); the title's background is interactive (clicking the logo changes car and location; random zombies get run over);
- the host hits play, or invites someone into a slot; each player picks their own character;
- menus are never synced (each player's own); only in-game event votes are shared, shown as tags (no cursors).
- So the guest must load the host's run without lockstep: send the host's starting state (seed, characters) and have the guest start the same run, then mirror. Open question: the map. Find where the level's tiles live and mirror them, or seed the guest's level generation with the host's RNG state at each new location.
2e. **The level (maps and tiles): WORKS (2026-11-29).** `level.rs`. Maps: table at 0x86dbc0 (0x34 each, 8 used; current index 0x86dba4, its address at 0x4d14b0): +0 tileset (static), +4 tiles (heap), +8 w, +0xc h, then tile size 16x16, scale, pixel size. A tile is 0x110 bytes (struct 4), (x, y) at tiles + (y*w + x)*0x110. Pick a map: 0x47d2e0(k) (returns the old index); resize the picked one: 0x47d380(w, h) (frees, allocates, clears). Two identical runs differ only in the +4 pointer (no tile had script handles).
   - The host sends headers every send and tile word changes, plus each map's tiles in full over ~2 s; the guest sizes its maps with the game's own resize and writes the host's tiles every frame. Everything together: ~104 KB/s.
   - Test: the guest's map 0 wrecked on purpose (5x5, cleared) after the switch; 2 s later it was 46x22 again; level hashes matched at every check after that (27 of 29; the two misses are before the rebuild); no crash.
   - Seen: each game shows its own menus (host in its pause screen, guest elsewhere) - good. But the guest's own sim still opens events (it sees the same triggers as the host, with the host's positions), and its picks would act locally (e.g. "go back to the title screen").
   - The owner's start flow: everyone picks or tweaks their own character, readies up; when all are ready a 5 s countdown (game font, middle of the screen) starts the run. Ready-up is the method for everything shared (event votes already are).
3. **Events: WORK (2026-11-29).** The host runs the vote with every player's pad (guests' over the network) and sends it every send ('V': cursors, locks, dice, winner, its picks) plus the open event's content ('E': title, text at 0x9614bc, choice labels at the start of each 0x70 slot at 0x962864). A guest's own event menu never gets its pads; when the host picks, the guest's menu picks the same (logged "picked choice N ... as the host did"). When the guest's game didn't open the event (e.g. the host's player triggered it), the guest draws it itself in the game's layout (title bar, text box, blue buttons in the bottom 41 px) with the spray tags on it. Tests: `vote_force_overlay = 1` (draw ours even over the game's), `dump_after = frames` (pictures after our drawing).
   - Not yet: an event the guest's game opens but the host's doesn't (it waits; logged after 10 s). Party state (food, gas, inventory, characters' stats) isn't mirrored yet: the guest's HUD shows its own.
   - The old plan for this step:  On the guest, its event menu shows but its pick never applies locally: the pick is sent to the host as a vote (vote.rs tags/d20 carry over); the host applies the winner; the guest's menu then takes the host's pick. Hooks: cyoa picked 0x962a44, confirm countdown 0x962a40, cursor 0x962a3c, count 0x96285c, title 0x961460.
4. **Guest mode.**
   - The guest's game stops simulating its world (hold its simulation step, or move its things to the snapshot) and draws the host's world around its own survivor.
   - The guest's own camera follows its survivor (`camera.pos`).
4. **Guest input.** The guest's pad goes to the host, which applies it to that guest's survivor (the fake controller there).
5. **Shared events.** The host's event menu is mirrored on the guest with voting (`vote.rs` carries over), and the menus are local.

**Reuse from lockstep:**
- the Steam lobby and the updater;
- vote visuals (spray tags, the d20, the blessing);
- localpad;
- the fake controllers;
- the input and widget-table findings (0x6ca300);
- the cyoa menu addresses.


## Owner's request (2026-11-29): the lobby inside the game
the online base puts the lobby on the game's own title screen: a row of LEADER 1 / BUDDY 2-4 boxes (name + character portrait, "?" when empty) and INVITE FRIENDS / OPEN LOBBY: OFF buttons, above the normal START GAME / CUSTOM CHARACTERS / UNLOCKS / EXTRA / EXIT menu. Copy it: draw ours on the title screen in the game's style (like the vote tags), clickable, instead of the Win32 lobby window before the game.

## First thing next session: the v0.3.5 real test (the owner + Ryan)

The menus "kinda" worked, but the games were not in sync from the start (different characters, menus, locations). The owner could walk, Ryan could melee, but **both controlled the same character**.
1. **Same character.** With the host as the keyboard player, `f.count = players - 1`, so Ryan became controller 0. The game gives controller 0 to P1 too (P1 = keyboard + first pad). Fix: keep a placeholder fake controller 0 (always neutral) and put Ryan on controller 1, so he's P2.
2. **Desync from the start.** The likely cause is the host's mouse replay on different window sizes (a fraction of the window -> a different pixel -> a different button or hover). Check both logs for the DESYNC frame. Options: replay only keys (drop the mouse), or send mouse clicks as "button i of the current menu" (widget table 0x6ca300) instead of positions.
3. **Then Buddy = Player 2 automatically** (see below).

## Where we stopped (end of 2026-11-29, v0.3.5)

- **v0.3.5: the host plays as the game's own keyboard + mouse player (P1).** Keys and the mouse (as a fraction of the window) travel through the input stream and are replayed on every copy. The key fix: every copy gets one identical "focus gained" event at the start; the game ignores keyboard input until its window has focus, and lockstep hides real focus events. Tested with bots: replayed keys move through the menus, and two copies stayed identical. Real mouse use is untested.
- **Next:** the owner's test results; then own menus part 1 (lobby characters into the CHARMAKE slots via `mod/dr_together.df`, verified to load and run; the installer must add `USES dr_together.df` to boot.df); Buddy = Player 2 automatically.

## Building now: own menus (the owner chose "1 and 2", 2026-11-29)

**1. Character setup in the lobby, per player.** Each player makes their own character (name, perk, trait, look, from their own unlocks), and the host picks the save slot and game mode. At START, the game skips its own character screen.
- **Our script.** `mod/dr_together.df` is the mod's own script. `boot.df` gets `USES dr_together.df` after `USES boot-end.df` (the installer adds it, the uninstaller removes it). Verified on a test copy: it loads, and `$swrite` writes into the save folder, which in co-op is the session folder the mod controls.
- **The game's flow.** `select-boot` -> cyoa menus -> `new-gamestart` (`saveslot!`, then `to-gamestart-setup` = the native character screen) -> `start-the-actual-game-here` (`MAIN_EVENT_NEW main-post-event`) -> `game-start-new` -> `start-game1`, which clones `CHARMAKE_LEADER` / `CHARMAKE_BUDDY` savechars (`#savechar-clone`), `.recruit`s them and applies perk and trait.
- **Plan.**
  1. The DLL writes `drt_session.df` (all characters as savechar data, plus slot and mode) into the session save folder.
  2. Our script loads it (`$load-savefile`), fills the CHARMAKE slots, sets Buddy = Player 2, and replaces `main-event-do-select` to start the run directly.
- **The savechar format** (from a real `custchars.save`): one `save-prop` line per property, `<value> <savechar#> #c .prop!`, e.g. `"Name" 2 #c .name!`, `<seed> 2 #c .seed!` (the look), `"Megabuff" 2 #c .perk!`, `"Warrior" 2 #c .trait!`, then stats (`<v> <stat> 2 #c .stat!`, `.knownstat!`, `.bonus!`), loot and weapons. The custom-character slots go through `slot>savechar#`, and savechar #1 is the one being edited. `char-gen ( chara )` rolls a full random character.
- **Simplest hook (next):**
  1. When `drt_session.df` exists, our script runs `CHARMAKE_LEADER #c char-gen` and `CHARMAKE_BUDDY #c char-gen`, then loads the session file, which overrides name/seed/perk/trait per player.
  2. The game's own character screen then already shows the players' characters, and the host just presses Start (host-only menus).
  3. Still to find: the native per-character "controlled by Player N" field (strings "Controlled by PLAYER.", "PLAYER 2 INPUT").
- **Old note:** the savechar format (`game-save-char.df` `#dumpchar`: `.name .seed .perk .trait` stats, voice, weapons, as `save-prop` lines) and how a CHARMAKE slot is filled.

**2. During the run.** Events are voted on (done). The game's own menus are the host's, with a working mouse (needs replayed input to work: see below). A per-player overlay shows your own character's stats.

## Controls in real play (2026-11-29, open)

The owner (host, P1) couldn't move, only press Enter. Ryan (P2) could move, but only after the Buddy slot was switched from AI to "Player 2" by hand.

Findings:
- **Real key messages work.** Sent to a test copy's window, they're read by `localpad` and land on fake controller 0, and Enter took the copy from the title screen into character creation (pad mode).
- **Keys injected by the mod are ignored.** With the host as the game's keyboard player (`host_keyboard = 1`), the game never reacted to the injected key events, even on the title screen, although they match the layout the game reads (type, repeat at +13, sym at +20). It's off by default; the cause is unknown.
- **The game's key map.** `0x40ba60` turns an SDL key code into the game's key number (Enter 8, Space 9, Esc 11, Backspace 12, arrows 2-5, a-z 47-72). Then `0x403c10` sends the key event to the scripts. `dump_keymap = 1` logs the whole map.
- **Likely cause:** the game's Controls options assign a device to each player ("P1 Controls" ... "P4 Controls", "PLAYER 2 INPUT" at 0x48b83a), and are probably stored in `settings_v5.data` (which the leader now shares). If P1 is set to the keyboard, P1 ignores our fake controller 0.
  - To do: find the P1-P4 device fields and, in co-op, set player k to controller k (fake pad k).
  - To do: set Buddy to "Player 2" (and so on) automatically ("Controlled by PLAYER.", CHARMAKE_BUDDY, native).
- **Possible stuck vote:** "only Enter works" also fits a vote held open. In 0.3.4 there's a hint bar and a 20 s limit. Ryan moving at the same moment suggests a desync, so check both logs.

## Tomorrow (2026-11-30)

**Test with a friend over real Steam (release v0.3.0):**
1. Both install v0.3.0 with `install.ps1`. Check that it finds the game on its own: it says "Death Road to Canada: <folder>" and "Installed.".
2. Both start the game from Steam. The lobby opens.
3. Try all three ways to join: INVITE FRIENDS > SEND INVITE, the friend's Steam list > Join Game, and COPY CODE > JOIN CODE.
4. The leader presses START. Check that both games boot into the same menu.
5. Play for 10+ minutes with real keyboards and controllers: move, fight, events, the car.
6. Afterwards, both send `death_road_together.log`. Look for `DESYNC`, long `waiting for player(s)` lines, and `audio: N underruns`.
7. Check that perks and traits unlocked by the friend can be picked by the leader.
8. **Voting.** At an event, both pick, lock with A, and check the spray tags match on both screens. Try a 1-1 tie (the d20 roll-off) and B to unlock.
9. **The game's menus are host-only.** Save slots and new game: only the leader's controls work there.

**Then build (in this order):**
1. **Fix whatever the friend test finds.**
2. **Voting: version 2 done** (spray tags, the game's colors, events only, host-only menus).
   - Open: map the game's own P1-P4 cursor bubbles. A candidate at 0x7d3d24 (stride 200) was wrong. The bubbles sometimes show at positions that differ from our votes, which could confuse players: consider hiding them during votes, or driving them.
   - The rest of the original plan: **Voting version 1** (`vote.rs`; native menu addresses are in its header). Next:
   - an underline in each player's color under their character's name on the game's character cards (the owner's mockup), which needs the native player-to-character mapping;
   - menus whose choice count doesn't match the buttons shown;
   - the 16:9 layout assumption.

   The owner's design:
   - a colored icon per player on their card;
   - the vote stamps the chosen option in that player's color;
   - ties roll a d20, using lockstep random numbers.

   First map the native cyoa menu in `prog.exe` (choices, cursor, confirm), then draw an overlay.
3. **Split up.** The game keeps one shared camera, and each copy draws its own player's view (see "Split-up findings" below).
4. **In-game co-op menus.** Move the lobby into the game, in the style of the friend's menu.
5. **Personal unlocks, part 2.** Limit perks and traits to the player who unlocked them; custom characters per player.
6. **A full game-state checksum** (today only the RNG word is compared).

## Working (tested)

- **Lockstep core.** It covers:
  - the virtual clock from the first GetTicks call;
  - audio mixed in frame time on the game loop;
  - focus events hidden from the game;
  - real controllers hidden from the game (the mod reads them itself).
- **Input stream.** Input delay, up to 4 players, and record and replay. A 10-minute two-bot soak was identical in both copies.
- **Online over UDP.** Two copies, one player each, stayed identical, also with 25% packet loss. A forced desync is caught by both copies.
- **Steam.** The lobby window (`lobby.rs`) works on a real account. The game boots from the leader's session saves through the `getenv("APPDATA")` hook.
- **Install.** `install.ps1` installs and uninstalls (tested on a scratch copy).

## Not yet tested

- **Two players over Steam.** Needs a friend on a second PC: invite, join code, start, play, check that `DESYNC` never shows in `death_road_together.log`.
- **Real keyboard and controller play.** Only tested idle, against a bot.
- **`install.ps1` auto-detect** on a real Steam install. Tested only with `-GameDir`.

## To do, in order

1. **First friend test** (see above). The release is up (v0.1.0).
2. **Personal unlocks, part 2.** Part 1 is done in `lobby.rs` (`merge_unlocks`, "DTU" messages, the leader waiting up to 5 s for them): perks and traits are combined across players.
   - Still the leader's: `cheevos.save` and `custchars.save`.
   - Wanted: perks, traits and characters stay each player's own, while gameplay and map unlocks come from the leader.
   - `cheevos.save` holds `cheevo-list` (see `deathforth/cheevos.df`); custom characters are in `game-save-char.df` (`custchars.save`).
   - Each player's personal part has to be sent to everyone and merged identically on every copy.
3. **Split up.** A camera per player (deathforth: `camera.pos`, see `car-logic.df`), so players can be in different rooms.
4. **Voting** for 2 to 4 players. Ties go to a d20 roll-off, using random numbers from the lockstep stream.
   - The owner's design: a colored icon per player on their card, and the vote stamps the chosen option in that color.
   - Needs: mapping the native cyoa menu in `prog.exe` (choices, cursor, confirm), then drawing an overlay.
5. **In-game co-op menus.** The lobby is a Win32 window for now.
6. **A full game-state checksum.** Today only the RNG word at `0x567f60` is compared, every 60 frames.

## Repo

- **Public:** https://github.com/SicksSens3/death-road-together, branch `main`.
- **Release v0.2.0 (pre-release, personal unlocks; v0.1.0 before it):** `SDL2.dll`, `install.ps1`, and a zip with `PLAYING.md`.
- **History** was rewritten to `SicksSens3 <120611523+SicksSens3@users.noreply.github.com>`. This repo's git config uses that identity. Never commit the owner's Gmail address.
- **Fake Steam two-copy test:**
  ```
  run_test.ps1 -LeaderSkipsTutorial -Ini "online = steam`nbot = 1`n..." -PerRun "fake_steam = 1`nlobby_autostart = 2 || fake_steam = 2`njoin = 4201"
  ```
- **Split-up findings:** gameplay reads `camera.pos`:
  - zombies spawn relative to it (`zombies.df` 176-192);
  - events bound players to the screen around it (`PANCREAS.df` 103-107);
  - things spawn around `camera.pos.y` (`graveyardcar.df`, `cemetery.df`).

  So the simulation needs one shared camera, and each copy draws from its own player's view (intercept the GL view transform). Where the game keeps players on one screen is still unknown.
