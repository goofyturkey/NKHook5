#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
classes="$root/build/android-java-tests"
mkdir -p "$classes"
javac -d "$classes" \
    "$root/android/app/src/main/java/com/nkhook/devkit/WorkspaceFiles.java" \
    "$root/android/tests/com/nkhook/devkit/WorkspaceFilesTest.java"
java -cp "$classes" com.nkhook.devkit.WorkspaceFilesTest
