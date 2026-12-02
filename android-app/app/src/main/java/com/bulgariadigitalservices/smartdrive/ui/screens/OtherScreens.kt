package com.bulgariadigitalservices.smartdrive.ui.screens

import androidx.appcompat.app.AppCompatDelegate
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.FilterChip
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.os.LocaleListCompat
import com.bulgariadigitalservices.smartdrive.BuildConfig
import com.bulgariadigitalservices.smartdrive.R
import com.bulgariadigitalservices.smartdrive.domain.LogEntry
import com.bulgariadigitalservices.smartdrive.domain.VehicleUiState
import com.bulgariadigitalservices.smartdrive.protocol.CapBit
import com.bulgariadigitalservices.smartdrive.protocol.ConfigParams
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import com.bulgariadigitalservices.smartdrive.protocol.ScanAction
import com.bulgariadigitalservices.smartdrive.protocol.StateFlagBit
import com.bulgariadigitalservices.smartdrive.transport.TransportKind
import com.bulgariadigitalservices.smartdrive.ui.AppPrefs
import com.bulgariadigitalservices.smartdrive.ui.AppViewModel
import com.bulgariadigitalservices.smartdrive.ui.components.BrandMark
import com.bulgariadigitalservices.smartdrive.ui.components.InfoRow
import com.bulgariadigitalservices.smartdrive.ui.components.SectionCard
import com.bulgariadigitalservices.smartdrive.ui.errorName
import com.bulgariadigitalservices.smartdrive.ui.faultLabel
import com.bulgariadigitalservices.smartdrive.ui.linkLabel
import com.bulgariadigitalservices.smartdrive.ui.profileName
import com.bulgariadigitalservices.smartdrive.ui.sensorLabel
import com.bulgariadigitalservices.smartdrive.ui.stateLabel
import com.bulgariadigitalservices.smartdrive.ui.theme.BdsColors
import kotlin.math.cos
import kotlin.math.sin

// =================================================================== RADAR
@Composable
fun RadarScreen(s: VehicleUiState, vm: AppViewModel) {
    val c = vm.controller
    val center = s.config[ConfigParams.SERVO_CENTER] ?: 90
    val minA = s.config[ConfigParams.SERVO_MIN_ANGLE] ?: 30
    val maxA = s.config[ConfigParams.SERVO_MAX_ANGLE] ?: 150
    var manual by remember { mutableFloatStateOf(center.toFloat()) }
    val available = s.cap(CapBit.ULTRASONIC) && s.cap(CapBit.SERVO)
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
        SectionCard(stringResource(R.string.radar_title)) {
            InfoRow(stringResource(R.string.radar_sensor), if (available) sensorLabel(s.sensors?.distanceStatus) else stringResource(R.string.sensor_not_installed),
                if (available) BdsColors.Text else BdsColors.Warning)
            InfoRow(stringResource(R.string.dash_servo), s.servoAngle?.let { "$it°" } ?: stringResource(R.string.value_na))
            InfoRow(stringResource(R.string.dash_distance), s.distanceCm?.let { "%.1f cm".format(it) } ?: stringResource(R.string.value_na),
                badge = if (s.simulatedData) "SIM" else null)
            Spacer(Modifier.height(8.dp))
            Canvas(Modifier.fillMaxWidth().height(220.dp)) {
                val cx = size.width / 2
                val cy = size.height - 8f
                val r = minOf(size.width / 2, size.height) - 12f
                val maxCm = 200.0
                listOf(0.25f, 0.5f, 0.75f, 1f).forEach { f ->
                    drawArc(BdsColors.Line, 180f, 180f, false, Offset(cx - r * f, cy - r * f), androidx.compose.ui.geometry.Size(2 * r * f, 2 * r * f), style = Stroke(2f))
                }
                s.radar.values.forEach { p ->
                    val d = p.distanceCm ?: return@forEach
                    val th = Math.toRadians((p.angle - center).toDouble())
                    val rr = r * (minOf(d, maxCm) / maxCm).toFloat()
                    drawCircle(BdsColors.Accent, 7f, Offset(cx - (sin(th) * rr).toFloat(), cy - (cos(th) * rr).toFloat()))
                }
                s.servoAngle?.let { a ->
                    val th = Math.toRadians((a - center).toDouble())
                    drawLine(BdsColors.Primary, Offset(cx, cy), Offset(cx - (sin(th) * r).toFloat(), cy - (cos(th) * r).toFloat()), 4f)
                }
            }
            Text(stringResource(R.string.radar_disclaimer), color = BdsColors.Muted, fontSize = 12.sp)
        }
        SectionCard(stringResource(R.string.radar_controls)) {
            Text(stringResource(R.string.radar_manual, manual.toInt()))
            Slider(value = manual, onValueChange = { manual = it }, onValueChangeFinished = { c.setServoAngle(manual.toInt()) },
                valueRange = minA.toFloat()..maxA.toFloat(), enabled = available && s.deviceState?.name != "DRIVING")
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(onClick = { c.startScan(ScanAction.START) }, enabled = available) { Text(stringResource(R.string.radar_start)) }
                OutlinedButton(onClick = { c.startScan(ScanAction.STOP) }, enabled = available) { Text(stringResource(R.string.radar_stop)) }
                OutlinedButton(onClick = { manual = center.toFloat(); c.startScan(ScanAction.CENTER) }, enabled = available) { Text(stringResource(R.string.radar_center)) }
            }
            if (s.flag(StateFlagBit.SCAN_ACTIVE)) Text(stringResource(R.string.radar_scanning), color = BdsColors.Accent)
            Text(stringResource(R.string.radar_only_stopped), color = BdsColors.Muted, fontSize = 12.sp)
        }
    }
}

