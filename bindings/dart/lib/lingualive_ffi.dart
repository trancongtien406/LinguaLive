import 'dart:ffi';
import 'dart:io';
import 'dart:typed_data';
import 'package:ffi/ffi.dart';

const int kLinguaLiveAbiVersion = 1;

final class LlBuffer extends Struct {
  external Pointer<Uint8> data;
  @Size()
  external int size;
}

final class LlAudioBuffer extends Struct {
  external Pointer<Float> samples;
  @Size()
  external int nSamples;
  @Int32()
  external int sampleRate;
  @Int32()
  external int channels;
}

final class LlEngineConfig extends Struct {
  @Int32()
  external int abiVersion;
  external Pointer<Utf8> dataDir;
  external Pointer<Utf8> modelsDir;
  @Int32()
  external int memoryBudgetMb;
  @Int32()
  external int maxCpuThreads;
  @Bool()
  external bool useGpu;
  @Bool()
  external bool nativeAecActive;
  @Bool()
  external bool saveHistoryDefault;
  @Bool()
  external bool allowLowRamSwapping;
  @Int32()
  external int bargeInPolicy;
}

final class LlDeviceCapabilities extends Struct {
  @Uint64()
  external int totalRamBytes;
  @Uint64()
  external int availableRamBytes;
  @Int32()
  external int cpuLogicalCores;
  @Int32()
  external int cpuPhysicalCores;
  @Bool()
  external bool hasMetal;
  @Bool()
  external bool hasVulkan;
  @Bool()
  external bool hasNeon;
  @Bool()
  external bool hasAvx2;
  @Int32()
  external int recommendedMemoryBudgetMb;
  @Int32()
  external int ramTier;
}

final class LlEngineMetrics extends Struct {
  @Int32()
  external int sessionState;
  @Int32()
  external int audioState;
  @Int32()
  external int sttState;
  @Int32()
  external int translationState;
  @Int32()
  external int llmState;
  @Int32()
  external int ttsState;
  @Uint64()
  external int rssBytes;
  @Uint64()
  external int peakRssBytes;
  @Uint64()
  external int audioFramesPushed;
  @Uint64()
  external int audioOverruns;
  @Double()
  external double lastSttFirstPartialMs;
  @Double()
  external double lastTranslationMs;
  @Double()
  external double lastLlmTtftMs;
  @Double()
  external double lastTtsFirstAudioMs;
  @Int32()
  external int thermalState;
}

/// Stable Dart FFI wrapper around liblingualive_core.
class LinguaLiveFfi {
  final DynamicLibrary _lib;

  late final void Function(Pointer<LlEngineConfig>) _defaultConfig =
      _lib.lookupFunction<Void Function(Pointer<LlEngineConfig>),
          void Function(Pointer<LlEngineConfig>)>('ll_engine_default_config');

  late final Pointer<Void> Function(Pointer<LlEngineConfig>, Pointer<Int32>)
      _engineCreate = _lib.lookupFunction<
          Pointer<Void> Function(Pointer<LlEngineConfig>, Pointer<Int32>),
          Pointer<Void> Function(
              Pointer<LlEngineConfig>, Pointer<Int32>)>('ll_engine_create');

  late final void Function(Pointer<Void>) _engineDestroy = _lib.lookupFunction<
      Void Function(Pointer<Void>),
      void Function(Pointer<Void>)>('ll_engine_destroy');

  late final int Function(Pointer<LlDeviceCapabilities>) _getDeviceCaps =
      _lib.lookupFunction<Int32 Function(Pointer<LlDeviceCapabilities>),
          int Function(Pointer<LlDeviceCapabilities>)>(
          'll_get_device_capabilities');

  late final int Function(Pointer<Void>, Pointer<LlEngineMetrics>) _getMetrics =
      _lib.lookupFunction<
          Int32 Function(Pointer<Void>, Pointer<LlEngineMetrics>),
          int Function(
              Pointer<Void>, Pointer<LlEngineMetrics>)>('ll_get_engine_metrics');

  late final void Function(Pointer<LlBuffer>) _bufferRelease =
      _lib.lookupFunction<Void Function(Pointer<LlBuffer>),
          void Function(Pointer<LlBuffer>)>('ll_buffer_release');

  late final int Function(Pointer<Void>, int, Pointer<Utf8>) _modelLoad =
      _lib.lookupFunction<Int32 Function(Pointer<Void>, Int32, Pointer<Utf8>),
          int Function(Pointer<Void>, int, Pointer<Utf8>)>('ll_model_load');

  late final int Function(Pointer<Void>, int) _modelUnload =
      _lib.lookupFunction<Int32 Function(Pointer<Void>, Int32),
          int Function(Pointer<Void>, int)>('ll_model_unload');

