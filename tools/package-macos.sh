#!/bin/sh
# Builds the Mac command-line tool and packs it as a dmg a Mac opens without a word:
# a universal binary signed with the Developer ID (hardened runtime), the dmg signed,
# notarized and stapled. Done as kRDPclient's tools/package-macos.sh.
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

STAGE="$OUT/$NAME"
DMG="$OUT/$NAME.dmg"
rm -rf "$STAGE" "$OUT"/touchunlock-*-macos.dmg
mkdir -p "$STAGE"
cp "$BUILT" "$STAGE/touchunlock"
strip -x "$STAGE/touchunlock"
# nothing published tells the build Mac's user name
if strings -a "$STAGE/touchunlock" | grep -q "$HOME/"; then
    echo "the program has $HOME/ in it:" >&2
    strings -a "$STAGE/touchunlock" | grep "$HOME/" | head -5 >&2
    exit 1
fi
SIGN=${TU_SIGN:-Developer ID Application}
codesign --force --options runtime --timestamp --identifier dev.keelos.touchunlock --sign "$SIGN" "$STAGE/touchunlock"
codesign --verify --strict "$STAGE/touchunlock"
lipo -archs "$STAGE/touchunlock"

cp LICENSE "$STAGE/LICENSE.txt"
cat > "$STAGE/README.txt" <<TXT
touchUnlock $VER ($COMMIT) for macOS 12 or later (Apple Silicon and Intel)
用这台 Mac 的 Touch ID 解锁旁边的 Windows。

安装：打开「终端」，运行
    sudo /Volumes/touchUnlock/touchunlock install
程序会装到 /usr/local/bin/touchunlock。

然后：
    touchunlock keygen                  生成密钥；把输出的公钥拿到 Windows 上 pair
    touchunlock set-host <Windows 地址>
    touchunlock unlock                  Windows 锁屏时运行，按 Touch ID 解锁

升级：sudo touchunlock update

Install: in Terminal, run  sudo /Volumes/touchUnlock/touchunlock install
Update:  sudo touchunlock update

Windows 端和说明 / the Windows side and the manual:
https://github.com/keelos-dev/touchUnlock
TXT
hdiutil create -quiet -volname touchUnlock -srcfolder "$STAGE" -fs HFS+ -format UDZO -ov "$DMG"
rm -rf "$STAGE"
codesign --force --timestamp --sign "$SIGN" "$DMG"
if [ -z "${TU_NO_NOTARY:-}" ]; then
    xcrun notarytool submit "$DMG" --keychain-profile "${TU_NOTARY:-macrdp-notary}" --wait
    xcrun stapler staple "$DMG"
    # Gatekeeper's word on it
    spctl -a -vv -t open --context context:primary-signature "$DMG" 2>&1 | tee "$OUT/spctl.txt"
    grep -q "Notarized Developer ID" "$OUT/spctl.txt" || { echo "spctl: not Notarized Developer ID" >&2; exit 1; }
fi
# What changed, for `touchunlock update` to list: the newest 400 commits.
git log -400 --format='%h%x09%cI%x09%s' | python3 -c '
import json, sys
out = []
for line in sys.stdin:
    h, t, s = line.rstrip("\n").split("\t", 2)
    out.append({"hash": h, "time": t, "subject": s})
json.dump({"format": 1, "commits": out}, sys.stdout, ensure_ascii=False)
' > "$OUT/changelog-macos.json"
shasum -a 256 "$DMG"