// =================================================================== DIAGNOSTICS
@Composable
fun DiagnosticsGeneral(s: VehicleUiState, vm: AppViewModel) {
    val d = s.diagnostics
    val info = s.deviceInfo
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
        SectionCard(stringResource(R.string.diag_device)) {
            InfoRow(stringResource(R.string.diag_fw), info?.let { "${it.fwMajor}.${it.fwMinor}.${it.fwPatch}" } ?: "—")
            InfoRow(stringResource(R.string.diag_protocol), info?.let { "v${it.protocolVersion} (app v${ProtocolDefs.PROTOCOL_VERSION})" } ?: "—")
            InfoRow(stringResource(R.string.diag_device_id), info?.let { "%08X".format(it.deviceId) } ?: "—")
            InfoRow(stringResource(R.string.diag_profile), profileName(info?.hwProfile))
            InfoRow(stringResource(R.string.diag_driver), when {
                info == null -> "—"
                info.capabilities and CapBit.PHYSICAL_MOTORS != 0 -> stringResource(R.string.diag_driver_physical)
                else -> stringResource(R.string.diag_driver_virtual)
            })
            InfoRow(stringResource(R.string.diag_transport), if (s.transport == TransportKind.DEMO) "DEMO" else "BLE")
            InfoRow(stringResource(R.string.conn_status), linkLabel(s.link))
            InfoRow(stringResource(R.string.dash_state), stateLabel(s.deviceState))
            InfoRow(stringResource(R.string.diag_uptime), s.telemetry?.let { "${it.uptimeS} s" } ?: "—")
        }
        SectionCard(stringResource(R.string.diag_counters)) {
            InfoRow(stringResource(R.string.diag_tx_drive), s.counters.txDrive.toString())
            InfoRow(stringResource(R.string.diag_tx_other), s.counters.txOther.toString())
            InfoRow(stringResource(R.string.diag_rx), s.counters.rxFrames.toString())
            InfoRow(stringResource(R.string.diag_rx_invalid), s.counters.rxInvalid.toString())
            InfoRow(stringResource(R.string.diag_dev_rx_ok), d?.rxOk?.toString() ?: "—")
            InfoRow(stringResource(R.string.diag_dev_rejected), d?.rxRejected?.toString() ?: "—")
            InfoRow(stringResource(R.string.diag_watchdog), d?.watchdogTrips?.toString() ?: "—")
            InfoRow(stringResource(R.string.diag_estops), d?.estopCount?.toString() ?: "—")
            InfoRow(stringResource(R.string.diag_link_timeouts), d?.linkTimeouts?.toString() ?: "—")
            InfoRow(stringResource(R.string.diag_last_error), errorName(d?.lastError))
            InfoRow(stringResource(R.string.dash_fault), faultLabel(d?.lastFault))
        }
        SectionCard(stringResource(R.string.diag_sensors)) {
            InfoRow("HC-SR04", sensorLabel(s.sensors?.distanceStatus))
            InfoRow("ACS712", sensorLabel(s.sensors?.currentStatus))
            InfoRow("SG90", if (s.cap(CapBit.SERVO)) "${s.servoAngle ?: "—"}°" else stringResource(R.string.sensor_not_installed))
            InfoRow(stringResource(R.string.dash_voltage), if (s.cap(CapBit.VOLTAGE_SENSOR)) stringResource(R.string.sensor_ok) else stringResource(R.string.value_na))
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(onClick = { vm.controller.requestStatus() }, enabled = s.connected) { Text(stringResource(R.string.diag_refresh)) }
            if (s.transport == TransportKind.DEMO) OutlinedButton(onClick = { vm.simulateLinkLoss() }, enabled = s.connected) {
                Text(stringResource(R.string.diag_sim_link_loss))
            }
        }
        SectionCard(stringResource(R.string.diag_logs)) {
            s.logs.takeLast(80).reversed().forEach { e ->
                Text(
                    "%7.1f  %s".format(e.atMs / 1000.0, e.text),
                    fontFamily = FontFamily.Monospace, fontSize = 11.sp,
                    color = when (e.level) {
                        LogEntry.Level.ERROR -> BdsColors.Danger
                        LogEntry.Level.WARN -> BdsColors.Warning
                        LogEntry.Level.TX -> BdsColors.Accent
                        LogEntry.Level.RX -> BdsColors.Success
                        LogEntry.Level.INFO -> BdsColors.Muted
                    },
                )
            }
        }
    }
}

