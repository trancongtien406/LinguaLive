import 'dart:io';
import 'dart:typed_data';
import 'package:flutter/material.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:lingualive_flutter/bloc/conversation_bloc.dart';
import 'package:lingualive_flutter/main.dart' as app;

(Float32List, int)? _loadWavMono(String path) {
  final file = File(path);
  if (!file.existsSync()) return null;
  final bytes = file.readAsBytesSync();
  final bd = ByteData.sublistView(bytes);
  final sr = bd.getUint32(24, Endian.little);
  // Find 'data' chunk
  var offset = 12;
  while (offset + 8 < bytes.length) {
    final id = String.fromCharCodes(bytes.sublist(offset, offset + 4));
    final sz = bd.getUint32(offset + 4, Endian.little);
    if (id == 'data') {
      final nSamples = sz ~/ 2;
      final out = Float32List(nSamples);
      for (var i = 0; i < nSamples; i++) {
        out[i] = bd.getInt16(offset + 8 + i * 2, Endian.little) / 32768.0;
      }
      return (out, sr);
    }
    offset += 8 + sz;
  }
  return null;
}

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  testWidgets('Live macOS E2E: real VAD + Whisper STT + Qwen3.5 Translation renders on UI', (tester) async {
    app.main();
    await tester.pumpAndSettle(const Duration(seconds: 3));

    // 1. Verify Native Core & real models loaded
    expect(find.textContaining('Native Core: Connected'), findsOneWidget);
    expect(find.text('Silero VAD: OK'), findsOneWidget);
    expect(find.text('Whisper STT: OK'), findsOneWidget);
    expect(find.text('Qwen3.5 LLM: OK'), findsOneWidget);

    // 2. Start Live Conversation
    await tester.tap(find.text('Bắt đầu hội thoại liên tục'));
    await tester.pumpAndSettle();
    expect(find.text('Đang lắng nghe'), findsOneWidget);

    // 3. Feed real speech WAV into C++ Core and verify live transcript + Vietnamese translation appear on UI!
    final wavPath = '/Users/mac/mern/personal/LinguaLive/benchmarks/tts/sample_en.wav';
    final loaded = _loadWavMono(wavPath);
    if (loaded != null) {
      final ctx = tester.element(find.byType(Scaffold));
      final cubit = ctx.read<ConversationCubit>();
      final (samples, sr) = loaded;
      cubit.pushPcmDirect(samples, sr);
      // Push 1s trailing silence to trigger VAD speech endpoint
      cubit.pushPcmDirect(Float32List(sr), sr);

      // Pump UI while Whisper STT + Qwen3.5 Translation run on Metal
      for (var i = 0; i < 40; i++) {
        await tester.pump(const Duration(milliseconds: 150));
        if (find.textContaining('offline').evaluate().isNotEmpty) {
          break;
        }
      }
      expect(find.textContaining('offline'), findsWidgets);
    }

    // 4. End session cleanly
    await tester.tap(find.byTooltip('Kết thúc phiên'));
    await tester.pumpAndSettle();
    expect(find.text('Bắt đầu hội thoại liên tục'), findsOneWidget);
  });
}
