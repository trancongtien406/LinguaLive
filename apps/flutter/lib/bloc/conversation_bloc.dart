import 'dart:async';
import 'dart:convert';
import 'dart:ffi';
import 'dart:io';
import 'dart:typed_data';
import 'package:equatable/equatable.dart';
import 'package:flutter/services.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import 'package:lingualive_ffi/lingualive_ffi.dart';

enum LLScreenRoute {
  welcome,
  onboarding,
  micPermission,
  deviceCheck,
  modelSetup,
  modelDownload,
  home,
  languageSelector,
  liveConversation,
  faceToFace,
  listeningMode,
  smartReply,
  replyEditor,
  pronunciationPractice,
  myVoice,
  voiceRecording,
  voicePreview,
  conversationHistory,
  conversationDetail,
  personalKnowledge,
  modelManager,
  audioSettings,
  performanceSettings,
  privacySettings,
  diagnostics,
  settings,
  about,
}

class TranscriptItem extends Equatable {
  final String id;
  final String speaker;
  final String sourceLang;
  final String targetLang;
  final String originalText;
  final String translatedText;

  const TranscriptItem({
    required this.id,
    required this.speaker,
    required this.sourceLang,
    required this.targetLang,
    required this.originalText,
    required this.translatedText,
  });

  TranscriptItem copyWith({
    String? speaker,
    String? sourceLang,
    String? targetLang,
    String? originalText,
    String? translatedText,
  }) {
    return TranscriptItem(
      id: id,
      speaker: speaker ?? this.speaker,
      sourceLang: sourceLang ?? this.sourceLang,
      targetLang: targetLang ?? this.targetLang,
      originalText: originalText ?? this.originalText,
      translatedText: translatedText ?? this.translatedText,
    );
  }

  @override
  List<Object?> get props => [id, speaker, sourceLang, targetLang, originalText, translatedText];
}

class SmartReplyItem extends Equatable {
  final String id;
  final String nativeText;
  final String targetText;
  final String pronunciationVi;
  final String tone;
  final bool requiresConfirmation;

  const SmartReplyItem({
    required this.id,
    required this.nativeText,
    required this.targetText,
    this.pronunciationVi = '',
    required this.tone,
    required this.requiresConfirmation,
  });

  @override
  List<Object?> get props => [id, nativeText, targetText, pronunciationVi, tone, requiresConfirmation];
}

class ConversationState extends Equatable {
  final LLScreenRoute route;
  final String nativeLang;
  final String partnerLang;
  final String audioSource; // 'mic', 'system', 'both'
  final String contextPreset;
  final String customContext;
  final bool isListening;
  final bool isPaused;
  final bool isSpeechDetected;
  final bool isPlayingAiVoice;
  final bool nativeCoreConnected;
  final bool vadLoaded;
  final bool sttLoaded;
  final bool transLoaded;
  final bool llmLoaded;
  final double micLevel;
  final String activePartialText;
  final List<TranscriptItem> transcripts;
  final List<SmartReplyItem> suggestions;
  final Map<String, String> customSayTranslations;
  final Map<String, dynamic> deviceCaps;
  final Map<String, dynamic> metrics;
  final String statusMessage;

  const ConversationState({
    this.route = LLScreenRoute.home,
    this.nativeLang = 'vi',
    this.partnerLang = 'en',
    this.audioSource = 'both',
    this.contextPreset = 'Hàng ngày',
    this.customContext = '',
    this.isListening = false,
    this.isPaused = false,
    this.isSpeechDetected = false,
    this.isPlayingAiVoice = false,
    this.nativeCoreConnected = false,
    this.vadLoaded = false,
    this.sttLoaded = false,
    this.transLoaded = false,
    this.llmLoaded = false,
    this.micLevel = 0.0,
    this.activePartialText = '',
    this.transcripts = const [],
    this.suggestions = const [],
    this.customSayTranslations = const {},
    this.deviceCaps = const {},
    this.metrics = const {},
    this.statusMessage = 'Đang khởi tạo...',
  });

