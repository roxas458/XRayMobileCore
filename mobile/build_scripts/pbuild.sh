#!/bin/bash
# pbuild.sh <id патча> <части: cs soc cop> -- ninja -> gradle -> патч-APK (без configure). Журнал: ~/pb_<id>.log
export ANDROID_NDK_HOME=$HOME/toolchains/android-ndk-r27d
ID=$1; shift
LOG=$HOME/pb_$ID.log
: > $LOG
build() { # имя каталог модуль env тип-патча
  local name=$1 dir=$2 mod=$3 depsenv=$4 kind=$5
  echo "=== $name ninja $(date +%T)" >> $LOG
  ( [ -n "$depsenv" ] && export XRAY_ANDROID_DEPS_DIR=$depsenv; cd $dir && ninja -C build-android > $HOME/pb_${ID}_$name.ninja.log 2>&1 ) || { echo "FAIL_NINJA $name" >> $LOG; grep -E "error|FAILED" $HOME/pb_${ID}_$name.ninja.log | head -30 >> $LOG; return 1; }
  echo "=== $name gradle $(date +%T)" >> $LOG
  ( [ -n "$depsenv" ] && export XRAY_ANDROID_DEPS_DIR=$depsenv; cd $dir && bash android/prepare.sh $mod > $HOME/pb_${ID}_$name.prep.log 2>&1 && cd android && ./gradlew :$mod:assembleDebug -q > $HOME/pb_${ID}_$name.gradle.log 2>&1 ) || { echo "FAIL_GRADLE $name" >> $LOG; tail -30 $HOME/pb_${ID}_$name.gradle.log >> $LOG; return 1; }
  ( cd $HOME && ./mkpatch.sh $kind $ID > $HOME/pb_${ID}_$name.patch.log 2>&1 ) || { echo "FAIL_PATCH $name" >> $LOG; tail -5 $HOME/pb_${ID}_$name.patch.log >> $LOG; return 1; }
  echo "OK $name $(date +%T)" >> $LOG
}
for p in "$@"; do
  case $p in
    cop) build cop $HOME/xray-cop app "" cop ;;
    soc) build soc $HOME/xray-16 app-soc "" soc ;;
    cs)  build cs $HOME/xray-cs app $HOME/.cache/openxray-android-deps-cs cs ;;
  esac
done
echo ALLDONE >> $LOG
