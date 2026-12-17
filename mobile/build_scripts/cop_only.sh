#!/bin/bash
export ANDROID_NDK_HOME=$HOME/toolchains/android-ndk-r27d
NUM=$1; LOG=$HOME/cop_only.log; : > $LOG
cd $HOME/xray-cop && ninja -C build-android > $HOME/cop_only.ninja.log 2>&1 || { echo FAIL_NINJA >> $LOG; exit 1; }
bash android/prepare.sh app > $HOME/cop_only.prep.log 2>&1 && cd android && ./gradlew :app:assembleDebug -q > $HOME/cop_only.gradle.log 2>&1 || { echo FAIL_GRADLE >> $LOG; exit 1; }
cd $HOME && ./mkpatch.sh cop $NUM > $HOME/cop_only.patch.log 2>&1 || { echo FAIL_PATCH >> $LOG; exit 1; }
echo ALLDONE >> $LOG