  ConversationState copyWith({
    LLScreenRoute? route,
    String? nativeLang,
    String? partnerLang,
    String? audioSource,
    String? contextPreset,
    String? customContext,
    bool? isListening,
    bool? isPaused,
    bool? isSpeechDetected,
    bool? isPlayingAiVoice,
    bool? nativeCoreConnected,
    bool? vadLoaded,
    bool? sttLoaded,
    bool? transLoaded,
    bool? llmLoaded,
    double? micLevel,
    String? activePartialText,
    List<TranscriptItem>? transcripts,
    List<SmartReplyItem>? suggestions,
    Map<String, String>? customSayTranslations,
    Map<String, dynamic>? deviceCaps,
    Map<String, dynamic>? metrics,
    String? statusMessage,
  }) {
    return ConversationState(
      route: route ?? this.route,
      nativeLang: nativeLang ?? this.nativeLang,
      partnerLang: partnerLang ?? this.partnerLang,
      audioSource: audioSource ?? this.audioSource,
      contextPreset: contextPreset ?? this.contextPreset,
      customContext: customContext ?? this.customContext,
      isListening: isListening ?? this.isListening,
      isPaused: isPaused ?? this.isPaused,
      isSpeechDetected: isSpeechDetected ?? this.isSpeechDetected,
      isPlayingAiVoice: isPlayingAiVoice ?? this.isPlayingAiVoice,
      nativeCoreConnected: nativeCoreConnected ?? this.nativeCoreConnected,
      vadLoaded: vadLoaded ?? this.vadLoaded,
      sttLoaded: sttLoaded ?? this.sttLoaded,
      transLoaded: transLoaded ?? this.transLoaded,
      llmLoaded: llmLoaded ?? this.llmLoaded,
      micLevel: micLevel ?? this.micLevel,
      activePartialText: activePartialText ?? this.activePartialText,
      transcripts: transcripts ?? this.transcripts,
      suggestions: suggestions ?? this.suggestions,
      customSayTranslations: customSayTranslations ?? this.customSayTranslations,
      deviceCaps: deviceCaps ?? this.deviceCaps,
      metrics: metrics ?? this.metrics,
      statusMessage: statusMessage ?? this.statusMessage,
    );
  }

  @override
  List<Object?> get props => [
        route,
        nativeLang,
        partnerLang,
        audioSource,
        contextPreset,
        customContext,
        isListening,
        isPaused,
        isSpeechDetected,
        isPlayingAiVoice,
        nativeCoreConnected,
        vadLoaded,
        sttLoaded,
        transLoaded,
        llmLoaded,
        micLevel,
        activePartialText,
        transcripts,
        suggestions,
        customSayTranslations,
        statusMessage,
      ];
}

class ConversationCubit extends Cubit<ConversationState> {
  static const _audioMethod = MethodChannel('com.lingualive/audio');
  static const _audioPcmStream = EventChannel('com.lingualive/audio_pcm');

  final LinguaLiveFfi? _ffi;
  final bool autoLoadModels;
  Pointer<Void>? _engine;
  StreamSubscription<dynamic>? _pcmSub;
  Timer? _eventPollTimer;

  ConversationCubit({String? nativeLibPath, this.autoLoadModels = true})
      : _ffi = LinguaLiveFfi.tryOpen(explicitPath: nativeLibPath),
        super(const ConversationState()) {
    _initNativeCore();
  }

  void _initNativeCore() {
    final ffi = _ffi;
    if (ffi == null) {
      emit(state.copyWith(statusMessage: 'Không tìm thấy liblingualive_core'));
      return;
    }
    try {
      final tmp = Directory.systemTemp.createTempSync('lingualive_flutter_');
      final weightsDir = LinguaLiveFfi.findModelsWeightsDir();
      _engine = ffi.createEngine(
        dataDir: tmp.path,
        modelsDir: weightsDir ?? '${tmp.path}/models',
      );
      final caps = ffi.getDeviceCapabilities();
      final metrics = ffi.getMetrics(_engine!);
      emit(state.copyWith(
        nativeCoreConnected: true,
        deviceCaps: caps,
        metrics: metrics,
        statusMessage: 'Đã kết nối Native Core (100% Offline)',
      ));
      if (autoLoadModels && weightsDir != null) {
        loadAvailableModels(weightsDir);
      }
    } catch (e) {
      emit(state.copyWith(statusMessage: 'Lỗi khởi tạo Core: $e'));
    }
  }

