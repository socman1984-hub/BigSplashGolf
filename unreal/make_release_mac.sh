#!/bin/bash
# The Big Splash Golf Unreal game as an app for Macs with Apple silicon:
# dist/BigSplashGolf-Unreal-<version>-mac-arm64.zip, with OpenTeeGolf.app inside. Runs on a Mac (Unreal
# can't build for one from Windows); a rented one will do: unreal/MAC.md has every step.
#
#   bash unreal/make_release_mac.sh [--skip-build] [--no-bridges]
#
#   --skip-build: package what's already in OpenTeeGolf/Release-Mac
#   --no-bridges: without the Garmin R10 and Square Golf bridges (they're built here with Rust: the
#                 projects they come from have no Mac downloads)
#
# Like make_release_linux.ps1: no installer, no updater. The game's own assets aren't made here: they
# come in Content/ from the Windows PC (make_assets.ps1). The course helper, its Node.js and the
# bridges go inside the app - macOS may run a downloaded app from a folder of its own, away from
# anything beside it - so the app is signed again afterwards.
#
#   UE_ENGINE: Unreal's Engine folder, if it isn't where the Epic Games Launcher puts it
#
# (every rm here names its folder as ${X:?}: an empty one stops the script instead)
set -euo pipefail

SKIP_BUILD=0
BRIDGES=1
for a in "$@"; do
  case "$a" in
    --skip-build) SKIP_BUILD=1 ;;
    --no-bridges) BRIDGES=0 ;;
    *) echo "Unknown option $a" >&2; exit 2 ;;
  esac
done
die() { echo "$*" >&2; exit 1; }

NODE_VERSION=24.19.0
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$HERE")"
GAME="$HERE/OpenTeeGolf"
ENGINE="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
OUT="$GAME/Release-Mac"
DIST="$ROOT/dist"
CACHE="$DIST/cache"

# ---- everything it needs, before an hour of building
[ "$(uname -s)" = Darwin ] || die 'This runs on a Mac.'
[ "$(uname -m)" = arm64 ] || die 'This needs a Mac with Apple silicon.'
command -v node >/dev/null || die 'Node.js is missing.'
command -v npm >/dev/null || die 'npm is missing.'
if [ $SKIP_BUILD = 0 ]; then
  [ -f "$ENGINE/Build/BatchFiles/RunUAT.sh" ] || die "No Unreal Engine 5.8 in $ENGINE (set UE_ENGINE)."
  xcodebuild -version >/dev/null 2>&1 || die 'Xcode is missing (the whole of it, not only the command line tools).'
  xcrun metal --version >/dev/null 2>&1 || die 'The Metal compiler is missing: xcodebuild -downloadComponent MetalToolchain'
  [ -d "$GAME/Content" ] && [ -d "$GAME/Plugins/Farcrest/Content" ] || die 'The Content folders are missing: they are not in git (unreal/MAC.md, step 3).'
fi
if [ $BRIDGES = 1 ]; then
  command -v cargo >/dev/null || die 'Rust is missing (rustup.rs), or use --no-bridges.'
  command -v protoc >/dev/null || die 'protoc is missing (brew install protobuf), or use --no-bridges.'
fi
mkdir -p "$CACHE"

VERSION="$(cd "$ROOT" && node -p "require('./package.json').version")"
[ -n "$VERSION" ] || die 'No version in package.json.'
/usr/bin/sed -i '' -E "s/^ProjectVersion=[^[:cntrl:]]*/ProjectVersion=$VERSION/" "$GAME/Config/DefaultGame.ini"
echo "Big Splash Golf $VERSION for Mac"

# ---- the game (Shipping)
if [ $SKIP_BUILD = 0 ]; then
  rm -rf "${GAME:?}/Release-Mac"
  mkdir -p "$GAME/Saved"
  LOG="$GAME/Saved/release_cook_mac.log"
  "$ENGINE/Build/BatchFiles/RunUAT.sh" BuildCookRun "-project=$GAME/OpenTeeGolf.uproject" -platform=Mac -clientconfig=Shipping \
    -build -cook -stage -package -pak -iostore -archive "-archivedirectory=$OUT" -nodebuginfo -unattended -utf8output -nop4 | tee "$LOG"
  # (a material that fails to compile is only a warning, and draws as a grey checkerboard: make_release.ps1)
  if grep -F 'Default Material will be used in game' "$LOG" | sort -u | grep .; then
    die "The materials above failed to compile and would draw as a grey checkerboard (see $LOG)"
  fi
