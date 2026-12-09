#!/bin/sh
# Publishes the dmg tools/package-macos.sh made as a GitHub release of its own, with
# changelog-macos.json beside it (Check for Updates lists what changed from it).
#
#   tools/package-macos.sh && tools/publish-macos.sh          a release
#   tools/package-macos.sh && tools/publish-macos.sh --pre    a pre-release
#
# Check for Updates takes the newest -macos.dmg of the releases; `touchunlock update --pre` of the
# releases and pre-releases together. A pre-release found good becomes a release by taking
# its mark off at GitHub: the same dmg.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
REPO=keelos-dev/touchUnlock
DMG=$(ls "$ROOT"/out/touchunlock-*-macos.dmg 2>/dev/null | head -1)
[ -n "$DMG" ] || { echo "no dmg in out/: tools/package-macos.sh first" >&2; exit 1; }
NAME=$(basename "$DMG" -macos.dmg)
case "$NAME" in *-dirty) echo "$NAME is of uncommitted changes: not published" >&2; exit 1 ;; esac
xcrun stapler validate -q "$DMG" || { echo "$NAME is not notarized: not published" >&2; exit 1; }
LOG="$ROOT/out/changelog-macos.json"
[ -f "$LOG" ] || { echo "no changelog-macos.json beside the dmg: tools/package-macos.sh again" >&2; exit 1; }
# touchunlock-<ver>-<commit>-<time>
COMMIT=$(echo "$NAME" | cut -d- -f3)
VER=$(echo "$NAME" | cut -d- -f2)
FULL_COMMIT=$(git -C "$ROOT" rev-parse "$COMMIT")
git -C "$ROOT" fetch -q origin
git -C "$ROOT" merge-base --is-ancestor "$FULL_COMMIT" origin/main || { echo "$COMMIT is not pushed to origin/main" >&2; exit 1; }
SHA=$(shasum -a 256 "$DMG" | cut -d' ' -f1)
NOTES=$(mktemp)
trap 'rm -f "$NOTES"' EXIT
if [ -n "${TU_NOTES:-}" ]; then cat "$TU_NOTES" > "$NOTES"; printf '\n' >> "$NOTES"; fi
cat >> "$NOTES" <<TXT
macOS 13 or later (Apple Silicon and Intel): $(basename "$DMG"), signed and notarized.
安装：打开 dmg，把 touchUnlock 拖进「应用程序」。以后升级：窗口里的「检查更新」。
sha256 $SHA
TXT
PRE=
[ "${1:-}" != "--pre" ] || PRE=--prerelease
# The Windows program has releases of its own in the same repository (tools/publish-windows.ps1,
# tags ending -windows); the Mac's end -macos.
TAG="$NAME-macos"
gh release create "$TAG" "$DMG" "$LOG" -R "$REPO" --target "$FULL_COMMIT" \
    --title "touchUnlock $VER ($COMMIT) macOS" --notes-file "$NOTES" $PRE
# One Mac release is kept (user, 2026-12-09: "只留这一版"): the older ones that hold a Mac dmg
# go, with their tags. The Windows releases are not touched.
[ -n "$PRE" ] || gh api "repos/$REPO/releases?per_page=50" \
    -q ".[] | select(.tag_name != \"$TAG\") | select([.assets[].name | endswith(\"-macos.dmg\")] | any) | .tag_name" |
    while read -r old; do
        gh release delete "$old" -R "$REPO" --cleanup-tag -y
    done
gh release view "$TAG" -R "$REPO" --json url,assets -q '.url, .assets[].name'
