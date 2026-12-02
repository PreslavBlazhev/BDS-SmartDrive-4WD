package com.bulgariadigitalservices.smartdrive.ui.screens

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.PrimaryScrollableTabRow
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bulgariadigitalservices.smartdrive.R
import com.bulgariadigitalservices.smartdrive.domain.DataQuality
import com.bulgariadigitalservices.smartdrive.domain.VehicleUiState
import com.bulgariadigitalservices.smartdrive.protocol.ActuatorTest
import com.bulgariadigitalservices.smartdrive.protocol.CapBit
import com.bulgariadigitalservices.smartdrive.protocol.DtcStatusBit
import com.bulgariadigitalservices.smartdrive.protocol.ErrorCode
import com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit
import com.bulgariadigitalservices.smartdrive.protocol.ImuFlagBit
import com.bulgariadigitalservices.smartdrive.protocol.ProtFlagBit
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import com.bulgariadigitalservices.smartdrive.protocol.SensorStatus
import com.bulgariadigitalservices.smartdrive.ui.AppViewModel
import com.bulgariadigitalservices.smartdrive.ui.components.AttitudeIndicator
import com.bulgariadigitalservices.smartdrive.ui.components.Badge
import com.bulgariadigitalservices.smartdrive.ui.components.InfoRow
import com.bulgariadigitalservices.smartdrive.ui.components.QInfoRow
import com.bulgariadigitalservices.smartdrive.ui.components.SectionCard
import com.bulgariadigitalservices.smartdrive.ui.driverStatusLabel
import com.bulgariadigitalservices.smartdrive.ui.dtcCode
import com.bulgariadigitalservices.smartdrive.ui.dtcDescription
import com.bulgariadigitalservices.smartdrive.ui.errorName
import com.bulgariadigitalservices.smartdrive.ui.eventName
import com.bulgariadigitalservices.smartdrive.ui.sensorLabel
import com.bulgariadigitalservices.smartdrive.ui.stateLabel
import com.bulgariadigitalservices.smartdrive.ui.theme.BdsColors
import com.bulgariadigitalservices.smartdrive.protocol.DeviceState

/** Автомобилно ориентирана диагностика (по аналогия с OBD сканер). */
@Composable
fun DiagnosticsScreen(s: VehicleUiState, vm: AppViewModel) {
    var tab by rememberSaveable { mutableIntStateOf(0) }
    val titles = listOf(
        R.string.dg_general, R.string.dg_live, R.string.dg_dtc, R.string.dg_freeze, R.string.dg_sensors,
        R.string.dg_actuators, R.string.dg_calibration, R.string.dg_history,
    )
    Column(Modifier.fillMaxSize()) {
        PrimaryScrollableTabRow(selectedTabIndex = tab, containerColor = BdsColors.Background, edgePadding = 8.dp) {
            titles.forEachIndexed { i, t -> Tab(selected = tab == i, onClick = { tab = i }, text = { Text(stringResource(t), fontSize = 13.sp) }) }
        }
        Column(Modifier.weight(1f)) {
            when (tab) {
                0 -> DiagnosticsGeneral(s, vm)
                1 -> LiveDataTab(s)
                2 -> DtcTab(s, vm)
                3 -> FreezeFrameTab(s)
                4 -> SensorStatusTab(s)
                5 -> ActuatorTab(s, vm)
                6 -> CalibrationTab(s, vm)
                else -> HistoryTab(s)
            }
        }
    }
}

@Composable
private fun Scroll(content: @Composable () -> Unit) {
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) { content() }
}

private fun f1(v: Double?, unit: String) = v?.let { "%.1f %s".format(it, unit) }
private fun f2(v: Double?, unit: String) = v?.let { "%.2f %s".format(it, unit) }

