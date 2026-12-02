package com.bulgariadigitalservices.smartdrive.ui.screens

import android.content.res.Configuration
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.FilterChip
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bulgariadigitalservices.smartdrive.R
import com.bulgariadigitalservices.smartdrive.domain.DriveControl
import com.bulgariadigitalservices.smartdrive.domain.ProtocolCompat
import com.bulgariadigitalservices.smartdrive.domain.VehicleUiState
import com.bulgariadigitalservices.smartdrive.protocol.StateFlagBit
import com.bulgariadigitalservices.smartdrive.ui.AppPrefs
import com.bulgariadigitalservices.smartdrive.ui.AppViewModel
import com.bulgariadigitalservices.smartdrive.ui.components.ChassisView
import com.bulgariadigitalservices.smartdrive.ui.components.EmergencyStopButton
import com.bulgariadigitalservices.smartdrive.ui.components.HoldButton
import com.bulgariadigitalservices.smartdrive.ui.stateColor
import com.bulgariadigitalservices.smartdrive.ui.stateLabel
import com.bulgariadigitalservices.smartdrive.ui.theme.BdsColors

@Composable
fun DriveScreen(s: VehicleUiState, prefs: AppPrefs, vm: AppViewModel) {
    val c = vm.controller
    val view = LocalView.current
    DisposableEffect(Unit) {
        view.keepScreenOn = true
        onDispose {
            view.keepScreenOn = false
            c.cancelInputs("екранът за управление е затворен")
        }
    }
    val canDrive = s.connected && s.isArmed && !s.telemetryStale && !s.driveSuspended
    val landscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE

    if (landscape) {
        Row(Modifier.fillMaxSize().padding(8.dp), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            if (prefs.dpadMode) Spacer(Modifier.weight(0.05f)) else SidePanel(left = true, enabled = canDrive, vm = vm, modifier = Modifier.weight(1f).fillMaxHeight())
            Column(Modifier.weight(if (prefs.dpadMode) 1.3f else 1.15f).fillMaxHeight(), horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.SpaceBetween) {
                StatusAndArm(s, vm)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    ChassisView(s.commanded.left, s.commanded.right, s.telemetry?.leftOut, s.telemetry?.rightOut, Modifier.size(130.dp))
                    Spacer(Modifier.width(8.dp))
                    EmergencyStopButton(size = 104.dp) { c.emergencyStop() }
                }
                SpeedAndMode(s, prefs, vm)
            }
            if (prefs.dpadMode) DPad(canDrive, vm, Modifier.weight(1.2f).fillMaxHeight())
            else SidePanel(left = false, enabled = canDrive, vm = vm, modifier = Modifier.weight(1f).fillMaxHeight())
        }
    } else {
        Column(Modifier.fillMaxSize().padding(12.dp), verticalArrangement = Arrangement.spacedBy(10.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            StatusAndArm(s, vm)
            Row(verticalAlignment = Alignment.CenterVertically) {
                ChassisView(s.commanded.left, s.commanded.right, s.telemetry?.leftOut, s.telemetry?.rightOut, Modifier.size(150.dp))
                Spacer(Modifier.width(12.dp))
                EmergencyStopButton(size = 118.dp) { c.emergencyStop() }
            }
            SpeedAndMode(s, prefs, vm)
            if (prefs.dpadMode) DPad(canDrive, vm, Modifier.fillMaxWidth().weight(1f))
            else Row(Modifier.fillMaxWidth().weight(1f), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                SidePanel(left = true, enabled = canDrive, vm = vm, modifier = Modifier.weight(1f).fillMaxHeight())
                SidePanel(left = false, enabled = canDrive, vm = vm, modifier = Modifier.weight(1f).fillMaxHeight())
            }
        }
    }
}

@Composable
private fun StatusAndArm(s: VehicleUiState, vm: AppViewModel) {
    val c = vm.controller
    Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(stateLabel(s.deviceState), color = stateColor(s.deviceState), fontWeight = FontWeight.Black, fontSize = 18.sp)
            if (s.telemetryStale && s.connected) Text(stringResource(R.string.dash_telemetry_stale), color = BdsColors.Warning, fontSize = 12.sp)
            if (s.flag(StateFlagBit.OBSTACLE_BLOCKING)) Text(stringResource(R.string.drive_obstacle), color = BdsColors.Danger, fontSize = 12.sp)
            if (s.flag(StateFlagBit.DIRECTION_CHANGE)) Text(stringResource(R.string.drive_dir_change), color = BdsColors.Accent, fontSize = 12.sp)
        }
        when {
            !s.connected -> Text(stringResource(R.string.drive_connect_first), color = BdsColors.Muted, textAlign = TextAlign.Center)
            s.protocol == ProtocolCompat.MISMATCH -> Text(stringResource(R.string.drive_protocol_mismatch), color = BdsColors.Danger)
            s.isEstop || s.isFault -> Button(onClick = { c.clearFault() }, colors = ButtonDefaults.buttonColors(containerColor = BdsColors.Warning)) {
                Text(stringResource(R.string.drive_clear_fault), color = BdsColors.Background)
            }
            else -> Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(onClick = { c.arm() }, enabled = !s.isArmed && s.protocol == ProtocolCompat.OK,
                    colors = ButtonDefaults.buttonColors(containerColor = BdsColors.Success), modifier = Modifier.height(48.dp)) {
                    Text(stringResource(R.string.drive_arm))
                }
                OutlinedButton(onClick = { c.disarm() }, enabled = s.isArmed, modifier = Modifier.height(48.dp)) {
                    Text(stringResource(R.string.drive_disarm))
                }
                OutlinedButton(onClick = { c.stop() }, enabled = s.isArmed, modifier = Modifier.height(48.dp)) {
                    Text(stringResource(R.string.drive_stop))
                }
            }
        }
    }
}