  late final int Function(Pointer<Void>, Pointer<Utf8>, Pointer<LlBuffer>)
      _sessionStart = _lib.lookupFunction<
          Int32 Function(Pointer<Void>, Pointer<Utf8>, Pointer<LlBuffer>),
          int Function(
              Pointer<Void>, Pointer<Utf8>, Pointer<LlBuffer>)>('ll_session_start');

  late final int Function(Pointer<Void>) _sessionPause = _lib.lookupFunction<
      Int32 Function(Pointer<Void>),
      int Function(Pointer<Void>)>('ll_session_pause');

  late final int Function(Pointer<Void>) _sessionResume = _lib.lookupFunction<
      Int32 Function(Pointer<Void>),
      int Function(Pointer<Void>)>('ll_session_resume');

  late final int Function(Pointer<Void>) _sessionStop = _lib.lookupFunction<
      Int32 Function(Pointer<Void>),
      int Function(Pointer<Void>)>('ll_session_stop');

  late final int Function(Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>)
      _setLanguages = _lib.lookupFunction<
          Int32 Function(Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>),
          int Function(
              Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>)>('ll_set_languages');

  late final int Function(Pointer<Void>, int, Pointer<Utf8>) _setMode =
      _lib.lookupFunction<Int32 Function(Pointer<Void>, Int32, Pointer<Utf8>),
          int Function(Pointer<Void>, int, Pointer<Utf8>)>(
          'll_set_conversation_mode');

  late final int Function(
          Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>, Pointer<Utf8>, Pointer<LlBuffer>)
      _translateText = _lib.lookupFunction<
          Int32 Function(Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>,
              Pointer<Utf8>, Pointer<LlBuffer>),
          int Function(Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>,
              Pointer<Utf8>, Pointer<LlBuffer>)>('ll_translate_text');

  late final int Function(
          Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>, Pointer<Utf8>, Pointer<LlBuffer>)
      _generateReply = _lib.lookupFunction<
          Int32 Function(Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>,
              Pointer<Utf8>, Pointer<LlBuffer>),
          int Function(Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>,
              Pointer<Utf8>, Pointer<LlBuffer>)>('ll_generate_reply');

  late final int Function(
          Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>, Pointer<Utf8>, Pointer<Utf8>)
      _knowledgeUpsert = _lib.lookupFunction<
          Int32 Function(Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>,
              Pointer<Utf8>, Pointer<Utf8>),
          int Function(Pointer<Void>, Pointer<Utf8>, Pointer<Utf8>,
              Pointer<Utf8>, Pointer<Utf8>)>('ll_knowledge_upsert');

  late final int Function(Pointer<Void>, Pointer<Utf8>, int, Pointer<LlBuffer>)
      _knowledgeSearch = _lib.lookupFunction<
          Int32 Function(
              Pointer<Void>, Pointer<Utf8>, Int32, Pointer<LlBuffer>),
          int Function(Pointer<Void>, Pointer<Utf8>, int, Pointer<LlBuffer>)>(
          'll_knowledge_search_json');

  late final int Function(Pointer<Void>, int, Pointer<LlBuffer>)
      _historyList = _lib.lookupFunction<
          Int32 Function(Pointer<Void>, Int32, Pointer<LlBuffer>),
          int Function(Pointer<Void>, int, Pointer<LlBuffer>)>(
          'll_history_list_json');

  late final int Function(Pointer<Void>) _historyClearAll = _lib.lookupFunction<
      Int32 Function(Pointer<Void>),
      int Function(Pointer<Void>)>('ll_history_clear_all');

  late final int Function(Pointer<Void>, Pointer<Float>, int, int) _pushPcm =
      _lib.lookupFunction<
          Int32 Function(Pointer<Void>, Pointer<Float>, Size, Int32),
          int Function(Pointer<Void>, Pointer<Float>, int, int)>(
          'll_audio_push_pcm');

  late final int Function(Pointer<Void>, Pointer<LlBuffer>) _eventPollJson =
      _lib.lookupFunction<Int32 Function(Pointer<Void>, Pointer<LlBuffer>),
          int Function(Pointer<Void>, Pointer<LlBuffer>)>('ll_event_poll_json');

  LinguaLiveFfi._(this._lib);

