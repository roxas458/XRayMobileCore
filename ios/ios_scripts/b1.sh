#!/bin/bash
# usage: b1.sh <dir> <tag> [configure]
cd ~/$1
[ "$3" = cfg ] && { bash ios/configure.sh > ~/ios/b1_$2_cfg.log 2>&1 || { echo "CFG FAIL"; exit 1; }; }
ninja -k 0 -j 11 -C build-ios xr_3da > ~/ios/b1_$2.log 2>&1
echo "$2 exit $?"
grep -E 'error:|undefined symbol|ld64.lld: error' ~/ios/b1_$2.log | sed -E 's#/home/nxvvsx1234/xray-ios[a-z-]*/##' | sort | uniq -c | sort -rn | head -40 | cut -c1-220
