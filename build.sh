#!/usr/bin/env bash
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${repo_dir}/build"

cmake -S "${repo_dir}" -B "${build_dir}" -DPICO_BOARD=pico
cmake --build "${build_dir}" --parallel

echo "Built: ${build_dir}/wavepass_pico.uf2"