  static LinguaLiveFfi? tryOpen({String? explicitPath}) {
    try {
      if (explicitPath != null && File(explicitPath).existsSync()) {
        return LinguaLiveFfi._(DynamicLibrary.open(explicitPath));
      }
      if (Platform.isIOS) {
        return LinguaLiveFfi._(DynamicLibrary.process());
      }
      if (Platform.isMacOS) {
        final exeDir = File(Platform.resolvedExecutable).parent;
        final frameworkPath = '${exeDir.path}/../Frameworks/liblingualive_core.dylib';
        if (File(frameworkPath).existsSync()) {
          return LinguaLiveFfi._(DynamicLibrary.open(frameworkPath));
        }
        // Walk up from executable or cwd to locate monorepo build/core/liblingualive_core.dylib
        for (final start in [exeDir, Directory.current]) {
          var dir = start;
          for (var i = 0; i < 12; i++) {
            final candidate = '${dir.path}/build/core/liblingualive_core.dylib';
            if (File(candidate).existsSync()) {
              return LinguaLiveFfi._(DynamicLibrary.open(candidate));
            }
            if (dir.parent.path == dir.path) break;
            dir = dir.parent;
          }
        }
        return LinguaLiveFfi._(DynamicLibrary.open('liblingualive_core.dylib'));
      }
      if (Platform.isAndroid || Platform.isLinux) {
        return LinguaLiveFfi._(DynamicLibrary.open('liblingualive_core.so'));
      }
      if (Platform.isWindows) {
        return LinguaLiveFfi._(DynamicLibrary.open('lingualive_core.dll'));
      }
    } catch (_) {
      return null;
    }
    return null;
  }

  Pointer<Void> createEngine({required String dataDir, required String modelsDir}) {
    final cfg = calloc<LlEngineConfig>();
    final status = calloc<Int32>();
    final dPtr = dataDir.toNativeUtf8();
    final mPtr = modelsDir.toNativeUtf8();
    try {
      _defaultConfig(cfg);
      cfg.ref.dataDir = dPtr;
      cfg.ref.modelsDir = mPtr;
      final ptr = _engineCreate(cfg, status);
      if (ptr == nullptr || status.value != 0) {
        throw StateError('ll_engine_create failed with status ${status.value}');
      }
      return ptr;
    } finally {
      calloc.free(dPtr);
      calloc.free(mPtr);
      calloc.free(status);
      calloc.free(cfg);
    }
  }

  void destroyEngine(Pointer<Void> engine) => _engineDestroy(engine);

  Map<String, dynamic> getDeviceCapabilities() {
    final caps = calloc<LlDeviceCapabilities>();
    try {
      _getDeviceCaps(caps);
      return {
        'totalRamBytes': caps.ref.totalRamBytes,
        'availableRamBytes': caps.ref.availableRamBytes,
        'cpuPhysicalCores': caps.ref.cpuPhysicalCores,
        'hasMetal': caps.ref.hasMetal,
        'hasVulkan': caps.ref.hasVulkan,
        'recommendedMemoryBudgetMb': caps.ref.recommendedMemoryBudgetMb,
        'ramTier': caps.ref.ramTier,
      };
    } finally {
      calloc.free(caps);
    }
  }

  Map<String, dynamic> getMetrics(Pointer<Void> engine) {
    final m = calloc<LlEngineMetrics>();
    try {
      _getMetrics(engine, m);
      return {
        'sessionState': m.ref.sessionState,
        'audioState': m.ref.audioState,
        'sttState': m.ref.sttState,
        'translationState': m.ref.translationState,
        'llmState': m.ref.llmState,
        'ttsState': m.ref.ttsState,
        'rssBytes': m.ref.rssBytes,
        'peakRssBytes': m.ref.peakRssBytes,
        'audioOverruns': m.ref.audioOverruns,
        'lastSttMs': m.ref.lastSttFirstPartialMs,
        'lastTranslationMs': m.ref.lastTranslationMs,
        'lastLlmTtftMs': m.ref.lastLlmTtftMs,
        'lastTtsFirstAudioMs': m.ref.lastTtsFirstAudioMs,
      };
    } finally {
      calloc.free(m);
    }
  }

  int loadModel(Pointer<Void> engine, int kind, String path) {
    final p = path.toNativeUtf8();
    try {
      return _modelLoad(engine, kind, p);
    } finally {
      calloc.free(p);
    }
  }

  int unloadModel(Pointer<Void> engine, int kind) => _modelUnload(engine, kind);

  String? startSession(Pointer<Void> engine) {
    final buf = calloc<LlBuffer>();
    try {
      if (_sessionStart(engine, nullptr, buf) != 0 || buf.ref.data == nullptr) {
        return null;
      }
      final s = buf.ref.data.cast<Utf8>().toDartString(length: buf.ref.size);
      _bufferRelease(buf);
      return s;
    } finally {
      calloc.free(buf);
    }
  }

  void pauseSession(Pointer<Void> engine) => _sessionPause(engine);
  void resumeSession(Pointer<Void> engine) => _sessionResume(engine);
  void stopSession(Pointer<Void> engine) => _sessionStop(engine);

