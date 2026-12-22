import SwiftUI
import CLinguaLive

/// Root Navigator hosting all 27 required LinguaLive screens (Section 21).
public struct LinguaLiveRootView: View {
    @ObservedObject var store: LinguaLiveStore
    @Environment(\.colorScheme) private var colorScheme
    private var theme: LLTheme { LLTheme(isDark: colorScheme == .dark) }

    public init(store: LinguaLiveStore) {
        self.store = store
    }

    public var body: some View {
        NavigationStack {
            screenBody
                .background(theme.canvas)
        }
    }

    @ViewBuilder
    private var screenBody: some View {
        switch store.route {
        case .welcome:
            onboardingCard(title: "LinguaLive", subtitle: "Phiên dịch & trợ lý giao tiếp AI 100% trên thiết bị. Không cloud, không API key.", cta: "Bắt đầu", next: .onboarding)
        case .onboarding:
            onboardingCard(title: "Trò chuyện tự nhiên", subtitle: "Đặt điện thoại xuống bàn. Nghe liên tục, dịch tức thì, gợi ý câu trả lời và nói bằng giọng cá nhân của bạn.", cta: "Cấp quyền Microphone", next: .micPermission)
        case .micPermission:
            onboardingCard(title: "Quyền Microphone", subtitle: "Âm thanh chỉ được xử lý cục bộ trên thiết bị và mặc định không lưu ghi âm thô.", cta: "Kiểm tra thiết bị", next: .deviceCheck)
        case .deviceCheck:
            deviceCheckView
        case .modelSetup:
            onboardingCard(title: "Chọn bộ Model", subtitle: "Gói mặc định: Silero VAD + Whisper Base Q5_1 + Qwen3.5 0.8B Q4 + OmniVoice Q4 (~1.25 GB).", cta: "Tải Model", next: .modelDownload)
        case .modelDownload:
            onboardingCard(title: "Tải & Xác thực SHA-256", subtitle: "Hỗ trợ tải tiếp tục (resumable) hoặc nhập file GGUF/GGML offline.", cta: "Vào trang chính", next: .home)
        case .home:
            homeView
        case .languageSelector:
            languageSelectorView
        case .liveConversation:
            LiveConversationView(store: store)
        case .faceToFace:
            faceToFaceView
        case .listeningMode:
            listeningModeView
        case .smartReply:
            simpleScreen(title: "Gợi ý trả lời (Smart Reply)", detail: "Hiển thị 1–3 gợi ý có ngữ cảnh, phong cách giao tiếp và cảnh báo thông tin chưa xác nhận.")
        case .replyEditor:
            replyEditorView
        case .pronunciationPractice:
            simpleScreen(title: "Luyện phát âm (Language Coach)", detail: "Nghe câu mẫu và đọc theo. Chỉ phản hồi dựa trên nhận diện thực tế, không giả lập điểm.")
        case .myVoice:
            myVoiceView
        case .voiceRecording:
            simpleScreen(title: "Ghi âm giọng cá nhân", detail: "Xác nhận quyền sử dụng giọng của chính bạn, kiểm tra SNR/tiếng ồn, trích xuất RVQ tokens cục bộ.")
        case .voicePreview:
            simpleScreen(title: "Nghe thử đa ngôn ngữ", detail: "Kiểm tra giọng cá nhân qua Việt, Anh, Hàn, Nhật, Trung kèm nhãn âm thanh AI.")
        case .conversationHistory:
            simpleScreen(title: "Lịch sử hội thoại", detail: "Lưu cục bộ trong SQLite. Xuất TXT / JSON / SRT hoặc xóa mà không ảnh hưởng hồ sơ giọng nói.")
        case .conversationDetail:
            simpleScreen(title: "Chi tiết hội thoại", detail: "Xem transcript gốc, bản dịch, tóm tắt và xuất phụ đề.")
        case .personalKnowledge:
            simpleScreen(title: "Kiến thức cá nhân (SQLite FTS5)", detail: "Lưu bảng giá, sản phẩm, thuật ngữ để gợi ý trả lời chính xác mà không cần embedding model.")
        case .modelManager:
            simpleScreen(title: "Quản lý Model", detail: "Load/unload, xác thực SHA-256, nhập file offline và kiểm tra RAM thực tế.")
        case .audioSettings:
            audioSettingsView
        case .performanceSettings:
            performanceSettingsView
        case .privacySettings:
            privacySettingsView
        case .diagnostics:
            diagnosticsView
        case .settings:
            settingsHubView
        case .about:
            simpleScreen(title: "Về LinguaLive Community", detail: "Dự án mã nguồn mở Local-first, Offline-first, Zero Backend. Powered by whisper.cpp, llama.cpp, omnivoice.cpp & SQLite FTS5.")
        }
    }

