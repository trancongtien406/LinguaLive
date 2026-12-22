import 'package:flutter/material.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import '../bloc/conversation_bloc.dart';
import '../design_system/ll_theme.dart';

/// Hosts all 27 required LinguaLive screens in Flutter using shared design tokens.
class LinguaLiveShell extends StatelessWidget {
  const LinguaLiveShell({super.key});

  @override
  Widget build(BuildContext context) {
    final c = LLColors.of(context);
    return BlocBuilder<ConversationCubit, ConversationState>(
      builder: (context, state) {
        final cubit = context.read<ConversationCubit>();
        return Scaffold(
          backgroundColor: c.canvas,
          appBar: AppBar(
            title: Text(_titleFor(state.route)),
            actions: [
              if (state.route != LLScreenRoute.settings)
                IconButton(
                  icon: const Icon(Icons.settings_outlined),
                  tooltip: 'Cài đặt',
                  onPressed: () => cubit.navigate(LLScreenRoute.settings),
                ),
            ],
          ),
          body: SafeArea(child: _buildScreen(context, state, cubit, c)),
        );
      },
    );
  }

  String _titleFor(LLScreenRoute r) {
    switch (r) {
      case LLScreenRoute.welcome: return 'LinguaLive';
      case LLScreenRoute.onboarding: return 'Giới thiệu';
      case LLScreenRoute.micPermission: return 'Quyền Microphone';
      case LLScreenRoute.deviceCheck: return 'Kiểm tra thiết bị';
      case LLScreenRoute.modelSetup: return 'Thiết lập Model';
      case LLScreenRoute.modelDownload: return 'Tải Model';
      case LLScreenRoute.home: return 'LinguaLive';
      case LLScreenRoute.languageSelector: return 'Chọn ngôn ngữ';
      case LLScreenRoute.liveConversation: return 'Hội thoại trực tiếp';
      case LLScreenRoute.faceToFace: return 'Phiên dịch đối diện';
      case LLScreenRoute.listeningMode: return 'Chế độ chỉ nghe';
      case LLScreenRoute.smartReply: return 'Gợi ý trả lời';
      case LLScreenRoute.replyEditor: return 'Soạn câu trả lời';
      case LLScreenRoute.pronunciationPractice: return 'Luyện phát âm';
      case LLScreenRoute.myVoice: return 'Giọng của tôi';
      case LLScreenRoute.voiceRecording: return 'Ghi âm mẫu giọng';
      case LLScreenRoute.voicePreview: return 'Nghe thử giọng cá nhân';
      case LLScreenRoute.conversationHistory: return 'Lịch sử hội thoại';
      case LLScreenRoute.conversationDetail: return 'Chi tiết hội thoại';
      case LLScreenRoute.personalKnowledge: return 'Kiến thức cá nhân';
      case LLScreenRoute.modelManager: return 'Quản lý Model';
      case LLScreenRoute.audioSettings: return 'Cài đặt Âm thanh';
      case LLScreenRoute.performanceSettings: return 'Hiệu năng & RAM';
      case LLScreenRoute.privacySettings: return 'Quyền riêng tư';
      case LLScreenRoute.diagnostics: return 'Chẩn đoán';
      case LLScreenRoute.settings: return 'Cài đặt';
      case LLScreenRoute.about: return 'Về LinguaLive';
    }
  }

