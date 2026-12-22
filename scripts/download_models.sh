#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
MODELS_DIR="${1:-$ROOT_DIR/models/weights}"
PROFILE="${2:-core}" # "core" (VAD+STT+LLM), "full" (adds Translation + OmniVoice TTS)

mkdir -p "$MODELS_DIR"

dl() {
  local filename="$1"
  local url="$2"
  local dest="$MODELS_DIR/$filename"
  if [ -f "$dest" ] && [ -s "$dest" ]; then
    echo "[OK] $filename ($(du -h "$dest" | cut -f1))"
    return
  fi
  echo "[DOWNLOAD] $filename"
  curl -fL --retry 3 --continue-at - -o "$dest.part" "$url"
  mv "$dest.part" "$dest"
  shasum -a 256 "$dest" | tee -a "$ROOT_DIR/models/checksums/verified_sha256.txt"
}

# Core minimal on-device stack (~593 MB total)
dl "ggml-silero-v6.2.0.bin" "https://huggingface.co/ggml-org/whisper-vad/resolve/main/ggml-silero-v6.2.0.bin"
dl "ggml-base-q5_1.bin" "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base-q5_1.bin"
dl "Qwen3.5-0.8B-Q4_K_M.gguf" "https://huggingface.co/unsloth/Qwen3.5-0.8B-GGUF/resolve/main/Qwen3.5-0.8B-Q4_K_M.gguf"

if [ "$PROFILE" = "full" ] || [ "$PROFILE" = "tts" ]; then
  dl "omnivoice-base-Q4_K_M.gguf" "https://huggingface.co/Serveurperso/OmniVoice-GGUF/resolve/main/omnivoice-base-Q4_K_M.gguf"
  dl "omnivoice-tokenizer-Q4_K_M.gguf" "https://huggingface.co/Serveurperso/OmniVoice-GGUF/resolve/main/omnivoice-tokenizer-Q4_K_M.gguf"
fi

if [ "$PROFILE" = "full" ]; then
  dl "HY-MT1.5-1.8B-Q4_K_M.gguf" "https://huggingface.co/tencent/HY-MT1.5-1.8B-GGUF/resolve/main/HY-MT1.5-1.8B-Q4_K_M.gguf"
fi

echo "Models ready in $MODELS_DIR."
