#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
THIRD_PARTY="$ROOT_DIR/third_party"
mkdir -p "$THIRD_PARTY"

clone_if_missing() {
  local name="$1"
  local url="$2"
  if [ -d "$THIRD_PARTY/$name/.git" ]; then
    echo "[OK] $name already present"
  else
    echo "[CLONE] $name from $url"
    git clone --depth 1 "$url" "$THIRD_PARTY/$name"
  fi
}

clone_if_missing "whisper.cpp" "https://github.com/ggml-org/whisper.cpp.git"
clone_if_missing "llama.cpp" "https://github.com/ggml-org/llama.cpp.git"
clone_if_missing "omnivoice.cpp" "https://github.com/ServeurpersoCom/omnivoice.cpp.git"

echo "All native runtimes are ready in $THIRD_PARTY."