  /// Loads real Silero VAD, Whisper (Small preferred, Base fallback), HY-MT1.5 Translation, and Qwen3.5 LLM.
  void loadAvailableModels(String weightsDir) {
    final ffi = _ffi;
    final eng = _engine;
    if (ffi == null || eng == null) return;

    var vadOk = state.vadLoaded;
    var sttOk = state.sttLoaded;
    var transOk = state.transLoaded;
    var llmOk = state.llmLoaded;

    final vadFile = File('$weightsDir/ggml-silero-v6.2.0.bin');
    if (vadFile.existsSync() && !vadOk) {
      vadOk = ffi.loadModel(eng, 0, vadFile.path) == 0;
    }
    // Prefer Whisper Small Q5_1 for superior VI/KO/ZH/JA accuracy; fallback to Base Q5_1
    final smallStt = File('$weightsDir/ggml-small-q5_1.bin');
    final baseStt = File('$weightsDir/ggml-base-q5_1.bin');
    if (!sttOk) {
      if (smallStt.existsSync()) {
        sttOk = ffi.loadModel(eng, 1, smallStt.path) == 0;
      } else if (baseStt.existsSync()) {
        sttOk = ffi.loadModel(eng, 1, baseStt.path) == 0;
      }
    }
    // Dedicated HY-MT1.5-1.8B translation model (kind = 2)
    final transFile = File('$weightsDir/HY-MT1.5-1.8B-Q4_K_M.gguf');
    if (transFile.existsSync() && !transOk) {
      transOk = ffi.loadModel(eng, 2, transFile.path) == 0;
    }
    final llmFile = File('$weightsDir/Qwen3.5-0.8B-Q4_K_M.gguf');
    if (llmFile.existsSync() && !llmOk) {
      llmOk = ffi.loadModel(eng, 3, llmFile.path) == 0;
    }

    final loaded = <String>[];
    if (vadOk) loaded.add('VAD');
    if (sttOk) loaded.add(smallStt.existsSync() ? 'Whisper Small' : 'Whisper Base');
    if (transOk) loaded.add('HY-MT1.5');
    if (llmOk) loaded.add('Qwen3.5');

    emit(state.copyWith(
      vadLoaded: vadOk,
      sttLoaded: sttOk,
      transLoaded: transOk,
      llmLoaded: llmOk,
      metrics: _fetchMetrics(),
      statusMessage: loaded.isEmpty
          ? 'Chưa có model trong models/weights/'
          : 'Sẵn sàng (${loaded.join(" + ")})',
    ));
  }

  void navigate(LLScreenRoute route) => emit(state.copyWith(route: route));

  void setNativeLanguage(String code) {
    if (_ffi != null && _engine != null) {
      _ffi.setLanguages(_engine!, code, state.partnerLang);
    }
    emit(state.copyWith(nativeLang: code, route: LLScreenRoute.home));
  }

  void setPartnerLanguage(String code) {
    if (_ffi != null && _engine != null) {
      _ffi.setLanguages(_engine!, state.nativeLang, code);
    }
    emit(state.copyWith(partnerLang: code, route: LLScreenRoute.home));
  }

  void setAudioSource(String source) => emit(state.copyWith(audioSource: source));

  void setContextPreset(String preset) => emit(state.copyWith(contextPreset: preset));

  void setCustomContext(String text) => emit(state.copyWith(customContext: text));

  String get effectiveContext {
    final custom = state.customContext.trim();
    return custom.isEmpty ? state.contextPreset : '${state.contextPreset} — $custom';
  }

  Future<void> startSession() async {
    if (_ffi != null && _engine != null) {
      _ffi.setLanguages(_engine!, state.nativeLang, state.partnerLang);
      _ffi.setMode(_engine!, 2, effectiveContext); // LL_MODE_CONVERSATION_COPILOT
      _ffi.startSession(_engine!);
    }

    emit(state.copyWith(
      isListening: true,
      isPaused: false,
      route: LLScreenRoute.liveConversation,
      statusMessage: 'Đang lắng nghe liên tục (Offline)',
      metrics: _fetchMetrics(),
    ));

    _startEventPolling();
    await _startNativeMicCapture();
  }