fi
BUILT="$(find "$OUT" -maxdepth 3 -name 'OpenTeeGolf*.app' -prune -print | head -1)"
[ -n "$BUILT" ] || die "No app in $OUT"

# ---- the app, and what goes inside it (Contents/UE, where the game looks: UOTGHelperSubsystem::HelperDir)
NAME="BigSplashGolf-Unreal-$VERSION-mac-arm64"
STAGE="$DIST/$NAME"
rm -rf "${DIST:?}/${NAME:?}"
mkdir -p "$STAGE"
APP="$STAGE/OpenTeeGolf.app"
ditto "$BUILT" "$APP"
IN="$APP/Contents/UE"
[ -d "$IN" ] || die "$BUILT has no Contents/UE: the game's files were not packaged into it"
cp "$HERE/release/WHATS_NEW.md" "$IN/"
cp "$HERE/release/NOTICE.md" "$HERE/release/WHATS_NEW.md" "$STAGE/"
cp "$HERE/LICENSE" "$STAGE/LICENSE-BigSplashGolf.txt"
cat > "$STAGE/README.txt" <<TXT
Big Splash Golf $VERSION - Mac test build

Needs a Mac with Apple silicon (M1 or newer) and macOS 14 or newer. Getting a course ready also needs
Google Chrome or Microsoft Edge installed.

1. Move OpenTeeGolf to your Applications folder.
2. This test build isn't registered with Apple, so macOS blocks it at first. Open Terminal, paste this
   line and press Return:
       xattr -dr com.apple.quarantine /Applications/OpenTeeGolf.app
   Do this only for a copy you got from the Big Splash Golf project itself.
3. Open it. Say yes when it asks for Documents (your courses), and for the microphone or Bluetooth
   if you use the caddie's voice or a Bluetooth launch monitor.

Not on the Mac yet: updates from inside the game (download the new version instead) and webcam swing
video.

If something goes wrong, the course helper's log is helper.log: in Finder choose Go > Go to Folder,
type ~/Library and search it for that name.
TXT

# ---- the bridges, built from the same pinned versions as the others (lib/bridges.js)
if [ $BRIDGES = 1 ]; then
  mkdir -p "$IN/bridges"
  # repository, version, commit, cargo features, program
  bridge() {
    local src="$CACHE/$1-src"
    rm -rf "${CACHE:?}/${1:?}-src"
    git clone --quiet --branch "$2" --depth 1 "https://github.com/divotmaker/$1" "$src"
    [ "$(git -C "$src" rev-parse HEAD)" = "$3" ] || die "$1 $2 is not the commit expected"
    if [ "$1" = allsquare ]; then
      # (our patch: the Square Home's club codes, vendor/allsquare/README.md)
      git -C "$src" -c user.name=build -c user.email=build@localhost am --quiet "$ROOT/vendor/allsquare/home-club-codes.patch"
      cp "$ROOT/vendor/allsquare/README.md" "$IN/bridges/allsquare-PATCHED.md"
      cp "$ROOT/vendor/allsquare/home-club-codes.patch" "$IN/bridges/allsquare-home-club-codes.patch"
    fi
    (cd "$src" && cargo build --release --features "$4" --bin "$5-frp")
    cp "$src/target/release/$5-frp" "$IN/bridges/$5-frp-macos-arm64"
    cp "$src/LICENSE-MIT" "$IN/bridges/$1-LICENSE-MIT.txt"
    codesign --force --sign - "$IN/bridges/$5-frp-macos-arm64"
  }
  bridge 10over v0.2.0 11a2b818880a38f6da98f95fbcfc12cf87739e71 ble,frp tenover
  bridge allsquare v0.3.0 407288338d0bb86952c8eac3185eb51f66564ef7 btleplug,frp allsquare
fi

