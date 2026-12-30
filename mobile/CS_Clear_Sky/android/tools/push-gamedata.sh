#!/usr/bin/env bash
# Deploy the Android port's loose gamedata overrides to an installed CS/SoC app.
#
#   bash android/tools/push-gamedata.sh -g cs
#   bash android/tools/push-gamedata.sh -g soc
#
# This does not copy licensed game archives. It stages:
#   res/gamedata/                 -- common OpenXRay resource fixes and shaders;
#   android/gamedata/             -- shared mobile scripts, UI, meshes and textures;
#   android/gamedata_cs|soc/      -- the selected game's mobile-only overrides.
#
# Optional extra trees (-x) are applied last, so a locally maintained overlay can
# deliberately override the checked-in mobile defaults.
set -euo pipefail

GAME=cs
SERIAL=
PKG=
EXTRA=()
while getopts "g:s:p:x:" opt; do
    case "$opt" in
        g) GAME=$OPTARG ;;
        s) SERIAL=$OPTARG ;;
        p) PKG=$OPTARG ;;
        x) EXTRA+=("$OPTARG") ;;
        *) echo "usage: $0 [-g cs|soc|olr] [-s adb-serial] [-p package] [-x extra-gamedata-dir]" >&2; exit 2 ;;
    esac
done

case "$GAME" in
    cs)
        VARIANT=gamedata_cs
        DEFAULT_PKG=app.stalker.clearsky
        ;;
    soc)
        VARIANT=gamedata_soc
        DEFAULT_PKG=app.stalker.shadowofchernobyl
        ;;
    olr)
        VARIANT=gamedata_olr
        DEFAULT_PKG=app.stalker.oblivionlost
        ;;
    *)
        echo "unknown game '$GAME' (expected cs, soc or olr)" >&2
        exit 2
        ;;
esac
PKG=${PKG:-$DEFAULT_PKG}

if [[ -z "${ADB:-}" ]]; then
    if command -v adb.exe >/dev/null 2>&1; then ADB=adb.exe; else ADB=adb; fi
else
    ADB=$ADB
fi
adb_cmd() {
    if [[ -n "$SERIAL" ]]; then "$ADB" -s "$SERIAL" "$@"; else "$ADB" "$@"; fi
}

HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
COMMON="$REPO/android/gamedata"
GAME_DATA="$REPO/android/$VARIANT"
DEV="/storage/emulated/0/Android/data/$PKG/files/gamedata"

if [[ ! -d "$REPO/res/gamedata" ]]; then
    echo "missing common resources: $REPO/res/gamedata" >&2
    exit 1
fi
if [[ ! -d "$COMMON" ]]; then
    echo "missing shared Android gamedata: $COMMON" >&2
    exit 1
fi
if [[ ! -d "$GAME_DATA" ]]; then
    echo "missing $GAME-specific Android gamedata: $GAME_DATA" >&2
    exit 1
fi

STAGE="$(mktemp -d)"
WIN_TMP=
cleanup() {
    rm -rf "$STAGE"
    if [[ -n "$WIN_TMP" ]]; then rm -rf "$WIN_TMP"; fi
}
trap cleanup EXIT
G="$STAGE/gamedata"
mkdir -p "$G"

cp -a "$REPO/res/gamedata/." "$G/"
cp -a "$COMMON/." "$G/"
cp -a "$GAME_DATA/." "$G/"
for extra in "${EXTRA[@]}"; do
    if [[ ! -d "$extra" ]]; then
        echo "extra gamedata directory does not exist: $extra" >&2
        exit 1
    fi
    cp -a "$extra/." "$G/"
done

# The engine consumes the mobile touch-label XML in legacy Windows encodings.
# Keep the source files in UTF-8 and convert only the staged copies.
while IFS= read -r -d '' file; do
    lang="$(basename "$(dirname "$file")")"
    case "$lang" in
        rus|ukr) encoding=CP1251 ;;
        *) encoding=CP1252 ;;
    esac
    tmp="$file.converted"
    iconv -f UTF-8 -t "$encoding" "$file" > "$tmp"
    mv "$tmp" "$file"
done < <(find "$G" -type f \( -name "ui_st_touch.xml" -o -name "ui_st_touch_ee.xml" \) -print0)

SRC="$G"
if command -v wslpath >/dev/null 2>&1 && [[ "$ADB" == *.exe ]]; then
    WIN_TMP="$(wslpath "$(cmd.exe /c echo %TEMP% 2>/dev/null | tr -d '\r')")/xr_gamedata_$$"
    rm -rf "$WIN_TMP"
    cp -a "$G" "$WIN_TMP"
    SRC="$(wslpath -w "$WIN_TMP")"
fi

adb_cmd shell mkdir -p "$DEV"
adb_cmd push "$SRC/." "$DEV/" | tail -1
printf 'gamedata -> %s (%s): %s files\n' "$PKG" "$GAME" "$(find "$G" -type f | wc -l | tr -d ' ')"
