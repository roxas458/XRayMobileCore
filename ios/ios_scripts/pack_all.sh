#!/bin/bash
cd ~
for t in "xray-ios cs CS" "xray-ios-cop cop CoP" "xray-ios-soc soc SoC"; do
  set -- $t
  python3 ~/$1/ios/package_ipa.py $2 ~/$1/bin/arm64/Release/StalkerMobile ~/ios/data_$2 ~/ios/out/STALKER_$3_ios_1z130.ipa --version 2026.11.06 > ~/ios/pack2_$2.log 2>&1
  echo "$2 exit $?" >> ~/ios/pack_all.res
done
echo ALLPACKED >> ~/ios/pack_all.res
