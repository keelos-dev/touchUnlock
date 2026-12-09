#!/bin/sh
# Builds the Mac app and packs it as a dmg a Mac opens without a word: out/touchUnlock.app
# (a universal binary, signed with the Developer ID, hardened runtime, notarized and
# stapled) and a dmg of it. Done as kRDPclient's tools/package-macos.sh.
#
#   tools/package-macos.sh            build, sign, notarize: out/touchunlock-<ver>-<commit>-<time>-macos.dmg
#   TU_NO_NOTARY=1 tools/...          signed only (for trying the packing itself)
#
# TU_SIGN: the signing identity (default: the keychain's Developer ID Application).
# TU_NOTARY: notarytool's keychain profile (default macrdp-notary).
#
# The version is <major.minor>-<commit>-<UTC time>: `touchunlock update` (Updater.swift)
# reads the commit and the time out of the dmg's name to tell what is newer. Commit first:
# a build of uncommitted changes is marked -dirty and tools/publish-macos.sh refuses it.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
# every text has its English and Japanese
python3 tools/l10n.py check
VERSION_FILE=mac/Sources/TouchUnlockCore/Version.swift
VER=$(sed -n 's/.*static let version = "\([0-9]*\.[0-9]*\)-.*/\1/p' "$VERSION_FILE")
[ -n "$VER" ] || { echo "no version in $VERSION_FILE" >&2; exit 1; }
COMMIT=$(git rev-parse --short=7 HEAD)
DIRTY=
[ -z "$(git status --porcelain)" ] || { echo "uncommitted changes: do not publish this" >&2; DIRTY=1; }
STAMP=$(date -u +%Y%m%dT%H%M%SZ)
FULL="$VER-$COMMIT-$STAMP${DIRTY:+-dirty}"
NAME="touchunlock-$FULL-macos"

# the version goes into the build, and the file back as it was
OUT="$ROOT/out"
mkdir -p "$OUT"
KEPT="$OUT/Version.swift.orig"
cp "$VERSION_FILE" "$KEPT"
trap 'mv "$KEPT" "$VERSION_FILE"' EXIT
sed -i '' "s/static let version = \".*\"/static let version = \"$FULL\"/" "$VERSION_FILE"
swift build --package-path mac -c release --arch arm64 --arch x86_64
mv "$KEPT" "$VERSION_FILE"
trap - EXIT
BUILT=$(swift build --package-path mac -c release --arch arm64 --arch x86_64 --show-bin-path)/touchunlock
[ "$("$BUILT" version)" = "$FULL" ] || { echo "$BUILT is not $FULL" >&2; exit 1; }

APP="$OUT/touchUnlock.app"
DMG="$OUT/$NAME.dmg"
rm -rf "$APP" "$OUT"/touchunlock-*-macos.dmg
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BUILT" "$APP/Contents/MacOS/touchunlock"
strip -x "$APP/Contents/MacOS/touchunlock"
# nothing published tells the build Mac's user name
if strings -a "$APP/Contents/MacOS/touchunlock" | grep -q "$HOME/"; then
    echo "the program has $HOME/ in it:" >&2
    strings -a "$APP/Contents/MacOS/touchunlock" | grep "$HOME/" | head -5 >&2
    exit 1
