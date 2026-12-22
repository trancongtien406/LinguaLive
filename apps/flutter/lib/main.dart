import 'package:flutter/material.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import 'bloc/conversation_bloc.dart';
import 'design_system/ll_theme.dart';
import 'screens/lingualive_shell.dart';

void main() {
  runApp(const LinguaLiveApp());
}

class LinguaLiveApp extends StatelessWidget {
  final String? nativeLibPath;
  final bool autoLoadModels;
  const LinguaLiveApp({super.key, this.nativeLibPath, this.autoLoadModels = true});

  @override
  Widget build(BuildContext context) {
    return BlocProvider(
      create: (_) => ConversationCubit(
        nativeLibPath: nativeLibPath,
        autoLoadModels: autoLoadModels,
      ),
      child: MaterialApp(
        title: 'LinguaLive',
        debugShowCheckedModeBanner: false,
        theme: buildLinguaLiveTheme(Brightness.light),
        darkTheme: buildLinguaLiveTheme(Brightness.dark),
        themeMode: ThemeMode.system,
        home: const LinguaLiveShell(),
      ),
    );
  }
}
