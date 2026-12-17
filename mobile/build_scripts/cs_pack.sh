#!/bin/bash
# cs_pack.sh <output.apk> <id>   -- патч ЧН: база ad + изменённые файлы репозитория, подпись, проверка
set -e
OUT=$1; ID=$2
R=~/xray-cs/android
S=~/cs_stage/work
rm -rf $S && cp -a ~/cs_stage/base $S
G=$S/gamedata
cp $R/gamedata/scripts/*.script $G/scripts/
cp $R/gamedata_cs/scripts/*.script $G/scripts/ 2>/dev/null || true
for f in ui_mm_opt_touch.xml ui_mm_opt_touch_16.xml; do cp $R/gamedata/configs/ui/$f $G/configs/ui/$f; done
# значки и текстуры, добавленные в репозитории после базы
cp -n $R/gamedata/textures/ui/*.dds $G/textures/ui/ 2>/dev/null || true
for l in rus ukr; do iconv -f utf-8 -t cp1251 $R/gamedata/configs/text/$l/ui_st_touch.xml > $G/configs/text/$l/ui_st_touch.xml; done
for l in eng fra ger ita spa; do iconv -f utf-8 -t cp1252 $R/gamedata/configs/text/$l/ui_st_touch.xml > $G/configs/text/$l/ui_st_touch.xml; done
# manifest.txt пересобирает pack_full_apk.py сам
rm -rf ~/cs_stage/pack && mkdir -p ~/cs_stage/pack && cp $S/fsgame.ltx ~/cs_stage/pack/ && ln -s $G ~/cs_stage/pack/gamedata
BT=~/android-sdk/build-tools/35.0.0
BASE=$R/app/build/outputs/apk/debug/app-debug.apk
RAW=$OUT.raw
rm -f $RAW $OUT $OUT.idsig
python3 $R/tools/pack_full_apk.py $BASE ~/cs_stage/pack $RAW "$ID"
$BT/apksigner sign --ks ~/.android/debug.keystore --ks-pass pass:android --key-pass pass:android --v1-signing-enabled false --alignment-preserved true --out $OUT $RAW
rm -f $RAW $OUT.idsig
$BT/apksigner verify $OUT && echo SIGN_OK
$BT/zipalign -c -P 16 4 $OUT && echo ALIGN_OK
ls -la $OUT
