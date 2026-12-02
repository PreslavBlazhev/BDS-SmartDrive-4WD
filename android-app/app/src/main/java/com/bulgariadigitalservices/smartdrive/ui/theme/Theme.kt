package com.bulgariadigitalservices.smartdrive.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp

object BdsColors {
    val Background = Color(0xFF080E1B)   // midnight blue
    val Surface = Color(0xFF111D30)
    val SurfaceHigh = Color(0xFF18263D)
    val Graphite = Color(0xFF1F2937)
    val Metal = Color(0xFF475569)
    val Line = Color(0xFF24344F)
    val Primary = Color(0xFF2563EB)      // electric blue
    val Accent = Color(0xFF60A5FA)
    val Success = Color(0xFF22C55E)
    val Warning = Color(0xFFF59E0B)
    val Danger = Color(0xFFEF4444)
    val Text = Color(0xFFF8FAFC)
    val Muted = Color(0xFF94A3B8)
}

private val scheme = darkColorScheme(
    primary = BdsColors.Primary,
    onPrimary = Color.White,
    secondary = BdsColors.Accent,
    onSecondary = BdsColors.Background,
    tertiary = BdsColors.Success,
    background = BdsColors.Background,
    onBackground = BdsColors.Text,
    surface = BdsColors.Surface,
    onSurface = BdsColors.Text,
    surfaceVariant = BdsColors.SurfaceHigh,
    onSurfaceVariant = BdsColors.Muted,
    surfaceContainer = BdsColors.Surface,
    surfaceContainerHigh = BdsColors.SurfaceHigh,
    outline = BdsColors.Line,
    error = BdsColors.Danger,
    onError = Color.White,
)

private val base = Typography()
private val typography = base.copy(
    headlineMedium = base.headlineMedium.copy(fontWeight = FontWeight.Bold, letterSpacing = 0.5.sp),
    titleLarge = base.titleLarge.copy(fontWeight = FontWeight.SemiBold),
    titleMedium = base.titleMedium.copy(fontWeight = FontWeight.SemiBold),
    labelLarge = TextStyle(fontWeight = FontWeight.Bold, fontSize = 15.sp, letterSpacing = 0.8.sp),
)

@Composable
fun SmartDriveTheme(content: @Composable () -> Unit) {
    MaterialTheme(colorScheme = scheme, typography = typography, content = content)
}
