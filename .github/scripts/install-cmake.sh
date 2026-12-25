#!/usr/bin/env bash
set -euo pipefail

cd "$RUNNER_TEMP"
curl --fail --location --retry 3 --silent --show-error \
    https://github.com/Kitware/CMake/releases/download/v4.5.2/cmake-4.5.2-linux-x86_64.tar.gz \
    --output cmake.tar.gz
echo '0a00a79ae6bf9f829d9b88a9b1a770db7a5d6fc188cc18cdec698916ec9c257a  cmake.tar.gz' | sha256sum --check
tar -xzf cmake.tar.gz
echo "$RUNNER_TEMP/cmake-4.5.2-linux-x86_64/bin" >> "$GITHUB_PATH"
