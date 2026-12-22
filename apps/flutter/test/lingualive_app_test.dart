import 'dart:io';
import 'package:flutter_test/flutter_test.dart';
import 'package:lingualive_flutter/bloc/conversation_bloc.dart';
import 'package:lingualive_flutter/main.dart';

void main() {
  test('All 27 required screens are registered', () {
    expect(LLScreenRoute.values.length, 27);
  });

  test('Dart FFI integrates with real liblingualive_core.dylib', () {
    final libPath = '${Directory.current.path}/../../build/core/liblingualive_core.dylib';
    final cubit = ConversationCubit(nativeLibPath: libPath, autoLoadModels: false);
    addTearDown(cubit.close);

    expect(cubit.state.nativeCoreConnected, isTrue);
    expect((cubit.state.deviceCaps['totalRamBytes'] as int) > 0, isTrue);

    cubit.startSession();
    expect(cubit.state.isListening, isTrue);
    cubit.togglePause();
    expect(cubit.state.isPaused, isTrue);
    cubit.stopSession();
    expect(cubit.state.isListening, isFalse);

    expect(
      cubit.upsertKnowledge('fl-1', 'faq', 'Privacy', 'Zero backend and 100% offline.'),
      isTrue,
    );
    final json = cubit.searchKnowledgeJson('Privacy');
    expect(json, contains('100% offline'));
  });

  testWidgets('Home and Live Conversation screens render cleanly', (tester) async {
    final libPath = '${Directory.current.path}/../../build/core/liblingualive_core.dylib';
    await tester.pumpWidget(LinguaLiveApp(nativeLibPath: libPath, autoLoadModels: false));
    await tester.pumpAndSettle();

    expect(find.text('Bắt đầu hội thoại liên tục'), findsOneWidget);
    await tester.tap(find.text('Bắt đầu hội thoại liên tục'));
    await tester.pumpAndSettle();

    expect(find.text('Đang lắng nghe'), findsOneWidget);
  });
}
