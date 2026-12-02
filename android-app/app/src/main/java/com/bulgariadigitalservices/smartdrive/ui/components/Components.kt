package com.bulgariadigitalservices.smartdrive.ui.components

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bulgariadigitalservices.smartdrive.R
import com.bulgariadigitalservices.smartdrive.ui.theme.BdsColors
import kotlin.math.abs

/**
 * Бутон "задръж за движение". Всеки екземпляр следи СОБСТВЕНИЯ си pointer, затова няколко
 * бутона работят едновременно (multi-touch). onRelease се вика при вдигане на пръста,
 * при отмяна на жеста (pointer cancellation) и при премахване на бутона от екрана.
 */
@Composable
fun HoldButton(
    label: String,
    modifier: Modifier = Modifier,
    color: Color = BdsColors.Primary,
    enabled: Boolean = true,
    onPress: () -> Unit,
    onRelease: () -> Unit,
) {
    var pressed by remember { mutableStateOf(false) }
    val press by rememberUpdatedState(onPress)
    val release by rememberUpdatedState(onRelease)
    DisposableEffect(Unit) { onDispose { if (pressed) release() } }
    Box(
        modifier = modifier
            .clip(RoundedCornerShape(18.dp))
            .background(
                if (!enabled) BdsColors.Graphite
                else if (pressed) color else color.copy(alpha = 0.22f)
            )
            .border(2.dp, if (pressed) Color.White else color.copy(alpha = if (enabled) 0.8f else 0.2f), RoundedCornerShape(18.dp))
            .semantics { role = Role.Button; contentDescription = label }
            .pointerInput(enabled) {
                if (!enabled) return@pointerInput
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = false)
                    down.consume()
                    pressed = true
                    press()
                    try {
                        while (true) {
                            val event = awaitPointerEvent()
                            val change = event.changes.firstOrNull { it.id == down.id } ?: break
                            change.consume()
                            if (!change.pressed) break
                        }
                    } finally {
                        // Достига се и при CancellationException (отменен жест / премахнат бутон).
                        pressed = false
                        release()
                    }
                }
            },
        contentAlignment = Alignment.Center,
    ) {
        Text(label, color = if (enabled) Color.White else BdsColors.Muted, style = MaterialTheme.typography.labelLarge, textAlign = TextAlign.Center)
    }
}

@Composable
fun EmergencyStopButton(modifier: Modifier = Modifier, size: Dp = 120.dp, onClick: () -> Unit) {
    val desc = stringResource(R.string.estop)
    Box(
        modifier = modifier
            .size(size)
            .clip(CircleShape)
            .background(Brush.radialGradient(listOf(Color(0xFFF87171), Color(0xFFB91C1C))))
            .border(4.dp, Color(0xFFFECACA), CircleShape)
            .semantics { role = Role.Button; contentDescription = desc }
            // Реагира на ДОКОСВАНЕ (down), не на вдигане — по-бързо при паника.
            .pointerInput(Unit) {
                awaitEachGesture {
                    awaitFirstDown(requireUnconsumed = false).consume()
                    onClick()
                }
            },
        contentAlignment = Alignment.Center,
    ) {
        Text(stringResource(R.string.estop_short), color = Color.White, fontWeight = FontWeight.Black,
            fontSize = (size.value / 7).sp, textAlign = TextAlign.Center, lineHeight = (size.value / 6).sp)
    }
}

@Composable
fun SectionCard(title: String, modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    Card(
        modifier = modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = BdsColors.Surface),
        border = BorderStroke(1.dp, BdsColors.Line),
        shape = RoundedCornerShape(16.dp),
    ) {
        Column(Modifier.padding(16.dp)) {
            Text(title.uppercase(), color = BdsColors.Accent, style = MaterialTheme.typography.labelMedium, letterSpacing = 1.2.sp)
            Spacer(Modifier.height(10.dp))
            content()
        }
    }
}

