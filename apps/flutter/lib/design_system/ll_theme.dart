import 'package:flutter/material.dart';

/// Synchronized with design/tokens/design_tokens.json.
class LLColors {
  final Color canvas;
  final Color surface;
  final Color surfaceRaised;
  final Color border;
  final Color inkPrimary;
  final Color inkSecondary;
  final Color inkMuted;
  final Color accent;
  final Color accentSoft;
  final Color accentOn;
  final Color listening;
  final Color listeningSoft;
  final Color warning;
  final Color danger;
  final Color aiVoiceBadge;
  final Color aiVoiceBadgeSoft;

  const LLColors({
    required this.canvas,
    required this.surface,
    required this.surfaceRaised,
    required this.border,
    required this.inkPrimary,
    required this.inkSecondary,
    required this.inkMuted,
    required this.accent,
    required this.accentSoft,
    required this.accentOn,
    required this.listening,
    required this.listeningSoft,
    required this.warning,
    required this.danger,
    required this.aiVoiceBadge,
    required this.aiVoiceBadgeSoft,
  });

  static const light = LLColors(
    canvas: Color(0xFFF4F6F7),
    surface: Color(0xFFFFFFFF),
    surfaceRaised: Color(0xFFEDF1F3),
    border: Color(0xFFD7DFE4),
    inkPrimary: Color(0xFF0F172A),
    inkSecondary: Color(0xFF475569),
    inkMuted: Color(0xFF64748B),
    accent: Color(0xFF0F766E),
    accentSoft: Color(0xFFCCFBF1),
    accentOn: Color(0xFFFFFFFF),
    listening: Color(0xFF059669),
    listeningSoft: Color(0xFFD1FAE5),
    warning: Color(0xFFB45309),
    danger: Color(0xFFB91C1C),
    aiVoiceBadge: Color(0xFF0369A1),
    aiVoiceBadgeSoft: Color(0xFFE0F2FE),
  );

  static const dark = LLColors(
    canvas: Color(0xFF0B0F12),
    surface: Color(0xFF13191E),
    surfaceRaised: Color(0xFF1B242B),
    border: Color(0xFF2A3640),
    inkPrimary: Color(0xFFF1F5F9),
    inkSecondary: Color(0xFFCBD5E1),
    inkMuted: Color(0xFF94A3B8),
    accent: Color(0xFF14B8A6),
    accentSoft: Color(0xFF134E4A),
    accentOn: Color(0xFF042F2E),
    listening: Color(0xFF10B981),
    listeningSoft: Color(0xFF064E3B),
    warning: Color(0xFFF59E0B),
    danger: Color(0xFFF87171),
    aiVoiceBadge: Color(0xFF38BDF8),
    aiVoiceBadgeSoft: Color(0xFF0C4A6E),
  );

  static LLColors of(BuildContext context) =>
      Theme.of(context).brightness == Brightness.dark ? dark : light;
}

ThemeData buildLinguaLiveTheme(Brightness brightness) {
  final c = brightness == Brightness.dark ? LLColors.dark : LLColors.light;
  return ThemeData(
    useMaterial3: true,
    brightness: brightness,
    scaffoldBackgroundColor: c.canvas,
    colorScheme: ColorScheme(
      brightness: brightness,
      primary: c.accent,
      onPrimary: c.accentOn,
      secondary: c.listening,
      onSecondary: Colors.white,
      error: c.danger,
      onError: Colors.white,
      surface: c.surface,
      onSurface: c.inkPrimary,
    ),
    appBarTheme: AppBarTheme(
      backgroundColor: c.surface,
      foregroundColor: c.inkPrimary,
      elevation: 0,
      scrolledUnderElevation: 0,
    ),
  );
}