@Composable
private fun SpeedAndMode(s: VehicleUiState, prefs: AppPrefs, vm: AppViewModel) {
    Column(Modifier.fillMaxWidth()) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(stringResource(R.string.drive_speed, s.speedPercent), modifier = Modifier.weight(1f), fontSize = 13.sp)
            FilterChip(selected = !prefs.dpadMode, onClick = { vm.setDpadMode(false) }, label = { Text(stringResource(R.string.drive_mode_tank)) })
            Spacer(Modifier.width(6.dp))
            FilterChip(selected = prefs.dpadMode, onClick = { vm.setDpadMode(true) }, label = { Text(stringResource(R.string.drive_mode_dpad)) })
        }
        Slider(value = s.speedPercent.toFloat(), onValueChange = { vm.setSpeed(it.toInt()) }, valueRange = 0f..100f, steps = 19)
    }
}

@Composable
private fun SidePanel(left: Boolean, enabled: Boolean, vm: AppViewModel, modifier: Modifier) {
    val c = vm.controller
    val fwd = if (left) DriveControl.LEFT_FWD else DriveControl.RIGHT_FWD
    val rev = if (left) DriveControl.LEFT_REV else DriveControl.RIGHT_REV
    Column(modifier, verticalArrangement = Arrangement.spacedBy(8.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        Text(stringResource(if (left) R.string.drive_left_side else R.string.drive_right_side), color = BdsColors.Accent, fontWeight = FontWeight.Bold, fontSize = 12.sp)
        HoldButton(stringResource(if (left) R.string.drive_left_fwd else R.string.drive_right_fwd), Modifier.fillMaxWidth().weight(1f),
            BdsColors.Primary, enabled, onPress = { c.press(fwd) }, onRelease = { c.release(fwd) })
        HoldButton(stringResource(if (left) R.string.drive_left_stop else R.string.drive_right_stop), Modifier.fillMaxWidth().height(52.dp),
            BdsColors.Metal, true, onPress = { c.stopSide(left) }, onRelease = { })
        HoldButton(stringResource(if (left) R.string.drive_left_rev else R.string.drive_right_rev), Modifier.fillMaxWidth().weight(1f),
            BdsColors.Warning, enabled, onPress = { c.press(rev) }, onRelease = { c.release(rev) })
    }
}

@Composable
private fun DPad(enabled: Boolean, vm: AppViewModel, modifier: Modifier) {
    val c = vm.controller
    @Composable
    fun ColumnScope.key(label: Int, control: DriveControl, m: Modifier) =
        HoldButton(stringResource(label), m, BdsColors.Primary, enabled, onPress = { c.press(control) }, onRelease = { c.release(control) })
    Column(modifier, verticalArrangement = Arrangement.spacedBy(8.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        key(R.string.dpad_up, DriveControl.DPAD_UP, Modifier.fillMaxWidth(0.45f).weight(1f))
        Row(Modifier.fillMaxWidth().weight(1f), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            HoldButton(stringResource(R.string.dpad_left), Modifier.weight(1f).fillMaxHeight(), BdsColors.Primary, enabled,
                onPress = { c.press(DriveControl.DPAD_LEFT) }, onRelease = { c.release(DriveControl.DPAD_LEFT) })
            Box(Modifier.weight(1f).fillMaxHeight()) {
                HoldButton(stringResource(R.string.dpad_stop), Modifier.fillMaxSize(), BdsColors.Metal, true,
                    onPress = { c.cancelInputs("D-pad STOP"); c.stop() }, onRelease = { })
            }
            HoldButton(stringResource(R.string.dpad_right), Modifier.weight(1f).fillMaxHeight(), BdsColors.Primary, enabled,
                onPress = { c.press(DriveControl.DPAD_RIGHT) }, onRelease = { c.release(DriveControl.DPAD_RIGHT) })
        }
        key(R.string.dpad_down, DriveControl.DPAD_DOWN, Modifier.fillMaxWidth(0.45f).weight(1f))
    }
}