fi
cp mac/Resources/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"
# Chinese, Japanese, English: the texts are in the program (Translations.swift); these folders
# hold what macOS itself shows, and tell it which languages the app has.
cp -R mac/Resources/*.lproj "$APP/Contents/Resources/"
cp LICENSE "$APP/Contents/Resources/LICENSE.txt"
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key><string>en</string>
    <key>CFBundleName</key><string>touchUnlock</string>
    <key>CFBundleDisplayName</key><string>touchUnlock</string>
    <key>CFBundleExecutable</key><string>touchunlock</string>
    <key>CFBundleIdentifier</key><string>dev.keelos.touchunlock</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$VER</string>
    <key>CFBundleVersion</key><string>$(git rev-list --count HEAD)</string>
    <key>CFBundleIconFile</key><string>AppIcon</string>
    <key>LSMinimumSystemVersion</key><string>13.0</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.utilities</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>NSHumanReadableCopyright</key><string>© 2026 keelOS. MIT License.</string>
    <key>NSLocalNetworkUsageDescription</key><string>touchUnlock connects to the Windows PC you unlock, which is on your local network.</string>
</dict>
</plist>
PLIST
printf 'APPL????' > "$APP/Contents/PkgInfo"

SIGN=${TU_SIGN:-Developer ID Application}
PROFILE=${TU_NOTARY:-macrdp-notary}
codesign --force --options runtime --timestamp --sign "$SIGN" "$APP"
codesign --verify --deep --strict "$APP"
lipo -archs "$APP/Contents/MacOS/touchunlock"
# The app is notarized by itself and stapled, so a copy in /Applications opens offline too
# (the dmg's ticket covers it only while it is checked from the dmg or online).
if [ -z "${TU_NO_NOTARY:-}" ]; then
    ditto -c -k --keepParent "$APP" "$OUT/$NAME-app.zip"
    xcrun notarytool submit "$OUT/$NAME-app.zip" --keychain-profile "$PROFILE" --wait
    rm -f "$OUT/$NAME-app.zip"
    xcrun stapler staple "$APP"
fi

STAGE="$OUT/$NAME"
rm -rf "$STAGE" && mkdir -p "$STAGE"
ditto "$APP" "$STAGE/touchUnlock.app"
cp LICENSE "$STAGE/LICENSE.txt"
cat > "$STAGE/README.txt" <<TXT
touchUnlock $VER ($COMMIT) for macOS 13 or later (Apple Silicon and Intel)
用这台 Mac 的 Touch ID 解锁旁边的 Windows。

安装：把 touchUnlock 拖进「应用程序」，从那里打开。
然后在窗口里选中要解锁的 Windows，点「配对」，到 Windows 上点「确定」。
升级：窗口里的「检查更新」。

Install: drag touchUnlock into Applications and open it from there.
Then in its window: pick the PC, click Pair, and click OK on the PC.
Update:  Check for Updates in its window.

インストール：touchUnlock を「アプリケーション」にドラッグし、そこから開きます。
ウインドウで PC を選んで「ペアリング」を押し、PC 側で「OK」を押します。
アップデート：ウインドウの「アップデートを確認」。

Windows 端和说明 / the Windows side and the manual:
https://github.com/keelos-dev/touchUnlock
TXT
# The window's layout is dmgbuild's (tools/dmg-settings-macos.py), in a venv of its own
# (Python 3.11+; no Finder scripting, so no Automation prompt).
VENV=$HOME/Library/Caches/touchunlock-dmgbuild
if [ ! -x "$VENV/bin/dmgbuild" ]; then
    python3.11 -m venv "$VENV" && "$VENV/bin/pip" install -q dmgbuild==1.6.7
fi
"$VENV/bin/dmgbuild" -s tools/dmg-settings-macos.py -D stage="$STAGE" touchUnlock "$DMG"
rm -rf "$STAGE"
codesign --force --timestamp --sign "$SIGN" "$DMG"
if [ -z "${TU_NO_NOTARY:-}" ]; then
    xcrun notarytool submit "$DMG" --keychain-profile "$PROFILE" --wait
    xcrun stapler staple "$DMG"
    # Gatekeeper's word on both
    spctl -a -vv -t open --context context:primary-signature "$DMG" 2>&1 | tee "$OUT/spctl.txt"
    spctl -a -vv "$APP" 2>&1 | tee -a "$OUT/spctl.txt"
    [ "$(grep -c "Notarized Developer ID" "$OUT/spctl.txt")" = 2 ] || { echo "spctl: not both Notarized Developer ID" >&2; exit 1; }
fi
# What changed, for Check for Updates to list: the newest 400 commits.
git log -400 --format='%h%x09%cI%x09%s' | python3 -c '
import json, sys
out = []
for line in sys.stdin:
    h, t, s = line.rstrip("\n").split("\t", 2)
    out.append({"hash": h, "time": t, "subject": s})
json.dump({"format": 1, "commits": out}, sys.stdout, ensure_ascii=False)
' > "$OUT/changelog-macos.json"
shasum -a 256 "$DMG"
