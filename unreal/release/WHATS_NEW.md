# What's new in Big Splash Golf for Unreal Engine

The newest version first. The game shows this on its What's new page. make_release.ps1 copies it next to
the game, and publish_release.py puts each version's part on its GitHub release.
A version's heading is "## <version> - <date>", and its changes are "- " lines under it, one line each:
"- [New] **A short title.** What it does and where to find it." The label is New, Improved, Fixed or News
(about the game itself). Keep a title to a few words and the rest to two or three short sentences. The game
and GitHub put them in order by label. The newest version should have a title on every line.

## 0.47.2 - 2 January 2027
- [New] **A simpler Course builder.** Making a course now goes one step at a time: find it, check what's on the map, build it, make it better, then play. Each step tells you what to do next, and everything that uses Claude is marked. Grass biomes, forests, terrain files and lost courses are under More tools. To get the old page back, press Classic view at the top, or go to Settings > Display > Course builder.
- [New] **See every shared course in one list.** You no longer have to know which course to look for. Press Shared courses on the Play page or in the Course builder to see everything other players have shared, with who made it, where it is and what they changed. Search by course, town or player, then press See it to get one. Choose a compact list to fit more on the page, or see them on a map that shows only the shared courses. Searching on the map still finds them too.
- [New] **Drive a golf cart.** Take a cart out to explore the course, then come back to the same shot. Press E when it's your turn to hit, or choose Drive golf cart from the pause menu. Drive from behind or from the driver's seat, with lights, a horn, GPS, and wipers for the rain. It leaves tracks in the grass and sand, there's traffic on the roads, and hard knocks damage the cart. You can turn the damage and the tracks off in the round's Settings. It works in rounds and on-course practice, but not in online games.
- [New] **More life on the course.** Other golfers, a marshal and the grounds crew now drive the cart paths, and mowers work the fairways. The people look more real too. When you're out in your own cart, they give way to you, golfers look up as you pass, and rabbits and ducks get out of your way.
- [New] **Play against a ghost.** Play against your last round, your personal best or any round you pick, and watch its shots next to yours. It can hit alongside you or take turns, and Tab compares your scores. Choose stroke play with one player, then look for Ghost opponent in the round setup, or open an old round in History and press Play against this round. It needs to be the same player, course, tees, pins and holes.
- [New] **Compare your course with the real one.** Claude can look for photos of the real course on the web, go round every hole and list what it would change: trees and what kind they are, buildings, fences, footbridges, car parks, rocks, sea cliffs, and greens or bunkers drawn the wrong shape. Each change says why, and nothing changes until you say yes. The page then takes you through what to press until it's ready to play. Press Start with Claude in step 4 of the Course builder, or on the course editor's AI assistant tab. You need the Claude app, and it uses your own Claude plan, a lot of it for a whole course. It's new, so tell us how it goes.
- [New] **Claude builds what you said yes to.** When the comparison finds a clubhouse, a big rock, a turf fan, a dead tree or anything else the game doesn't have, say yes and press Build with Claude. It makes a 3D model of it in Blender, which is free, and shows you a picture before it goes on the course. Apply puts it up, and Skip leaves it off. The game helps you set up Claude and Blender, and asks first.
- [New] **Sea cliffs like the real ones.** Cliffs by the sea used to be pale, smooth and bare on every course. Claude can now match them to photos: the color of the rock, ledges, blocks or columns, plants growing on them, and rock or sand at the bottom. It's part of comparing your course with the real one.
- [New] **Build courses that were never mapped.** Some courses have no tees, fairways or greens on the map the game builds from. Claude can now mark them from the aerial photo and use the scorecard to work out which hole is which. You see the result on a map, with the holes to check pointed out, and nothing is built until you say so. Find the course in the Course builder, press Next: check this course, then Map it with Claude. You need the Claude app, and it uses your own Claude plan. It's new, so tell us how it goes.
- [New] **Rock walls and flower beds.** When Claude compares your course with photos, it now looks for landscaping too. It can stack a boulder wall along a bank or lay out a rock garden, then plant flowers, grasses and shrubs around it in the colors the photo shows. You say yes to each one in the course editor before it goes in.
- [New] **Plant azaleas, shrubs and flowers.** In the course editor, open the Plants tab, pick a plant and a color, and click where it goes, or hold the button and fill a whole bed with the brush. Azaleas come in white, pink, white and pink together, and more. Save puts them in the game in a few seconds. Thanks to joel.
- [New] **Pine straw.** Cover the ground under your pines with it. In the course editor, open Tall grass, pine straw, then paint it on, or press Put it under every pine to do them all at once. Your ball plays from it as from ordinary rough. Thanks to joel.
- [New] **ProTee VX through ProTee Link (experimental).** Connect a ProTee VX straight to the game, without VX Connector. You need ProTee Labs 1.12.24 or newer and a file you download from ProTee. Choose ProTee VX (ProTee Link) in the Launch monitor panel and follow the steps there. Big Splash Golf is not supported, approved or certified by ProTee United, and a ProTee update can stop this working. For help, ask us, not ProTee. Thanks to jpiepkow, who built it.
- [New] **More club numbers on screen.** Shot data can now show face to path, and with a ProTee VX through ProTee Link, dynamic lie and where on the face you hit it. Press I during a round to turn them on.
- [Fixed] **Club data that arrives late.** Some launch monitors send the club's numbers a moment after the ball's, and the game used to ignore them. They're now added to the shot.
- [Fixed] **Apply in the course editor.** After you clicked a tree or the edge of a shape, the editor could say you had unsaved changes when you hadn't, and Apply, Undo and Save couldn't clear it. That's fixed. If you do have changes of your own, Apply now asks whether to save or drop them first.
- [New] **Read what's new after an update.** The first time you start a new version, the game asks if you want to read the release notes. Say yes and they open with everything that changed since the version you had. Press Skip to go straight to the menu. They're always under Help > What's new.
- [New] **See more of the scenery before you hit.** A wider view shows more sky, mountains and trees while you stand over the ball, and the horizon sits lower. Your ball stays at the same height on the screen, and putts look the same as before. Go to Settings > Camera and set View before you hit to Wide or Very wide. Thanks to Heyho.
- [New] **Change the play order during a round.** With two or more players, you can switch between furthest away first, finishing the hole before the next player goes, and left- and right-handers together. Press Esc, then Turns and play order (with the classic menus, it's under Whose turn). It applies from the next turn. Scrambles and online games keep their usual order. Thanks to Jordiee.
- [New] **Say who's hitting on the range.** Pick the player on any Practice card for one person, or change it from the pause menu (Esc) without leaving the range. Clubs, distances, left- or right-handed, and the swing coach's notes all follow the player you pick.
- [New] **Take turns calibrating your clubs.** Pick who's hitting in the bar at the top while you calibrate. Each player's clubs are saved as their own, and when you switch back you carry on from where you left off.
- [New] **Check each club before it's saved.** When you finish a club while calibrating, you see every swing with its carry, ball speed, launch, spin and side, and the numbers the caddie will use. Delete any swing you don't want, or all of them, and hit more. Nothing is saved until you press Keep.
- [Fixed] **Left-handed players on the range.** The range told your launch monitor that everyone was right-handed, and the swing coach kept everyone's progress under "You". Both now use the player who's hitting. In games where you take turns, each player now hits with their own clubs and distances instead of the first player's.
- [New] **Change the graphics during a round.** The pause menu's Settings now has graphics quality, render resolution, video memory, vertical sync, display mode, monitor and resolution, so you don't have to leave your round. Distant trees change the next time you open a course. If you opened the course in Simple (cartoon), the quality settings stay locked until you're back in the main menu.
- [Improved] **The camera follows your ball on the driving range.** It goes after the ball the way it does on a course, with the same Settings > Camera choices, and comes back to the mat for the next one. When you're just hitting balls, it stays on the ball and doesn't turn to any flag. In games, drills and the swing coach's test that give you a flag to hit at, it turns to that flag once the ball lands.
- [Improved] **No tee peg on par 3s.** On a par 3, your ball now sits on the grass of the tee box. Par 4s and par 5s still have the tee under it.
- [New] **Plugged lies in bunkers.** The harder your ball drops into a bunker, the deeper it goes. A high, hard shot digs in and can plug in a steep face, while a ball that rolls in sits on top of the sand. You'll see it down in its own mark, and a buried ball costs you ball speed and spin on the next shot.
- [Fixed] **The putt ring resets for the next player.** With auto-putt or gimmes on, the ring stayed colored after a ball stopped inside it, even when the next player was up. It now goes back to white dashes for every shot.
- [Improved] **The camera climbs with your chips.** When you chip up to a raised green, the camera now rises with the ground as it follows the ball, and comes down with it on a downhill chip. Before, it stayed at the height you hit from.
- [Improved] **The camera stays with the ball until it lands.** It could stop early, or start moving to show the flag, while the ball was still in the air. It now follows the ball all the way down, and brings the flag into view after it lands. If you miss to the side, it swings around your ball to show both. If you fly well past the flag, it stays on your ball. It also stays steady while the ball bounces.
- [New] **Move the ball in your stance.** When you play without a launch monitor, put the ball back in your stance to keep a shot low, under the wind or running up to the pin, or forward for a high, soft flop. Press Comma or Period, or RT on a gamepad, to go through five places. The swing meter's gold tick allows for it, and the ball goes back to its usual place after each shot. Thanks to AZDesertRat.
- [New] **Very firm ground.** Course conditions now go up to Very firm, for fast, bouncy greens. Find it under Settings > Game, or in the round's Settings. Firmness also matters more than it did, on full shots and chips. Thanks to AZDesertRat.
- [Improved] **Chips and pitches release.** They used to stop almost where they landed. Now they check and then run on, farther with less loft, a firmer green or a faster one, with a launch monitor too. Part swings with the swing meter or the stick no longer carry a full swing's spin, and the gold tick now counts the roll, so it's the power that finishes at the pin on a level green. Thanks to AZDesertRat.
- [Fixed] **Hosting when the port is already forwarded.** If you had forwarded the port on your router yourself, hosting an online game could tell you to pick another port. The game now uses your own rule. If something else on your network has the port, it finds a free one by itself, and the game code includes it. Thanks to SamA923.
- [Fixed] **Keys and shot data on top of each other.** The list of keys along the bottom had grown long enough to run into the shot data during a round. They no longer overlap.
- [Fixed] **Shared courses arrive the way you made them.** Creeks you changed by hand were left out when you shared a course, and trees you had taken out could come back on other players' PCs. Your creeks now go with the course, and it's built from the same aerial photo you used. If you've already shared a course with creeks you changed, share it again. Thanks to Vandal.
- [Fixed] **No surprise trees after you edit a course.** If you moved, reshaped or added a tee, fairway, pond or creek, new trees could come up around it later, or only for players who got your shared course. Now only the trees your change covers go, and no new ones appear around it. Players who get your course see the same. Thanks to Vandal.
- [Fixed] **Updating the map data keeps your ponds and creeks.** Update its map data used to put the map's own ponds and creeks back over the ones you had changed. Yours now stay. A pond you deleted still comes back if it's on the map.
- [Fixed] **Bridges stay on the ground.** If a course's ground was downloaded again, or you got someone's shared course, bridges added on the Bridges tab could end up high in the air or sunk into the ground. They now always sit on the ground, and ones that had moved are put right the next time you open the course. Thanks to Mijmu.
- [Fixed] **Stone walls stay at the water's edge.** When Claude added stones or a stone wall around a pond, they could end up away from the edge, or make a second ring inside the first. A wall around a pond now follows its edge, and there's only ever one. Stones along a creek go right at the edge too.
- [Fixed] **No more bridge on top of a bridge.** When Claude puts a footbridge where there already is one, the new one takes its place. Undo brings the old one back.
- [Fixed] **New 3D models show up right away.** A model Claude made while the game was open could look like a white box until you opened Add-ons > Mods. The game now finds new models whenever you open a course or the course editor.
- [Improved] **Claude sees lone trees and tells you about fences.** It can now spot a single tree standing on a fairway and add it at the right height. If it can't work out where a fence runs, it says so and tells you how to draw it yourself, instead of leaving it out.
- [Improved] **Settings folder under the new name.** For new players, settings, players and logs now go in %LOCALAPPDATA%\Big Splash Golf. If you've played before, yours stay in %LOCALAPPDATA%\OpenTeeGolf and nothing changes. Thanks to Mper.
- [Improved] **Claude can change more of your course.** It can now change, move or take out any building, fence, road or bridge, and redraw a green, bunker, fairway, tee or pond. It can also work through your wish list: press Do these with Claude on the course editor's AI assistant tab.
- [Improved] **A clearer scorecard on My golf.** The page that shows your golf on your phone now has a scorecard like a printed one, with fairways, greens and hole handicaps. It also knows every club in the game, wedges by loft included.
- [Improved] **Monitor's carry is now Raw carry.** It's the same number, the carry your launch monitor sends. Press I during a round to show it.
- [Fixed] **Black patches by some bunkers.** Where a bunker ran close beside a green, the ground along its edge could be black. It's now grass.
- [Fixed] **Pines by the sea.** On Pacific coast courses, the pines heaved about in a light breeze and looked pale and bare from far away. They now stand still and keep their needles.
- [Fixed] **The same course listed twice.** A course you had put in the game more than once showed up twice under Being built. It's now there once.

## 0.47.1 - 31 December 2026
- [New] **Connect Claude and Blender with one button.** To build things from your photos, you no longer have to edit Claude's settings or install Blender's add-on yourself. Go to How to > Build something from your photos, step 2, and press Set it up for me. It tells you what it will change and asks first.
- [Fixed] **Pale streaks across the grass.** On warm-weather and seaside courses, thin sandy streaks ran over the tees, fairways and rough, whichever grass you picked. They're gone, and the sand now stays by the water. Thanks to nbargolf.
- [New] **Calibrate your clubs.** Hit a few full swings with each club on the range, one club at a time, and the caddie, auto-aim and club choice use how far you really hit them. Bad strikes are left out by themselves, and you can take a shot back with Backspace. Go to Practice > Calibrate your clubs, set up your launch monitor first, and pick the clubs. If you're new, the game offers it at the start.
- [New] **More clubs for your bag.** Add a wedge by its loft, any degree from 46 to 64, so a 55 can sit beside your 50. There are also a 2 and an 11 wood, 1, 8 and 9 hybrids, and a 1 iron. Go to Players > Clubs. The online backup keeps them with the rest of your bag.
- [New] **Look before you drop.** When you hit into the water, the game now takes you to each spot you could play from, with the distance left to the pin. Step through them with the aim keys or a click, then press Enter to play from the one you're looking at.
- [New] **Play with foam balls.** If you hit foam balls at home, the game can turn what your launch monitor reads into what a real ball would have done. Go to Settings > Ball you're hitting. Foam balls differ a lot, so you can also set your own ball speed and spin. Putts are played as read.
- [New] **Two auto-putt rings.** Auto-putt can now have a second ring round the hole: 1 putt inside the first, 2 inside the second and 3 from further away. Pick one ring or two, and how far out each one is, on the Play page under Game > Putting.
- [Improved] **Your numbers come up at once.** Carry, total, height and the rest now show as soon as your launch monitor sends the shot, not once the ball has landed. Each number also keeps its place on the screen.
- [Improved] **The camera follows the ball better.** With wedges and the shorter irons, it now watches the ball climb and goes after it the moment it starts to come down. On chips it stays at the same height and moves toward the hole with the ball. On every shot it keeps to the ball's path, and once the ball lands it turns to show you the flag. If you go over the green, it stops short of the flag so you see both. The Follow the ball setting is for woods, hybrids and long irons. If you've set it to never, that still counts for every club.
- [Fixed] **Menus stay where you are.** Changing a setting could send the page back to the top. Every page now stays where you scrolled to, in the main menu and in the menu during a round.
- [Improved] **The auto-putt ring is easy to see.** It's a thin white dashed ring until your ball is close enough. Then it flashes and turns into a thick, glowing pink ring. With two rings, the outer one turns orange. It only lights up when your ball is on the green, because a ball on the fringe or in the rough doesn't count, even inside the ring.
- [Fixed] **The view on the driving range.** The camera kept turning to one of the flags while the ball was in the air. It now stays behind you, looking down the range.
- [Improved] **More natural divots on the tees.** They're scattered where people would really hit from, where before they lay in rows like on a driving range.

## 0.47.0 - 30 December 2026
- [New] **Share your courses with everyone.** Pick a course on the Play page and press Share with everyone to put your version in the game's library, with the mods you tick. A person checks each one first. To get someone else's, find the course in the Course builder and look under Shared versions. You can take yours down any time under My shared courses. It's still being tested, so tell us how it goes.
- [Improved] **Online backup asks if you want it.** If you haven't turned it on, the game now shows you what it does and lets you choose. It keeps your players, clubs, rounds and courses online, for every PC you play on and your phone. It's optional, and nothing is sent until you start it. It's still being tested, so we may wipe what's online at any time, but never what's on your PC.
- [New] **Two new commentators, Grant and Pat.** Grant is the deadpan announcer and Pat is the ex-player who gets carried away. They were recorded ahead of time, so they sound more like people and talk to each other without a wait. The voices were made with AI. Go to Settings > Commentary and press Download Grant and Pat: it's free, about 100 MB, and only downloads once. They don't say players' names.
- [New] **Slow motion from fast swing cameras.** The swing replay now keeps every picture your webcam sends, so a 180 fps camera gives you all 180. The replay slows down through impact on its own, and you can pick full, 1/4 or 1/8 speed instead under the picture. The Impact button now looks for impact in the video itself. Turn on Swing replay in the second screen's menu.
- [New] **Your mods go with an online game.** When you host, players who join now also get the models you placed on the course, and your flag, grass and sand pictures, so they see it as you do. They only download what they don't have, and their own mods don't change. To be asked first or play without them, set The host's mods under Join a game on the Online page.
- [New] **Practice drills at your own distances.** The Practice page has two new drills. In Approach ladder, set three flags at any distances, hit to each in turn and count how many finish close enough. In Target scoring, score points for finishing near the flag, and pass the round to move on to the next one. You choose the distances, how close counts, the points and the goal, and your results are kept in History. Range games must be on in Add-ons. Thanks to Vandal for both.
- [New] **Pick your water color.** If the ponds and creeks on a course look too green or murky, press R in a round, open Water and choose Water color: clear, blue, deep blue, turquoise, green, brown or dark. It covers the whole course, or tick Pick ponds to color some on their own. The sea keeps its color. Press Save for this course to keep it. Thanks to Marko.
- [New] **Move your ball on the tee.** Press N before your tee shot, then slide the ball with the aim and club keys or click where you want it. You can go anywhere on your tee box, from side to side and back from the markers. Press N again when you're happy. Thanks to Marko.
- [New] **See your shot through thick brush.** Press B and the trees, bushes and tall grass in your way are hidden until you hit. It's only the picture: the ball still hits them. Thanks to Marko.
- [New] **Swap mods with friends.** Go to Add-ons > Mods and press Save as a zip to save one mod or all of them in a file to send. Your friend opens it there with Add its mods, and the game asks before replacing a mod of the same name. The Online backup page has it too.
- [Improved] **Edit and share from the Play page.** In the new menus, editing, updating, sharing and deleting a course are now together in one row under its name on the Play page. Load a shared course and Mods are at the bottom, beside Course library. Before, you had to open the Course library to find them.
- [New] **More for launch monitor apps.** An app that sends your shots to the game can now ask where your ball, the pin and your aim are, the slope you're standing on, and where each shot finished. If you make one, the guide is at https://github.com/socman1984-hub/BigSplashGolf/blob/main/docs/connectors.md
- [New] **Your AI assistant can place your models.** If you use an AI assistant with your courses, it can now put up the buildings and objects from your mods folder, turn and size them, and take them down again. Load the course again to see them.
- [New] **Build the real clubhouse from your photos.** Claude can turn your photos into a 3D model with Blender, which is free, and put it on your course. A little map shows where it thinks the building goes, and you can move it before it starts. Press Build from photos in the course builder, the course editor or the course designer (R in a round): the guide takes you through it and copies what to paste.
- [Improved] **Easier short shots without a launch monitor.** The swing meter now waits when you open it, so you can see the power you need, aim and change club first. Press X again to start the bar, or on a gamepad press X and pull the right stick back when you're ready. The bar also moves more slowly on chips and pitches, so you can stop it in time. Thanks to SamA923 and AZDesertRat.
- [Fixed] **Missing trees after a dropped connection.** If your internet dropped for a moment while a course was being built, it could end up with fewer trees than it should. The game now tries that part again. If a course looks short of trees, update it in the course builder.
- [Fixed] **Connecting Claude Code.** Newer versions of Claude Code refused the command the game copied. Copy it again from How to or the course editor's AI assistant tab. The assistant also finds your courses and mods now if you keep them somewhere else, or if Documents is on OneDrive.
- [Improved] **Drops that get you out of the trees.** Press U, or Take a drop in the round's menu, when you're stuck in the woods or a bush. The drop now looks for the nearest spot with a clear shot, no nearer the hole, where before it could leave you among the same trees. It costs a stroke, or nothing if you set Taking a drop to Costs nothing in Settings. The game reminds you of the key when you're in trouble. Not in online games yet. Thanks to Marko.
- [Improved] **Your own lidar goes with a shared course.** If you built a course with your own lidar heights, Share this course now puts them in the file, so your friend gets the same ground as you. You both need this version. Share it again if you sent one before.
- [Improved] **Shared courses are checked first.** When you load a course someone sent you, the game now looks through the whole file before using any of it. If the file is damaged or something in it can't be right, it tells you and leaves your own courses alone.
- [Improved] **New courses build faster.** Building a course now takes less than half as long, and big courses gain the most. The aerial photos download several pieces at a time, and getting the course ready for the game is much quicker, also when you update one. You can still pick another photo in the course builder, and it downloads when you do.
- [Improved] **See how far a build has got.** The Course builder now shows a progress bar and a percentage while a course is made. The panel also keeps still, where before it flashed and changed size with every message.
- [Improved] **A new icon, and Big Splash Golf folders.** The game has its splash icon now. If you're new, your courses go in a Big Splash Golf folder in Documents. If you already play, everything stays in the folder it's in.
- [Improved] **Courses look more real.** Fairways, tee boxes and rough have finer grass and softer mowing stripes. Clear days have more natural light, afternoon skies are a deeper blue with taller clouds, and you can see into the shallow edges of ponds. The picture also stutters less when the view jumps to another part of the course.
- [New] **Your ball leaves its mark.** It leaves a track where it rolls through sand, and a darker trail through morning dew. Pitch marks are deeper after a fast, steep landing or on wet ground, and sand and bits of turf fly when you hit. It's only for looks, so the ball rolls the same as before, and it doesn't show in Simple graphics.
- [Improved] **Better-looking parked cars.** The parking lots on every course now have nine Big Splash cars: a sedan, hatchback, SUV, minivan, pickup, van, coupe, supercar and open-top roadster, in a mix of colors. They have see-through windows with seats inside, lit headlights and detailed wheels. The golf carts are Big Splash ones too, with golf bags on the back: a row of them stands ready by the clubhouse, wherever there's room beside the path or parking lot, and some are parked by the tees.
- [Improved] **New hole signs, benches and more.** Every course now has better-looking hole signs, benches, ball washers, bins, bunker rakes, yardage posts and tee markers. The markers match the color of their tee.
- [Improved] **Proper hitting bays on the driving range.** You now hit from a turf mat on a concrete bay, with numbered walls carrying the Big Splash Golf logo, baskets of balls, golf bags, benches and new distance boards.
- [Improved] **Clearer scoreboards for practice.** The driving range, the range games and drills, and putt-putt have a new scoreboard with bigger numbers and your last shot or score at a glance. Press Details for the rest, such as your shot numbers or each hole's score. Regular rounds look the same as before.
- [Improved] **New boats to sink.** Sink the boats has five new sailboats, each in its own colors.
- [Improved] **Better-looking putt-putt.** All three putt-putt courses have a new windmill, stone tunnel, rope bridge, lily pads, flower beds, signs, picket fence and real trees. The holes play the same as before. The camera now follows your ball through the windmill and the tunnel, and the shot line shows each bounce where it happens.
- [Fixed] **Courses that wouldn't build on some PCs.** The game gets a course ready in a hidden Edge or Chrome, and on some PCs it never answered, so every course failed after four minutes. The game now gives up sooner and tries your other browser, then an ordinary window. Leave that window open: it closes by itself. The game starts with whatever worked last time.
- [News] **Some courses need another name.** A few famous courses don't want their names used in games. When you build one, the game asks for a different name and suggests some, or you can type your own. If you already have one, it asks the next time you play it. Only the name changes.
- [News] **The assistant's name changed.** The command and settings the game copies for Claude now call it bigsplashgolf. If you connected Claude before, it still works and you don't need to do anything.

## 0.46.1 - 28 December 2026
- [New] **New menus.** The main menu has a new look: flick through your courses by photo, mark favorites, then press Quick play or Set up round. In a round, Esc opens a matching menu, and Finish hole shows the score it will record first. If you prefer the old look, press Classic menus on the Play page, or change Menu style in Settings > Game > Display.
- [New] **The caddie can aim for you.** Turn on Shot auto-aim in Settings > Help while you play, or in the round's menu. If your driver goes 220 yards and drifts right, the map's yellow aim ring sits left of the fairway's middle at 220, and a teal dot shows where the ball should land. It aims again when you change club. Move the aim yourself and it leaves it alone.
- [New] **Aim at the middle of the screen from one side.** If you hit from left or right of the middle, set Where you aim in Settings > Game > Camera to the middle of the screen. The ball stays lined up with yours and your aim stays in the middle. Pick it if your launch monitor points there. Straight ahead of the ball is still the default.
- [New] **A separate spot for putting.** If you putt from a mat beside your hitting mat, set Ball when putting in Settings > Game > Camera, or in the round menu's Camera tab. The picture moves there when you're on the green or have the putter out, and moves back for your next full shot.
- [New] **Uneekor (experimental).** A new launch monitor choice for shots sent by the community Uneekor Connector. It hasn't been tried with a real Uneekor yet; reports welcome.
- [New] **VTrack (experimental).** A new launch monitor choice, with the steps to connect it through rēlā. One player has it working with a real VTrack; more reports welcome.
- [New] **Your round on a floor projector or dashboard.** Other programs on your PC can now read the distance to the flag, lie, wind, shots and scores as you play. The data stays on your computer, and Live data feed on the Add-ons page turns it off. If you make one of these programs, the guide is at https://github.com/socman1984-hub/BigSplashGolf/blob/main/docs/live-feed.md
- [New] **A walk through the add-ons.** The first time you start the game, it shows you each add-on with a picture, what it does and where to find it, and you choose the ones you want. If you already play, it only asks about add-ons that are new since your last version. Go through them all again with Walk me through them on the Add-ons page.
- [New] **Online backup (still being tested).** Copy your players, clubs, rounds, range games and courses online and share them between your PCs. We may wipe everything online at any time as we test, but never what's on your PC. To try it, tick Online backup on the Add-ons page, then press Start backing up under Players > Online backup. Names, shots and courses are encrypted, and only your sync code opens them. What we can see is at https://bigsplashgolf.com/privacy.html
- [New] **See your golf on your phone (still being tested).** If you're trying the online backup, open https://bigsplashgolf.com/my-golf.html on a phone, tablet or computer and type your sync code. You get your scores, trends, rounds, clubs and range games, and can play each hole's shots again on a map. The page only shows your golf: it can't change or delete anything.
- [New] **Choose who plays next.** With two or more players, set Play order in the round's setup. Each player can finish the hole before the next one tees off, or the left-handers and right-handers can each finish it together, so you change sides once a hole. Furthest away first is still the default. Scrambles and online games keep their usual order.
- [New] **Pick the team's ball in a scramble.** Set Next shot from to The team chooses in the round's setup. Once everyone has hit, you see how far each ball is from the pin and its lie, and pick the one to play. The game picking for you is still the default.
- [New] **Everyone putts in a scramble.** Tick Everyone putts in the round's setup, and when one player's putt goes in, the rest of the team still get theirs. The first putt in sets the team's score. To skip the rest, choose Finish this hole in the round's menu.
- [New] **Scrambles online.** Host an online game with Scramble picked, and each player chooses Team A or Team B in the lobby. Play as one team or against each other. Everyone sees each shot, anyone on the team can pick the ball to play, and Everyone putts works too. If somebody leaves, their team plays on. Online scrambles always take turns. All of you need this version.
- [New] **Your launch monitor's own carry.** Press I in a round and tick Monitor's carry to see it beside the game's carry, which counts the wind, lie and slope. The driving range shows it too. It needs a launch monitor that sends its carry.
- [New] **A bigger ball.** If the ball is hard to see, set Ball size up to 400% in Settings > Game > Screen layout, or in the round's menu under Settings. Only its looks change: it flies, rolls and drops the same.
- [New] **Mulligans show on the scorecard.** A hole where you took one has a small M beside its score, or M2 for two. The scorecards in History and on the second screen show it too. It is only a note: the score stays the same.
- [New] **Bigger or smaller shot numbers.** Set the shot data's size from 75% to 300% in Settings > Game > Screen layout, or press I in a round and see it change. If the numbers don't fit in one row or column, they take another.
- [New] **Put your own 3D models on a course.** Add a clubhouse, statue or sign saved as a .glb file to a mod, then press R in a round and place it from the Structures tab. You can turn and scale it, and the ball bounces off it. The guide is at https://github.com/socman1984-hub/BigSplashGolf/blob/main/docs/modding.md
- [New] **Grow your own trees.** Put a tree saved as a .glb file in a mod's trees folder. In a round, press R, open Trees, and pick it under Drawn as for a whole species, for one tree, or for one you add. The guide linked above covers trees too.
- [New] **Grow your own tall grass.** Put a clump of grass saved as a .glb file in a mod's grass folder. In a round, press R, open Grass, and pick it under Add a plant. Set how thick, how tall and what color it is, and it moves in the wind. You can use it in grass biomes too. The guide linked above covers it.
- [New] **Your own blades on the greens, fairways and rough.** Model a small square patch of blades, save it as a .glb file named for what it replaces, such as fairway.glb, and put it in a mod's turf folder. It shows on every course, in the color and stripes of the grass it stands on. The guide linked above covers it.
- [New] **Sounds on the course.** Hear the club, the ball landing, trees, splashes and the cup. Drivers, irons, wedges and putts come from recordings of real golf shots, and landings differ on grass, rough, sand and cart paths. Birds sing in dry weather, most of all in the morning, once the scenery has downloaded. Set how loud each is in Settings > Game > Sound or in the round's menu, where you can also turn the club hit off.
- [Improved] **Fuller, more natural rough.** Blades now curve, lean and vary in height, with fewer gaps and less black between them. Close to you they stir in the wind, and they press down under the ball. The step from the first cut up to the rough is softer, and the rough far off sparkles less.
- [Improved] **Mowing lines in the rough.** Soft, wide mowing lines now follow the edges of the fairways and bunkers, then straighten out across open rough. They show more or less with the sun and where you stand.
- [Improved] **Warmer light and softer trees.** On clear days the sun is stronger, shadows are softer, there's more light under the trees, and the sky is bluer. Distant trees look smoother, with less speckle. New rounds now start at 4:30 in the afternoon. To change it, press L in a round, where Sun behind you puts it back as it was.
- [Improved] **Divots where players really hit from.** The worn spots on the tees are now between and just behind the markers, and point down the hole.
- [Improved] **Water that moves when a ball lands in it.** The surface dips where the ball goes in, then a swell rolls out and bends the reflections as it passes. It replaces the pale rings and white froth. A faster ball makes bigger waves, and they stop at the bank.
- [Improved] **How long each set of tees is.** The Tees list in a round's setup now shows the course's length from each one, such as White · 6,214 yards. If a hole doesn't have that tee, it counts the one you'd play there instead.
- [Improved] **Rain ripples to match.** Raindrops on ponds and creeks now make small moving ripples in the water, more of them the harder it rains.
- [Improved] **Commentators who talk to each other.** With two commentators, one is now a calm caller and the other a former player who takes every shot personally. They tease, disagree, react under each other's lines, cut in at big moments, and come back later to things they said earlier in the round. Replies come as quickly as in a real conversation, and both voices are the same loudness.
- [Fixed] **Shots going to another simulator.** If another simulator or its connector was open, it could quietly take the shots meant for this game. The game now keeps its connection, and tells you if another program already has it.
- [Fixed] **Mulligans with two or more players.** Backspace now takes back the last shot even after the turn has passed to the next player. Whoever hit it plays it again with the same club, and the shot comes off their score. Once the next player hits, it's too late. A shot that finishes the hole can't be taken back, and online games still have no mulligans.
- [Fixed] **Gimmes and auto-putt in a scramble.** The first ball to stop on the green could finish the hole before the rest of the team had hit. Now everyone hits first.
- [Fixed] **Courses no longer replace each other.** Building a second course with a Korean or Japanese name could overwrite the first, and so could two courses with the same name. Each one now gets its own folder, and so does a course a friend shares with you. If you lost one this way, build it again from the Course builder.
- [Fixed] **Shared courses keep all your changes.** Deep rough you painted, the water's look and your flyovers were left out of a shared course. They now go with it, so share it again if a friend is missing them.
- [Fixed] **Whole course out of bounds.** Drawing a small Out of bounds shape in the course editor put every hole out of bounds, because it replaced the course boundary. Now only the ground inside that shape is out. If a course of yours is stuck like this, open it in the course editor, delete the white Out of bounds shape and press Save.
- [Fixed] **Splashes come on time.** The splash waited until the ball reached the bottom of the pond, and even longer in a slow-motion replay. Now it comes as the ball meets the water.
- [Fixed] **Trees you can see before the scenery downloads.** A course played before its scenery had downloaded showed no trees, but the ball still hit them. Now they show as simple shapes until the real ones arrive.
- [Fixed] **No more flash when you change a setting.** Picking from a dropdown in the menus made the whole screen flash for a moment. Now only what you changed changes. With a lot of courses, each choice in a round's setup is quicker too.
- [Fixed] **Loading screen text stays one size.** While a course loaded, the text could shrink and grow again, most of all at 1440p and 4K.
- [Fixed] **Straight lines in the rough.** Faint straight lines could show in the rough where lighter and darker patches met. They're gone.
- [Fixed] **No more black tufts in the tall grass.** On courses colored from the aerial photo, clumps of wild grass looked almost black from some sides. They are now the same straw color all the way round.

## 0.46.0 - 24 December 2026
- [News] **The game is now called Big Splash Golf.** Its old name was already used elsewhere. Your courses, players, settings and rounds stay where they are, and it still updates itself. The website and downloads are at https://socman1984-hub.github.io/BigSplashGolf/
- [News] **A new license.** The game is now under the Mozilla Public License 2.0, which suits a game made with Unreal Engine. The course helper stays under the GNU GPL v3. It's all still free and open source.
- [New] **Buildings, fences, roads and train tracks.** Press R during a round and open the new Structures tab to place houses, barns, shops and more, or draw a fence, a road or a track. The course editor's Buildings, roads tab does the same on the map. The ball bounces off what you build.
- [New] **Randomize a building's look.** Each press gives it new walls, roof, windows and colors. You can also set its style and size, turn it, move it, or change it into another kind of building.
- [New] **Change the buildings a course came with.** On the Structures tab, click the clubhouse or any house on the course. Take it out goes at once, and Put it back returns it. Make it mine swaps it for one of yours in the same place, which you can move, turn, size and restyle.
- [New] **Finish a round another day.** Pick Save and quit in the round's menu, then Resume round at the top of the Play page. The game keeps one unfinished round at a time. Online rounds, the range, practice and putt-putt aren't saved this way.
- [New] **Slope heatmap.** Press G for colors on the fairway and green, again for the green only, and again to turn it off. It is off when you start a round, and only the grid comes up by itself, on putts, until you hit. Blue is flat and red is steepest. A key on the minimap shows the slope each color means, in percent. Settings and the round's menu set how strong the colors are, hide the key, and pick what comes up on putts: the grid, the heatmap or nothing. If you had turned the grid off before, turn it off again there.
- [New] **Pick the clubs you carry.** The new Players > Clubs page has everything from a mini driver to wedges. Share one bag or give each player their own. The caddie, the range's games and the club keys use only those clubs.
- [New] **Practice your misses.** Practice my misses, in History or on the final scorecard, sets up as many as three of the shots that cost you most, with five tries at each. Practice shot in History does it for any one shot. These tries don't count in your history.
- [New] **Your landing spread on the minimap.** After five measured full swings with a club, an outline shows where your shots with it tend to land. It turns orange over sand, water or out of bounds, and the caddie uses it when picking a club.
- [New] **Play with a gamepad.** Turn on Gamepad and stick swing under Add-ons, then pull the right stick back and push it through to swing. Settings > Game > Playing > Stick swing sets how forgiving it is. The main menu still needs a mouse.
- [New] **Add-ons page.** Turn extras such as range games, online play, the caddie and the commentators on or off. They're all on to start with, except the gamepad. Turning one off keeps its settings and scores.
- [New] **Use your own pictures.** Change the ball, flag, grass and sand under Add-ons > Mods, which has a button to start a mod of your own. To use someone else's, put its folder in the mods folder.
- [New] **Broadcast camera.** Long-lens and greenside cameras, on replays only or on live shots too. Full broadcast adds instant replays and a highlights reel at the end of the round, except online. It's off until you pick it in Settings > Game > Camera.
- [New] **Choose the course's monitor.** Pick your projector in Settings > Game > Display > Monitor and the game opens on it every time.
- [New] **Line the picture up with your ball.** If you don't hit from the middle of the screen, Settings > Game > Camera > Ball on the screen moves the picture left or right.
- [New] **Move the yardage off the flag.** The small box with the distance and height to the pin can sit left or right of the flag, or be hidden. It's under Settings > Game > Screen layout, or press I in a round.
- [New] **Seasons and more life on the course.** Broadleaf trees change color through the year, except in hot, dry places. You'll also see groundskeepers, distant golfers, trails in the morning dew, puddles after heavy rain, and footprints in bunkers.
- [New] **Save your best shots from History.** Use the Save button beside a shot, or press K while watching its replay. The Saved shots page can play all the ones from a course in a row.
- [Improved] **See who's up next.** With two or more players, the list shows how far each one is from the pin and who plays after this shot.
- [Improved] **Yardages on the range's games.** Every target shows how far away it is. The one you're aimed at is gold, and its yardage is beside your club too.
- [Improved] **Commentators judge you by your level.** Set Judge me as, from beginner to tour pro or by your handicap, in Settings > Commentary or the round's menu.
- [Improved] **Commentary that changes every round.** If you've set up Claude for the caddie, it can write the commentators' lines as you play. A model on this computer can write the second commentator's replies. Written by AI sets how much, or none.
- [Improved] **Putts show the height to the hole.** You see how far it is uphill or downhill and what the putt plays like on the flat: "2 in uphill, plays like 26 ft". The slope grid and aiming dashes are thinner.
- [Improved] **More realistic spin on greens.** The first bounce always goes forward, then the spin takes hold. About 8,000 rpm stops near its mark, and a wedge at 10,000 rpm or more spins back.
- [Improved] **Bigger, livelier splashes.** A ball in the water throws up drops, spray and froth, and the rings spread to match. A drive sends up a plume and a chip only plops. The splash comes up right where the ball went in, and the rings stop at the bank. Replays and the range's pond have them too.
- [Improved] **Replays from History keep going.** Back and Next go through the rest of the round, Watch the whole round plays it in order, and H lists every replay on the course.
- [Improved] **Big courses load much faster.** PGA National took nearly 13 minutes and now takes about 3. The loading bar moves more evenly too.
- [Improved] **Less video memory.** About 5.9 GB instead of 7.3 GB on a test course at 1080p and Epic quality. If your card still runs short, Settings > Game > Display > Video memory lowers it further.
- [Improved] **A little faster on wooded courses.** Distant trees hidden behind something are no longer drawn, and the rest get simpler a little sooner.
- [Improved] **Real trees in the woods around the course.** The woods just past the course's edge use the same detailed trees as the course, on every quality but Low.
- [Improved] **A simpler launch monitor page.** It shows only what your monitor needs. The swing coach now goes only by numbers your monitor really sends.
- [Improved] **Add terrain files in the game.** The Course builder page has an Add terrain file button, and says whether each file covers the course you've picked.
- [Improved] **Better mountains and swamps.** Mountains have sharp ridges and real-looking rock instead of smooth, blurry green domes. Swamp ponds have fuller reeds and duckweed that move in the wind.
- [Improved] **Slopes show in Free View.** Fly round the hole with the heatmap or grid on. G works there too.
- [Improved] **Key bindings are easier to find.** They're under Settings > Key bindings.
- [Fixed] **Square Golf Home stopping after one shot.** Its lights went off and the game said it wasn't ready. The game now sets it ready again after every shot.
- [Fixed] **Flat, flooded courses in Sweden and Finland.** They were given Norway's height data, which has nothing there. Build the course again to get its real ground.
- [Fixed] **Cart paths and dry grass turned into bunkers.** The course builder makes far fewer of these mistakes when it looks for bunkers in the aerial photo. Build a course again to use it.
- [Fixed] **The ball going through wooden fences.** It hits them now. These fences have moved from the Bridges tab to the Structures tab.
- [Fixed] **Faint rings in the grass.** They showed where the fairway meets the green and along some fairway edges.
- [Fixed] **A gap between creeks and their banks.** The water stopped short and left a strip of bare bed showing. It now reaches both banks, and more reeds, grass and stones grow along the edge.
- [Fixed] **Black squares on the trees around the course.** From the air, the woods past the course's edge looked like smooth green balloons with square holes. They have leaves now.
- [Fixed] **The designer's brush missing the mouse over water.** Over a pond or creek, the ring sat well away from the cursor. It now stays under it, so lily pads go where you point.
- [Fixed] **White ponds and gold blobs in the distance.** Far-off ponds looked like flat white shapes, and distant tall grass could show as gold blobs.
- [Fixed] **Test and pick slowing the game down.** It could raise the render resolution to 100%. It now keeps yours or lowers it.
- [Fixed] **Graphics quality showing Custom (mixed).** This happened when only the render resolution was different. It names the quality you picked now.
- [Fixed] **History's list jumping back to the top.** It stays where you scrolled it when you pick a round.

## 0.45.1 - 21 December 2026
- [Fixed] The X key both started the swing meter and opened the round's Camera tab. The Camera tab is on M now, and X is the swing meter's alone. Either can be changed on the Keys page.
- [Fixed] **Spin that doesn't add up.** Since 0.45.0, when a launch monitor sends back spin and side spin that don't match the total spin and spin axis it sends with them (rēlā's shots curved too far), the ball now flies by the total and axis.

## 0.45.0 - 21 December 2026
- [New] **Sloped lies.** A ball on a slope plays as if you stood on it. Uphill launches higher and downhill lower; with the ball above your feet it goes left and hooks, below them it goes right and fades (the other way round left-handed), and more so with a lofted club. The line under your lie says what to expect, and the caddie allows for it in the club and the aim. On by default: turn it off with Sloped lies in Settings or the round's menu (it's always on online).
- [New] **Online without setting up your router.** When you host, the game asks your router to let the other players in by itself (UPnP), and the Online page shows a game code, seven letters and digits, to give them in place of the address. They type it where the address went. If the router can't do it (UPnP turned off, or an internet provider that shares one address between homes), the page says so and forwarding the port by hand works as before.
- [New] **A swing without a launch monitor.** Press X for the swing meter. The first press starts the bar rising, the second sets the power (a gold tick marks what the shot needs; past full is an overswing), and the third, as the marker comes back, is the strike: on the line it flies straight, early it's pushed and sliced, late it's pulled and hooked. It works for putts too. The key can be changed on the Keys page.
- [New] **Your practice plan, at the top of the Practice page.** From your last ten rounds it shows where you lose the most strokes (off the tee, approach shots, around the green, putting), the numbers behind it, the distance your approaches cost you most from, and a button that starts the practice for each.
- [New] **Handicap from your rounds.** The Players page shows the handicap your rounds in History work out to, with a button to play off it.
- [New] **Course conditions.** The ground can play firm or soft. With live weather, rain in the last couple of days leaves it soft (the ball stops sooner) and a dry week leaves it firm (more bounce and run, quicker greens). Settings > Course conditions, and the round's menu, can set it soft, normal or firm every time. The wind box says when the ground is firm or soft, the caddie knows, and online everyone plays the host's ground.
- [New] **Highlights.** The round's menu and the replays list (H) have a Highlights button that plays the round's five best shots one after another, chosen by strokes gained, hole-outs, long putts, the longest drive and approaches left close. Past rounds on the course have it too.
- [New] **A button for your own terrain on the Course builder page.** It opens the page where your own GeoTIFF heights (.tif) are added, which the game had no way to open before.
- [New] **Your own AI assistant can work on your courses.** Claude Code, Claude Desktop and the like connect to the course helper (on your own subscription) and can look at a course from above, compare it with photos of the real one, and plant or take out trees, paint tall grass, lay rocks (a boulder, a rip-rap bank, a stone wall), say what a building is, and change the look. The course editor's new AI assistant tab shows how to connect it, lists every change it made, marked on the map, with Keep or Remove for each, and can hold its changes for you to approve first. What it saw and the game can't build goes on a wish list for the developers.
- [New] **Earlier versions of a course.** Every save keeps the course as it was, in very little space. The course editor's Versions tab lists them with what each changed, marks the differences on the map, and puts an earlier one back or deletes it.
- [Improved] **Course editor.** One Save puts everything in the game, saying first how long it will take. Buildings and public roads can be deleted, a pond's penalty area moves and goes with it, and a pond can be natural, clean, or a swamp with scum, reeds and dead trees.
- [New] Scenery for each course's region (parkland, alpine, warm, desert, links or Pacific coast): its turf, planting, rocks and haze, and ponds and creeks planted to match. Under the trees, a forest floor of leaves or needles, roots and young trees; mist that settles in the dips at a morning tee time, dew on the grass, and cloud shadows drifting across the course.
- [New] **Turf.** Four more grasses in the Grass tab (bentgrass, Bermuda, ryegrass and fine fescue), mowing passes and wear shared by the ground and the blades, and old divots and repaired pitch marks. Bunkers get their proper depth and a finish to suit the course, and buildings walls, roofs and windows to suit their use and region, streaked and darkened in the rain.
- [New] **Shots leave their mark.** A divot from an iron, a pitch mark on the green, a splash of sand from a bunker. The ball has dimples and a shadow under it, tee markers and benches fit the region, and ducks, drifting leaves and distant mowers liven up the course.
- [Improved] **Flight camera.** As the ball comes down the camera moves so the ball and the pin are both in the picture. Settings > Camera and the round's new Camera tab (M) set how far behind and how high it follows, which side, how fast and whether it shows the pin, and can replay the last shot with them.
- [New] Picture brightness in Settings > Display and the round's menu (Darker to Brightest), for projectors and bright rooms, and grass no longer turns near black under a grey sky. The grass designer's colors now work on courses colored from the aerial photo.
- [Improved] Canadian courses are built on Canada's own 1 m lidar, and courses near the border use it first.
- [Fixed] Streams keep to their channels instead of spreading over the banks and onto greens, each tee box goes to the hole it belongs to, mapped bridges are kept, and no tree grows inside a building.
- [Fixed] A hole beside an indented course boundary could go missing; an export without the aerial photo failed; a course exported again while the game was open had paths and water floating over the old ground; rela in OpenGolfSim mode didn't follow the club picked in the game; three of the Fast caddie voices wouldn't download.

## 0.44.1 - 18 December 2026
- [Fixed] An update could stop over and over with "The update didn't download" and need Try again pressed many times. A dropped connection on one of the big files now picks up again by itself from where it stopped, and the message only comes up if the connection keeps failing.

## 0.44.0 - 18 December 2026
- [New] **Commentators.** A round on a course can be called like a broadcast, by one voice or two, in a serious, funny or mean mood, on every shot or the highlights only. The hole introduced, a word on where the ball's heading, what came of it and the score when it drops. Two commentators talk to each other and call each other by name, remember your round (the second ball in the water, a run of pars, a birdie after a bogey), sound livelier for an ace, an eagle, a chip-in or a long putt, and name each player as the turn changes. The caddie's model can write a line about your round as you play. On the driving range's games they call each ball and the result. Off as the game comes: Settings has a new Commentary page, and the round's menu has it too.
- [New] **The crowd under the commentators.** A roar for a hole in one, an eagle, a chip-in or a long putt dropping, applause for a close approach, a birdie or a big drive, "aww" for a lip-out, a groan for the water and a gasp for out of bounds. It can be turned off on its own.
- [Improved] **Caddie voices.** A faster voice engine and 19 voices to pick from (with Hear it), on the Caddie page and in the round's menu. A line said before is reused instead of made again.
- [Improved] **The caddie always says where to aim.** At the pin, or so many yards left or right of it, from the wind and your own shot shape. Its answer can be shown again after it fades (CADDIE - Show what it said, under the hole box), and the HUD labels the lie, club and caddie rows.
- [New] **Gimmes.** A third way to putt beside Putt everything and Auto-putt. Putt until the ball stops inside a 2, 3, 4 or 6 ft circle, then the next putt is given. Kept with the round in History and shown online.
- [New] **Every putt shows where it's aimed.** A dashed line along the green to a marker at the hole's distance, and the HUD says how far left or right of the hole you're aimed. Putt auto-aim (Settings > Help while you play, off as the game comes) starts the aim already turned for the break.
- [New] **Garmin R50 (experimental).** A launch monitor choice, through the community KG2L Universal R50 Connector sending to this PC on port 921. Not yet tried with a real R50.
- [Fixed] rela set to OpenGolfSim now shows ready and plays its shots on port 921.
- [Fixed] **Square Home.** The green light comes on for every club, not only with the ball straight in front of the monitor. The game's Square bridge now tells the Home its real clubs (the Omni is as before).
- [New] **Your own terrain.** In the Course builder or the lost course page, add GeoTIFF heights of your own (latitude/longitude, UTM, the British, Canadian and New Zealand grids and more, in metres or feet), and a build uses them wherever they cover the course, blended into the downloaded heights at their edge.
- [Improved] **Hole numbers.** The builder keeps the map's own hole numbers ("7A", "Hole 7"), and two nines mapped with the same numbers are offered as Nine A, Nine B or all 18. In the editor, typing a number another hole has swaps the two, and Earlier / Later move a hole in the round.
- [New] **Scenery fitted to each course.** The aerial photo, the ground and the trees decide a dry, alpine, warm, links or temperate look. Young trees and scrub along the forest edges, tee signs with the hole and par, 100, 150 and 200 yard posts, rakes by the bunkers, parked carts, weathered wooden bridges, birds circling and hares feeding, cloud shadows, and flags, grass and trees moving in the same gusts.
- [Improved] Roads fitted to the ground with kerbs, shoulders and road markings, car parks with parked cars, and drives and paths up to the buildings.
- [Improved] Distant woods are real instanced forests instead of flat strips of trees, and Banff's clubhouse, terrace and grounds are detailed.
- [Improved] Riverbanks with stones, reeds and sedges, smoother creek banks with no steps, creeks that sit in their banks, and water that ripples and foams round the stones.
- [Improved] **Coastal courses.** Smooth rock cliffs and wet sand along the shore, no grass on bare faces, and waves that break and wash back.
- [Fixed] Tall grass no longer glares or glows against a low sun.
- [Fixed] Big buildings no longer get towering, pyramid roofs, and a tee the map is missing gets a tee box, so you play off tee instead of rough.
- [Improved] If the course helper doesn't start, the message gives Windows' reason, with a hint to check the antivirus when access is denied.

## 0.43.1 - 16 December 2026
- [Fixed] In 0.43.0 the course's ground drew as a grey checkerboard. The ground's material used more textures than the graphics card allows; it now packs the fairway, green, tee, bunker, path, fringe and road into two.

## 0.43.0 - 16 December 2026
- [New] **Games on the driving range (Practice).** Target practice (rings round the target greens, 10 for the bullseye, a set number of shots), Closest to the pin and Long drive (players take turns, every ball marked in its player's colour, the best kept), Golf bocce (a par 3 played in ends, on the range or any course's par 3, first to 11, 15 or 21), Knock-down (towers, walls, pyramids, castles and a city block of physics blocks to knock over), Balloon pop, Hoops, Sink the boats (a pond with boats sailing across the range) and Exactly 21. Each card shows a picture of its game, and every game you finish is kept in History's new Range games view.
- [New] **Swing coach on the driving range.** Each shot read for face, path and strike (from club data when your launch monitor gives it, else from the ball's start and curve), the faults ranked by the yards they cost you, eight drills graded ball by ball at three levels, a 12-ball skills test out of 100, your tempo, and Ask the coach or Look at my swing for Claude's view of it.
- [New] The caddie can give its thoughts before each shot without being asked: turn on Before each shot in the round's menu or Settings > Caddie. The answer is worked out the moment the shot is ready, so it's there as you set up, and waits for the hole's flyover to finish.
- [Improved] The round's menu (Settings) now chooses who the caddie's answers come from (the best there is, Claude, a model on this computer or the game's own words) and turns its voice on or off, mid-round.
- [Improved] **A caddie model on your own computer is much quicker.** It runs on the processor, where it answers in seconds, instead of waiting for the graphics card the game is using. Settings > Caddie picks the model that fits your PC (Gemma 4, the larger one on 12 threads and 16 GB of memory or more), downloads it with one button and uses it straight away.
- [Improved] **The caddie is its own part of the screen layout.** Its club, why, and what you asked, on the course screen, the second screen, both or neither.
- [New] **Putt-putt.** Two more courses of nine holes, Lakeside (water, narrow bridges, a volcano, a mill race) and The gauntlet (a post slalom, a tunnel, a windmill behind a hump, a moat), picked on the Putt-putt card.
- [New] **Recreate a lost course.** In the Course builder, rebuild a course that's gone from an old aerial photo. Pin a few spots that haven't changed, click each hole's line, and the greens, tees, fairways, bunkers, ponds and trees come from the old photo.
- [Improved] **Distant land.** Woodland all the way out to 9.6 km and denser near the course, mixed pine, spruce and broadleaf woods on the hills, a treeline and snow on the summits, a forest floor under the trees, rock ledges and ridges on the mountains, and shading along the ridges. Beyond the course, streams, roads and the roofs of valley towns, and the course blends into the land round it without a seam. Clouds sit above the mountains instead of across them.
- [Improved] Mapped buildings near the course get their own architecture, sit properly on the ground instead of floating, and have their grounds landscaped from the aerial photo: trees and shrubs round them, and their paved and gravel drives and paths kept.
- [Improved] Tees, greens and fairways have smooth, rounded edges instead of corners, the trees' shadows in the aerial photo no longer show as a dark rim along their edges, and tee grass stays on the tee's flat top instead of running down its bank. Rebuild a course in the Course builder to get these.
- [Improved] Where the map gives no hole locations, the pins go where a greenkeeper would cut them: well in from the edge, on flat ground away from tiers and banks, and spread front, back, left and right over the days.
- [Improved] New Zealand courses are built on the national 1 m lidar.
- [Improved] Putts skid before they roll, as a struck putt does, so a putt hit for 4 m goes about 4 m instead of running nearly twice as far. The slope grid's colours read like a real green (red from 4%), and its dots move at a calmer pace.
- [Improved] O watches the hole's flyover again. The round's menu has a tick box for the keys along the bottom, and scrolls on small screens.
- [New] The Ground tab has an overhead view, straight down over the ground (W A S D to slide across, Q and E lower and higher), for shaping a bunker or hollow from above.
- [Fixed] The minimap's Front / Pin / Back line always fits, with the numbers beside their marks on the map.
- [Fixed] The Mevo+ live view keeps its shape, centred with its guide box.
- [New] A log of everything that connects on port 921 (Saved\Logs\port921-log.txt), to send if a connector says it's connected but no shots come through.
- [New] Every fourth "Did you know?" on the loading screen is a Chuck Norris golf fact.

## 0.42.1 - 14 December 2026
- [Fixed] On some PCs the scenery and updates wouldn't download, and Download the scenery and Check for updates did nothing ("the release's file list didn't download"). The game now carries its own list of trusted certificates instead of relying on the ones Windows happens to have, and if GitHub can't be asked about updates, missing scenery still downloads.

## 0.42.0 - 13 December 2026
- [New] **Hole flyovers.** Each hole starts with a flyover from tee to green, low over the ground (Enter skips it). Settings picks the flyover, a view from above or straight to the ball, and the course designer's new Flyover tab lets you set up a hole's own flyover from camera views you place.
- [New] **A Menu button in the round (or Esc).** Watch the flyover again, finish the hole (what it would likely take, plus a penalty stroke), skip a hole, go to any hole, see the scorecard, or quit. Online, skipping or changing hole asks everyone first. Click a player's name to make it their turn.
- [New] **Practice on a course.** Any hole, nothing scored, the ball dropped anywhere you click on the course or minimap, then every shot from that spot or played on from where it finishes.
- [New] **Houses round the course.** Where OpenStreetMap has no buildings, the homes come from Overture Maps' outlines, many with their real heights. Big and L-shaped homes are built along their own outline instead of standing as plain blocks, and every house gets its own roof (shingles in eight colours, metal, terracotta, cedar shakes, flat roofs), wall colour, trim, shutters, front door and one of six garage doors, all varied along the street.
- [New] **Swimming pools.** Found in the map and the aerial photo, and dug into the ground with tiled walls and floor, water, a stone coping and a paved deck. A ball in a pool on the course is in the water; in a garden's pool it's out of bounds. Rebuild a course in the Course builder to get its pools.
- [Improved] **The second screen.** Lock a part in place, parts snap to edges and each other and never pile up, and a menu ticks each part on or off and tidies them up. New parts: the last shot traced from the side and above, this round's shots, the scorecard, round stats and strokes gained, the hole and the course in your past rounds, and your averages with the club in hand.
- [New] **Swing replay with any launch monitor.** Pick a webcam (or the Mevo+'s own camera) and each swing is cut out and kept to watch again, slowed or a frame at a time.
- [New] **Course designer.** A Water tab to grow lily pads, cattails and reeds and choose each pond's edge (wet mud, grassy bank, sandy beach, stones) and bottom, and a Deep rough tab to paint deep rough onto the rough or rub it back out.
- [New] **Course defaults.** Set up a course's grass as you like it (the turf, sand, rough and tall grass), then Save as course defaults in the grass designer, and every new course starts with it. Clear defaults goes back to the game's own.
- [Improved] The minimap gives the distance to the front and back of the green as well as the pin.
- [Improved] The course list shows a photo of each course or its club's logo, fills in at once, and has Large, Compact and List views.
- [Improved] Collars round the greens are an even, smooth band, and pond banks are a dark wet edge with the bottom fading out as the water deepens.
- [Fixed] New courses' rough comes in the right green instead of dark.
- [Improved] **Course builder.** Map data comes from the game's own map tiles round the world's golf courses, so building no longer waits on busy public map servers; a failed aerial photo no longer stops a build, and a course whose boundary is in several parts keeps all its holes.
- [Improved] If the scenery download is missing, the menu says so and one button fetches it, instead of courses loading bare.
- [Improved] Updates download several files at once, so big updates start much sooner.
- [Fixed] Simple graphics no longer draws the sea over the land.

## 0.41.0 - 11 December 2026
- [New] **Virtual caddie.** A club suggested for every shot, from your own recorded distances and how you're hitting it today, shown under the club in a round. Ask the caddie questions out loud (hold a key, or say "Hey Caddie") and it answers by voice, using Claude, a free local model through Ollama, or the game's own plain advice. Settings > Caddie sets it up step by step, or turns it off.
- [New] **A second screen.** Send the shot data, minimap, hole, wind, standings and a launch monitor card to a window on another monitor, and drag each where you like on it. Each part can show on the course screen, the second screen, both or neither (Settings > Screen layout).
- [New] **Shape the ground during a round.** The course designer (R) has a new Ground tab to raise, lower, smooth, flatten, roll and put back the ground with a brush, add mounds, hollows and ramps, and undo or redo. The ball plays the new ground straight away, the grass, trees, flag and tees follow it, and it's saved with the course. Bare ground clears the grass and everything standing on it.
- [New] **Share a course.** Share this course on the Play page writes a small file (about 320 KB) for a friend, and Load shared builds it on their PC with your changes on top. Delete a course from the Play page too.
- [New] Club boost (Settings, off or +3% to +25% ball speed). History keeps the launch monitor's own numbers, and online everyone sees who has it on and accepts it or leaves.
- [Improved] **Lies matter more with long clubs.** A driver, fairway wood or long iron loses more speed from rough, sand and tall grass than a short iron, and a hybrid only half as much as the iron it replaces. The HUD's lie line shows the figure for the club in hand, and the caddie counts it.
- [Improved] Replays (H) now include every shot of past rounds on the course, with date, round and player filters. Watch a whole round or list in order, step with Back and Next, or let it play on by itself.
- [New] **History.** Export your rounds as every shot (CSV), scorecards (CSV) or everything (JSON).
- [New] **ProTee VX (experimental).** A new launch monitor choice for shots sent by the community VX Connector. It hasn't been tried with a real VX yet; reports welcome.
- [New] A launch monitor log for the Garmin R10, Square Golf and FRP devices (Saved\Logs\bridge-log.txt), to send if the monitor connects but no shots come through.
- [Fixed] **Storms and rain.** You can see the course again. The haze is lighter, wet turf no longer turns navy, and the light under heavy cloud shows the grass green.
- [Improved] **The turf and rough.** A rough that looks like rough, with thin, still blades in soft patches and no smearing as the camera moves; olive fairways and greens; tall grass a natural straw; tan bunker sand again.
- [Fixed] Mowing stripes run one way across each whole fairway, green and tee, instead of breaking where another hole is nearer.
- [Improved] Pins go where the map has them, when a course's map marks them.
- [Improved] The minimap and the photos in the menu and editor have richer, more even summer colours.
- [Improved] **Course builder.** Choose what to build by dragging a box on the aerial photo, neighbouring courses included, and how far the distant land reaches. Shapes the map leaves out are traced from the photo for you to check, the clearest aerial photo is picked for you (choose another if you like), and Denmark and Australia have detailed lidar ground. If the course helper can't start, it now says why.
- [Improved] **Course editor.** Trace a shape by dragging a loose loop round it in the photo, or scribble over part of it, and the tracing view (T) makes greens, fairways, sand and water stand out. Right-click a corner to remove it. Other holes' tees show too.
- [Improved] **Settings are tidier.** Display, Sound, Playing, Screen layout and Updates and files, each on its own page. Sound picks the speakers and the microphone the caddie listens on.
- [New] A warning on start when your NVIDIA driver is old enough to close the game while it loads, with a link to update it.
- [Fixed] A crash going back to the menu; a ball stuck on a tree top or a roof holding up the round.
- [Improved] Drives run out a yard or two less on the fairway.

## 0.40.0 - 6 December 2026
- [New] **Round history.** Every round you play is kept, shot by shot. The menu's new History tab shows each round's scorecard, stats, strokes gained for each part of your game, and every hole's shots drawn over the aerial photo. Pick a player to see their trends: a handicap-like index, score, putts, greens, fairways and driving over time, club gapping, best and hardest holes, and personal bests. It shows how much space the rounds take, and you can delete any of them.
- [New] With a launch monitor, each shot's ball and club data (ball speed, launch, spin, club speed and the rest) is kept with it and shown in History, and a table gives your averages with every club. Tick Full swings only to leave out chips and pitches.
- [New] **Watch a shot again.** V replays your last shot at full, half or quarter speed, and K saves it. In a round, H lists the round's shots and the ones saved on that course. Online, you can show a replay to everyone: it plays if they all say yes. The menu's Saved shots page lists your saved shots to watch again on the course.
- [New] **Screen layout.** In Settings, or the I panel during a round, put the hole info, wind, standings, minimap and shot data in any corner or edge, or hide them. The wind now shows at the top middle and reads headwind, tailwind, left to right or right to left.
- [Improved] **The menu's tabs are grouped into six.** Play, Practice, Course builder, Players, Settings and Help.
- [Fixed] **Square Golf.** The Square now follows the club you pick in the game, instead of staying on the club it connected with.
- [Improved] Play a round goes straight to the loading page instead of sitting for several seconds first, and a spinner keeps turning while the course is built.
- [Improved] New asphalt on car parks and cart paths, and every parking bay has its white lines, empty ones too.
- [Improved] Fuller rough with no bare patches, right up to the first cut, and it still looks like rough far down the hole. The first cut has its own short blades.
- [Improved] Bunkers have round, natural edges, the collars round the greens a smooth one, and no dark line or pale lip shows where a green meets its collar.
- [Improved] Ponds have smooth shorelines with no pale blocks under the water by the shore, and calmer water. A creek mapped in pieces is joined up across the gaps, and two ponds side by side no longer have a creek between them.
- [Fixed] Pressing ; could leave you stuck in a frozen free view with no keys working.
- [Improved] **Course editor.** Cart paths can be picked, moved and reshaped. Auto-align moves the shapes, and the aerial photo, to line up with what's in the photo, and Restore puts them back. Find car parks outlines paved lots the map is missing. Each surface can take the aerial photo's colours or the game's, and moving a bunker fills in its old hollow.

## 0.39.1 - 4 December 2026
- [Fixed] After updating to 0.39.0 the fairways, cart paths and some other ground showed a grey and white checkerboard instead of grass.
- [Improved] The tee boxes, fairways, greens, collars and bunkers have their own new turf and sand.
- [Fixed] A fairway's mowing stripes run one way along its whole length again, instead of changing direction partway down, and they're a little lighter. A course you changed in the course editor in 0.39.0 gets this the next time you save it there.
- [Improved] The free camera stops 1.5 m above the ground, so you can't sink it into the grass.

## 0.39.0 - 4 December 2026
- [New] **Mix your own turf.** In the course editor's new Grass tab, pick the grass for the tee boxes, fairways, greens, rough and tall grass from pictures of every grass the game has, then tick Mix in under up to two more to blend them in, in natural patches about 20 m across. Sliders set how much of each, and a preview above the list shows the ground as you'd see it in a round, with the mix in its patches (drag to move, mouse wheel to look from higher or lower).
- [New] 28 new grasses to choose from, 45 in all.
- [Improved] The grass on the ground no longer shows a repeating pattern, near or far, and has soft lighter and darker patches like real turf.
- [New] **Out of bounds or in the water, you choose.** Replay from where you hit, or take a drop. Out of bounds, the drop is near where the ball went out; in the water, where it went in. Both cost one stroke. (Not in online games.)
- [New] **Settings > Green speed.** Play each course's own green speed, or set one from 7 to 13 for every course.
- [Improved] Every pond now has the new water, with calm ripples and a smooth edge where it meets the bank. The sea stays calmer as it reaches the shore.
- [Fixed] A tee that a map puts in a pond or creek moves to the nearest dry ground.
- [Improved] The loading screen stays up until the first view has fully loaded, so the hole no longer appears with blurry textures or missing grass, and it shows a golf fact while you wait.
- [Improved] **Course editor.** Save now puts your changes in the game straight away, only the parts you changed, and choosing no mowing stripes now turns them off.
- [Fixed] Courses keep tees and bunkers that sit just outside the course's mapped boundary when its holes use them (Pebble Beach's holes 1, 7 and 17 had lost their tees), and car parks show up on more courses.
- [Improved] The flight camera follows the ball more smoothly, and the shot data settings open with I.

## 0.38.0 - 30 November 2026
- [New] **Stuck in the bushes? Press U for an unplayable lie.** One stroke, and the ball is dropped within two club lengths, no nearer the hole, on clear ground away from the bushes. If there's nowhere clear that close, it goes back along the line from the hole, or failing that to where you played the last shot from. (Not in online games yet.)
- [Fixed] **A ball sitting in or against a bush can always be hit out.** The bush it's in no longer soaks up the shot.
- [Improved] Bushes in the way while you line up a shot now fade like the trees do, and both are less see-through than before. In Settings, Plants in the way turns this on or off and sets how see-through they are.
- [Improved] The flight camera sets off after the ball just after it peaks, instead of waiting until it's well on its way down, and follows a little to one side, the side the ball curves to, so the tracer no longer runs straight down the middle of the picture.
- [Improved] **New water for the sea and the biggest ponds.** Detailed waves that run out to the horizon, gentle ripples on the ponds following their own shapes, and surf along the coast. Creeks and smaller ponds keep the water they had.
- [Improved] **Online.** The Online page shows your address over the internet as well as on your home network, with the port, so players outside your home can join (forward the TCP port to this PC on your router).

## 0.37.0 - 30 November 2026
- [New] **How to.** A new menu tab that walks you through building a course and changing it later, in four short lessons: build a course on the Course builder page, look it over in the editor (holes, tees, pins and shapes), set its trees, tall grass and looks, and change it during a round with the course designer (R). Each step shows a sketch of the screen with the part to look at lit up, and buttons open the real page, so you can try each step as you read it.
- [New] **Try it on a course.** Pick one of your courses and open it in the editor, or start a round on it. A few seconds into that round a message reminds you to press R for the course designer.
- [Improved] The Course builder's Find a course box has a How to build one button that opens the first lesson.
- [New] The website has a new course guide with the same lessons in more detail, with pictures of each screen.

## 0.36.0 - 30 November 2026
- [New] Simple (cartoon) graphics, a new graphics quality for slow PCs and laptops: the course in flat, bright colours with a thin dark outline, keeping the mowing stripes, round cartoon trees and pines made of cones, bushes as blobs, grey rocks, still blue water and a clear sky. It needs a quarter or less of the graphics card's work of the usual look and runs in DirectX 11. The trees are exactly the ones the ball hits. Pick it in Settings, or let Pick for this PC choose it on a slow graphics card.
- [New] **The ball meets bushes and rocks.** Thick bushes catch it and slow it hard, a rolling ball stops within a metre or so of one, and rocks are hard and lively, so a ball landing on one kicks off.
- [New] **Walls at the water's edge.** Where a green, collar or tee comes close to a pond, or round an island green, a stone or timber wall holds the edge. A ball from the water bounces off it, and one rolling off the turf goes over and in. On the designer's Bridges tab pick stone, wood or no walls, add a wall along a pond's edge between two clicks, or pick any wall to change it or take it out; the picked wall is marked in gold.
- [New] Every hole's flag and cup stands on the course, and every tee has a pair of markers in its colour. In calm air the flag hangs beside the pole in folds, flying out flatter as the wind rises.
- [Improved] **Course designer.** Move a tree, rock or bush by clicking Move, then where it goes.
- [Improved] Bushes are seen as far off as the trees, so distant woods no longer stand bare between their trunks.
- [Fixed] The sun is in place the moment a new hole comes up, instead of the shadows sweeping round.
- [Improved] The rough's edge round the greens is a smooth curve instead of small steps. A course you built before gets it when you put it in the game again.
- [Improved] The wind box's arrow turns with the camera, so it stays right in the free view, and the auto-putt circle turns green as soon as the ball rolls inside it.

## 0.35.0 - 29 November 2026
- [Improved] **Real ground under courses outside the US.** Courses in the Netherlands, England, Scotland, France, Flanders, North Rhine-Westphalia, Norway and Canada are built on 1 m lidar from each country's own survey, and courses in Japan on a 5 m model, instead of coarse worldwide elevation. Flat courses show their real mounds, bunkers, ditches and dykes instead of made-up bumps. A course you built before gets it when you build it again on the Course builder page.
- [New] **A new sky.** Ultra Dynamic Sky's sun, clouds, fog and lightning, with its own rain, wet surfaces, haze, and the sound of rain, wind and thunder. The sun stands where the real one does at the course's time of day.
- [New] A ball hidden in the rough or long grass has an outline round it. Settings > Ball in long grass picks the outline, the tag or nothing.
- [New] **Keys.** A new Settings page to choose your own keys. Each action in a round gets two keys (click one, then press a key), it warns you when a key does two things, and one click puts the game's own keys back. Esc always opens the menu.
- [Improved] The rough rises out of the first cut, from a third of its height at the edge to full height a metre and a half out, instead of standing along it like a wall.
- [Fixed] No more grass growing up through bridges, and the tall grass no longer spreads over the tee boxes.
- [Fixed] Two ponds close together at different levels are joined by a creek where the ground dips between them, instead of a dry hole with the upper pond's water hanging in the air over it.

## 0.34.0 - 29 November 2026
- [New] **Metric or imperial.** Settings has a Units choice. Imperial shows yards, feet, mph and °F; Metric shows metres, km/h and °C. Every screen switches together, at once: the hole and the pin, the minimap, the shot data, the wind and weather, the scorecard, the putt circle, the driving range and the menus.

## 0.33.0 - 28 November 2026
- [Improved] Bushes fill in under the trees wherever they stand together, in forests and copses, so the woods look full. They never grow on the fairways, greens, tees, sand, paths or water.
- [Improved] **Course designer (R in a round).** Its tabs are now Grass, Trees, Rocks, Bushes and Bridges. On Bushes you can click a bush to make it bigger or smaller, draw it as another shrub or take it out, add bushes where you click, and turn them all on or off, pick their look, size and how many.
- [New] **Pick each surface's grass texture.** The grass designer's Grass textures has a dropdown for the fairways, tees, greens, collars, first cut, rough and tall grass, from the Fab grass surfaces in the game. You see it at once, and Save for this course keeps it.
- [Improved] **The turf is sharper up close.** One crisp grass texture near you, instead of two layered over each other.
- [Improved] The first cut is smooth mown turf, with no speckled strip of short blades along every fairway.
- [Improved] The fairways, tees and greens have a new cut-grass texture.
- [New] **Ground mist.** A thin layer over the hole at dawn, a little at dusk, more in still, damp air, in fog and in rain, torn up by the wind. The weather panel (L) has a Ground mist setting: none, light, as the weather has it, or heavy.
- [New] Mountains on the horizon only where the real land round a course rises into a range, about as high as it really is. Flat country has none. The driving range has its own mountains with clouds round them.
- [New] A tag shows where your ball is when it's hidden in the rough, deep rough or heather.
- [Fixed] The ball stays put in the deep rough and heather on a slope, instead of rolling on down the hill.
- [Improved] **Shot data (D).** Move each number Up or Down to show them in your own order.
- [Improved] **Chips and pitches.** The camera following the ball keeps the bottom of the flag in the picture.
- [Fixed] The fairways and greens no longer glare with the sky when you look along them, and there's no pale ring round the greens.
- [Fixed] **Low and Medium shadow quality.** No more patches of missing shadows on a wooded course in full sun.

## 0.32.0 - 28 November 2026
- [New] **Playing with others.** Everyone's name is listed at the top left, in order of play, with their strokes on the hole. Whoever is up to hit is outlined in gold and marked UP.
- [Improved] **The camera on a full shot.** It stays where you hit from and tilts up to watch the ball climb, then, once the ball is on its way down, goes after it from behind along its flight.
- [Improved] The shot tracer stops where the ball lands and fades away, and there's none for shots from close to the green, where it only got in the way.
- [Improved] **Minimap.** Pointing at it no longer covers the hole with distances. They show in the bar under the map (how far, how far on to the pin, and what's there), and the map's own labels are for where you clicked to aim.
- [Improved] Ponds have a smooth, rounded shoreline, without square teeth along the water's edge, and the grass grows right down to the water instead of stopping short of a bare strip.

## 0.31.0 - 28 November 2026
- [Improved] **The ground under the rough looks like real ground close up.** Moss, soil and twigs between the blades, instead of a bright, wavy pattern.
- [Fixed] The deep rough is a green a little greyer than the rough, no longer a pale straw-coloured patch beside it.
- [Fixed] No more blocky, checkered shadows across tees and fairways when the sun is low.
- [Fixed] The windows on the houses no longer seem to blink or sparkle from a distance.
- [Improved] **Course editor, Buildings.** What a building is (house, clubhouse, barn ...) is a dropdown, and The game's guess says what the game thinks it is.
- [Improved] **Course editor.** Plants, a forest's Planted out, the tree species and the shot data's items are dropdowns and tick boxes instead of buttons that change when you click them.
- [Improved] **Settings.** Graphics quality shows Custom (mixed) when its parts are set to different levels.
- [Improved] The frame-rate bar (P) shows where the camera is, so a screenshot with it on says exactly where something was.
- [Improved] Courses put in the game from now on (or again, with Put in the game (full)) get a cleaner fairway map, and the first cut grows all the way along the fairways.

## 0.30.0 - 27 November 2026
- [Improved] **The scorecard looks like a club's own card.** Each hole's yardage from your tees, par and your score, birdies circled and bogeys boxed, Out, In and Total. After each hole it counts down to the next.
- [New] **Go straight to the next hole.** Tick the box on the scorecard, or turn it on in Settings (Between holes), and the card no longer stops you after each hole. Tab still shows it any time.
- [Improved] **The ball stops sooner on sloping fairways.** As it slows it settles into the grass, so a wedge onto a bank no longer creeps back down for ages. Each cut holds it a little more, from the fringe to the deep rough.
- [New] The minimap zooms in as you get closer to the hole, and its + and - buttons (or the mouse wheel) zoom in or out further.
- [Improved] Auto-putt's circle has thicker dashes, and turns green when your ball stops inside it.
- [Improved] **The rough looks deeper.** Its blades shade each other and the ground, darker down among the roots, and the same for the rough's tufts and the tall grass.
- [Fixed] No more grass poking up through the sand in the bunkers.
- [Fixed] Tees, fairways and greens with the game's colours no longer show what was in the aerial photo (parked carts, straw-coloured rough along the edges), and their mowing stripes run one way across each one instead of turning partway. To see these on a course you already have, open it in the course editor and use Put in the game (full).
- [Fixed] Ponds and creeks are a dark olive green from above, not black.
- [Improved] Every choice in the course editor and the grass biome studio is now a dropdown list showing all the options, and on/off settings are tick boxes.
- [Improved] **Trees and rocks designer (R in a round).** A tree you pick shows the forest it belongs to, with a button to pick that forest.
- [Improved] **Settings.** Graphics quality shows Custom (mixed) when its parts are set to different levels.

## 0.29.1 - 27 November 2026
- [Fixed] The rough took no sunlight, so from high up or far off it showed as a dark navy blue, with a bright line where the course met the land round it.

## 0.29.0 - 27 November 2026
- [New] **Online games.** Play a round with friends on other computers from the new Online page. One of you hosts the Play page's course and round; the others join with the host's address (on the same network, or over the internet with TCP port 7787 forwarded on the host's router). You all need the same version of the game.
- [New] Anyone without the course gets it from the host, only the files they don't already have. If yours is a different version of it, you choose: keep yours and save the host's beside it as a copy, or overwrite yours.
- [New] Online, take turns and watch each other's shots, or everyone plays at once with all the balls and tracers on screen; nobody goes on to the next hole until everyone has finished it. The host's weather is everyone's, and nobody can change the course during an online game.
- [New] **Rapsodo MLM2PRO.** A new choice in the Launch monitor panel, through the free MLM2PRO Connector. Set it up as its own instructions say, and in the Connector send to this PC, port 921. Putts still come from the game.
- [New] **Course editor, Tall grass.** Mark a patch - click a patch of tall grass (found in the photo or painted) and it becomes an area of the grass biome picked, traced round its edge.
- [New] **Course editor, Trees.** Pick trees yourself for a forest (shift-click them or shift-drag a box), join one forest to another with Join another forest to it, and Go to it to see a forest whole.
- [Improved] **In a round (R), Trees and rocks.** Go to it flies the free view to see the forests picked.
- [Improved] **Course editor.** Save and Close show a list of exactly what you've changed since it was last saved, to confirm, with Save and close, Close without saving or Keep editing.
- [New] **In a round (R), Bridges.** Click one end, then the other, and pick its shape (flat or arched), rails, look (wood, stone or white) and width. Pick one later to change it or take it out. The ball plays off its deck and bounces off its rails.
- [Improved] Rain falls round wherever you're looking, the free view too. Heavy rain and storms bring a grey mist, and heavy rain takes a little carry off the ball (about 5 yards off a 240-yard drive in a storm).
- [Improved] **Grass biome studio.** Each grass has a checkbox to grow it, and folds away under +/- (Fold all closes them). A forest's How many goes up to 10 times as many trees.
- [Improved] The rough looks smoother from far off, without a faint repeating grid over the deep rough.
- [Improved] **Building a course.** The OpenStreetMap servers are timed and the quickest is asked first, so a busy server slows a build less.

## 0.28.0 - 26 November 2026
- [New] **Auto-putt.** On the Play page, Game > Putting > Auto-putt. Once your ball stops on the green the hole's done: 1 putt from inside the circle round the hole (6, 10, 15 or 20 ft, painted on the green), 2 from further away.
- [New] **Updates as the game starts.** If there's a new version the game asks first. Update now downloads it with its progress shown, then installs it and starts the new version; Not now plays this one.
- [Improved] The flight camera follows behind the ball again as it did before 0.27, and on the ball's way down it turns toward the pin so the flag stays in view as it lands and rolls.
- [Improved] Trees in the way while you line up a shot are see-through now instead of hidden (their shadows stay). The ball still hits them.
- [Fixed] The grass biome studio's preview no longer washes out pale when you show one grass alone or fly up high.
- [Improved] **Mevo+.** A swing it saw but couldn't read shows a message in the round, so you know to hit again.

## 0.27.0 - 26 November 2026
- [Improved] **New ball physics from the latest OpenFairway.** The flight is fitted to tour averages, launch-monitor shots and a trajectory calculator (carries within about a yard of the calculator), landings on grass read each impact's angle and backspin, and the roll-out is fitted to real launch-monitor roll. A topped shot runs along the ground the way it really does.
- [New] **A TV-style camera.** It follows the ball up, then holds its height as the ball comes down, so the fairway, the green and the hole stay in view as it lands. Once the ball is rolling the camera glides down behind it, with the hole in view when it's close.
- [Improved] **Lining up a shot among trees.** The trees right in front of you, between the camera and about 40 m along your aim, are hidden so you can see where you're aiming. They come back as you swing, and the ball still hits them.
- [Improved] **Grass biomes.** Every grass is listed with a picture of it beside its name (ticked if the biome uses it). Click a picture to see that grass alone in the 3D preview.
- [New] **In a round (R), Trees and rocks.** Pick one or more of the course's forests, see them outlined on the course, and make them thicker or thinner, bigger or smaller, or plant them with one of your forests.
- [New] **In a round (R), Grass.** Choose which grass biome the course's tall grass grows, and each area you drew in the course editor.

## 0.26.2 - 25 November 2026
- [New] **rēlā.** A new choice in the Launch monitor panel. rēlā (docs.rela.golf) connects many launch monitors, such as SkyTrak, GC2, FlightScope, Nova, Mevo+, R10 and Square. In rēlā, under Settings > Simulator Connection, send to this PC (127.0.0.1) and port 921.

## 0.26.1 - 25 November 2026
- [Improved] New course is now called Course builder. A course already in the game is edited from the Play page: pick it, then Edit this course. Update its map data is there too.
- [Improved] The Course builder no longer looks up what's mapped as soon as you pick a course: press See what's mapped there, and a moving bar shows it's working.
- [Improved] **Grass biomes.** Each kind has a checkbox and stays in its place in the list when turned on or off. Each is folded to one line until you open it (+), or use Open all and Fold all.
- [Improved] **Grass biomes and forests.** Fly round the preview with W A S D, Q / E down and up, the right mouse button to look and Shift to go faster. The camera no longer goes under the grass.
- [Improved] The course editor's choices of grass biome and forest are dropdown lists.
- [Fixed] The sea mist draws properly again instead of with a plain stand-in material.

## 0.26.0 - 25 November 2026
- [New] **Mevo+ live view in the game.** The Launch monitor panel shows the Mevo+ camera, with the "ball here" guide, to help you line up the ball. It works whether or not the Mevo+ is armed.
- [New] **Mevo+ fast shots (Launch monitor setup, off by default).** Full swings take off sooner. The ball starts from the radar's first reading and waits a moment for the measured spin (0.7 s unless you change it, from 0.6 to 3 s).
- [Improved] The shot data shows both of the Mevo+'s spin readings, the first estimate and the final one.
- [Improved] Full swings always use the Mevo+'s net and simulator mode, which reads spin on every shot and finishes sooner. The setup no longer asks you to choose a detection mode.

## 0.25.0 - 25 November 2026
- [New] **Grass biomes.** In New course > Grass biomes, mix the tall grasses, wildflowers, heather and ferns into your own "biome" (how many of each, how tall, in what patches, what colour) and see it grow on a preview plot as you change it. Five come ready made: heathland, wildflower meadow, links dunes, woodland floor and the game's own tall grass.
- [New] **Forests.** In New course > Forests, mix tree species into a forest (how many of each, drawn as which model, how tall, how close, and the grass under them), with a live preview. Four come ready made.
- [Improved] Your biomes and forests are kept for every course, in the game's Library folder in Documents.
- [New] In the course editor, give a course's tall grass a biome, or draw areas with their own (the rough stays one even colour).
- [New] In the course editor, click inside a group of trees to mark it as a forest (or draw one), then make it thicker or thinner, its trees bigger or smaller, or give it one of your forests. It's in the game the next time you play the course: no rebuild needed.

## 0.24.0 - 20 November 2026
- [Fixed] **Creeks are full of water right to their ends.** No more dry dirt where a creek meets a pond, and the creek joins the pond at its level.
- [Fixed] A pond that sits above a creek is held back by a grassy bank instead of its water hanging in the air.
- [Improved] Creek banks are gentle grassy slopes instead of steep dirt cliffs, and a wide river's bed is full of water instead of bare dirt.
- [New] Rain makes small rings on ponds and creeks, more of them the harder it rains.
- [New] Parked cars in the car parks, in a car park's usual mix of colours.
- [Fixed] Greens are smooth turf, without dark specks.
- [Improved] The rough looks like grass much further out, all the way round a long hole's green, and the game runs a little faster.
- [Fixed] Grass at the edge between two cuts no longer shows pale slivers.

## 0.23.0 - 20 November 2026
- [Improved] **More natural grass colour.** A true living-lawn green instead of lime, a touch darker on every cut.
- [Improved] Fairways and tees are a smooth mown carpet, without separate blades sticking up.
- [Improved] Ponds have smooth, rounded edges, with the water and grass meeting all the way round: no jagged shoreline, no ledge and no gap between the water and the bank.
- [Improved] The plain box cars are gone from the car parks (cars from a car pack can stand there instead).

## 0.22.0 - 20 November 2026
- [Improved] **Brighter, more natural grass.** Fresher lime greens on every cut, and a longer, lusher rough that glows when the sun is behind it.
- [Improved] **The rough looks like real grass all the way out.** Its ground is now made from the game's own grass, not a flat green.
- [Fixed] Water flows around rocks in creeks instead of running straight through them.
- [New] A splash and spreading ripples when your ball goes in the water.
- [New] A sandy beach along the sea, and the water's edge follows the shore smoothly.
- [Improved] Ponds fill right up to their banks, and are darker and greener the deeper they are.
- [Improved] Cart paths have smooth, straight edges.
- [Fixed] **Rain.** No more wall of rain in the distance, splashes only on hard ground, and a natural rain sound.
- [Fixed] Wildflowers no longer show as yellow blotches from afar.

## 0.21.0 - 19 November 2026
- [New] **Real houses round the course.** The homes along the fairways are now proper houses, with roofs, windows, porches and garages, instead of plain blocks.
- [Fixed] **Calmer shores.** No more white surf washing up over dry land at the sea.
- [Improved] Ponds fill right up to their banks, and creeks run without a white edge of foam.
- [Improved] Darker, greener rivers and streams, getting darker the deeper they are.
- [Fixed] Rocks in a creek now sit on its bed instead of floating.
- [Improved] The deep rough blends into the rough instead of meeting it at a hard line.
- [Fixed] The camera stays above the water.

## 0.20.0 - 19 November 2026
- [New] **New water everywhere (Tidewright).** Ponds and lakes ripple in the breeze and mirror the trees, rivers and streams flow downhill between their banks, and the sea rolls in with real waves, whitecaps and surf breaking along the shore.
- [Improved] Water hazards play just as before.
- [Improved] Runs as fast as before.

## 0.19.1 - 18 November 2026
- [Improved] **Smooth grass lines.** The rough meets the tees, fairways, collars and bunkers in a clean curve again, not a jagged one.
- [Improved] **Matching colours.** Every cut is now the same fresh green, lighter the shorter it's mown - the greens lightest, then the fairways and tees, then the rough - so the course reads as one lawn.
- [New] **A deep rough.** Thick, knee-high grass under the tall grass, so you can see where the rough ends.
- [Improved] Runs as fast as before.

## 0.19.0 - 17 November 2026
- [New] **A new sky (Meridian Sky).** The sun sits where it really is over each course at the time of day you pick, so every course gets its own light, and evening rounds end in a golden sunset.
- [New] New clouds, from a few fair-weather puffs to a grey overcast deck and dark storm clouds, drifting with the wind and casting their shadows across the course.
- [New] **Storms.** You can now see the lightning bolts, and the thunder follows.
- [New] **New rough (Greensward).** Denser, even-coloured grass that meets the first cut, the collars and the bunkers with a natural ragged edge.
- [Improved] Runs as fast as before, and on some courses a little faster.

## 0.18.0 - 17 November 2026
- [New] **A new sky.** Real clouds that drift with the wind - a few fair-weather clouds, big heaped cumulus, a grey overcast layer, dark storm clouds - and their shadows move across the course.
- [Improved] **Rain looks like rain.** A grey sky, thinner drops, splashes on the ground, rings on the ponds, and grey curtains of rain over the far end of the hole.
- [New] **The course gets wet in the rain.** The grass, paths and roofs darken and shine, and dry slowly once it stops.
- [New] **Storms.** Lightning lights up the clouds and the course, and the thunder follows.
- [New] **Sound.** Rain, wind that rises and falls with the gusts, and thunder.
- [New] **"Changing" weather.** Showers come and go during the round (now and then a storm). Live weather is fetched again every 15 minutes.
- [New] **New grass.** Fine, dense turf cut to its height - greens, collars, fairways and tees, a first cut, then the rough - with crisp mowing lines between them and the stripes in the blades themselves.
- [New] **Every surface plays differently.** The ball stops quickly in the rough, plugs in sand, and bounces and runs on cart paths.
- [New] Roads and car parks are drawn from the map (export the course again to get them). The heather is off unless you turn it on.
- [Fixed] **Water.** No more lines across streams or brown patches in ponds.
- [Fixed] The shot data tiles placed on the right sit under the minimap, not behind it.
- [Fixed] Overcast and rain skies are grey, not blue with sunshine.

## 0.17.3 - 16 November 2026
- [New] **Shot data.** Ball speed, club speed, smash, launch, direction, spin and more as tiles after each shot. Press D to pick which show and where on the screen.
- [New] The course's name, and the ball's lie (fairway, rough, bunker...) on its own line in the corner.
- [New] **Over the flag.** How far to the pin, and how far uphill or downhill it is.
- [Improved] The course editor shows the trees you took out or added in a round (R), and can put them back.
- [Improved] Saving in the course editor now also sends the game changes it hadn't received yet, such as removed bunkers.
- [New] A "Join the Discord" button and a What's new page on the menu.

## 0.17.2 - 16 November 2026
- [Improved] **Players page.** Pick each player's colour from swatches, and the chosen hand and tees are highlighted.
- [Improved] **New course.** Every course you've built is listed, including ones made with the web version, and each can be edited.
- [New] **Play page.** "Edit this course" opens the picked course in the editor.
- [Improved] **World map.** Tick boxes show or hide built courses, unbuilt ones and search results.
- [Improved] **Course designer.** The tree or rock you click is marked with a gold arrow and a ring.
- [Improved] **Course designer.** "Drawn as" and "Looks like" are drop-down lists.
- [Fixed] **Course designer.** The lists keep their place when you change something.
- [New] **Course designer.** Recolour the fairways (and tees) and the greens, saved for each course.

## 0.17.1 - 16 November 2026
- [Improved] The installer is about half the size (760 MB).
- [Fixed] A crash when a queued course finished building after the New course page was closed.

## 0.17.0 - 16 November 2026
- [Improved] **A new main page.** Search and sort your courses, the picked course up top, and the round's options in cards.
- [New] **Practice.** A driving range with target greens, every shot's numbers and averages per club.
- [New] **Practice.** Nine holes of putt-putt, with a windmill, tunnel, ramps and a pond.
- [New] **Course designer.** Colour the rough and tall grass, and fly to where a grass grows.
- [New] **Course designer.** Change, add or remove trees and rocks one by one.
- [New] Heather, wildflowers, Scots pine, hill oak and rocks to plant.

## 0.16.3 - 15 November 2026
- [New] **Build courses in the background.** Queue several and keep playing.
- [Improved] The course editor's side panel is on tabs, one section at a time.
- [Fixed] A crash drawing a course's rough.
- [Fixed] Changing the time of day under cloud no longer turns the sky black.

## 0.16.2 - 15 November 2026
- [Improved] **New course.** The world's courses grouped on the map, and how a build is going.

## 0.16.1 - 15 November 2026
- [Fixed] Building courses works in the installed game.

## 0.16.0 - 15 November 2026
- [New] **New course.** Find a real course on a world map and build it in the game.
- [New] **The course editor.** Holes, greens, fairways, bunkers, water, trees, tall grass and buildings, with most changes in the game in seconds.
- [New] **The course designer (R in a round).** The rough and tall grass, and each tree species' model, size and number.
- [New] The sea beside seaside courses.
