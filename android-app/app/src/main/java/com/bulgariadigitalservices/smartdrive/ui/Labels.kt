package com.bulgariadigitalservices.smartdrive.ui

import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.stringResource
import com.bulgariadigitalservices.smartdrive.R
import com.bulgariadigitalservices.smartdrive.protocol.DeviceState
import com.bulgariadigitalservices.smartdrive.protocol.ErrorCode
import com.bulgariadigitalservices.smartdrive.protocol.FaultCode
import com.bulgariadigitalservices.smartdrive.protocol.HwProfile
import com.bulgariadigitalservices.smartdrive.protocol.SensorStatus
import com.bulgariadigitalservices.smartdrive.transport.LinkError
import com.bulgariadigitalservices.smartdrive.transport.LinkState
import com.bulgariadigitalservices.smartdrive.ui.theme.BdsColors

@Composable
fun stateLabel(s: DeviceState?): String = stringResource(
    when (s) {
        DeviceState.BOOTING -> R.string.state_booting
        DeviceState.DISARMED -> R.string.state_disarmed
        DeviceState.CONNECTED -> R.string.state_connected
        DeviceState.ARMED -> R.string.state_armed
        DeviceState.DRIVING -> R.string.state_driving
        DeviceState.STOPPED -> R.string.state_stopped
        DeviceState.EMERGENCY_STOP -> R.string.state_estop
        DeviceState.FAULT -> R.string.state_fault
        null -> R.string.state_unknown
    }
)

fun stateColor(s: DeviceState?): Color = when (s) {
    DeviceState.ARMED, DeviceState.DRIVING -> BdsColors.Success
    DeviceState.STOPPED, DeviceState.CONNECTED -> BdsColors.Accent
    DeviceState.EMERGENCY_STOP, DeviceState.FAULT -> BdsColors.Danger
    else -> BdsColors.Muted
}

@Composable
fun sensorLabel(code: Int?): String = stringResource(
    when (SensorStatus.of(code ?: -1)) {
        SensorStatus.NOT_INSTALLED -> R.string.sensor_not_installed
        SensorStatus.OK -> R.string.sensor_ok
        SensorStatus.TIMEOUT -> R.string.sensor_timeout
        SensorStatus.OUT_OF_RANGE -> R.string.sensor_out_of_range
        SensorStatus.STALE -> R.string.sensor_stale
        SensorStatus.NOT_FORWARD -> R.string.sensor_not_forward
        SensorStatus.NOT_CALIBRATED -> R.string.sensor_not_calibrated
        SensorStatus.SENSOR_FAULT -> R.string.sensor_fault
        SensorStatus.WAITING -> R.string.sensor_waiting
        SensorStatus.CALIBRATING -> R.string.sensor_calibrating
        null -> R.string.value_na
    }
)

@Composable
fun faultLabel(code: Int?): String = stringResource(
    when (FaultCode.of(code ?: 0)) {
        FaultCode.NONE, null -> R.string.fault_none
        FaultCode.INVALID_HW_CONFIG -> R.string.fault_invalid_hw
        FaultCode.INVALID_SETTINGS -> R.string.fault_invalid_settings
        FaultCode.MOTOR_DRIVER_UNAVAILABLE -> R.string.fault_driver_unavailable
        FaultCode.MOTOR_DRIVER_FAULT -> R.string.fault_driver_fault
        FaultCode.OVERCURRENT -> R.string.fault_overcurrent
        FaultCode.INTERNAL_ERROR -> R.string.fault_internal
        FaultCode.IMU_FAILURE -> R.string.fault_imu
    }
)

fun errorName(code: Int?): String = code?.let { ErrorCode.of(it)?.name ?: "#$it" } ?: "—"

fun profileName(code: Int?): String = code?.let { HwProfile.of(it)?.name ?: "#$it" } ?: "—"

@Composable
fun linkLabel(l: LinkState): String = when (l) {
    LinkState.Idle -> stringResource(R.string.link_idle)
    LinkState.Scanning -> stringResource(R.string.link_scanning)
    is LinkState.Connecting -> stringResource(R.string.link_connecting) + " (" + l.stage.name.lowercase() + ")"
    is LinkState.Connected -> stringResource(R.string.link_connected, l.deviceName)
    is LinkState.Failed -> linkErrorLabel(l.error)
}

@Composable
fun linkErrorLabel(e: LinkError): String = stringResource(
    when (e) {
        LinkError.NO_BLE_SUPPORT -> R.string.err_no_ble
        LinkError.BLUETOOTH_OFF -> R.string.err_bt_off
        LinkError.PERMISSION_DENIED -> R.string.err_permission
        LinkError.DEVICE_NOT_FOUND -> R.string.err_not_found
        LinkError.CONNECTION_TIMEOUT -> R.string.err_timeout
        LinkError.SERVICE_DISCOVERY_FAILED -> R.string.err_service
        LinkError.NOTIFICATION_FAILED -> R.string.err_notify
        LinkError.UNEXPECTED_DISCONNECT -> R.string.err_disconnect
        LinkError.GATT_ERROR -> R.string.err_gatt
        LinkError.SCAN_FAILED -> R.string.err_scan
    }
)

@Composable
fun driverStatusLabel(code: Int?): String = stringResource(
    when (com.bulgariadigitalservices.smartdrive.protocol.DriverStatus.of(code ?: -1)) {
        com.bulgariadigitalservices.smartdrive.protocol.DriverStatus.VIRTUAL -> R.string.drv_virtual
        com.bulgariadigitalservices.smartdrive.protocol.DriverStatus.READY -> R.string.drv_ready
        com.bulgariadigitalservices.smartdrive.protocol.DriverStatus.ENABLED -> R.string.drv_enabled
        com.bulgariadigitalservices.smartdrive.protocol.DriverStatus.LOCKED -> R.string.drv_locked
        com.bulgariadigitalservices.smartdrive.protocol.DriverStatus.FAULT -> R.string.drv_fault
        com.bulgariadigitalservices.smartdrive.protocol.DriverStatus.UNAVAILABLE -> R.string.drv_unavailable
        null -> R.string.value_na
    }
)

fun dtcCode(id: Int): String = com.bulgariadigitalservices.smartdrive.protocol.Dtcs.byId(id)?.code ?: "#$id"
fun dtcDescription(id: Int): String = com.bulgariadigitalservices.smartdrive.protocol.Dtcs.byId(id)?.description ?: ""
fun eventName(code: Int): String = com.bulgariadigitalservices.smartdrive.protocol.SafetyEventCode.of(code)?.name ?: "#$code"
