import Foundation
import AVFoundation
import CLinguaLive

public struct LinguaLiveEvent: Sendable, Identifiable {
    public let id: UInt64
    public let type: Int32
    public let timestampMs: Int64
    public let sessionId: String
    public let utteranceId: String
    public let payloadJson: String
}

public struct LinguaLiveDeviceCapabilities: Sendable {
    public let totalRamBytes: UInt64
    public let availableRamBytes: UInt64
    public let cpuPhysicalCores: Int32
    public let hasMetal: Bool
    public let recommendedMemoryBudgetMb: Int32
    public let ramTier: Int32
}

public struct LinguaLiveMetrics: Sendable {
    public let sessionState: Int32
    public let audioState: Int32
    public let sttState: Int32
    public let translationState: Int32
    public let llmState: Int32
    public let ttsState: Int32
    public let rssBytes: UInt64
    public let peakRssBytes: UInt64
    public let audioFramesPushed: UInt64
    public let audioOverruns: UInt64
    public let lastSttMs: Double
    public let lastTranslationMs: Double
    public let lastLlmTtftMs: Double
    public let lastTtsFirstAudioMs: Double
    public let thermalState: Int32
}

/// Native Swift bridge to the Shared C++20 LinguaLive AI Core via stable C ABI.
/// Manages AVAudioEngine always-on full-duplex capture (with VoiceProcessingIO native AEC on iOS)
/// and forwards raw PCM lock-free into C++ without allocations on the realtime audio thread.
public final class LinguaLiveNativeBridge: @unchecked Sendable {
    private var handle: OpaquePointer?
    private var subscriptionId: UInt64 = 0
    private var eventHandler: (@Sendable (LinguaLiveEvent) -> Void)?

    #if os(iOS) || os(macOS)
    private let audioEngine = AVAudioEngine()
    private let playerNode = AVAudioPlayerNode()
    private var isAudioRunning = false
    #endif

    public init(dataDir: String, modelsDir: String, nativeAecActive: Bool = true) throws {
        var cfg = ll_engine_config_t()
        ll_engine_default_config(&cfg)
        cfg.native_aec_active = nativeAecActive
        cfg.use_gpu = true
        cfg.allow_low_ram_swapping = true

        var status = LL_OK
        self.handle = dataDir.withCString { dPtr in
            modelsDir.withCString { mPtr in
                cfg.data_dir = dPtr
                cfg.models_dir = mPtr
                return ll_engine_create(&cfg, &status)
            }
        }
        guard self.handle != nil, status == LL_OK else {
            let msg = String(cString: ll_error_message(status))
            throw NSError(domain: "LinguaLive", code: Int(status.rawValue), userInfo: [NSLocalizedDescriptionKey: msg])
        }
    }

    deinit {
        stopAudioCapture()
        if let h = handle {
            if subscriptionId != 0 {
                _ = ll_event_unsubscribe(h, subscriptionId)
            }
            ll_engine_destroy(h)
        }
    }

    public static func deviceCapabilities() -> LinguaLiveDeviceCapabilities {
        var c = ll_device_capabilities_t()
        _ = ll_get_device_capabilities(&c)
        return LinguaLiveDeviceCapabilities(
            totalRamBytes: c.total_ram_bytes,
            availableRamBytes: c.available_ram_bytes,
            cpuPhysicalCores: c.cpu_physical_cores,
            hasMetal: c.has_metal,
            recommendedMemoryBudgetMb: c.recommended_memory_budget_mb,
            ramTier: c.ram_tier
        )
    }