// =================================================================== SETTINGS
@Composable
fun SettingsScreen(s: VehicleUiState, prefs: AppPrefs, vm: AppViewModel) {
    val c = vm.controller
    val editable = s.connected && !s.isArmed
    var confirmReset by remember { mutableStateOf(false) }
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
        SectionCard(stringResource(R.string.set_app)) {
            Text(stringResource(R.string.set_language))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                val current = AppCompatDelegate.getApplicationLocales().toLanguageTags()
                FilterChip(selected = !current.startsWith("en"), onClick = { AppCompatDelegate.setApplicationLocales(LocaleListCompat.forLanguageTags("bg")) }, label = { Text("Български") })
                FilterChip(selected = current.startsWith("en"), onClick = { AppCompatDelegate.setApplicationLocales(LocaleListCompat.forLanguageTags("en")) }, label = { Text("English") })
            }
            SwitchRow(stringResource(R.string.demo_title), prefs.demoMode) { vm.setDemoMode(it) }
            SwitchRow(stringResource(R.string.set_dpad_default), prefs.dpadMode) { vm.setDpadMode(it) }
        }
        SectionCard(stringResource(R.string.set_vehicle)) {
            Text(
                stringResource(if (!s.connected) R.string.set_need_connection else if (s.isArmed) R.string.set_locked_armed else R.string.set_editable),
                color = if (editable) BdsColors.Success else BdsColors.Warning, fontSize = 13.sp,
            )
            ParamSlider(R.string.p_max_speed, ConfigParams.MAX_SPEED, s, editable, c::setConfig, "%")
            ParamSlider(R.string.p_accel, ConfigParams.ACCEL_RATE, s, editable, c::setConfig, "%/s")
            ParamSlider(R.string.p_decel, ConfigParams.DECEL_RATE, s, editable, c::setConfig, "%/s")
            ParamSlider(R.string.p_trim, ConfigParams.TRIM, s, editable, c::setConfig, "%")
            ParamSlider(R.string.p_min_eff, ConfigParams.MIN_EFFECTIVE, s, editable, c::setConfig, "%")
            ParamSwitch(R.string.p_invert_left, ConfigParams.INVERT_LEFT, s, editable, c::setConfig)
            ParamSwitch(R.string.p_invert_right, ConfigParams.INVERT_RIGHT, s, editable, c::setConfig)
            ParamSlider(R.string.p_dir_delay, ConfigParams.DIRECTION_DELAY_MS, s, editable, c::setConfig, "ms")
            ParamSlider(R.string.p_watchdog, ConfigParams.WATCHDOG_MS, s, editable, c::setConfig, "ms")
        }
        SectionCard(stringResource(R.string.set_imu)) {
            ParamSwitch(R.string.p_imu_prot, ConfigParams.IMU_PROTECTION, s, editable, c::setConfig)
            ParamSlider(R.string.p_tilt_warn, ConfigParams.IMU_TILT_WARN_DEG, s, editable, c::setConfig, "°")
            ParamSlider(R.string.p_tilt_stop, ConfigParams.IMU_TILT_STOP_DEG, s, editable, c::setConfig, "°")
            ParamSlider(R.string.p_rollover, ConfigParams.IMU_ROLLOVER_DEG, s, editable, c::setConfig, "°")
            ParamSlider(R.string.p_impact, ConfigParams.IMU_IMPACT_MG, s, editable, c::setConfig, "mg")
            ParamSlider(R.string.p_harsh, ConfigParams.IMU_HARSH_MG, s, editable, c::setConfig, "mg")
            if (!s.cap(CapBit.IMU)) Text(stringResource(R.string.set_no_imu), color = BdsColors.Muted, fontSize = 12.sp)
        }
        SectionCard(stringResource(R.string.set_obstacle)) {
            ParamSwitch(R.string.p_obstacle, ConfigParams.OBSTACLE_PROTECTION, s, editable && s.cap(CapBit.ULTRASONIC), c::setConfig)
            ParamSlider(R.string.p_obstacle_stop, ConfigParams.OBSTACLE_STOP_CM, s, editable, c::setConfig, "cm")
            ParamSlider(R.string.p_obstacle_warn, ConfigParams.OBSTACLE_WARN_CM, s, editable, c::setConfig, "cm")
            ParamSlider(R.string.p_obstacle_speed, ConfigParams.OBSTACLE_WARN_SPEED, s, editable, c::setConfig, "%")
            if (!s.cap(CapBit.ULTRASONIC)) Text(stringResource(R.string.set_no_ultrasonic), color = BdsColors.Muted, fontSize = 12.sp)
        }
        SectionCard(stringResource(R.string.set_servo)) {
            ParamSlider(R.string.p_servo_min, ConfigParams.SERVO_MIN_ANGLE, s, editable, c::setConfig, "°")
            ParamSlider(R.string.p_servo_center, ConfigParams.SERVO_CENTER, s, editable, c::setConfig, "°")
            ParamSlider(R.string.p_servo_max, ConfigParams.SERVO_MAX_ANGLE, s, editable, c::setConfig, "°")
            ParamSlider(R.string.p_pulse_min, ConfigParams.SERVO_PULSE_MIN_US, s, editable, c::setConfig, "µs")
            ParamSlider(R.string.p_pulse_max, ConfigParams.SERVO_PULSE_MAX_US, s, editable, c::setConfig, "µs")
        }
        SectionCard(stringResource(R.string.set_current)) {
            Text(stringResource(R.string.p_current_variant))
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                listOf(0 to "?", 1 to "5A", 2 to "20A", 3 to "30A").forEach { (v, l) ->
                    FilterChip(selected = s.config[ConfigParams.CURRENT_VARIANT] == v, enabled = editable,
                        onClick = { c.setConfig(ConfigParams.CURRENT_VARIANT, v) }, label = { Text(l) })
                }
            }
            ParamSlider(R.string.p_divider, ConfigParams.CURRENT_DIVIDER_X1000, s, editable, c::setConfig, "/1000")
            InfoRow(stringResource(R.string.p_zero), s.config[ConfigParams.CURRENT_ZERO_MV]?.let { if (it == 0) stringResource(R.string.sensor_not_calibrated) else "$it mV" } ?: "—")
            Button(onClick = { c.calibrateCurrentZero() }, enabled = editable && s.cap(CapBit.CURRENT_SENSOR)) { Text(stringResource(R.string.set_calibrate_zero)) }
            ParamSwitch(R.string.p_current_prot, ConfigParams.CURRENT_PROTECTION, s, editable && s.cap(CapBit.CURRENT_SENSOR), c::setConfig)
            ParamSlider(R.string.p_current_warn, ConfigParams.CURRENT_WARN_MA, s, editable, c::setConfig, "mA")
            ParamSlider(R.string.p_current_limit, ConfigParams.CURRENT_LIMIT_MA, s, editable, c::setConfig, "mA")
            Text(stringResource(R.string.set_current_note), color = BdsColors.Muted, fontSize = 12.sp)
        }
        SectionCard(stringResource(R.string.set_reset)) {
            if (!confirmReset) OutlinedButton(onClick = { confirmReset = true }, enabled = editable) { Text(stringResource(R.string.set_factory_reset)) }
            else Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(onClick = { c.factoryReset(); confirmReset = false }, colors = ButtonDefaults.buttonColors(containerColor = BdsColors.Danger)) {
                    Text(stringResource(R.string.set_confirm))
                }
                OutlinedButton(onClick = { confirmReset = false }) { Text(stringResource(R.string.set_cancel)) }
            }
            OutlinedButton(onClick = { c.refreshConfig() }, enabled = s.connected) { Text(stringResource(R.string.set_reload)) }
        }
    }
}