  Widget _buildScreen(BuildContext context, ConversationState state, ConversationCubit cubit, LLColors c) {
    switch (state.route) {
      case LLScreenRoute.home:
        const contextPresets = [
          'Hàng ngày',
          'Đi họp / Công việc',
          'Đi chợ / Mua sắm',
          'Du lịch',
          'Bán hàng',
          'CSKH',
          'Học ngoại ngữ',
        ];
        return Padding(
          padding: const EdgeInsets.all(16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Expanded(
                child: ListView(
                  children: [
                    Container(
                      padding: const EdgeInsets.all(14),
                      decoration: BoxDecoration(
                        color: c.surface,
                        borderRadius: BorderRadius.circular(16),
                        border: Border.all(color: c.border),
                      ),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Row(
                            children: [
                              Icon(Icons.offline_bolt, color: c.accent),
                              const SizedBox(width: 10),
                              Expanded(
                                child: Text(
                                  '${state.statusMessage} • Native Core: ${state.nativeCoreConnected ? "Connected" : "Standby"}',
                                  style: TextStyle(color: c.inkPrimary, fontWeight: FontWeight.w600),
                                ),
                              ),
                            ],
                          ),
                          const SizedBox(height: 8),
                          Wrap(
                            spacing: 8,
                            runSpacing: 6,
                            children: [
                              _modelPill('Silero VAD', state.vadLoaded, c),
                              _modelPill('Whisper STT', state.sttLoaded, c),
                              _modelPill('HY-MT1.5 Dịch', state.transLoaded, c),
                              _modelPill('Qwen3.5 LLM', state.llmLoaded, c),
                            ],
                          ),
                        ],
                      ),
                    ),
                    const SizedBox(height: 12),
                    // Context Preset + Custom Context Input
                    Container(
                      padding: const EdgeInsets.all(14),
                      decoration: BoxDecoration(
                        color: c.surface,
                        borderRadius: BorderRadius.circular(16),
                        border: Border.all(color: c.border),
                      ),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text('Ngữ cảnh hội thoại (giúp dịch & gợi ý 3–4 câu sát ý)',
                              style: TextStyle(color: c.inkPrimary, fontWeight: FontWeight.w600)),
                          const SizedBox(height: 8),
                          Wrap(
                            spacing: 8,
                            runSpacing: 6,
                            children: contextPresets.map((preset) {
                              final selected = state.contextPreset == preset;
                              return ChoiceChip(
                                label: Text(preset),
                                selected: selected,
                                onSelected: (_) => cubit.setContextPreset(preset),
                              );
                            }).toList(),
                          ),
                          const SizedBox(height: 10),
                          TextFormField(
                            initialValue: state.customContext,
                            onChanged: cubit.setCustomContext,
                            decoration: InputDecoration(
                              hintText: 'Nhập thêm ngữ cảnh cụ thể (vd: Đang đi chợ mặc cả, đang họp dự án...)',
                              isDense: true,
                              border: OutlineInputBorder(borderRadius: BorderRadius.circular(12)),
                            ),
                          ),
                        ],
                      ),
                    ),
                    const SizedBox(height: 12),
                    Wrap(
                      spacing: 8,
                      runSpacing: 8,
                      children: [
                        OutlinedButton(
                          onPressed: () => cubit.navigate(LLScreenRoute.languageSelector),
                          child: Text('Dịch về: ${state.nativeLang.toUpperCase()}'),
                        ),
                        OutlinedButton(
                          onPressed: () => cubit.navigate(LLScreenRoute.myVoice),
                          child: const Text('Giọng của tôi'),
                        ),
                        OutlinedButton(
                          onPressed: () => cubit.navigate(LLScreenRoute.conversationHistory),
                          child: const Text('Lịch sử'),
                        ),
                        OutlinedButton(
                          onPressed: () => cubit.navigate(LLScreenRoute.personalKnowledge),
                          child: const Text('Kiến thức FTS5'),
                        ),
                        OutlinedButton(
                          onPressed: () => cubit.navigate(LLScreenRoute.diagnostics),
                          child: const Text('Chẩn đoán'),
                        ),
                      ],
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 10),
              SizedBox(
                height: 54,
                child: FilledButton.icon(
                  onPressed: () => cubit.startSession(),
                  icon: const Icon(Icons.graphic_eq),
                  label: const Text('Bắt đầu hội thoại liên tục'),
                ),
              ),
            ],
          ),
        );

