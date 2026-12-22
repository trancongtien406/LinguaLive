import Foundation
import SwiftUI
import AVFoundation
import CLinguaLive

public enum LLRoute: String, CaseIterable, Identifiable, Hashable {
    case welcome, onboarding, micPermission, deviceCheck, modelSetup, modelDownload
    case home, languageSelector, liveConversation, faceToFace, listeningMode
    case smartReply, replyEditor, pronunciationPractice
    case myVoice, voiceRecording, voicePreview
    case conversationHistory, conversationDetail, personalKnowledge
    case modelManager, audioSettings, performanceSettings, privacySettings
    case diagnostics, settings, about

    public var id: String { rawValue }
}

public struct TranscriptEntry: Identifiable, Sendable {
    public let id: String
    public let speaker: String
    public let sourceLang: String
    public let targetLang: String
    public let originalText: String
    public let translatedText: String
    public let isFinal: Bool
}

public struct SmartReplyOption: Identifiable, Sendable, Codable {
    public let id: String
    public let intent: String
    public let nativeText: String
    public let targetText: String
    public let sourceLanguage: String
    public let targetLanguage: String
    public let tone: String
    public let requiresConfirmation: Bool
}

@MainActor
public final class LinguaLiveStore: ObservableObject {
    @Published public var route: LLRoute = .home
    @Published public var nativeLang: String = "vi"
    @Published public var partnerLang: String = "en"
    @Published public var mode: Int32 = Int32(LL_MODE_CONVERSATION_COPILOT.rawValue)
    @Published public var contextName: String = "everyday"

    @Published public var isListening: Bool = false
    @Published public var isPaused: Bool = false
    @Published public var isPlayingAiVoice: Bool = false
    @Published public var activePartialText: String = ""
    @Published public var transcripts: [TranscriptEntry] = []
    @Published public var suggestions: [SmartReplyOption] = []
    @Published public var draftReply: String = ""
    @Published public var statusMessage: String = "Sẵn sàng (100% Offline)"

    @Published public var deviceCaps: ll_device_capabilities_t = ll_device_capabilities_t()
    @Published public var metrics: ll_engine_metrics_t = ll_engine_metrics_t()

    @Published public var nativeAecEnabled: Bool = true
    @Published public var saveHistoryEnabled: Bool = true
    @Published public var lowRamSwapEnabled: Bool = true

    nonisolated(unsafe) private var engineHandle: OpaquePointer?
    nonisolated(unsafe) private var subId: UInt64 = 0

    public init(dataDir: String? = nil, modelsDir: String? = nil) {
        var c = ll_device_capabilities_t()
        _ = ll_get_device_capabilities(&c)
        self.deviceCaps = c

        let baseDir = dataDir ?? (NSTemporaryDirectory() + "lingualive_swift_data")
        let modDir = modelsDir ?? (NSTemporaryDirectory() + "lingualive_models")
        var cfg = ll_engine_config_t()
        ll_engine_default_config(&cfg)
        cfg.native_aec_active = true
        cfg.use_gpu = true

        var status = LL_OK
        self.engineHandle = baseDir.withCString { dPtr in
            modDir.withCString { mPtr in
                cfg.data_dir = dPtr
                cfg.models_dir = mPtr
                return ll_engine_create(&cfg, &status)
            }
        }
        refreshMetrics()
    }

    deinit {
        if let h = engineHandle {
            if subId != 0 { _ = ll_event_unsubscribe(h, subId) }
            ll_engine_destroy(h)
        }
    }

    public func refreshMetrics() {
        guard let h = engineHandle else { return }
        var m = ll_engine_metrics_t()
        if ll_get_engine_metrics(h, &m) == LL_OK {
            self.metrics = m
        }
    }

    public func startLiveSession() {
        guard let h = engineHandle else { return }
        nativeLang.withCString { nPtr in
            partnerLang.withCString { pPtr in
                _ = ll_set_languages(h, nPtr, pPtr)
            }
        }
        contextName.withCString { cPtr in
            _ = ll_set_conversation_mode(h, ll_conversation_mode_t(rawValue: UInt32(mode)), cPtr)
        }
        var sid = ll_buffer_t()
        if ll_session_start(h, nil, &sid) == LL_OK {
            ll_buffer_release(&sid)
            isListening = true
            isPaused = false
            statusMessage = "Đang lắng nghe liên tục (Offline)"
            route = .liveConversation
            refreshMetrics()
        }
    }

    public func togglePause() {
        guard let h = engineHandle else { return }
        if isPaused {
            _ = ll_session_resume(h)
            isPaused = false
            isListening = true
            statusMessage = "Đang lắng nghe liên tục"
        } else {
            _ = ll_session_pause(h)
            isPaused = true
            isListening = false
            statusMessage = "Đã tạm dừng"
        }
        refreshMetrics()
    }

    public func stopLiveSession() {
        guard let h = engineHandle else { return }
        _ = ll_session_stop(h)
        isListening = false
        isPaused = false
        statusMessage = "Phiên đã kết thúc"
        refreshMetrics()
    }

    public func loadModel(kind: ll_model_kind_t, path: String) -> Bool {
        guard let h = engineHandle else { return false }
        let rc = path.withCString { ll_model_load(h, kind, $0) }
        refreshMetrics()
        return rc == LL_OK
    }

    public func upsertKnowledge(id: String, category: String, title: String, content: String) -> Bool {
        guard let h = engineHandle else { return false }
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

    public func searchKnowledge(query: String) -> String {
        guard let h = engineHandle else { return "[]" }
        var buf = ll_buffer_t()
        let rc = query.withCString { ll_knowledge_search_json(h, $0, 10, &buf) }
        defer { ll_buffer_release(&buf) }
        guard rc == LL_OK, let ptr = buf.data else { return "[]" }
        return String(cString: ptr)
    }

    public func clearAllHistory() {
        guard let h = engineHandle else { return }
        _ = ll_history_clear_all(h)
    }

    public func testConsentGuardRejected() -> Bool {
        guard let h = engineHandle else { return false }
        let samples = [Float](repeating: 0.1, count: 24000 * 2)
        var pid = ll_buffer_t()
        let rc = samples.withUnsafeBufferPointer { ptr in
            "Test".withCString { namePtr in
                "xin chao".withCString { txPtr in
                    "vi".withCString { langPtr in
                        ll_voice_profile_create(h, namePtr, ptr.baseAddress, ptr.count, txPtr, langPtr, false, &pid)
                    }
                }
            }
        }
        ll_buffer_release(&pid)
        return rc == LL_ERR_PERMISSION_DENIED
    }
}