  void setLanguages(Pointer<Void> engine, String nativeLang, String partnerLang) {
    final n = nativeLang.toNativeUtf8();
    final p = partnerLang.toNativeUtf8();
    try {
      _setLanguages(engine, n, p);
    } finally {
      calloc.free(n);
      calloc.free(p);
    }
  }

  void setMode(Pointer<Void> engine, int mode, String context) {
    final c = context.toNativeUtf8();
    try {
      _setMode(engine, mode, c);
    } finally {
      calloc.free(c);
    }
  }

  String? translateText(Pointer<Void> engine, String text, String src, String dst) {
    final t = text.toNativeUtf8();
    final s = src.toNativeUtf8();
    final d = dst.toNativeUtf8();
    final buf = calloc<LlBuffer>();
    try {
      if (_translateText(engine, t, s, d, buf) != 0 || buf.ref.data == nullptr) {
        return null;
      }
      final out = buf.ref.data.cast<Utf8>().toDartString(length: buf.ref.size);
      _bufferRelease(buf);
      return out;
    } finally {
      calloc.free(t);
      calloc.free(s);
      calloc.free(d);
      calloc.free(buf);
    }
  }

  String? generateReply(Pointer<Void> engine, String uttId, String partnerText, String hint) {
    final u = uttId.toNativeUtf8();
    final p = partnerText.toNativeUtf8();
    final h = hint.toNativeUtf8();
    final buf = calloc<LlBuffer>();
    try {
      if (_generateReply(engine, u, p, h, buf) != 0 || buf.ref.data == nullptr) {
        return null;
      }
      final out = buf.ref.data.cast<Utf8>().toDartString(length: buf.ref.size);
      _bufferRelease(buf);
      return out;
    } finally {
      calloc.free(u);
      calloc.free(p);
      calloc.free(h);
      calloc.free(buf);
    }
  }

  bool upsertKnowledge(Pointer<Void> engine, String id, String cat, String title, String content) {
    final i = id.toNativeUtf8();
    final c = cat.toNativeUtf8();
    final t = title.toNativeUtf8();
    final b = content.toNativeUtf8();
    try {
      return _knowledgeUpsert(engine, i, c, t, b) == 0;
    } finally {
      calloc.free(i);
      calloc.free(c);
      calloc.free(t);
      calloc.free(b);
    }
  }

  String searchKnowledgeJson(Pointer<Void> engine, String query, {int limit = 10}) {
    final q = query.toNativeUtf8();
    final buf = calloc<LlBuffer>();
    try {
      if (_knowledgeSearch(engine, q, limit, buf) != 0 || buf.ref.data == nullptr) {
        return '[]';
      }
      final out = buf.ref.data.cast<Utf8>().toDartString(length: buf.ref.size);
      _bufferRelease(buf);
      return out;
    } finally {
      calloc.free(q);
      calloc.free(buf);
    }
  }

  String listHistoryJson(Pointer<Void> engine, {int limit = 50}) {
    final buf = calloc<LlBuffer>();
    try {
      if (_historyList(engine, limit, buf) != 0 || buf.ref.data == nullptr) {
        return '[]';
      }
      final out = buf.ref.data.cast<Utf8>().toDartString(length: buf.ref.size);
      _bufferRelease(buf);
      return out;
    } finally {
      calloc.free(buf);
    }
  }

  void clearAllHistory(Pointer<Void> engine) => _historyClearAll(engine);

  int pushPcm(Pointer<Void> engine, Float32List samples, int sampleRate) {
    if (samples.isEmpty) return 0;
    final ptr = calloc<Float>(samples.length);
    try {
      ptr.asTypedList(samples.length).setAll(0, samples);
      return _pushPcm(engine, ptr, samples.length, sampleRate);
    } finally {
      calloc.free(ptr);
    }
  }

  String pollEventsJson(Pointer<Void> engine) {
    final buf = calloc<LlBuffer>();
    try {
      if (_eventPollJson(engine, buf) != 0 || buf.ref.data == nullptr) {
        return '[]';
      }
      final out = buf.ref.data.cast<Utf8>().toDartString(length: buf.ref.size);
      _bufferRelease(buf);
      return out;
    } finally {
      calloc.free(buf);
    }
  }

  static String? findModelsWeightsDir() {
    for (final start in [File(Platform.resolvedExecutable).parent, Directory.current]) {
      var dir = start;
      for (var i = 0; i < 12; i++) {
        final candidate = Directory('${dir.path}/models/weights');
        if (candidate.existsSync()) {
          return candidate.path;
        }
        if (dir.parent.path == dir.path) break;
        dir = dir.parent;
      }
    }
    return null;
  }
}
