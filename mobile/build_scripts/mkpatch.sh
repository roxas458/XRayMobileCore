#!/bin/bash
# mkpatch.sh soc|cop|cs <номер патча> -- патч-APK: debug-сборка + данные порта (скрипты, разметка, тексты, значки).
# Берёт оверлеи репозитория, кладёт их в подготовленную папку прежних патчей, пакует, подписывает, проверяет.
set -e
KIND=$1; NUM=$2; DATE=$(date +%Y-%m-%d.%H%M)
BT=~/android-sdk/build-tools/35.0.0
PK=~/xray-16/android/tools/pack_full_apk.py
case $KIND in
  soc) REPO=~/xray-16; BASE=$REPO/android/app-soc/build/outputs/apk/debug/app-soc-debug.apk
       STAGE=~/pack_src; FSG=$STAGE/fsgame.ltx; OVER="gamedata gamedata_soc"; FLAG=--soc; ID="SoC patch $NUM $DATE"; NAME="STALKER SoC Patch OBT ${NUM}.apk"
       PACK=~/pack_patch ;;
  cop) REPO=~/xray-cop; BASE=$REPO/android/app/build/outputs/apk/debug/app-debug.apk
       STAGE=~/pack_full_cop; FSG=$STAGE/fsgame.ltx; OVER="gamedata"; FLAG=; ID="CoP patch $NUM $DATE"; NAME="STALKER CoP Patch OBT ${NUM}.apk"
       PACK=~/pack_patch_cop ;;
  cs)  REPO=~/xray-cs; BASE=$REPO/android/app/build/outputs/apk/debug/app-debug.apk
       STAGE=~/cs_stage/base; FSG=$STAGE/fsgame.ltx; OVER="gamedata gamedata_cs"; FLAG=; ID="CS patch $NUM $DATE"; NAME="STALKER CS Patch OBT ${NUM}.apk"
       PACK=~/cs_stage/pack ;;
  *) echo "soc|cop|cs"; exit 1 ;;
esac
python3 ~/syncpack.py $REPO/android $STAGE/gamedata $OVER $FLAG --apply
rm -rf $PACK && mkdir -p $PACK && cp $FSG $PACK/fsgame.ltx && ln -s $STAGE/gamedata $PACK/gamedata
OUT="/mnt/e/phone_transfer/$NAME"; RAW="$OUT.raw"
rm -f "$RAW" "$OUT" "$OUT.idsig"
python3 $PK $BASE $PACK "$RAW" "$ID"
$BT/apksigner sign --ks ~/.android/debug.keystore --ks-pass pass:android --key-pass pass:android --v1-signing-enabled true --v2-signing-enabled true --alignment-preserved true --out "$OUT" "$RAW"
rm -f "$RAW" "$OUT.idsig"
$BT/apksigner verify "$OUT" && echo SIGN_OK
$BT/zipalign -c -P 16 4 "$OUT" && echo ALIGN_OK
ls -la "$OUT"
echo PATCH_DONE "$NAME"
