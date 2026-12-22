# LinguaLive — 27-Screen Design Specification

Shared across **Swift Native iOS** (`apps/swift-ios`) and **Flutter** (`apps/flutter`), built from `design/tokens/design_tokens.json`.

## Design Principles
- Calm, human-centered, scannable in <3 seconds during live face-to-face conversation.
- Real tonal surfaces in Light and Dark modes (never invert-only, never purple/neon AI-slop gradients).
- Primary controls placed in the bottom thumb zone (minimum 44pt touch target).
- Explicit AI-generated audio badge whenever synthesized speech (default or cloned) is played.
- Full Vietnamese & English localization, Dynamic Type / text scaling, and Reduce Motion support.

## Screen Inventory (All 27 Required Screens)

| # | Screen | Primary Job (<3s) | Density |
|---|---|---|---|
| 1 | Welcome | Communicate 100% offline privacy & start setup | Calm hero + single CTA |
| 2 | Onboarding | Explain always-on listening, copilot replies, and My Voice | 3-step calm pager |
| 3 | Microphone Permission | Request mic permission with clear local-only guarantee | Focused permission sheet |
| 4 | Device Capability Check | Show real RAM tier (4/6-8/16GB), Metal/Vulkan, recommended profile | Compact spec list |
| 5 | Model Setup | Let user pick Light (4GB) or Standard (6-8GB) model pack | Calm selectable list |
| 6 | Model Download | Show resumable download progress, SHA-256 verification, offline import | Progress list |
| 7 | Home | Pick language pair, mode, context, and start conversation in 1 tap | Thumb-zone primary CTA |
| 8 | Language Selector | Pick Native and Partner language (vi, en, ko, ja, zh, etc.) | Calm searchable list |
| 9 | Live Conversation | Core screen: always-on indicator, live transcript, translation, smart replies, Read Myself / Hear Sample / Speak as Me / Edit, Pause & End | Split transcript + thumb-zone reply bar |
| 10 | Face-to-face Interpreter | Dual-orientation split screen (top rotated 180° for partner) | Split face-to-face |
| 11 | Listening Mode | Full-screen high-contrast live captions & translation | Calm subtitle stream |
| 12 | Smart Reply | Dedicated expanded list of 1–3 LLM reply suggestions with tone & confirmation badges | Calm list |
| 13 | Reply Editor | Edit suggestion or type/speak custom reply in native language to translate & speak | Focused editor + CTA |
| 14 | Pronunciation Practice | Language Coach: hear reference, repeat aloud, inspect verified STT word-level match (no fake scores) | Practice card |
| 15 | My Voice | Manage local personal voice profiles, privacy rules, delete profiles | Calm list |
| 16 | Voice Recording | Guided consent + recording with real-time SNR/noise check | Recording studio |
| 17 | Voice Preview | Test cloned voice across vi/en/ko/ja/zh with explicit AI audio indicator | Preview list |
| 18 | Conversation History | Browse & search past sessions, export TXT/JSON/SRT | Calm list |
| 19 | Conversation Detail | Inspect full transcript, translations, summary, and export/delete | Detail view |
| 20 | Personal Knowledge | Manage FTS5 local notes, pricing, company info, and glossary | Calm list + editor |
| 21 | Model Manager | Load/unload, verify SHA-256, import offline GGUF/GGML, benchmark | Calm list |
| 22 | Audio Settings | AEC mode (Native vs Software), NS, AGC, barge-in policy, Bluetooth routing | Settings list |
| 23 | Performance Settings | Memory budget, CPU threads, GPU acceleration, 4GB sequential swap | Settings list |
| 24 | Privacy Settings | Offline guarantee, no raw audio storage, disable history, clear all data | Settings list |
| 25 | Diagnostics | Live RSS/Peak RSS, audio overruns, pipeline states, latency telemetry | Metric list |
| 26 | Settings | Hub linking Audio, Performance, Privacy, Model Manager, Diagnostics, About | Calm list |
| 27 | About | Open-source license, model attributions, third-party runtimes, version | Info list |