@Composable
private fun SwitchRow(label: String, checked: Boolean, enabled: Boolean = true, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(label, Modifier.weight(1f))
        Switch(checked = checked, onCheckedChange = onChange, enabled = enabled)
    }
}

@Composable
private fun ParamSwitch(label: Int, id: Int, s: VehicleUiState, enabled: Boolean, set: (Int, Int) -> Boolean) {
    val v = s.config[id]
    SwitchRow(stringResource(label), v == 1, enabled && v != null) { set(id, if (it) 1 else 0) }
}

@Composable
private fun ParamSlider(label: Int, id: Int, s: VehicleUiState, enabled: Boolean, set: (Int, Int) -> Boolean, unit: String) {
    val spec = ConfigParams.byId(id) ?: return
    val current = s.config[id]
    var local by remember(current) { mutableFloatStateOf((current ?: spec.default).toFloat()) }
    Column(Modifier.padding(top = 6.dp)) {
        Row {
            Text(stringResource(label), Modifier.weight(1f), fontSize = 14.sp)
            Text(if (current == null) "—" else "${local.toInt()} $unit", fontWeight = FontWeight.SemiBold)
        }
        Slider(
            value = local, onValueChange = { local = it }, onValueChangeFinished = { if (!set(id, local.toInt())) local = (current ?: spec.default).toFloat() },
            valueRange = spec.min.toFloat()..spec.max.toFloat(), enabled = enabled && current != null,
        )
    }
}

