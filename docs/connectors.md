# Connecting a launch monitor app

How an app sends shots to Big Splash Golf, and what the game tells it back. It's for people who make
launch monitor connectors.

- **Connection:** plain TCP to port `921` on the PC running the game (`127.0.0.1` if your app runs there
  too). The game listens from the moment it starts, menu included.
- **Messages:** JSON objects in UTF-8, one after another. The game doesn't need anything between them, and
  puts nothing between its own, so find the end of each by its closing brace.
- **Several apps** can be connected at once.
- If the connection is refused or drops, the game isn't running. Try again every few seconds.

New fields may be added to any message, so ignore the ones you don't know.

## What you send

### A shot

```json
{
  "DeviceID": "My Launch Monitor", "Units": "Yards", "ShotNumber": 17, "APIversion": "1",
  "BallData": { "Speed": 147.5, "SpinAxis": -3.2, "TotalSpin": 3250, "HLA": 2.3, "VLA": 14.3, "CarryDistance": 256.5 },
  "ClubData": { "Speed": 101.2, "AngleOfAttack": 1.5, "FaceToTarget": 0.8, "Path": 2.1, "Loft": 13.1, "SmashFactor": 1.46 },
  "ShotDataOptions": { "ContainsBallData": true, "ContainsClubData": true, "LaunchMonitorIsReady": true, "LaunchMonitorBallDetected": true, "IsHeartBeat": false }
}
```

| Field | What it is |
|---|---|
| `ShotNumber` | Count up by one for each shot. It comes back in the shot's result. |
| `BallData.Speed` | Ball speed in mph. The only one a shot can't do without. |
| `VLA`, `HLA` | Launch angle and direction in degrees. `HLA`: + is right of the target, - is left. |
| `TotalSpin`, `SpinAxis` | rpm and degrees. `SpinAxis`: + curves right, - left. You can send `BackSpin` and `SideSpin` instead. |
| `CarryDistance` | Your own carry in yards. Optional: the game works out its own, and can show yours beside it. |
| `ClubData` | Optional, and so is each field in it: mph and degrees |

A shot that arrives while a ball is still moving ends that flight and is played next. At the menu or between
holes, shots aren't played. The same shot sent twice within 5 seconds is
played once.

### A heartbeat

Optional. It tells the game your launch monitor is ready.

```json
{ "DeviceID": "My Launch Monitor", "Units": "Yards", "APIversion": "1", "ExtendedInfo": true,
  "ShotDataOptions": { "ContainsBallData": false, "ContainsClubData": false, "LaunchMonitorIsReady": true, "IsHeartBeat": true } }
```

### Asking for everything: `ExtendedInfo`

**Send `"ExtendedInfo": true` once after you connect**, in a heartbeat like the one above or any other
message. From then on you get the full player information (201) and the shot results (203) below. Without
it you get the short 201 only, so connectors made before this keep working as they were. Ask again each time you
reconnect. It needs Big Splash Golf 0.47.0 or later; earlier versions ignore it.

## What the game sends

| Code | When |
|---|---|
| `200` | Your shot or heartbeat arrived |
| `201` | Player information: who's hitting, with what, from where |
| `203` | Shot result: the ball has stopped (`ExtendedInfo` only) |
| `501` | A shot arrived without a ball speed, so it wasn't played |

```json
{ "Code": 200, "Message": "Shot received successfully" }
```

### 201: player information

The short one, sent as you connect and when the club, distance or player changes:

```json
{ "Code": 201, "Message": "Player Information", "Player": { "Handed": "RH", "Club": "DR", "DistanceToTarget": 412.3 } }
```

With `ExtendedInfo`:

