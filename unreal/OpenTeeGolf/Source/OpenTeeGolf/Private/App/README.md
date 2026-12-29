# App

The game's frame: what runs before and around a round.

| Class | What it does |
|---|---|
| `AOTGGameMode` (`OTGGameMode.h`) | In the start level, shows the main menu (`UI/Menus`). In a course's level, starts the round (`Round/OTGRound.h`), the course built first if it comes from an export. |
| `otg::addons` (`OTGAddOns.h`) | The optional parts of the game, each on or off on the menu's Add-ons page: `On(id)` is asked wherever one shows. How to make a feature an add-on is at the top of the header. A new one is asked about by itself at each player's next start: the walkthrough, `UI/Menus/SOTGMainMenuAddOnTour.cpp`. |
| `otg::mods` (`OTGMods.h`) | Players' own pictures in place of the game's: folders in Documents/Big Splash Golf/Mods, listed on the Mods page (Add-ons > Mods). `Picture(key)` where the game sets that thing's texture. `Things` are a mod's 3D models for a course (its `buildings`, `objects`, `trees`, `grass` and `turf` folders), drawn by `World/OTGModModels.cpp`. How to let mods replace something else is at the top of the header; players' guide: `docs/modding.md`. |
| `otg::monitor` (`OTGMonitor.h`) | Which monitor the course shows on (Settings > Display): the one it was last on, or one picked, gone back to at every start. |
| `UOTGHelperSubsystem` (`OTGHelperSubsystem.h`) | The course helper: the web version's Node server run hidden, on this computer only. The course builder and editor find, build, export and save courses through it. |
| `UOTGNetSubsystem` (`OTGNetSubsystem.h`) | Online games over direct IP: hosting (TCP port 7787 unless changed) and joining, the lobby, the host's course checked file by file and downloaded to the players who need it (only the files they don't have), the host's mods after it, and the round's messages passed between the games. |
| `otg::sync` (`OTGCourseSync.h`, private) | A course folder's files compared with the host's: sizes and SHA-1s, what to keep, copy from another course here or download, and the marker (`.otg_shared.json`) that names a saved copy of another player's version. |
| `otg::modpack` (`OTGModPack.h`, private) | The host's mods on their way to the players who join: which files go with a course, what each player still needs (by SHA-1), and the checks on what comes, since none of it is trusted. `Zip` puts the player's own in a zip to send by hand, and `OpenZip` adds one that came to theirs. They're kept in "Mods received", beside the player's own mods; `otg::mods::OnCourse` says when they're used. Tests: `OpenTeeGolf.Online.HostMods`, and two games on one PC in `unreal/tests/online_mods.py`. |
| `UOTGLiveFeed` (`OTGLiveFeed.h`, private) | The live feed for other programs on this PC (floor projectors, dashboards): the round as JSON over a WebSocket on 127.0.0.1:9211, one way. `FOTGFeedServer` is the server, `Round/OTGRoundFeed.cpp` reads the round. What it sends is in `docs/live-feed.md`; check it with `unreal/tests/livefeed/feed_check.mjs`. |
| `UOTGConnectorInfo` (`OTGConnectorInfo.h`, private) | What a launch monitor app on port 921 is told if it asks (`"ExtendedInfo": true`): the player, positions, slope and stroke before each shot, and where the ball finished. `Round/OTGRoundFeed.cpp` reads the round, the launch monitor plugin sends it. `docs/connectors.md` is the guide for the people who make them; check with `tests/launchmonitor/connector_info.mjs`. |
| `UOTGUpdateSubsystem` (`OTGUpdateSubsystem.h`) | Keeps the game up to date from its GitHub releases, downloading only the files that changed. |
| `UOTGOnlineBackup` (`OTGOnlineBackup.h`) | The optional online backup: players, bags, rounds and range games kept on the server in `online/` and the same on every PC with the sync code. It finds changes by looking; only deleting has to be said (`otg::backup::Deleted`). Hidden until `DefaultServer` has an address; `-onlinebackup=http://127.0.0.1:8791` tries it with a local server. |
| `otg::driver` (`OTGDriverCheck.h`, private) | An NVIDIA graphics driver older than the one the engine suggests for the card: the menu says so on start, once per driver version, with where to get the new one. |

The module itself is `OpenTeeGolfModule.cpp`, one line.