@Composable
fun LiveDataTab(s: VehicleUiState) = Scroll {
    val na = stringResource(R.string.value_na)
    val imuSt = s.imuAttitude?.status
    SectionCard(stringResource(R.string.ld_motion)) {
        InfoRow(stringResource(R.string.dash_cmd_left), "${s.telemetry?.leftCmd ?: "—"} %")
        InfoRow(stringResource(R.string.dash_cmd_right), "${s.telemetry?.rightCmd ?: "—"} %")
        InfoRow(stringResource(R.string.dash_out), "${s.telemetry?.leftOut ?: "—"} / ${s.telemetry?.rightOut ?: "—"} % PWM")
        Text(stringResource(R.string.dash_no_encoders), color = BdsColors.Muted, fontSize = 12.sp)
    }
    SectionCard(stringResource(R.string.ld_imu)) {
        val a = s.accelG
        val g = s.gyroDps
        QInfoRow(stringResource(R.string.ld_accel), a?.let { "%.2f / %.2f / %.2f g".format(it.first, it.second, it.third) } ?: na, s.quality(imuSt, a != null))
        QInfoRow(stringResource(R.string.ld_gyro), g?.let { "%.1f / %.1f / %.1f °/s".format(it.first, it.second, it.third) } ?: na, s.quality(imuSt, g != null))
        QInfoRow(stringResource(R.string.ld_roll), f1(s.rollDeg, "°") ?: na, s.quality(imuSt, s.rollDeg != null))
        QInfoRow(stringResource(R.string.ld_pitch), f1(s.pitchDeg, "°") ?: na, s.quality(imuSt, s.pitchDeg != null))
        QInfoRow(stringResource(R.string.ld_yaw), f1(s.yawDeg, "°") ?: na, s.quality(imuSt, s.yawDeg != null))
        QInfoRow(stringResource(R.string.ld_temp), f1(s.imuTempC, "°C") ?: na, s.quality(imuSt, s.imuTempC != null))
        Text(stringResource(R.string.ld_yaw_note), color = BdsColors.Muted, fontSize = 12.sp)
    }
    SectionCard(stringResource(R.string.ld_power)) {
        val cs = s.power?.currentStatus ?: s.sensors?.currentStatus
        QInfoRow(stringResource(R.string.dash_current), s.currentMa?.let { "$it mA" } ?: na, s.quality(cs, s.currentMa != null))
        QInfoRow(stringResource(R.string.ld_avg_current), s.avgCurrentMa?.let { "$it mA" } ?: na, s.quality(cs, s.avgCurrentMa != null))
        QInfoRow(stringResource(R.string.ld_peak_current), s.peakCurrentMa?.let { "$it mA" } ?: na, s.quality(cs, s.peakCurrentMa != null))
        QInfoRow(stringResource(R.string.dash_voltage), s.voltageV?.let { "%.2f V".format(it) } ?: na,
            if (s.voltageV == null) DataQuality.UNAVAILABLE else if (s.simulatedData) DataQuality.SIMULATED else DataQuality.MEASURED)
        if (s.currentHistory.size > 2) {
            Text(stringResource(R.string.ld_history), color = BdsColors.Muted, fontSize = 12.sp, modifier = Modifier.padding(top = 6.dp))
            CurrentChart(s)
        }
    }
    SectionCard(stringResource(R.string.ld_distance)) {
        QInfoRow(stringResource(R.string.dash_distance), s.distanceCm?.let { "%.1f cm".format(it) } ?: na, s.quality(s.sensors?.distanceStatus, s.distanceCm != null))
    }
}

@Composable
private fun CurrentChart(s: VehicleUiState) {
    val pts = s.currentHistory
    val maxV = (pts.maxOf { it.avgMa }.coerceAtLeast(100)).toFloat()
    Canvas(Modifier.fillMaxWidth().height(90.dp).clip(RoundedCornerShape(8.dp)).background(BdsColors.Graphite)) {
        val dx = size.width / (pts.size - 1).coerceAtLeast(1)
        for (i in 1 until pts.size) {
            val y0 = size.height - pts[i - 1].avgMa / maxV * size.height * 0.9f
            val y1 = size.height - pts[i].avgMa / maxV * size.height * 0.9f
            drawLine(BdsColors.Accent, Offset((i - 1) * dx, y0), Offset(i * dx, y1), strokeWidth = 3f)
        }
    }
}