  Future<void> _startNativeMicCapture() async {
    try {
      await _pcmSub?.cancel();
      _pcmSub = _audioPcmStream.receiveBroadcastStream().listen((dynamic event) {
        if (event is Map && _ffi != null && _engine != null && state.isListening && !state.isPaused) {
          final samples = event['samples'];
          final sr = (event['sampleRate'] as int?) ?? 48000;
          final rms = (event['rms'] as num?)?.toDouble() ?? 0.0;
          if (samples is Float32List && samples.isNotEmpty) {
            _ffi.pushPcm(_engine!, samples, sr);
          }
          // Normalize RMS to 0..1 for visual mic meter
          final normalized = (rms * 12.0).clamp(0.0, 1.0);
          if ((normalized - state.micLevel).abs() > 0.03) {
            emit(state.copyWith(micLevel: normalized));
          }
        }
      }, onError: (_) {});

      await _audioMethod.invokeMethod<bool>('startCapture', {'source': state.audioSource});
    } on MissingPluginException {
      // Headless unit test environment without native macOS/iOS runner
    } catch (e) {
      emit(state.copyWith(statusMessage: 'Lỗi Microphone: $e'));
    }
  }

  Future<void> _stopNativeMicCapture() async {
    await _pcmSub?.cancel();
    _pcmSub = null;
    try {
      await _audioMethod.invokeMethod<bool>('stopCapture');
    } catch (_) {}
  }

  void _startEventPolling() {
    _eventPollTimer?.cancel();
    _eventPollTimer = Timer.periodic(const Duration(milliseconds: 60), (_) {
      pollNativeEventsNow();
    });
  }

  /// Directly push PCM audio into C++ Core (used by both live mic and E2E tests).
  void pushPcmDirect(Float32List samples, int sampleRate) {
    if (_ffi != null && _engine != null) {
      _ffi.pushPcm(_engine!, samples, sampleRate);
    }
  }

  /// Drains pending C++ Core events and updates UI state immediately.
  void pollNativeEventsNow() {
    final ffi = _ffi;
    final eng = _engine;
    if (ffi == null || eng == null) return;

    final raw = ffi.pollEventsJson(eng);
    if (raw == '[]' || raw.isEmpty) return;

    try {
      final list = jsonDecode(raw) as List<dynamic>;
      var transcripts = List<TranscriptItem>.from(state.transcripts);
      var suggestions = List<SmartReplyItem>.from(state.suggestions);
      var partial = state.activePartialText;
      var speechDetected = state.isSpeechDetected;

      for (final item in list) {
        if (item is! Map<String, dynamic>) continue;
        final type = item['type'] as int? ?? 0;
        final uttId = item['utteranceId'] as String? ?? 'utt-${item['sequence']}';
        final payload = (item['payload'] as Map<String, dynamic>?) ?? const {};

        switch (type) {
          case 300: // LL_EVENT_SPEECH_STARTED
            speechDetected = true;
            break;
          case 301: // LL_EVENT_SPEECH_ENDED
            speechDetected = false;
            break;
          case 400: // LL_EVENT_STT_PARTIAL
          case 401: // LL_EVENT_STT_STABLE
            partial = (payload['text'] as String?) ?? partial;
            break;
          case 402: // LL_EVENT_STT_FINAL
            final text = (payload['text'] as String?) ?? '';
            final lang = (payload['language'] as String?) ?? state.partnerLang;
            if (text.isNotEmpty) {
              partial = '';
              final idx = transcripts.indexWhere((t) => t.id == uttId);
              final entry = TranscriptItem(
                id: uttId,
                speaker: lang == state.nativeLang ? 'user' : 'partner',
                sourceLang: lang,
                targetLang: lang == state.nativeLang ? state.partnerLang : state.nativeLang,
                originalText: text,
                translatedText: 'Đang dịch...',
              );
              if (idx >= 0) {
                transcripts[idx] = entry;
              } else {
                transcripts.add(entry);
              }
            }
            break;
          case 601: // LL_EVENT_TRANSLATION_FINAL
            final srcText = (payload['sourceText'] as String?) ?? '';
            final transText = (payload['translatedText'] as String?) ?? '';
            final srcLang = (payload['sourceLang'] as String?) ?? '';
            final tgtLang = (payload['targetLang'] as String?) ?? '';
            final speaker = (payload['speaker'] as String?) ?? 'partner';
            final idx = transcripts.indexWhere((t) => t.id == uttId);
            if (idx >= 0) {
              transcripts[idx] = transcripts[idx].copyWith(
                speaker: speaker,
                sourceLang: srcLang,
                targetLang: tgtLang,
                translatedText: transText,
              );
            } else if (srcText.isNotEmpty) {
              transcripts.add(TranscriptItem(
                id: uttId,
                speaker: speaker,
                sourceLang: srcLang,
                targetLang: tgtLang,
                originalText: srcText,
                translatedText: transText,
              ));
            }
            break;
          case 702: // LL_EVENT_REPLY_COMPLETED
            final rawSugs = payload['suggestions'] as List<dynamic>?;
            if (rawSugs != null) {
              suggestions = rawSugs
                  .whereType<Map<String, dynamic>>()
                  .map((s) => SmartReplyItem(
                        id: (s['id'] as String?) ?? 'reply',
                        nativeText: (s['nativeText'] as String?) ?? '',
                        targetText: (s['targetText'] as String?) ?? '',
                        pronunciationVi: (s['pronunciationVi'] as String?) ?? '',
                        tone: (s['tone'] as String?) ?? 'neutral',
                        requiresConfirmation: (s['requiresConfirmation'] as bool?) ?? false,
                      ))
                  .toList();
            }
            break;
        }
      }

      emit(state.copyWith(
        isSpeechDetected: speechDetected,
        activePartialText: partial,
        transcripts: transcripts,
        suggestions: suggestions,
        metrics: _fetchMetrics(),
      ));
    } catch (_) {}
  }

