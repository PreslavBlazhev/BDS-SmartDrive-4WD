package com.bulgariadigitalservices.smartdrive.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bulgariadigitalservices.smartdrive.R
import com.bulgariadigitalservices.smartdrive.domain.VehicleUiState
import com.bulgariadigitalservices.smartdrive.protocol.StateFlagBit
import com.bulgariadigitalservices.smartdrive.ui.AppViewModel
import com.bulgariadigitalservices.smartdrive.ui.Screen
import com.bulgariadigitalservices.smartdrive.ui.components.ChassisView
import com.bulgariadigitalservices.smartdrive.ui.components.InfoRow
import com.bulgariadigitalservices.smartdrive.ui.components.QInfoRow
import androidx.compose.ui.draw.clip
import com.bulgariadigitalservices.smartdrive.ui.components.SectionCard
import com.bulgariadigitalservices.smartdrive.ui.components.SideBar
import com.bulgariadigitalservices.smartdrive.ui.faultLabel
import com.bulgariadigitalservices.smartdrive.ui.linkLabel
import com.bulgariadigitalservices.smartdrive.ui.sensorLabel
import com.bulgariadigitalservices.smartdrive.ui.stateColor
import com.bulgariadigitalservices.smartdrive.ui.stateLabel
import com.bulgariadigitalservices.smartdrive.ui.theme.BdsColors