// =================================================================== ABOUT
@Composable
fun AboutScreen(s: VehicleUiState) {
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            BrandMark(Modifier.size(64.dp))
            Spacer(Modifier.width(14.dp))
            Column {
                Text("BDS SmartDrive 4WD", fontSize = 22.sp, fontWeight = FontWeight.Black)
                Text("v${BuildConfig.VERSION_NAME} · protocol v${ProtocolDefs.PROTOCOL_VERSION}", color = BdsColors.Muted)
            }
        }
        SectionCard(stringResource(R.string.about_project)) {
            Text("Bulgaria Digital Services × Технически университет – Варна", fontWeight = FontWeight.SemiBold)
            Text(stringResource(R.string.about_specialty), color = BdsColors.Accent)
            Spacer(Modifier.height(8.dp))
            Text(stringResource(R.string.about_description))
            Spacer(Modifier.height(8.dp))
            Text(stringResource(R.string.about_disclaimer), color = BdsColors.Muted, fontSize = 12.sp)
        }
        SectionCard(stringResource(R.string.about_tech)) {
            Text(stringResource(R.string.about_tech_list))
        }
        SectionCard(stringResource(R.string.about_hw)) {
            Text(stringResource(R.string.about_hw_list))
            s.deviceInfo?.let { Text(stringResource(R.string.about_connected_profile, profileName(it.hwProfile)), color = BdsColors.Accent, modifier = Modifier.padding(top = 6.dp)) }
        }
        SectionCard(stringResource(R.string.about_arch)) {
            Text(stringResource(R.string.about_arch_text))
        }
        SectionCard(stringResource(R.string.about_logos)) {
            Text(stringResource(R.string.about_logos_text), color = BdsColors.Muted, fontSize = 13.sp)
        }
    }
}
