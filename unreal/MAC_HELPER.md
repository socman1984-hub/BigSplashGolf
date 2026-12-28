# Building Big Splash Golf on your Mac

Thank you for helping! You don't need to know how to program. You'll install a few free tools, paste some
commands into Terminal, and wait a lot.

This game has never been built on a Mac, so **the first try will probably stop with an error**. That's
expected, and you haven't done anything wrong. Send me the log (step 7) and I'll send back a fix.

**Please keep the project files private.** They include paid art that I'm not allowed to share publicly.
Don't pass them on or use them for anything else, and delete them when we're done (step 9).

## 1. Check your Mac

- Apple silicon (M1 or newer). 24 GB of memory or more is best.
- About 250 GB of free disk space.
- macOS 15.6 or newer, or macOS 26. **Not macOS 27**: people report this version of Unreal failing to
  build there.

Apple menu > About This Mac shows the chip, memory and macOS version. System Settings > General > Storage
shows the free space. Please don't change your macOS version just for this; ask me first.

## 2. Download the project

I'll send you a private link to `BigSplashGolf-for-mac.tar`, about 40 GB. Save it in your **Downloads**
folder and **don't double-click it**; step 4 unpacks it. You can do step 3 while it downloads.

## 3. Install the tools

**Xcode 26.1.1** (Apple's tools for building apps)

1. Go to https://developer.apple.com/download/all and sign in with your Apple Account. A free one is fine.
2. Search for **Xcode 26.1.1** and download it. Please get that exact version, not the one in the App
   Store: some newer ones don't work with Unreal.
3. Double-click the download to unpack it, then drag Xcode into **Applications**.
4. Open Xcode once and let it install what it asks for. You only need macOS, not iOS or the others. Then
   quit it.
5. Open **Terminal** (press Command-Space, type Terminal, press Return). Paste these one at a time,
   pressing Return after each. The first asks for your Mac's password; nothing shows as you type it, which
   is normal.

```bash
sudo xcode-select -s /Applications/Xcode.app
```

```bash
sudo xcodebuild -license accept
```

```bash
xcodebuild -downloadComponent MetalToolchain
```

**Unreal Engine 5.8**

1. Get the Epic Games Launcher from https://www.unrealengine.com/download and sign in (a free account).
2. Go to Unreal Engine > Library, press **+** and choose version **5.8**.
3. Install it in the folder it suggests. Under Options you can untick Android, iOS and the other
   platforms, Starter Content and Templates to save space.

**Node.js 24**: from https://nodejs.org, download the macOS installer for version **24** and run it.

**Google Chrome**, if you don't have it: https://www.google.com/chrome. The game uses it in the background.

## 4. Unpack the project

When the download has finished, paste this into Terminal. It takes a few minutes and shows nothing while
it works.

```bash
mkdir -p ~/golf && tar -xf ~/Downloads/BigSplashGolf-for-mac.tar -C ~/golf
```

If macOS asks whether Terminal may use your Downloads folder, say yes.

## 5. Build it

Plug the Mac in, close other big programs, and open a **new** Terminal window. Paste this:

```bash
cd ~/golf && caffeinate -i bash unreal/make_release_mac.sh --no-bridges 2>&1 | tee ~/Desktop/golf-build-log.txt
```

Expect it to take hours the first time, with long stretches where little seems to happen. The Mac may get
warm and slow. It won't fall asleep by itself while this runs, but keep a laptop's lid open.

- **It worked** if the last line starts with `Built`. Go to step 6.
- **Anything else**: go to step 7.

(`--no-bridges` leaves out Bluetooth support for two launch monitors. We'll add that once the game runs.)

## 6. Try it

In Finder, open your home folder (Go > Home), then **golf > dist**, then the folder whose name ends in
**mac-arm64**. Double-click **OpenTeeGolf** (the game's old name). Say yes when it asks to use Documents.

Please look at these and tell me what you find, with screenshots of anything odd:

- [ ] Does it open, and do the menus look right?
- [ ] Open the **Course builder**, find a course you know, and build it. Does it finish and open?
- [ ] Do the grass, trees, water, sand and sky look right? Any gray checkerboards or black squares?
- [ ] If the course has houses or mountains nearby, are they there?
- [ ] Press **Space** for a test shot. Does the ball fly, make a sound and count?
- [ ] Is it smooth? Tell me the graphics quality it's set to.
- [ ] After you quit, does it close properly?

Then send me the **.zip** file in the **dist** folder. It's several GB; I'll tell you where to upload it.

## 7. If it stops with an error

Send me **golf-build-log.txt** from your Desktop, and a screenshot of the end of the Terminal window. The
log may show your Mac's user name in folder names; that's the only personal thing I'd expect in it.

If it says a tool **is missing**, check that part of step 3, open a new Terminal window, and do step 5 again.

If the game opens but a course won't build, send me **helper.log** too. In Terminal, this puts a copy on
your Desktop:

```bash
find ~/Library ~/golf/dist -name helper.log -path "*OpenTeeGolf*" -exec cp {} ~/Desktop/ \; 2>/dev/null
```

## 8. When I send you a fix

It will be a much smaller file, `BigSplashGolf-for-mac-code.tar`. Save it in Downloads and paste this. It
updates the project you already have:

```bash
tar -xf ~/Downloads/BigSplashGolf-for-mac-code.tar -C ~/golf
```

Then do step 5 again. It should be quicker than the first time.

## 9. When we're done

Once I've told you I have everything, please drag these to the Trash and empty it:

- the **golf** folder in your home folder
- both **BigSplashGolf-for-mac** files in Downloads

You can remove Unreal Engine (in the Epic Games Launcher) and Xcode too, if you don't want them. Keep the
game itself if you like: copy **OpenTeeGolf** to Applications first.

Thank you! You're the reason there might be a Mac version.
