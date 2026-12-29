# Building the game for the Mac

Unreal can't build a Mac game on Windows: it needs Apple's Xcode. A rented Mac does. Everything that
could be got ready on Windows has been; **no Mac build has been made yet**, so expect to fix a few things
on the first one.

(Sending this to someone else with a Mac? Give them [MAC_HELPER.md](MAC_HELPER.md) instead.)

## 1. Rent the Mac

- Apple silicon (M4 or newer is quickest), 24 GB of memory or more if there's a choice, **1 TB disk**.
- macOS 15 or 26. Not macOS 27: people report Unreal 5.8 failing to build there.
- Remote desktop and SSH access, and administrator rights.

## 2. Pack the project (Windows)

Run `make_assets.ps1` first if the game's own assets have changed since the last release. Then:

```powershell
powershell -ExecutionPolicy Bypass -File unreal\pack_for_mac.ps1
```

`dist\BigSplashGolf-for-mac.tar` is about 40 GB. Start sending it early: at 20 Mbit/s up it takes about
four and a half hours. It holds the paid art, so it goes to a Mac of yours only, never to players.

```powershell
scp dist\BigSplashGolf-for-mac.tar USER@ADDRESS:
```

Later code changes: `pack_for_mac.ps1 -NoContent` makes a small one to unpack over the first.

## 3. Set the Mac up

1. **Xcode 26.1.1**, from developer.apple.com/download/all (a free Apple account will do). Epic recommends
   this one, and says 26.4 doesn't work. Open it once, then in Terminal:
   `sudo xcode-select -s /Applications/Xcode.app`, `sudo xcodebuild -license accept` and
   `xcodebuild -downloadComponent MetalToolchain`.
2. **Unreal Engine 5.8**, from the Epic Games Launcher, in the folder it suggests.
3. **Node.js 24** (nodejs.org), **Rust** (rustup.rs), **Homebrew** (brew.sh), then `brew install protobuf`.
   Rust and protobuf are only for the Bluetooth bridges.
4. **Google Chrome**: the course helper gets courses ready in it.
5. Unpack the project: `mkdir ~/golf && tar -xf ~/BigSplashGolf-for-mac.tar -C ~/golf`

## 4. Build

```bash
cd ~/golf && caffeinate -i bash unreal/make_release_mac.sh
```

The first build is slow: every material is compiled for the Mac. If the bridges are what fails, add
`--no-bridges`; if it's something after the game itself, add `--skip-build` to carry on from there. It
makes `dist/BigSplashGolf-Unreal-<version>-mac-arm64.zip`.

## 5. Check it on that Mac

- [ ] It opens, and the menu's pictures and text are right
- [ ] `helper.log` (search `~/Library` for it) says "Ready"
- [ ] A course builds in the course builder, and opens
- [ ] Ground, grass, trees, water and sky look right: no grey checkerboard, no black squares
- [ ] Mountains and houses are there (the Farcrest and Hearthline Homes plugins' first time off Windows
      or Linux)
- [ ] Frames a second, with the graphics quality and the kind of Mac written down
- [ ] A test shot (Space) flies, sounds and is scored
- [ ] A launch monitor over the network connects
- [ ] Quitting leaves no `node` or Chrome running (Activity Monitor)

A remote desktop shows few frames and no launch monitor, so the last word is from players with Macs.

**Copy the zip and `unreal/OpenTeeGolf/Saved/release_cook_mac.log` off the Mac, and bring any changes made
there back, before giving it up.** Then delete the project from it.

## 6. Give it to testers

The zip's README tells them how to open an app that isn't registered with Apple. It is over GitHub's 2 GB
a file, so it needs splitting or another host. A proper release needs Apple's Developer Program ($99 a
year): signing with a Developer ID, and notarization.

## What's different on the Mac

| | |
|---|---|
| Where things go | The helper, bridges and What's new are inside the app: `OpenTeeGolf.app/Contents/UE` |
| Permissions | `OpenTeeGolf/Build/Mac/Resources`: no sandbox (Unreal's default blocks the network and the helper), microphone, Bluetooth, Documents |
| Settings | `Config/DefaultEngine.ini`, the Mac sections: Apple silicon only, Metal SM6, signed to run locally |
| Bluetooth bridges | Built on the Mac by the script. Their maker lists Windows and Linux only: untried |
| Updates in the game | Off: the updater is Windows only |
| Webcam swing video | Windows only |
| Your own terrain | Opens the helper's page in the browser in place of a file window, as on Linux |
