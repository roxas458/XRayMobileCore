#!/bin/bash
export ANDROID_NDK_HOME=$HOME/toolchains/android-ndk-r27d XRAY_ANDROID_DEPS_DIR=$HOME/.cache/openxray-android-deps-cs
NUM=$1; LOG=$HOME/cs_only.log; : > $LOG
cd $HOME/xray-cs && ninja -C build-android > $HOME/cs_only.ninja.log 2>&1 || { echo FAIL_NINJA >> $LOG; grep -E " error |FAILED" $HOME/cs_only.ninja.log | head >> $LOG; exit 1; }
bash android/prepare.sh app > $HOME/cs_only.prep.log 2>&1 && cd android && ./gradlew :app:assembleDebug -q > $HOME/cs_only.gradle.log 2>&1 || { echo FAIL_GRADLE >> $LOG; exit 1; }
cd $HOME && ./mkpatch.sh cs $NUM > $HOME/cs_only.patch.log 2>&1 || { echo FAIL_PATCH >> $LOG; tail -5 $HOME/cs_only.patch.log >> $LOG; exit 1; }
echo ALLDONE >> $LOG