# ---- the course helper: what scripts/package-win.ps1 stages, with the Mac's packages and Node.js
(cd "$ROOT" && npm ci --no-audit --no-fund)
H="$IN/Helper"
mkdir -p "$H/node_modules" "$H/node"
for f in server.js mcp-stdio.js package.json LICENSE NOTICE.md README.md lib public; do cp -R "$ROOT/$f" "$H/"; done
M="$ROOT/node_modules"
part() { # package, then the parts of it to take
  local p="$1" f
  shift
  for f in "$@"; do
    mkdir -p "$(dirname "$H/node_modules/$p/$f")"
    cp -R "$M/$p/$f" "$H/node_modules/$p/$f"
  done
}
part three build examples/jsm package.json LICENSE
part jolt-physics dist/jolt-physics.wasm-compat.js package.json LICENSE
part @dgreenheck/ez-tree build/ez-tree.es.js package.json LICENSE
part leaflet dist package.json LICENSE
part leaflet.markercluster dist package.json MIT-LICENCE.txt
whole() { # package, any parts of it to leave out
  local p="$1" x
  shift
  local skip=(--exclude '*.map')
  for x in "$@"; do skip+=(--exclude "$x"); done
  mkdir -p "$H/node_modules/$p"
  rsync -a "${skip[@]}" "$M/$p/" "$H/node_modules/$p/"
}
for p in geotiff hyparquet fzstd jpeg-js @petamoriken/float16 lerc pako parse-headers quick-lru web-worker xml-utils zstddec; do whole "$p"; done
DEPS="$(cd "$ROOT" && node scripts/helper-deps.js darwin arm64)"
[ -n "$DEPS" ] || die "Listing the caddie's packages failed."
while IFS= read -r p; do
  case "$p" in
    @anthropic-ai/sdk) whole "$p" /src ;;
    onnxruntime-node) whole "$p" /bin/napi-v3/linux /bin/napi-v3/win32 /bin/napi-v3/darwin/x64 ;;
    *) whole "$p" ;;
  esac
done <<< "$DEPS"

# (Node.js, checked against the official checksums; signed by its makers, so it's left as it comes)
TAR="node-v$NODE_VERSION-darwin-arm64.tar.gz"
URL="https://nodejs.org/dist/v$NODE_VERSION"
[ -f "$CACHE/$TAR" ] || curl -fsSL "$URL/$TAR" -o "$CACHE/$TAR"
WANT="$(curl -fsSL "$URL/SHASUMS256.txt" | awk -v f="$TAR" '$2 == f { print $1 }')"
if [ -z "$WANT" ] || [ "$(shasum -a 256 "$CACHE/$TAR" | awk '{ print $1 }')" != "$WANT" ]; then
  rm -f "${CACHE:?}/${TAR:?}"
  die 'Node.js failed its checksum check. Run the script again.'
fi
tar -xzf "$CACHE/$TAR" -C "$H/node" --strip-components 2 "node-v$NODE_VERSION-darwin-arm64/bin/node"
tar -xzf "$CACHE/$TAR" -C "$H/node" --strip-components 1 "node-v$NODE_VERSION-darwin-arm64/LICENSE"
chmod 755 "$H/node/node"

# ---- does the helper start, with the app's own Node.js and packages?
PORT=18999
TRY="$(mktemp -d)"
OTG_HELPER=1 PORT=$PORT OTG_COURSES_DIR="$TRY/courses" OTG_DATA_DIR="$TRY/data" OTG_EXPORTS_DIR=- "$H/node/node" "$H/server.js" > "$TRY/log" 2>&1 &
PID=$!
OK=0
for _ in $(seq 1 30); do
  if curl -fs "http://127.0.0.1:$PORT/api/helper/ping" >/dev/null; then OK=1; break; fi
  sleep 1
done
kill $PID 2>/dev/null || true
wait $PID 2>/dev/null || true
[ $OK = 1 ] || { cat "$TRY/log" >&2; die "The course helper didn't start."; }
echo 'The course helper starts'

# ---- signed again, now there's more in it (this Mac's own signature: no Apple account). Not --deep:
# Node.js and the packages keep the signatures they came with
codesign --force --sign - --entitlements "$GAME/Build/Mac/Resources/OpenTeeGolf.entitlements" "$APP"
codesign --verify --strict "$APP" || die 'The app is not signed properly.'

ZIP="$DIST/$NAME.zip"
rm -f "${DIST:?}/${NAME:?}.zip"
ditto -c -k --sequesterRsrc --keepParent "$STAGE" "$ZIP"
echo "Built $ZIP ($(du -h "$ZIP" | cut -f1 | tr -d ' '))"