@Composable
fun DtcTab(s: VehicleUiState, vm: AppViewModel) = Scroll {
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Button(onClick = { vm.controller.readDtc() }, enabled = s.connected) { Text(stringResource(R.string.dtc_read)) }
        OutlinedButton(onClick = { vm.controller.clearDtc() }, enabled = s.connected && !s.isArmed) { Text(stringResource(R.string.dtc_clear)) }
    }
    if (s.isArmed) Text(stringResource(R.string.dtc_clear_locked), color = BdsColors.Warning, fontSize = 12.sp)
    SectionCard(stringResource(R.string.dg_dtc) + " (${s.dtcs.size})") {
        if (s.dtcs.isEmpty()) Text(stringResource(R.string.dtc_none), color = BdsColors.Muted)
        s.dtcs.values.sortedBy { it.dtc }.forEach { d ->
            val active = d.status and DtcStatusBit.ACTIVE != 0
            Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                Text(dtcCode(d.dtc), fontFamily = FontFamily.Monospace, fontWeight = FontWeight.Bold,
                    color = if (active) BdsColors.Danger else BdsColors.Warning, modifier = Modifier.width(70.dp))
                Column(Modifier.weight(1f)) {
                    Text(dtcDescription(d.dtc), fontSize = 14.sp)
                    Text(stringResource(R.string.dtc_meta, d.count, d.firstS, d.lastS), color = BdsColors.Muted, fontSize = 12.sp)
                }
                Badge(stringResource(if (active) R.string.dtc_active else R.string.dtc_stored), if (active) BdsColors.Danger else BdsColors.Muted)
            }
        }
    }
    if (s.simulatedData) Text(stringResource(R.string.dtc_sim_note), color = BdsColors.Warning, fontSize = 12.sp)
}

@Composable
fun FreezeFrameTab(s: VehicleUiState) = Scroll {
    if (s.freezeFrames.isEmpty()) Text(stringResource(R.string.ff_none), color = BdsColors.Muted)
    s.freezeFrames.values.sortedBy { it.dtc }.forEach { f ->
        SectionCard("${dtcCode(f.dtc)} — ${dtcDescription(f.dtc)}") {
            InfoRow(stringResource(R.string.ff_time), "${f.uptimeS} s")
            InfoRow(stringResource(R.string.dash_state), stateLabel(DeviceState.of(f.state)))
            InfoRow(stringResource(R.string.dash_out), "${f.leftOut} / ${f.rightOut} %")
            InfoRow(stringResource(R.string.dash_distance), if (f.distanceCm == 0xFFFF) stringResource(R.string.value_na) else "${f.distanceCm} cm")
            InfoRow(stringResource(R.string.dash_current), if (f.currentMa == ProtocolDefs.Special.CURRENT_NA) stringResource(R.string.value_na) else "${f.currentMa} mA")
            InfoRow(stringResource(R.string.ld_roll) + " / " + stringResource(R.string.ld_pitch),
                if (f.rollDeg == 127) stringResource(R.string.value_na) else "${f.rollDeg}° / ${f.pitchDeg}°")
            if (s.simulatedData) Badge(stringResource(R.string.q_simulated), BdsColors.Warning)
        }
    }
}

