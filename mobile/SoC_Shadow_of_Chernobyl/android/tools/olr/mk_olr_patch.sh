#!/bin/bash
# mk_olr_patch.sh <номер патча, например 002.14> -- патч-APK Oblivion Lost Remake: debug-сборка app-olr + слой порта (без данных мода).
# Данные мода (около 77 ГБ) в APK не входят: патч ставится поверх уже разложенной игры, как патчи ТЧ/ЧН/ЗП.
# Перед запуском: собрать app-olr (~/olr_build.sh). Результат: /mnt/e/phone_transfer/STALKER OLR Patch OBT <номер>.apk
set -e
NUM=${1:?номер патча, например 002.14}
BT=~/android-sdk/build-tools/35.0.0
REPO=~/xray-16
BASE=$REPO/android/app-olr/build/outputs/apk/debug/app-olr-debug.apk
PK=$REPO/android/tools/pack_full_apk.py
PACK=~/olr_pack
NAME="STALKER OLR Patch OBT $NUM.apk"
OUT="/mnt/e/phone_transfer/$NAME"; RAW="$OUT.raw"
[ -f "$BASE" ] || { echo "нет $BASE: сначала ~/olr_build.sh"; exit 1; }
rm -rf $PACK && mkdir -p $PACK
# Распакованные данные мода (3.1.6): проверяются конфликты файлов слоя порта с файлами мода. Распаковка -- xrdb_extract на E:.
OLR_DATA=${OLR_DATA:-/mnt/e/olr316_gd/gamedata}
[ -d "$OLR_DATA" ] || OLR_DATA=~/olr/OLR31/gamedata
python3 $REPO/android/tools/olr/stage_overlay.py $PACK/gamedata --check "$OLR_DATA"
cp $REPO/android/tools/olr/fsgame_olr.ltx $PACK/fsgame.ltx
rm -f "$RAW" "$OUT" "$OUT.idsig"
python3 $PK $BASE $PACK "$RAW" "OLR patch $NUM $(date +%Y-%m-%d)"
$BT/apksigner sign --ks ~/.android/debug.keystore --ks-pass pass:android --key-pass pass:android --v1-signing-enabled true --v2-signing-enabled true --alignment-preserved true --out "$OUT" "$RAW"
rm -f "$RAW" "$OUT.idsig"
$BT/apksigner verify "$OUT" && echo SIGN_OK
$BT/zipalign -c -P 16 4 "$OUT" && echo ALIGN_OK
ls -la "$OUT"
echo PATCH_DONE "$NAME"