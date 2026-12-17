#!/bin/bash
cd ~; : > ~/ios/final.res
OUT=/mnt/e/phone_transfer/ios
python3 ~/syncpack.py ~/xray-16/android ~/ios/data_soc_24/gamedata gamedata gamedata_soc --soc --apply > /dev/null
for t in "soc xray-ios-soc xray-16 soc-support ios-soc ~/ios/data_soc_24 STALKER_SoC_iOS_1.0006.002.24.ipa 1.0006.24 soc" "cs xray-ios xray-cs cs-patch1 ios-cs ~/ios/data_cs STALKER_CS_iOS_1.5.10.002.24.ipa 1.5.10.24 cs" "cop xray-ios-cop xray-cop android-cop ios-cop2 ~/ios/data_cop STALKER_CoP_iOS_1.6.02.002.24.ipa 1.6.02.24 cop"; do
  set -- $t; cd ~/$2
  git add -A src CMakeLists.txt ios; git commit -qm "iOS: ASTC-кодировщик для BC с альфой (память), CMake" -m "Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>"
  bash ~/ios/port3.sh $1 $2 $3 $4 $5 2>&1 | grep -E 'unmerged|changed' >> ~/ios/final.res
  git add -A src; git commit -qm "iOS: подтянуты правки Android (синхронизация 4)" -m "Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>"
  git branch -f $5 HEAD; git checkout -q $5; git branch -D $5-sync >/dev/null 2>&1; mv ~/ios/baseR_next_$1 ~/ios/baseR_$1
  bash ~/ios/b1.sh $2 $1 > ~/ios/final_b_$1.log 2>&1; head -1 ~/ios/final_b_$1.log >> ~/ios/final.res
  grep -q "$1 exit 0" ~/ios/final_b_$1.log || { echo "$1 BUILD FAIL" >> ~/ios/final.res; continue; }
  eval python3 ~/$2/ios/package_ipa.py $9 ~/$2/bin/arm64/Release/StalkerMobile $6 $OUT/$7 --version $8 > ~/ios/final_p_$1.log 2>&1
  echo "$1 pack exit $?" >> ~/ios/final.res
done
echo FINALDONE >> ~/ios/final.res