    public func metrics() -> LinguaLiveMetrics {
        var m = ll_engine_metrics_t()
        if let h = handle {
            _ = ll_get_engine_metrics(h, &m)
        }
        return LinguaLiveMetrics(
            sessionState: Int32(m.session_state.rawValue),
            audioState: Int32(m.audio_state.rawValue),
            sttState: Int32(m.stt_state.rawValue),
            translationState: Int32(m.translation_state.rawValue),
            llmState: Int32(m.llm_state.rawValue),
            ttsState: Int32(m.tts_state.rawValue),
            rssBytes: m.rss_bytes,
            peakRssBytes: m.peak_rss_bytes,
            audioFramesPushed: m.audio_frames_pushed,
            audioOverruns: m.audio_overruns,
            lastSttMs: m.last_stt_first_partial_ms,
            lastTranslationMs: m.last_translation_ms,
            lastLlmTtftMs: m.last_llm_ttft_ms,
            lastTtsFirstAudioMs: m.last_tts_first_audio_ms,
            thermalState: m.thermal_state
        )
    }

    public func subscribeEvents(_ handler: @escaping @Sendable (LinguaLiveEvent) -> Void) {
        guard let h = handle else { return }
        self.eventHandler = handler
        let unmanaged = Unmanaged.passUnretained(self).toOpaque()
        self.subscriptionId = ll_event_subscribe(h, { evPtr, userData in
            guard let ev = evPtr?.pointee, let ud = userData else { return }
            let bridge = Unmanaged<LinguaLiveNativeBridge>.fromOpaque(ud).takeUnretainedValue()
            let event = LinguaLiveEvent(
                id: ev.sequence,
                type: Int32(ev.type.rawValue),
                timestampMs: ev.timestamp_ms,
                sessionId: ev.session_id.map { String(cString: $0) } ?? "",
                utteranceId: ev.utterance_id.map { String(cString: $0) } ?? "",
                payloadJson: ev.payload_json.map { String(cString: $0) } ?? "{}"
            )
            bridge.eventHandler?(event)
        }, unmanaged)
    }

    @discardableResult
    public func loadModel(kind: ll_model_kind_t, path: String) -> ll_status_t {
        guard let h = handle else { return LL_ERR_NOT_INITIALIZED }
        return path.withCString { ll_model_load(h, kind, $0) }
    }

    @discardableResult
    public func unloadModel(kind: ll_model_kind_t) -> ll_status_t {
        guard let h = handle else { return LL_ERR_NOT_INITIALIZED }
        return ll_model_unload(h, kind)
    }

    public func setLanguages(native: String, partner: String) {
        guard let h = handle else { return }
        native.withCString { nPtr in
            partner.withCString { pPtr in
                _ = ll_set_languages(h, nPtr, pPtr)
            }
        }
    }

    public func setMode(_ mode: ll_conversation_mode_t, context: String) {
        guard let h = handle else { return }
        context.withCString { cPtr in
            _ = ll_set_conversation_mode(h, mode, cPtr)
        }
    }

    public func startSession() -> String? {
        guard let h = handle else { return nil }
        var buf = ll_buffer_t()
        let rc = ll_session_start(h, nil, &buf)
        defer { ll_buffer_release(&buf) }
        guard rc == LL_OK, let ptr = buf.data else { return nil }
        return String(cString: ptr)
    }

    public func pauseSession() {
        if let h = handle { _ = ll_session_pause(h) }
    }

    public func resumeSession() {
        if let h = handle { _ = ll_session_resume(h) }
    }

    public func stopSession() {
        stopAudioCapture()
        if let h = handle { _ = ll_session_stop(h) }
    }

    public func translate(text: String, sourceLang: String, targetLang: String) -> String? {
        guard let h = handle else { return nil }
        var buf = ll_buffer_t()
        let rc = text.withCString { tPtr in
            sourceLang.withCString { sPtr in
                targetLang.withCString { dstPtr in
                    ll_translate_text(h, tPtr, sPtr, dstPtr, &buf)
                }
            }
        }
        defer { ll_buffer_release(&buf) }
        guard rc == LL_OK, let ptr = buf.data else { return nil }
        return String(cString: ptr)
    }

    public func generateReply(utteranceId: String, partnerText: String, contextHint: String = "") -> String? {
        guard let h = handle else { return nil }
        var buf = ll_buffer_t()
        let rc = utteranceId.withCString { uPtr in
            partnerText.withCString { pPtr in
                contextHint.withCString { cPtr in
                    ll_generate_reply(h, uPtr, pPtr, cPtr, &buf)
                }
            }
        }
        defer { ll_buffer_release(&buf) }
        guard rc == LL_OK, let ptr = buf.data else { return nil }
        return String(cString: ptr)
    }