@Composable
fun SensorStatusTab(s: VehicleUiState) = Scroll {
    SectionCard(stringResource(R.string.dg_sensors)) {
        InfoRow("HC-SR04", sensorLabel(s.sensors?.distanceStatus))
        InfoRow("MPU6050", if (!s.cap(CapBit.IMU)) stringResource(R.string.sensor_not_installed) else sensorLabel(s.imuAttitude?.status))
        InfoRow("ACS712", sensorLabel(s.power?.currentStatus ?: s.sensors?.currentStatus))
        InfoRow("SG90", if (s.cap(CapBit.SERVO)) "${s.servoAngle ?: "—"}°" else stringResource(R.string.sensor_not_installed))
        InfoRow(stringResource(R.string.dash_voltage), if (s.cap(CapBit.VOLTAGE_SENSOR)) stringResource(R.string.sensor_ok) else stringResource(R.string.value_na))
    }
    SectionCard(stringResource(R.string.ss_hardware)) {
        InfoRow(stringResource(R.string.diag_driver), driverStatusLabel(s.power?.driverStatus))
        InfoRow(stringResource(R.string.ss_motors_locked), stringResource(if (s.hw(HwFlagBit.MOTORS_LOCKED)) R.string.yes else R.string.no),
            if (s.hw(HwFlagBit.MOTORS_LOCKED)) BdsColors.Success else BdsColors.Warning)
        InfoRow(stringResource(R.string.ss_safe_profile), stringResource(if (s.hw(HwFlagBit.SAFE_PROFILE)) R.string.yes else R.string.no))
        InfoRow(stringResource(R.string.ss_imu_cal), stringResource(if (s.hw(HwFlagBit.IMU_CALIBRATED)) R.string.yes else R.string.no))
        InfoRow(stringResource(R.string.ss_cur_cal), stringResource(if (s.hw(HwFlagBit.CURRENT_CALIBRATED)) R.string.yes else R.string.no))
        InfoRow(stringResource(R.string.ss_us_mount), stringResource(if (s.hw(HwFlagBit.US_ON_SERVO)) R.string.ss_us_servo else R.string.ss_us_fixed))
    }
    SectionCard(stringResource(R.string.ss_protections)) {
        ProtRow(R.string.p_obstacle, s.prot(ProtFlagBit.OBSTACLE_ACTIVE))
        ProtRow(R.string.p_imu_prot, s.prot(ProtFlagBit.IMU_PROTECTION_ACTIVE))
        ProtRow(R.string.p_current_prot, s.prot(ProtFlagBit.CURRENT_PROTECTION_ACTIVE))
        ProtRow(R.string.ss_watchdog, s.connected)
        ProtRow(R.string.ss_estop, s.connected)
        if (s.prot(ProtFlagBit.TILT_WARNING)) Text(stringResource(R.string.warn_tilt), color = BdsColors.Warning)
        if (s.prot(ProtFlagBit.OVERCURRENT_WARNING)) Text(stringResource(R.string.warn_current), color = BdsColors.Warning)
        if (s.prot(ProtFlagBit.STALL_SUSPECTED)) Text(stringResource(R.string.warn_stall), color = BdsColors.Danger)
        if (s.prot(ProtFlagBit.LOW_VOLTAGE)) Text(stringResource(R.string.warn_low_voltage), color = BdsColors.Danger)
    }
}

@Composable
private fun ProtRow(label: Int, active: Boolean) =
    InfoRow(stringResource(label), stringResource(if (active) R.string.prot_active else R.string.prot_inactive), if (active) BdsColors.Success else BdsColors.Muted)

