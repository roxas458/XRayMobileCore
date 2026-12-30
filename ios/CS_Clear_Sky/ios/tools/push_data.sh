#!/bin/bash
# push_data.sh <bundle-id> <data-dir>: original game data into Documents/GameData (the Files app folder), symlinks followed.
set -eu
B=$1; D=$2
export USBMUXD_SOCKET_ADDRESS=${USBMUXD_SOCKET_ADDRESS:-172.18.96.1:27015}
cd "$D"
{
  echo "mkdir /Documents/GameData"
  find -L . -mindepth 1 -type d | sed 's|^\./||' | grep -v ' ' | sort | while read -r d; do echo "mkdir /Documents/GameData/$d"; done
  find -L . -type f | sed 's|^\./||' | grep -v ' ' | sort | while read -r f; do echo "put $D/$f /Documents/GameData/$f"; done
} > ~/ios/push_cmds.txt
wc -l ~/ios/push_cmds.txt
afcclient --container "$B" < ~/ios/push_cmds.txt > ~/ios/push.log 2>&1
echo AFC_EXIT $?
afcclient --container "$B" ls /Documents/GameData