      case LLScreenRoute.liveConversation:
        return Column(
          children: [
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 10),
              color: c.surface,
              child: Column(
                children: [
                  Row(
                    children: [
                      Container(
                        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 5),
                        decoration: BoxDecoration(
                          color: state.isListening ? c.listeningSoft : c.surfaceRaised,
                          borderRadius: BorderRadius.circular(999),
                        ),
                        child: Text(
                          state.isSpeechDetected
                              ? 'Đang nghe giọng nói...'
                              : (state.isListening ? 'Đang lắng nghe' : 'Tạm dừng'),
                          style: TextStyle(
                            color: state.isListening ? c.listening : c.inkSecondary,
                            fontWeight: FontWeight.w600,
                            fontSize: 12,
                          ),
                        ),
                      ),
                      const SizedBox(width: 10),
                      // Live microphone input level indicator
                      Expanded(
                        child: ClipRRect(
                          borderRadius: BorderRadius.circular(999),
                          child: LinearProgressIndicator(
                            value: state.isListening ? state.micLevel : 0.0,
                            minHeight: 6,
                            backgroundColor: c.surfaceRaised,
                            valueColor: AlwaysStoppedAnimation<Color>(c.listening),
                          ),
                        ),
                      ),
                      const SizedBox(width: 12),
                      Text(
                        'AUTO → ${state.nativeLang.toUpperCase()}',
                        style: TextStyle(color: c.inkPrimary, fontWeight: FontWeight.w600, fontSize: 12),
                      ),
                    ],
                  ),
                  const SizedBox(height: 4),
                  Align(
                    alignment: Alignment.centerLeft,
                    child: Text(
                      'Ngữ cảnh: ${cubit.effectiveContext}',
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(color: c.inkMuted, fontSize: 12),
                    ),
                  ),
                ],
              ),
            ),
            Expanded(
              child: ListView(
                padding: const EdgeInsets.all(16),
                children: [
                  if (state.transcripts.isEmpty && state.activePartialText.isEmpty)
                    Container(
                      padding: const EdgeInsets.all(16),
                      decoration: BoxDecoration(
                        color: c.surface,
                        borderRadius: BorderRadius.circular(16),
                        border: Border.all(color: c.border),
                      ),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            'Hãy nói vào Microphone (Tiếng Việt hoặc ${state.partnerLang.toUpperCase()})',
                            style: TextStyle(color: c.inkPrimary, fontWeight: FontWeight.w600, fontSize: 16),
                          ),
                          const SizedBox(height: 6),
                          Text(
                            'Thanh xanh ở trên nhảy khi micro nhận tiếng. Sau khi bạn ngừng ~0.6 giây, Whisper STT sẽ chốt câu và tự động dịch hoàn toàn offline.',
                            style: TextStyle(color: c.inkSecondary, fontSize: 14),
                          ),
                        ],
                      ),
                    ),
                  for (final item in state.transcripts)
                    Container(
                      margin: const EdgeInsets.only(bottom: 12),
                      padding: const EdgeInsets.all(14),
                      decoration: BoxDecoration(
                        color: c.surface,
                        borderRadius: BorderRadius.circular(16),
                        border: Border.all(color: c.border),
                      ),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            '${item.speaker == "user" ? "Bạn" : "Đối phương"} · ${item.sourceLang.toUpperCase()} → ${item.targetLang.toUpperCase()}',
                            style: TextStyle(color: c.inkMuted, fontSize: 12, fontWeight: FontWeight.w600),
                          ),
                          const SizedBox(height: 6),
                          Text(item.originalText, style: TextStyle(color: c.inkSecondary, fontSize: 16)),
                          const SizedBox(height: 6),
                          Text(
                            item.translatedText,
                            style: TextStyle(color: c.inkPrimary, fontSize: 19, fontWeight: FontWeight.w600),
                          ),
                        ],
                      ),
                    ),
                  if (state.activePartialText.isNotEmpty)
                    Container(
                      padding: const EdgeInsets.all(14),
                      decoration: BoxDecoration(
                        color: c.surfaceRaised,
                        borderRadius: BorderRadius.circular(16),
                        border: Border.all(color: c.accent.withValues(alpha: 0.4)),
                      ),
                      child: Text(
                        '… ${state.activePartialText}',
                        style: TextStyle(color: c.inkPrimary, fontSize: 17, fontStyle: FontStyle.italic),
                      ),
                    ),
                ],
              ),
            ),
            if (state.suggestions.isNotEmpty)
              Container(
                height: 146,
                color: c.surface,
                padding: const EdgeInsets.only(top: 8, bottom: 4),
                child: ListView.separated(
                  scrollDirection: Axis.horizontal,
                  padding: const EdgeInsets.symmetric(horizontal: 16),
                  itemCount: state.suggestions.length,
                  separatorBuilder: (_, _) => const SizedBox(width: 10),
                  itemBuilder: (_, i) {
                    final s = state.suggestions[i];
                    return Container(
                      width: 300,
                      padding: const EdgeInsets.all(12),
                      decoration: BoxDecoration(
                        color: c.surfaceRaised,
                        borderRadius: BorderRadius.circular(14),
                        border: Border.all(color: c.border),
                      ),
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        mainAxisAlignment: MainAxisAlignment.center,
                        children: [
                          Text(
                            s.targetText,
                            maxLines: 2,
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(color: c.inkPrimary, fontWeight: FontWeight.w700, fontSize: 15),
                          ),
                          if (s.pronunciationVi.isNotEmpty) ...[
                            const SizedBox(height: 4),
                            Text(
                              'Đọc: ${s.pronunciationVi}',
                              maxLines: 1,
                              overflow: TextOverflow.ellipsis,
                              style: TextStyle(color: c.accent, fontWeight: FontWeight.w600, fontSize: 13),
                            ),
                          ],
                          const SizedBox(height: 4),
                          Text(
                            s.nativeText,
                            maxLines: 2,
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(color: c.inkSecondary, fontSize: 12),
                          ),
                        ],
                      ),
                    );
                  },
                ),
              ),
            Container(
              padding: const EdgeInsets.all(16),
              color: c.surface,
              child: Row(
                children: [
                  Expanded(
                    child: OutlinedButton(
                      onPressed: () => cubit.navigate(LLScreenRoute.replyEditor),
                      child: const Text('Trả lời'),
                    ),
                  ),
                  const SizedBox(width: 10),
                  Expanded(
                    child: FilledButton(
                      onPressed: cubit.togglePause,
                      child: Text(state.isPaused ? 'Tiếp tục' : 'Tạm dừng'),
                    ),
                  ),
                  const SizedBox(width: 10),
                  IconButton.outlined(
                    onPressed: () => cubit.stopSession(),
                    icon: const Icon(Icons.close),
                    tooltip: 'Kết thúc phiên',
                  ),
                ],
              ),
            ),
          ],
        );

      case LLScreenRoute.replyEditor:
        return _ReplyEditorView(state: state, cubit: cubit, colors: c);

      case LLScreenRoute.languageSelector:
        const langs = [('vi', 'Tiếng Việt'), ('en', 'English'), ('ko', '한국어'), ('ja', '日本語'), ('zh', '中文')];
        return ListView(
          children: [
            const Padding(
              padding: EdgeInsets.all(16),
              child: Text('Chọn ngôn ngữ đích (mọi ngoại ngữ đầu vào sẽ tự động dịch về ngôn ngữ này):'),
            ),
            ...langs.map((l) => ListTile(
                  title: Text(l.$2),
                  trailing: state.nativeLang == l.$1 ? Icon(Icons.check, color: c.accent) : null,
                  onTap: () => cubit.setNativeLanguage(l.$1),
                )),
          ],
        );

      case LLScreenRoute.diagnostics:
        final ramMb = ((state.deviceCaps['totalRamBytes'] ?? 0) as int) ~/ (1024 * 1024);
        final rssMb = ((state.metrics['rssBytes'] ?? 0) as int) ~/ (1024 * 1024);
        final peakMb = ((state.metrics['peakRssBytes'] ?? 0) as int) ~/ (1024 * 1024);
        return Padding(
          padding: const EdgeInsets.all(16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text('RAM thiết bị: $ramMb MB (Tier ${state.deviceCaps['ramTier'] ?? '-'} GB)'),
              Text('RSS hiện tại: $rssMb MB | Peak RSS: $peakMb MB'),
              Text('Models: VAD=${state.vadLoaded} | STT=${state.sttLoaded} | LLM=${state.llmLoaded}'),
              Text('Audio Overruns: ${state.metrics['audioOverruns'] ?? 0}'),
              const Spacer(),
              OutlinedButton(onPressed: () => cubit.navigate(LLScreenRoute.home), child: const Text('Quay lại')),
            ],
          ),
        );

      case LLScreenRoute.settings:
        return ListView(
          children: [
            ListTile(title: const Text('Cài đặt Âm thanh (AEC / Barge-in)'), onTap: () => cubit.navigate(LLScreenRoute.audioSettings)),
            ListTile(title: const Text('Hiệu năng & RAM'), onTap: () => cubit.navigate(LLScreenRoute.performanceSettings)),
            ListTile(title: const Text('Quyền riêng tư'), onTap: () => cubit.navigate(LLScreenRoute.privacySettings)),
            ListTile(title: const Text('Quản lý Model'), onTap: () => cubit.navigate(LLScreenRoute.modelManager)),
            ListTile(title: const Text('Chẩn đoán'), onTap: () => cubit.navigate(LLScreenRoute.diagnostics)),
            ListTile(title: const Text('Về LinguaLive'), onTap: () => cubit.navigate(LLScreenRoute.about)),
            ListTile(title: const Text('Quay lại trang chính'), onTap: () => cubit.navigate(LLScreenRoute.home)),
          ],
        );

      default:
        return Padding(
          padding: const EdgeInsets.all(20),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(_titleFor(state.route), style: Theme.of(context).textTheme.headlineSmall),
              const SizedBox(height: 12),
              Text(
                '100% On-device • Offline-first • Zero Backend. Sử dụng chung Shared C++20 AI Core qua Dart FFI.',
                style: TextStyle(color: c.inkSecondary),
              ),
              const Spacer(),
              OutlinedButton(
                onPressed: () => cubit.navigate(LLScreenRoute.home),
                child: const Text('Quay lại trang chính'),
              ),
            ],
          ),
        );
    }
  }

  Widget _modelPill(String label, bool ready, LLColors c) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 4),
      decoration: BoxDecoration(
        color: ready ? c.listeningSoft : c.surfaceRaised,
        borderRadius: BorderRadius.circular(999),
      ),
      child: Text(
        '$label: ${ready ? "OK" : "Chưa nạp"}',
        style: TextStyle(
          color: ready ? c.listening : c.inkMuted,
          fontSize: 11,
          fontWeight: FontWeight.w600,
        ),
      ),
    );
  }
}

