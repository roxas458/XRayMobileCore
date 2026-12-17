#!/bin/bash
cd ~
: > ~/ios/build3.res
for t in "xray-ios-soc soc" "xray-ios cs" "xray-ios-cop cop"; do set -- $t
  cd ~/$1
  bash ios/configure.sh > ~/ios/b3_$2_cfg.log 2>&1 || { echo "$2 CFG FAIL" >> ~/ios/build3.res; continue; }
  ninja -k 0 -j 7 -C build-ios xr_3da > ~/ios/b3_$2_ninja.log 2>&1
  echo "$2 ninja exit $?" >> ~/ios/build3.res
done
echo ALLBUILT >> ~/ios/build3.res