  void togglePause() {
    if (state.isPaused) {
      if (_ffi != null && _engine != null) _ffi.resumeSession(_engine!);
      emit(state.copyWith(
        isPaused: false,
        isListening: true,
        statusMessage: 'Đang lắng nghe liên tục',
        metrics: _fetchMetrics(),
      ));
    } else {
      if (_ffi != null && _engine != null) _ffi.pauseSession(_engine!);
      emit(state.copyWith(
        isPaused: true,
        isListening: false,
        micLevel: 0.0,
        statusMessage: 'Đã tạm dừng',
        metrics: _fetchMetrics(),
      ));
    }
  }

  Future<void> stopSession() async {
    _eventPollTimer?.cancel();
    _eventPollTimer = null;
    await _stopNativeMicCapture();
    if (_ffi != null && _engine != null) _ffi.stopSession(_engine!);
    emit(state.copyWith(
      isListening: false,
      isPaused: false,
      isSpeechDetected: false,
      micLevel: 0.0,
      activePartialText: '',
      route: LLScreenRoute.home,
      statusMessage: 'Phiên đã kết thúc',
      metrics: _fetchMetrics(),
    ));
  }

  /// Translates a user-typed phrase ("Tôi cần nói") into 4 target languages (EN, KO, JA, ZH) on-device.
  void translateCustomSayToFourLanguages(String text) {
    final trimmed = text.trim();
    if (trimmed.isEmpty || _ffi == null || _engine == null) return;
    final out = <String, String>{};
    for (final lang in ['en', 'ko', 'ja', 'zh']) {
      final res = _ffi.translateText(_engine!, trimmed, state.nativeLang, lang);
      if (res != null && res.isNotEmpty) {
        out[lang] = res;
      }
    }
    emit(state.copyWith(customSayTranslations: out));
  }

  bool upsertKnowledge(String id, String cat, String title, String content) {
    if (_ffi == null || _engine == null) return false;
    return _ffi.upsertKnowledge(_engine!, id, cat, title, content);
  }

  String searchKnowledgeJson(String query) {
    if (_ffi == null || _engine == null) return '[]';
    return _ffi.searchKnowledgeJson(_engine!, query);
  }

  void clearHistory() {
    if (_ffi != null && _engine != null) _ffi.clearAllHistory(_engine!);
  }

  Map<String, dynamic> _fetchMetrics() {
    if (_ffi != null && _engine != null) {
      return _ffi.getMetrics(_engine!);
    }
    return state.metrics;
  }

  @override
  Future<void> close() async {
    _eventPollTimer?.cancel();
    await _stopNativeMicCapture();
    if (_ffi != null && _engine != null) {
      _ffi.destroyEngine(_engine!);
      _engine = null;
    }
    return super.close();
  }
}