@Composable
fun DashboardScreen(s: VehicleUiState, vm: AppViewModel) {
    val sim = if (s.simulatedData) "SIM" else null
    val na = stringResource(R.string.value_na)
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
        if (!s.connected) {
            SectionCard(stringResource(R.string.dash_title)) {
                Text(stringResource(R.string.dash_not_connected), color = BdsColors.Muted)
                Button(onClick = { vm.navigate(Screen.CONNECTION) }, modifier = Modifier.padding(top = 10.dp)) { Text(stringResource(R.string.conn_title)) }
            }
            return@Column
        }
        SectionCard(stringResource(R.string.dash_status)) {
            InfoRow(stringResource(R.string.conn_status), linkLabel(s.link), BdsColors.Success)
            InfoRow(stringResource(R.string.dash_state), stateLabel(s.deviceState), stateColor(s.deviceState))
            InfoRow(stringResource(R.string.dash_fault), faultLabel(s.telemetry?.fault), if ((s.telemetry?.fault ?: 0) != 0) BdsColors.Danger else BdsColors.Text)
            InfoRow(stringResource(R.string.dash_telemetry),
                if (s.telemetryStale) stringResource(R.string.dash_telemetry_stale) else stringResource(R.string.dash_telemetry_live),
                if (s.telemetryStale) BdsColors.Warning else BdsColors.Success)
            InfoRow(stringResource(R.string.dash_last_telemetry), s.telemetry?.let { stringResource(R.string.dash_uptime_s, it.uptimeS) } ?: "—")
        }
        SectionCard(stringResource(R.string.dash_motion)) {
            ChassisView(s.commanded.left, s.commanded.right, s.telemetry?.leftOut, s.telemetry?.rightOut,
                Modifier.fillMaxWidth().height(170.dp))
            InfoRow(stringResource(R.string.dash_cmd_left), "${s.telemetry?.leftCmd ?: 0} %")
            SideBar(s.telemetry?.leftOut, Modifier.fillMaxWidth())
            InfoRow(stringResource(R.string.dash_cmd_right), "${s.telemetry?.rightCmd ?: 0} %")
            SideBar(s.telemetry?.rightOut, Modifier.fillMaxWidth())
            InfoRow(stringResource(R.string.dash_out), "${s.telemetry?.leftOut ?: "—"} / ${s.telemetry?.rightOut ?: "—"} % PWM")
            InfoRow(stringResource(R.string.dash_max_speed), "${s.telemetry?.maxSpeed ?: "—"} %")
            Text(stringResource(R.string.dash_no_encoders), color = BdsColors.Muted, fontSize = 12.sp, modifier = Modifier.padding(top = 6.dp))
        }
        SectionCard(stringResource(R.string.dash_sensors)) {
            InfoRow(stringResource(R.string.dash_distance),
                s.distanceCm?.let { "%.1f cm".format(it) } ?: na + " (" + sensorLabel(s.sensors?.distanceStatus) + ")", badge = sim)
            if (s.flag(StateFlagBit.OBSTACLE_BLOCKING)) Text(stringResource(R.string.dash_obstacle_block), color = BdsColors.Danger)
            else if (s.flag(StateFlagBit.OBSTACLE_WARNING)) Text(stringResource(R.string.dash_obstacle_warn), color = BdsColors.Warning)
            InfoRow(stringResource(R.string.dash_current), s.currentMa?.let { "$it mA" } ?: na + " (" + sensorLabel(s.sensors?.currentStatus) + ")", badge = sim)
            InfoRow(stringResource(R.string.dash_voltage), s.voltageV?.let { "%.2f V".format(it) } ?: na, badge = sim)
            InfoRow(stringResource(R.string.dash_servo), s.servoAngle?.let { "$it°" } ?: na, badge = sim)
        }
        SectionCard(stringResource(R.string.dash_tilt)) {
            com.bulgariadigitalservices.smartdrive.ui.components.AttitudeIndicator(s.rollDeg, s.pitchDeg,
                Modifier.fillMaxWidth().height(110.dp).clip(androidx.compose.foundation.shape.RoundedCornerShape(12.dp)))
            val imuSt = s.imuAttitude?.status
            QInfoRow(stringResource(R.string.ld_roll) + " / " + stringResource(R.string.ld_pitch),
                if (s.rollDeg == null) na else "%.1f° / %.1f°".format(s.rollDeg, s.pitchDeg), s.quality(imuSt, s.rollDeg != null))
            QInfoRow(stringResource(R.string.ld_yaw), s.yawDeg?.let { "%.1f°".format(it) } ?: na, s.quality(imuSt, s.yawDeg != null))
            if (!s.cap(com.bulgariadigitalservices.smartdrive.protocol.CapBit.IMU)) Text(stringResource(R.string.set_no_imu), color = BdsColors.Muted, fontSize = 12.sp)
            if (s.prot(com.bulgariadigitalservices.smartdrive.protocol.ProtFlagBit.TILT_WARNING)) Text(stringResource(R.string.warn_tilt), color = BdsColors.Warning)
        }
        SectionCard(stringResource(R.string.dash_power_safety)) {
            val cs = s.power?.currentStatus
            QInfoRow(stringResource(R.string.ld_avg_current), s.avgCurrentMa?.let { "$it mA" } ?: na, s.quality(cs, s.avgCurrentMa != null))
            QInfoRow(stringResource(R.string.ld_peak_current), s.peakCurrentMa?.let { "$it mA" } ?: na, s.quality(cs, s.peakCurrentMa != null))
            InfoRow(stringResource(R.string.diag_driver), com.bulgariadigitalservices.smartdrive.ui.driverStatusLabel(s.power?.driverStatus))
            InfoRow(stringResource(R.string.ss_motors_locked),
                stringResource(if (s.hw(com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit.MOTORS_LOCKED)) R.string.yes else R.string.no))
            InfoRow(stringResource(R.string.dash_dtc), "${s.dtcs.size} (${s.activeDtcCount} " + stringResource(R.string.dtc_active).lowercase() + ")",
                if (s.activeDtcCount > 0) BdsColors.Danger else BdsColors.Text)
            InfoRow(stringResource(R.string.diag_fw), s.deviceInfo?.let { "${it.fwMajor}.${it.fwMinor}.${it.fwPatch}" } ?: "—")
            InfoRow(stringResource(R.string.diag_profile), com.bulgariadigitalservices.smartdrive.ui.profileName(s.deviceInfo?.hwProfile))
        }
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Button(onClick = { vm.navigate(Screen.DRIVE) }, modifier = Modifier.weight(1f).height(52.dp)) { Text(stringResource(R.string.nav_drive)) }
            Button(onClick = { vm.controller.emergencyStop() }, modifier = Modifier.weight(1f).height(52.dp),
                colors = ButtonDefaults.buttonColors(containerColor = BdsColors.Danger)) { Text(stringResource(R.string.estop_short_one_line)) }
        }
    }
}
