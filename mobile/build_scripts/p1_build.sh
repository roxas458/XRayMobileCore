#!/bin/bash
# Сборка трёх частей патча 1: ЗП, ТЧ, ЧН. Журнал: ~/p1_build.log
export ANDROID_NDK_HOME=$HOME/toolchains/android-ndk-r27d
LOG=$HOME/p1_build.log
: > $LOG
build() { # имя каталог модуль env
  local name=$1 dir=$2 mod=$3 depsenv=$4
  echo "=== $name ninja $(date +%T)" >> $LOG
  ( [ -n "$depsenv" ] && export XRAY_ANDROID_DEPS_DIR=$depsenv; cd $dir && ninja -C build-android > $HOME/p1_$name.ninja.log 2>&1 ) || { echo "FAIL_NINJA $name" >> $LOG; tail -30 $HOME/p1_$name.ninja.log >> $LOG; return 1; }
  echo "=== $name gradle $(date +%T)" >> $LOG
  ( [ -n "$depsenv" ] && export XRAY_ANDROID_DEPS_DIR=$depsenv; cd $dir && bash android/prepare.sh $mod > $HOME/p1_$name.prep.log 2>&1 && cd android && ./gradlew :$mod:assembleDebug -q > $HOME/p1_$name.gradle.log 2>&1 ) || { echo "FAIL_GRADLE $name" >> $LOG; tail -30 $HOME/p1_$name.gradle.log >> $LOG; return 1; }
  echo "OK $name $(date +%T)" >> $LOG
}
build cop $HOME/xray-cop app ""
build soc $HOME/xray-16 app-soc ""
build cs $HOME/xray-cs app $HOME/.cache/openxray-android-deps-cs
echo ALLDONE >> $LOG
