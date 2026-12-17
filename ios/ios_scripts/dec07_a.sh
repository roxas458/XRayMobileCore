#!/bin/bash
# сборка и упаковка трёх IPA после переноса (по образцу ~/ios/final.sh)
RES=~/ios/dec07a.res; : > $RES
OUT=/mnt/e/phone_transfer/ios/2026-12-07; mkdir -p $OUT
for t in "soc xray-ios-soc ios-soc data_soc_24 STALKER_SoC_iOS_1.0006.002.24.ipa 1.0006.24 1.0006.002.24 28" "cs xray-ios ios-cs data_cs STALKER_CS_iOS_1.5.10.002.24.ipa 1.5.10.24 1.5.10.002.24 29" "cop xray-ios-cop ios-cop2 data_cop STALKER_CoP_iOS_1.6.02.002.24.ipa 1.6.02.24 1.6.02.002.24 34"; do
  set -- $t
  cd ~/$2
  git add -A src ios
  git commit -qm "iOS: правки Android 7.12 (MPPlayersBag, свет, PowerVR, ASTC)" -m "Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>"
  git branch -f $3 HEAD && git checkout -q $3 && git branch -D $3-sync >/dev/null 2>&1; mv ~/ios/baseR_next_$1 ~/ios/baseR_$1
  bash ~/ios/b1.sh $2 $1 cfg > ~/ios/dec07a_b_$1.log 2>&1
  head -1 ~/ios/dec07a_b_$1.log >> $RES
  grep -q "$1 exit 0" ~/ios/dec07a_b_$1.log || { echo "$1 BUILD FAIL" >> $RES; continue; }
  python3 ~/$2/ios/package_ipa.py $1 ~/$2/bin/arm64/Release/StalkerMobile ~/ios/$4 "$OUT/$5" --version $6 --name "$7 OBT" --code $8 > ~/ios/dec07a_p_$1.log 2>&1
  echo "$1 pack exit $? $(stat -c %s "$OUT/$5" 2>/dev/null)" >> $RES
done
echo FINALDONE >> $RES