```json
{
  "Code": 201, "Message": "Player Information",
  "Player": { "Handed": "RH", "Club": "DR", "DistanceToTarget": 412.3, "Surface": "Tee", "PlayerId": "p1", "DisplayName": "Sam" },
  "RoundId": "20261228-181402", "CourseId": "Example_Golf_Club", "HoleNumber": 1, "TeeId": "White",
  "PinPosition": { "Latitude": 40.12345678, "Longitude": -83.12345678, "ElevationMeters": 271.35 },
  "BallPosition": { "Latitude": 40.12012345, "Longitude": -83.12298765, "ElevationMeters": 268.1 },
  "TargetPosition": { "Latitude": 40.12211223, "Longitude": -83.12310987, "ElevationMeters": 269.42 },
  "LieUpDownDeg": 1.5, "LieLeftRightDeg": -0.8, "StrokeNumber": 1
}
```

It's sent once a player is ready to hit, and again if anything in it changes: another club, or the aim
turned (once the player stops turning it). A mulligan sends the stroke again, with the same `StrokeNumber`.

| Field | What it is |
|---|---|
| `Handed` | `RH` or `LH` |
| `Club` | `DR`, `W3`, `H4`, `I7`, `PW`, `GW`, `SW`, `LW`, `PT` and so on |
| `DistanceToTarget` | Yards from the ball to the **pin**. On the driving range, to the target. |
| `Surface` | What the ball is on: see below |
| `PlayerId` | The same for a saved player in every round. A player without a profile gets their place in the order (`1`, `2`). |
| `RoundId` | Different for each round. A round saved and finished later keeps its own. |
| `CourseId` | The course's folder name on this PC. The same course can have another name on another PC. |
| `TeeId` | The name of the player's tees |
| `TargetPosition` | Where the player is **aiming**, which isn't always the pin |
| `LieUpDownDeg` | The ground under the ball along the aim: + is uphill, - is downhill |
| `LieLeftRightDeg` | The ground under the ball across the aim: + rises to the right, - to the left. For a right-handed player, + means the ball is above their feet. |
| `StrokeNumber` | The stroke about to be hit on this hole, penalties counted |

### 203: shot result

Sent as the ball comes to rest, before the next player's 201.

```json
{
  "Code": 203, "Message": "Shot Result", "ShotNumber": 17,
  "RoundId": "20261228-181402", "PlayerId": "p1", "HoleNumber": 1,
  "EndPosition": { "Latitude": 40.12201234, "Longitude": -83.12301234, "ElevationMeters": 269.2 }, "EndSurface": "Fairway",
  "Holed": false, "PenaltyStrokes": 0, "PuttsAdded": 0, "HoleStrokes": 1, "HoleComplete": false
}
```

| Field | What it is |
|---|---|
| `ShotNumber` | The one you sent with the shot. `null` if you didn't send one, or the shot didn't come through port 921. |
| `EndPosition`, `EndSurface` | Where the ball stopped. In the water or out of bounds, that's there: the next 201 has where it's played from. |
| `Holed` | The ball went in the hole |
| `PenaltyStrokes` | Added for this shot: 1 for water or out of bounds |
| `PuttsAdded` | Putts the game counts itself, when the player has gimmes or auto-putt on |
| `HoleStrokes` | The player's score on the hole so far: shots, penalties and added putts |
| `HoleComplete` | The player is finished with the hole: holed, given, or picked up at the most strokes allowed |

No 203 is sent for a shot from another computer in an online game, or when a player finishes the hole
from the menu.

### Surfaces

`Tee`, `Fairway`, `FirstCut`, `Rough`, `DeepRough`, `Native`, `Fringe`, `Green`, `Sand`, `Path`, `Water` and
`OutOfBounds`.

### When something doesn't apply

It's `null`. On the driving range there's no round, hole, stroke or position. Putt-putt has no positions
either, as its courses aren't real places. In practice on a course there's no `RoundId`. At the menu you get the
short 201.

**Positions** are WGS 84 degrees, and metres above sea level. They're worked out from the map and elevation data
the course was built from, so they're as good as those, but always agree with each other.

## If something doesn't work

`port921-log.txt` has every message both ways, for the last time the game ran. It's in
`%LOCALAPPDATA%\Big Splash Golf\Saved\Logs` (`%LOCALAPPDATA%\OpenTeeGolf` if you first played before version 0.47.2).