class _ReplyEditorView extends StatefulWidget {
  final ConversationState state;
  final ConversationCubit cubit;
  final LLColors colors;
  const _ReplyEditorView({required this.state, required this.cubit, required this.colors});

  @override
  State<_ReplyEditorView> createState() => _ReplyEditorViewState();
}

class _ReplyEditorViewState extends State<_ReplyEditorView> {
  final _ctrl = TextEditingController();

  @override
  void dispose() {
    _ctrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final c = widget.colors;
    const labels = {'en': 'Tiếng Anh (EN)', 'ko': 'Tiếng Hàn (KO)', 'ja': 'Tiếng Nhật (JA)', 'zh': 'Tiếng Trung (ZH)'};
    return Padding(
      padding: const EdgeInsets.all(16),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Text('Nhập câu bạn cần nói (dịch sang 4 ngôn ngữ offline):',
              style: TextStyle(color: c.inkPrimary, fontWeight: FontWeight.w600)),
          const SizedBox(height: 10),
          TextField(
            controller: _ctrl,
            decoration: InputDecoration(
              hintText: 'Ví dụ: Phía trước có địch',
              border: OutlineInputBorder(borderRadius: BorderRadius.circular(12)),
            ),
          ),
          const SizedBox(height: 10),
          FilledButton.icon(
            onPressed: () => widget.cubit.translateCustomSayToFourLanguages(_ctrl.text),
            icon: const Icon(Icons.translate),
            label: const Text('Dịch sang Anh / Hàn / Nhật / Trung'),
          ),
          const SizedBox(height: 14),
          Expanded(
            child: ListView(
              children: widget.state.customSayTranslations.entries.map((e) {
                return Container(
                  margin: const EdgeInsets.only(bottom: 10),
                  padding: const EdgeInsets.all(14),
                  decoration: BoxDecoration(
                    color: c.surface,
                    borderRadius: BorderRadius.circular(14),
                    border: Border.all(color: c.border),
                  ),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(labels[e.key] ?? e.key.toUpperCase(),
                          style: TextStyle(color: c.accent, fontSize: 12, fontWeight: FontWeight.w600)),
                      const SizedBox(height: 4),
                      Text(e.value, style: TextStyle(color: c.inkPrimary, fontSize: 18, fontWeight: FontWeight.w600)),
                    ],
                  ),
                );
              }).toList(),
            ),
          ),
          OutlinedButton(
            onPressed: () => widget.cubit.navigate(LLScreenRoute.liveConversation),
            child: const Text('Quay lại Hội thoại'),
          ),
        ],
      ),
    );
  }
}