@Composable
fun InfoRow(label: String, value: String, valueColor: Color = BdsColors.Text, badge: String? = null) {
    Row(Modifier.fillMaxWidth().padding(vertical = 3.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(label, color = BdsColors.Muted, modifier = Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
        Text(value, color = valueColor, fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.End)
        if (badge != null) {
            Spacer(Modifier.width(6.dp))
            Badge(badge, BdsColors.Warning)
        }
    }
}

@Composable
fun Badge(text: String, color: Color) {
    Surface(color = color.copy(alpha = 0.18f), shape = RoundedCornerShape(50), border = BorderStroke(1.dp, color)) {
        Text(text, color = color, fontSize = 11.sp, fontWeight = FontWeight.Bold, modifier = Modifier.padding(horizontal = 8.dp, vertical = 2.dp))
    }
}

/** Постоянен индикатор, че данните са симулирани. */
@Composable
fun DemoBanner(modifier: Modifier = Modifier) {
    Box(
        modifier
            .fillMaxWidth()
            .background(Brush.horizontalGradient(listOf(Color(0xFFD97706), BdsColors.Warning, Color(0xFFD97706))))
            .padding(vertical = 3.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(stringResource(R.string.demo_banner), color = Color(0xFF111111), fontWeight = FontWeight.Black, fontSize = 12.sp, letterSpacing = 1.sp)
    }
}

/** Логическа визуализация на 4WD шасито отгоре: колела по страни, стрелки за командата/изхода. */
@Composable
fun ChassisView(leftCmd: Int, rightCmd: Int, leftOut: Int?, rightOut: Int?, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val bodyW = w * 0.42f
        val bodyH = h * 0.78f
        val left = (w - bodyW) / 2
        val top = (h - bodyH) / 2
        drawRoundRect(BdsColors.Primary.copy(alpha = 0.25f), Offset(left, top), Size(bodyW, bodyH), CornerRadius(26f))
        drawRoundRect(BdsColors.Accent, Offset(left, top), Size(bodyW, bodyH), CornerRadius(26f), style = Stroke(4f))
        // стрелка "напред"
        val p = Path().apply {
            moveTo(w / 2, top + 14f); lineTo(w / 2 - 18f, top + 42f); lineTo(w / 2 + 18f, top + 42f); close()
        }
        drawPath(p, Color.White)
        val wheelW = w * 0.11f
        val wheelH = bodyH * 0.3f
        fun wheel(x: Float, y: Float, out: Int?) {
            val c = when {
                out == null -> BdsColors.Graphite
                out > 0 -> BdsColors.Success
                out < 0 -> BdsColors.Warning
                else -> BdsColors.Metal
            }
            drawRoundRect(c, Offset(x, y), Size(wheelW, wheelH), CornerRadius(10f))
        }
        val lx = left - wheelW - 6f
        val rx = left + bodyW + 6f
        wheel(lx, top + 8f, leftOut); wheel(lx, top + bodyH - wheelH - 8f, leftOut)
        wheel(rx, top + 8f, rightOut); wheel(rx, top + bodyH - wheelH - 8f, rightOut)
        drawSideArrow(lx - 22f, h / 2, leftCmd, h * 0.32f)
        drawSideArrow(rx + wheelW + 22f, h / 2, rightCmd, h * 0.32f)
    }
}

private fun DrawScope.drawSideArrow(x: Float, cy: Float, cmd: Int, maxLen: Float) {
    if (cmd == 0) {
        drawCircle(BdsColors.Metal, 7f, Offset(x, cy))
        return
    }
    val len = maxLen * abs(cmd) / 100f
    val dir = if (cmd > 0) -1f else 1f
    val color = if (cmd > 0) BdsColors.Success else BdsColors.Warning
    val end = cy + dir * len
    drawLine(color, Offset(x, cy), Offset(x, end), strokeWidth = 8f)
    val head = Path().apply {
        moveTo(x, end + dir * 14f); lineTo(x - 13f, end); lineTo(x + 13f, end); close()
    }
    drawPath(head, color)
}

@Composable
fun SideBar(value: Int?, modifier: Modifier = Modifier) {
    Canvas(modifier.height(10.dp)) {
        drawRoundRect(BdsColors.Graphite, cornerRadius = CornerRadius(8f))
        val v = (value ?: 0).coerceIn(-100, 100)
        if (v == 0) return@Canvas
        val half = size.width / 2
        val len = half * abs(v) / 100f
        val x = if (v > 0) half else half - len
        drawRoundRect(if (v > 0) BdsColors.Success else BdsColors.Warning, Offset(x, 0f), Size(len, size.height), CornerRadius(8f))
    }
}

@Composable
fun StatusDot(color: Color, modifier: Modifier = Modifier) {
    Box(modifier.size(10.dp).clip(CircleShape).background(color))
}

@Composable
fun BrandMark(modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val s = size.minDimension
        drawRoundRect(Brush.linearGradient(listOf(BdsColors.Primary, Color(0xFF1E3A8A))), cornerRadius = CornerRadius(s * 0.22f))
        val bw = s * 0.34f
        val bh = s * 0.56f
        val bx = (size.width - bw) / 2
        val by = (size.height - bh) / 2
        drawRoundRect(Color(0xFFDBEAFE), Offset(bx, by), Size(bw, bh), CornerRadius(s * 0.06f))
        val ww = s * 0.09f
        val wh = s * 0.17f
        listOf(by + s * 0.03f, by + bh - wh - s * 0.03f).forEach { y ->
            drawRoundRect(Color(0xFF0F172A), Offset(bx - ww - s * 0.03f, y), Size(ww, wh), CornerRadius(s * 0.02f))
            drawRoundRect(Color(0xFF0F172A), Offset(bx + bw + s * 0.03f, y), Size(ww, wh), CornerRadius(s * 0.02f))
        }
        val a = Path().apply {
            moveTo(size.width / 2, by + s * 0.07f); lineTo(size.width / 2 - s * 0.08f, by + s * 0.2f); lineTo(size.width / 2 + s * 0.08f, by + s * 0.2f); close()
        }
        drawPath(a, BdsColors.Primary)
    }
}

@Composable
fun Labeled(text: String, content: @Composable () -> Unit) {
    Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(4.dp)) {
        content()
        Text(text, color = BdsColors.Muted, fontSize = 11.sp)
    }
}

