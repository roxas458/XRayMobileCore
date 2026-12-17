#!/bin/bash
cd "$1"
export BUILD_DIR=build-ios15 XRAY_IOS_DEPS_DIR=$HOME/.cache/openxray-ios15-deps IOS_MIN_VERSION=15.0
bash ios/configure.sh > ~/ios/n_$2_15cfg.log 2>&1 || { echo "CFG FAIL" > ~/ios/n_$2_15.log; exit 1; }
ninja -k 0 -C build-ios15 xr_3da > ~/ios/n_$2_15.log 2>&1
echo "done $?" >> ~/ios/n_$2_15.log