    private func onboardingCard(title: String, subtitle: String, cta: String, next: LLRoute) -> some View {
        VStack(alignment: .leading, spacing: 16) {
            Spacer()
            Text(title).font(.largeTitle.bold()).foregroundStyle(theme.inkPrimary)
            Text(subtitle).font(.body).foregroundStyle(theme.inkSecondary)
            Spacer()
            Button {
                store.route = next
            } label: {
                Text(cta).font(.headline).frame(maxWidth: .infinity, minHeight: 50)
            }
            .buttonStyle(.borderedProminent)
            .tint(theme.accent)
        }
        .padding(24)
    }

    private var deviceCheckView: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("Kiểm tra phần cứng").font(.title2.bold())
            Text("RAM: \(store.deviceCaps.total_ram_bytes / (1024 * 1024)) MB • Tier: \(store.deviceCaps.ram_tier) GB")
            Text("CPU Physical Cores: \(store.deviceCaps.cpu_physical_cores)")
            Text("Metal GPU: \(store.deviceCaps.has_metal ? "Hỗ trợ" : "CPU fallback")")
            Text("Ngân sách RAM khuyến nghị: \(store.deviceCaps.recommended_memory_budget_mb) MB")
            Spacer()
            Button("Tiếp tục thiết lập Model") { store.route = .modelSetup }
                .buttonStyle(.borderedProminent).tint(theme.accent)
        }
        .padding(24)
    }

    private var homeView: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack {
                VStack(alignment: .leading, spacing: 4) {
                    Text("LinguaLive").font(.title.bold()).foregroundStyle(theme.inkPrimary)
                    Text(store.statusMessage).font(.caption).foregroundStyle(theme.inkSecondary)
                }
                Spacer()
                Button { store.route = .settings } label: {
                    Image(systemName: "gearshape").font(.title3)
                }
            }

            HStack(spacing: 12) {
                Button("\(store.nativeLang.uppercased()) ↔ \(store.partnerLang.uppercased())") {
                    store.route = .languageSelector
                }
                .buttonStyle(.bordered)
                Button("Giọng của tôi") { store.route = .myVoice }.buttonStyle(.bordered)
                Button("Lịch sử") { store.route = .conversationHistory }.buttonStyle(.bordered)
            }

            List {
                Section("Chế độ nhanh") {
                    Button("Phiên dịch đối diện (Face-to-face)") { store.route = .faceToFace }
                    Button("Chế độ chỉ nghe (Listening Mode)") { store.route = .listeningMode }
                    Button("Kiến thức cá nhân (FTS5)") { store.route = .personalKnowledge }
                    Button("Quản lý Model & Chẩn đoán") { store.route = .diagnostics }
                }
            }
            .listStyle(.automatic)

            Button {
                store.startLiveSession()
            } label: {
                Label("Bắt đầu hội thoại liên tục", systemImage: "waveform.circle.fill")
                    .font(.headline)
                    .frame(maxWidth: .infinity, minHeight: 54)
            }
            .buttonStyle(.borderedProminent)
            .tint(theme.accent)
        }
        .padding(16)
    }

    private var languageSelectorView: some View {
        let langs = [("vi", "Tiếng Việt"), ("en", "English"), ("ko", "한국어"), ("ja", "日本語"), ("zh", "中文")]
        return List {
            Section("Ngôn ngữ đối phương") {
                ForEach(langs, id: \.0) { code, label in
                    Button {
                        store.partnerLang = code
                        store.route = .home
                    } label: {
                        HStack {
                            Text(label)
                            Spacer()
                            if store.partnerLang == code { Image(systemName: "checkmark") }
                        }
                    }
                }
            }
        }
    }

    private var faceToFaceView: some View {
        VStack(spacing: 12) {
            VStack {
                Text("Đối phương (\(store.partnerLang.uppercased()))").font(.caption)
                Text(store.transcripts.last?.translatedText ?? "Đang chờ lời nói...")
                    .font(.title2.bold()).multilineTextAlignment(.center)
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(theme.surfaceRaised, in: RoundedRectangle(cornerRadius: 16))
            .rotationEffect(.degrees(180))

            VStack {
                Text("Bạn (\(store.nativeLang.uppercased()))").font(.caption)
                Text(store.transcripts.last?.originalText ?? "Đang lắng nghe liên tục...")
                    .font(.title2.bold()).multilineTextAlignment(.center)
                Button("Quay lại Live Conversation") { store.route = .liveConversation }
                    .buttonStyle(.bordered)
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(theme.surface, in: RoundedRectangle(cornerRadius: 16))
        }
        .padding(16)
    }

    private var listeningModeView: some View {
        VStack(alignment: .leading, spacing: 16) {
            LLStatusPill("Listening Mode • Offline", fg: theme.listening, bg: theme.listeningSoft)
            Text(store.transcripts.last?.translatedText ?? "Đang nghe và hiển thị phụ đề trực tiếp...")
                .font(.title.bold())
            Spacer()
            Button("Về trang chính") { store.route = .home }.buttonStyle(.bordered)
        }
        .padding(24)
    }

    private var replyEditorView: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("Chỉnh sửa / Nhập câu trả lời").font(.title3.bold())
            TextField("Nhập ý bạn muốn nói...", text: $store.draftReply, axis: .vertical)
                .textFieldStyle(.roundedBorder)
            HStack {
                Button("Phát giọng AI") { store.isPlayingAiVoice = true; store.route = .liveConversation }
                    .buttonStyle(.borderedProminent).tint(theme.accent)
                Button("Phát giọng tôi") { store.isPlayingAiVoice = true; store.route = .liveConversation }
                    .buttonStyle(.bordered)
            }
            Spacer()
        }
        .padding(20)
    }

    private var myVoiceView: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("Hồ sơ giọng nói cá nhân").font(.title2.bold())
            Text("Lưu cục bộ, bảo vệ bởi hệ điều hành. Không bao giờ tự động nhân bản giọng đối phương.")
                .font(.subheadline).foregroundStyle(theme.inkSecondary)
            Button("Tạo hồ sơ giọng mới") { store.route = .voiceRecording }.buttonStyle(.borderedProminent).tint(theme.accent)
            Button("Nghe thử đa ngôn ngữ") { store.route = .voicePreview }.buttonStyle(.bordered)
            Spacer()
            Button("Quay lại") { store.route = .home }.buttonStyle(.bordered)
        }
        .padding(20)
    }

    private var audioSettingsView: some View {
        Form {
            Toggle("Native VoiceProcessingIO AEC", isOn: $store.nativeAecEnabled)
            Button("Quay lại") { store.route = .settings }
        }
    }

    private var performanceSettingsView: some View {
        Form {
            Toggle("Tối ưu RAM 4 GB (tải tuần tự model nặng)", isOn: $store.lowRamSwapEnabled)
            Button("Quay lại") { store.route = .settings }
        }
    }

    private var privacySettingsView: some View {
        Form {
            Toggle("Lưu lịch sử hội thoại cục bộ", isOn: $store.saveHistoryEnabled)
            Button("Xóa toàn bộ lịch sử (giữ nguyên Voice Profile)", role: .destructive) {
                store.clearAllHistory()
            }
            Button("Quay lại") { store.route = .settings }
        }
    }

    private var diagnosticsView: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Chẩn đoán & Tài nguyên").font(.title2.bold())
            Text("RSS: \(store.metrics.rss_bytes / (1024 * 1024)) MB | Peak RSS: \(store.metrics.peak_rss_bytes / (1024 * 1024)) MB")
            Text("Audio Overruns: \(store.metrics.audio_overruns)")
            Text(String(format: "STT: %.1f ms | Trans: %.1f ms | LLM TTFT: %.1f ms",
                        store.metrics.last_stt_first_partial_ms,
                        store.metrics.last_translation_ms,
                        store.metrics.last_llm_ttft_ms))
            Button("Cập nhật") { store.refreshMetrics() }.buttonStyle(.bordered)
            Spacer()
            Button("Quay lại") { store.route = .home }.buttonStyle(.bordered)
        }
        .padding(20)
    }

    private var settingsHubView: some View {
        List {
            Button("Cài đặt Âm thanh (AEC / Barge-in)") { store.route = .audioSettings }
            Button("Hiệu năng & RAM") { store.route = .performanceSettings }
            Button("Quyền riêng tư") { store.route = .privacySettings }
            Button("Quản lý Model") { store.route = .modelManager }
            Button("Chẩn đoán") { store.route = .diagnostics }
            Button("Về LinguaLive") { store.route = .about }
            Button("Quay lại trang chính") { store.route = .home }
        }
    }

    private func simpleScreen(title: String, detail: String) -> some View {
        VStack(alignment: .leading, spacing: 14) {
            Text(title).font(.title2.bold())
            Text(detail).font(.body).foregroundStyle(theme.inkSecondary)
            Spacer()
            Button("Quay lại trang chính") { store.route = .home }.buttonStyle(.bordered)
        }
        .padding(24)
    }
}