@Composable
fun ActuatorTab(s: VehicleUiState, vm: AppViewModel) = Scroll {
    val unlocked = s.hw(HwFlagBit.ACTUATOR_TESTS_UNLOCKED)
    SectionCard(stringResource(R.string.dg_actuators)) {
        Text(stringResource(if (unlocked) R.string.act_unlocked else R.string.act_locked), color = if (unlocked) BdsColors.Warning else BdsColors.Success)
        Spacer(Modifier.height(8.dp))
        var confirm by remember { mutableStateOf<Int?>(null) }
        listOf(ActuatorTest.SERVO_CENTER to R.string.act_servo_center, ActuatorTest.SERVO_SWEEP to R.string.act_servo_sweep,
            ActuatorTest.LEFT_PULSE to R.string.act_left_pulse, ActuatorTest.RIGHT_PULSE to R.string.act_right_pulse).forEach { (t, label) ->
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(vertical = 4.dp)) {
                Text(stringResource(label), Modifier.weight(1f))
                if (confirm == t.code) {
                    Button(onClick = { vm.controller.actuatorTest(t.code, 25); confirm = null },
                        colors = ButtonDefaults.buttonColors(containerColor = BdsColors.Danger)) { Text(stringResource(R.string.set_confirm)) }
                } else OutlinedButton(onClick = { confirm = t.code }, enabled = s.connected && unlocked) { Text(stringResource(R.string.act_run)) }
            }
        }
        s.lastActuatorResult?.let {
            Text(if (it == 0) stringResource(R.string.act_ok) else stringResource(R.string.act_rejected, errorName(it)),
                color = if (it == 0) BdsColors.Success else BdsColors.Warning, modifier = Modifier.padding(top = 6.dp))
        }
        if (!unlocked) Text(stringResource(R.string.act_how), color = BdsColors.Muted, fontSize = 12.sp, modifier = Modifier.padding(top = 6.dp))
        if (s.lastActuatorResult == ErrorCode.HARDWARE_LOCKED.code) Text(stringResource(R.string.act_hw_locked), color = BdsColors.Muted, fontSize = 12.sp)
    }
}

@Composable
fun CalibrationTab(s: VehicleUiState, vm: AppViewModel) = Scroll {
    val editable = s.connected && !s.isArmed
    SectionCard("MPU6050") {
        AttitudeIndicator(s.rollDeg, s.pitchDeg, Modifier.fillMaxWidth().height(120.dp).clip(RoundedCornerShape(12.dp)))
        InfoRow(stringResource(R.string.ss_imu_cal), stringResource(if (s.hw(HwFlagBit.IMU_CALIBRATED)) R.string.yes else R.string.no))
        Text(stringResource(R.string.cal_imu_how), color = BdsColors.Muted, fontSize = 12.sp)
        Button(onClick = { vm.controller.calibrateImu() }, enabled = editable && s.cap(CapBit.IMU) && s.imuOk) { Text(stringResource(R.string.cal_imu)) }
    }
    SectionCard("ACS712") {
        InfoRow(stringResource(R.string.ss_cur_cal), stringResource(if (s.hw(HwFlagBit.CURRENT_CALIBRATED)) R.string.yes else R.string.no))
        Text(stringResource(R.string.set_current_note), color = BdsColors.Muted, fontSize = 12.sp)
        Button(onClick = { vm.controller.calibrateCurrentZero() }, enabled = editable && s.cap(CapBit.CURRENT_SENSOR)) { Text(stringResource(R.string.set_calibrate_zero)) }
    }
    Text(stringResource(R.string.cal_more), color = BdsColors.Muted, fontSize = 12.sp)
}

@Composable
fun HistoryTab(s: VehicleUiState) = Scroll {
    SectionCard(stringResource(R.string.dg_history) + " (${s.events.size})") {
        if (s.events.isEmpty()) Text(stringResource(R.string.hist_none), color = BdsColors.Muted)
        s.events.takeLast(150).reversed().forEach { e ->
            Text("%7.1f s  %-20s  %s".format(e.atMs / 1000.0, eventName(e.event), DeviceState.of(e.state)?.name ?: ""),
                fontFamily = FontFamily.Monospace, fontSize = 11.sp, color = BdsColors.Muted)
        }
    }
}

/** Използва се и в таблото: защо IMU стойност е N/A. */
fun imuFlagsText(flags: Int): String = buildList {
    if (flags and ImuFlagBit.TILT_WARNING != 0) add("TILT")
    if (flags and ImuFlagBit.ROLLOVER != 0) add("ROLLOVER")
    if (flags and ImuFlagBit.IMPACT != 0) add("IMPACT")
    if (flags and ImuFlagBit.HARSH_BRAKE != 0) add("HARSH_BRAKE")
    if (flags and ImuFlagBit.HARSH_ACCEL != 0) add("HARSH_ACCEL")
}.joinToString(", ")

@Suppress("unused")
private val unusedSensorRef = SensorStatus.OK
