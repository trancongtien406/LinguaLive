import SwiftUI
import CLinguaLive

/// Screen 9: Live Conversation — Core screen of LinguaLive.
/// Prioritizes: listening state, language pair, live transcript, translation, smart replies,
/// Read Myself / Hear Sample / Speak as Me / Edit, and Pause / End controls in the thumb zone.
public struct LiveConversationView: View {
    @ObservedObject var store: LinguaLiveStore
    @Environment(\.colorScheme) private var colorScheme
    private var theme: LLTheme { LLTheme(isDark: colorScheme == .dark) }

    public init(store: LinguaLiveStore) {
        self.store = store
    }

    public var body: some View {
        VStack(spacing: 0) {
            // Top bar: Always-on indicator + Language pair + Face-to-face switch
            HStack(spacing: 12) {
                LLStatusPill(
                    store.isListening ? "Đang lắng nghe" : (store.isPaused ? "Tạm dừng" : "Chờ"),
                    fg: store.isListening ? theme.listening : theme.inkSecondary,
                    bg: store.isListening ? theme.listeningSoft : theme.surfaceRaised
                )
                Spacer()
                Button {
                    store.route = .languageSelector
                } label: {
                    Text("\(store.nativeLang.uppercased()) ↔ \(store.partnerLang.uppercased())")
                        .font(.subheadline.weight(.semibold))
                        .foregroundStyle(theme.inkPrimary)
                        .padding(.horizontal, 12)
                        .padding(.vertical, 6)
                        .background(theme.surfaceRaised, in: Capsule())
                }
                Button {
                    store.route = .faceToFace
                } label: {
                    Image(systemName: "arrow.up.arrow.down.circle")
                        .font(.title3)
                        .foregroundStyle(theme.accent)
                }
                .accessibilityLabel("Chế độ đối diện")
            }
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
            .background(theme.surface)

            if store.isPlayingAiVoice {
                HStack(spacing: 8) {
                    Image(systemName: "waveform")
                    Text("Đang phát âm thanh tổng hợp bởi AI trên thiết bị")
                        .font(.caption.weight(.semibold))
                }
                .foregroundStyle(theme.aiVoiceBadge)
                .frame(maxWidth: .infinity)
                .padding(.vertical, 6)
                .background(theme.aiVoiceBadgeSoft)
            }

            // Live Transcript & Translation Stream
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 14) {
                    if store.transcripts.isEmpty && store.activePartialText.isEmpty {
                        VStack(alignment: .leading, spacing: 8) {
                            Text("Đặt điện thoại xuống bàn và bắt đầu trò chuyện")
                                .font(.headline)
                                .foregroundStyle(theme.inkPrimary)
                            Text("Microphone luôn lắng nghe liên tục. Bạn không cần bấm nút sau mỗi câu.")
                                .font(.subheadline)
                                .foregroundStyle(theme.inkSecondary)
                        }
                        .padding(16)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .background(theme.surface, in: RoundedRectangle(cornerRadius: 16))
                    }

                    ForEach(store.transcripts) { item in
                        VStack(alignment: .leading, spacing: 6) {
                            Text(item.speaker == "user" ? "Bạn" : "Đối phương")
                                .font(.caption.weight(.semibold))
                                .foregroundStyle(theme.inkMuted)
                            Text(item.originalText)
                                .font(.body)
                                .foregroundStyle(theme.inkSecondary)
                            Text(item.translatedText)
                                .font(.title3.weight(.semibold))
                                .foregroundStyle(theme.inkPrimary)
                        }
                        .padding(14)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .background(theme.surface, in: RoundedRectangle(cornerRadius: 16))
                        .overlay(RoundedRectangle(cornerRadius: 16).stroke(theme.border, lineWidth: 1))
                    }
                }
                .padding(16)
            }

            // Smart Reply & Thumb-Zone Action Deck
            VStack(spacing: 10) {
                if !store.suggestions.isEmpty {
                    ScrollView(.horizontal, showsIndicators: false) {
                        HStack(spacing: 10) {
                            ForEach(store.suggestions) { reply in
                                VStack(alignment: .leading, spacing: 6) {
                                    Text(reply.nativeText)
                                        .font(.caption)
                                        .foregroundStyle(theme.inkSecondary)
                                    Text(reply.targetText)
                                        .font(.subheadline.weight(.semibold))
                                        .foregroundStyle(theme.inkPrimary)
                                    HStack(spacing: 8) {
                                        Button("Tự đọc") { store.draftReply = reply.targetText; store.route = .pronunciationPractice }
                                        Button("Nghe mẫu") { store.isPlayingAiVoice = true }
                                        Button("Giọng tôi") { store.isPlayingAiVoice = true }
                                        Button("Sửa") { store.draftReply = reply.targetText; store.route = .replyEditor }
                                    }
                                    .font(.caption.weight(.semibold))
                                    .foregroundStyle(theme.accent)
                                }
                                .padding(12)
                                .frame(width: 280, alignment: .leading)
                                .background(theme.surfaceRaised, in: RoundedRectangle(cornerRadius: 14))
                            }
                        }
                        .padding(.horizontal, 16)
                    }
                }

                // Bottom Thumb Controls: Edit/Custom Reply, Pause/Resume, End Session
                HStack(spacing: 12) {
                    Button {
                        store.route = .replyEditor
                    } label: {
                        Label("Trả lời", systemImage: "text.bubble")
                            .frame(maxWidth: .infinity, minHeight: 46)
                    }
                    .buttonStyle(.bordered)

                    Button {
                        store.togglePause()
                    } label: {
                        Label(store.isPaused ? "Tiếp tục" : "Tạm dừng",
                              systemImage: store.isPaused ? "play.fill" : "pause.fill")
                            .frame(maxWidth: .infinity, minHeight: 46)
                    }
                    .buttonStyle(.borderedProminent)
                    .tint(theme.accent)

                    Button(role: .destructive) {
                        store.stopLiveSession()
                        store.route = .home
                    } label: {
                        Image(systemName: "xmark")
                            .frame(width: 46, height: 46)
                    }
                    .buttonStyle(.bordered)
                    .accessibilityLabel("Kết thúc phiên")
                }
                .padding(.horizontal, 16)
                .padding(.bottom, 12)
            }
            .padding(.top, 10)
            .background(theme.surface)
        }
        .background(theme.canvas)
    }
}