    public func upsertKnowledge(id: String, category: String, title: String, content: String) -> Bool {
        guard let h = handle else { return false }
        return id.withCString { iPtr in
            category.withCString { cPtr in
                title.withCString { tPtr in
                    content.withCString { bPtr in
                        ll_knowledge_upsert(h, iPtr, cPtr, tPtr, bPtr) == LL_OK
                    }
                }
            }
        }
    }

    public func searchKnowledgeJson(query: String, limit: Int32 = 10) -> String {
        guard let h = handle else { return "[]" }
        var buf = ll_buffer_t()
        let rc = query.withCString { ll_knowledge_search_json(h, $0, limit, &buf) }
        defer { ll_buffer_release(&buf) }
        guard rc == LL_OK, let ptr = buf.data else { return "[]" }
        return String(cString: ptr)
    }

    public func listHistoryJson(limit: Int32 = 50) -> String {
        guard let h = handle else { return "[]" }
        var buf = ll_buffer_t()
        let rc = ll_history_list_json(h, limit, &buf)
        defer { ll_buffer_release(&buf) }
        guard rc == LL_OK, let ptr = buf.data else { return "[]" }
        return String(cString: ptr)
    }

    public func exportSession(sessionId: String, format: String) -> String {
        guard let h = handle else { return "" }
        var buf = ll_buffer_t()
        let rc = sessionId.withCString { sPtr in
            format.withCString { fPtr in
                ll_history_export(h, sPtr, fPtr, &buf)
            }
        }
        defer { ll_buffer_release(&buf) }
        guard rc == LL_OK, let ptr = buf.data else { return "" }
        return String(cString: ptr)
    }

    public func clearAllHistory() {
        if let h = handle { _ = ll_history_clear_all(h) }
    }

    public func pushPcm(_ samples: [Float], sampleRate: Int32) {
        guard let h = handle, !samples.isEmpty else { return }
        samples.withUnsafeBufferPointer { ptr in
            _ = ll_audio_push_pcm(h, ptr.baseAddress, ptr.count, sampleRate)
        }
    }

    /// Starts full-duplex AVAudioEngine capture with VoiceProcessingIO native AEC on iOS.
    public func startAudioCapture() throws {
        #if os(iOS)
        let session = AVAudioSession.sharedInstance()
        try session.setCategory(.playAndRecord, mode: .voiceChat, options: [.defaultToSpeaker, .allowBluetooth, .allowBluetoothA2DP])
        try session.setActive(true)
        #endif

        #if os(iOS) || os(macOS)
        guard !isAudioRunning, let engineHandle = self.handle else { return }
        let input = audioEngine.inputNode
        #if os(iOS)
        try input.setVoiceProcessingEnabled(true)
        #endif
        let format = input.outputFormat(forBus: 0)
        let sr = Int32(format.sampleRate)
        input.installTap(onBus: 0, bufferSize: 1024, format: format) { buffer, _ in
            guard let channelData = buffer.floatChannelData?[0] else { return }
            let frameCount = Int(buffer.frameLength)
            _ = ll_audio_push_pcm(engineHandle, channelData, frameCount, sr)
        }
        if !audioEngine.attachedNodes.contains(playerNode) {
            audioEngine.attach(playerNode)
            audioEngine.connect(playerNode, to: audioEngine.mainMixerNode, format: nil)
        }
        audioEngine.prepare()
        try audioEngine.start()
        isAudioRunning = true
        #endif
    }

    public func stopAudioCapture() {
        #if os(iOS) || os(macOS)
        guard isAudioRunning else { return }
        audioEngine.inputNode.removeTap(onBus: 0)
        playerNode.stop()
        audioEngine.stop()
        isAudioRunning = false
        #endif
    }
}
