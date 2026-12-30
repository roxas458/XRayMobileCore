#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
for test in mobile_profiler_test vk_timestamp_test vk_pass_classification_test android_audio_policy_test task_manager_thread_count_test; do
    "${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -pedantic "$test.cpp" -o "$tmp/$test"
    "$tmp/$test"
    echo "PASS: $test"
done