/** Значка за произхода на стойността: ИЗМЕРЕНО / SIM / N/A / НЕКАЛИБРИРАН. */
@Composable
fun QualityBadge(q: com.bulgariadigitalservices.smartdrive.domain.DataQuality) {
    val (text, color) = when (q) {
        com.bulgariadigitalservices.smartdrive.domain.DataQuality.MEASURED -> stringResource(R.string.q_measured) to BdsColors.Success
        com.bulgariadigitalservices.smartdrive.domain.DataQuality.SIMULATED -> stringResource(R.string.q_simulated) to BdsColors.Warning
        com.bulgariadigitalservices.smartdrive.domain.DataQuality.UNAVAILABLE -> stringResource(R.string.q_unavailable) to BdsColors.Muted
        com.bulgariadigitalservices.smartdrive.domain.DataQuality.NOT_CALIBRATED -> stringResource(R.string.q_not_calibrated) to Color(0xFFFB923C)
    }
    Badge(text, color)
}

@Composable
fun QInfoRow(label: String, value: String, q: com.bulgariadigitalservices.smartdrive.domain.DataQuality, valueColor: Color = BdsColors.Text) {
    Row(Modifier.fillMaxWidth().padding(vertical = 3.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(label, color = BdsColors.Muted, modifier = Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
        Text(value, color = valueColor, fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.End)
        Spacer(Modifier.width(6.dp))
        QualityBadge(q)
    }
}

/** Изкуствен хоризонт: наклон на количката (roll/pitch). null = няма данни. */
@Composable
fun AttitudeIndicator(rollDeg: Double?, pitchDeg: Double?, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        drawRoundRect(BdsColors.Graphite, cornerRadius = CornerRadius(24f))
        if (rollDeg == null || pitchDeg == null) {
            drawLine(BdsColors.Metal, Offset(w * 0.2f, h / 2), Offset(w * 0.8f, h / 2), strokeWidth = 4f)
            return@Canvas
        }
        val horizon = h / 2 + (pitchDeg.toFloat().coerceIn(-45f, 45f)) * h / 90f
        rotate(-rollDeg.toFloat(), Offset(w / 2, h / 2)) {
            drawRect(Color(0xFF1E3A8A), Offset(-w, -h), Size(3 * w, horizon + h))
            drawRect(Color(0xFF5B3A1E), Offset(-w, horizon), Size(3 * w, 2 * h))
            drawLine(Color.White, Offset(-w, horizon), Offset(2 * w, horizon), strokeWidth = 3f)
        }
        drawLine(BdsColors.Warning, Offset(w / 2 - 70f, h / 2), Offset(w / 2 - 20f, h / 2), strokeWidth = 6f)
        drawLine(BdsColors.Warning, Offset(w / 2 + 20f, h / 2), Offset(w / 2 + 70f, h / 2), strokeWidth = 6f)
        drawCircle(BdsColors.Warning, 6f, Offset(w / 2, h / 2))
    }
}
