#!/bin/bash
export ANDROID_NDK_HOME=$HOME/toolchains/android-ndk-r27d
NUM=$1; LOG=$HOME/soc_only.log; : > $LOG
cd $HOME/xray-16 && ninja -C build-android > $HOME/soc_only.ninja.log 2>&1 || { echo FAIL_NINJA >> $LOG; grep -E "error|FAILED" $HOME/soc_only.ninja.log | head >> $LOG; exit 1; }
bash android/prepare.sh app-soc > $HOME/soc_only.prep.log 2>&1 && cd android && ./gradlew :app-soc:assembleDebug -q > $HOME/soc_only.gradle.log 2>&1 || { echo FAIL_GRADLE >> $LOG; exit 1; }
cd $HOME && ./mkpatch.sh soc $NUM > $HOME/soc_only.patch.log 2>&1 || { echo FAIL_PATCH >> $LOG; tail -5 $HOME/soc_only.patch.log >> $LOG; exit 1; }
echo ALLDONE >> $LOG
