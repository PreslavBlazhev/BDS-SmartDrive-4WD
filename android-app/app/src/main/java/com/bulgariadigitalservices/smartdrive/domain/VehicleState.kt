package com.bulgariadigitalservices.smartdrive.domain

import com.bulgariadigitalservices.smartdrive.protocol.CapBit
import com.bulgariadigitalservices.smartdrive.protocol.DeviceMessage
import com.bulgariadigitalservices.smartdrive.protocol.DeviceState
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import com.bulgariadigitalservices.smartdrive.protocol.StateFlagBit
import com.bulgariadigitalservices.smartdrive.protocol.DtcStatusBit
import com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit
import com.bulgariadigitalservices.smartdrive.protocol.SensorStatus
import com.bulgariadigitalservices.smartdrive.transport.LinkState
import com.bulgariadigitalservices.smartdrive.transport.ScannedDevice
import com.bulgariadigitalservices.smartdrive.transport.TransportKind

data class LogEntry(val atMs: Long, val level: Level, val text: String) {
    enum class Level { INFO, TX, RX, WARN, ERROR }
}

data class RadarSample(val angle: Int, val distanceCm: Double?, val atMs: Long)

data class Counters(
    val txDrive: Long = 0, val txOther: Long = 0, val rxFrames: Long = 0, val rxInvalid: Long = 0,
    val deviceErrors: Long = 0, val safetyEvents: Long = 0,
)

enum class ProtocolCompat { UNKNOWN, OK, MISMATCH }

/** Произход/качество на всяка показвана стойност — никога не показваме измислени реални измервания. */
enum class DataQuality { MEASURED, SIMULATED, UNAVAILABLE, NOT_CALIBRATED }

data class EventRecord(val atMs: Long, val event: Int, val state: Int)
data class CurrentPoint(val atMs: Long, val avgMa: Int)

/** Пълното състояние, което UI показва. Без измислени стойности: липсващото е null. */
data class VehicleUiState(
    val transport: TransportKind = TransportKind.BLE,
    val link: LinkState = LinkState.Idle,
    val scan: List<ScannedDevice> = emptyList(),
    val deviceInfo: DeviceMessage.DeviceInfo? = null,
    val protocol: ProtocolCompat = ProtocolCompat.UNKNOWN,
    val telemetry: DeviceMessage.TelemetryState? = null,
    val sensors: DeviceMessage.TelemetrySensors? = null,
    val diagnostics: DeviceMessage.Diagnostics? = null,
    val lastTelemetryAtMs: Long? = null,
    val telemetryStale: Boolean = false,
    val config: Map<Int, Int> = emptyMap(),
    val radar: Map<Int, RadarSample> = emptyMap(),
    val commanded: SideCommands = SideCommands.ZERO,
    val speedPercent: Int = 60,
    val driveSuspended: Boolean = false,
    val lastDeviceError: Int? = null,
    val lastEvent: Int? = null,
    val counters: Counters = Counters(),
    val logs: List<LogEntry> = emptyList(),
    val imuMotion: DeviceMessage.ImuMotion? = null,
    val imuAttitude: DeviceMessage.ImuAttitude? = null,
    val power: DeviceMessage.Power? = null,
    val dtcs: Map<Int, DeviceMessage.DtcEntry> = emptyMap(),
    val freezeFrames: Map<Int, DeviceMessage.FreezeFrame> = emptyMap(),
    val events: List<EventRecord> = emptyList(),
    val currentHistory: List<CurrentPoint> = emptyList(),
    val lastActuatorResult: Int? = null,
) {
    val isDemo get() = transport == TransportKind.DEMO
    val connected get() = link.isConnected
    val deviceState: DeviceState? get() = telemetry?.let { DeviceState.of(it.state) }
    val isArmed get() = deviceState == DeviceState.ARMED || deviceState == DeviceState.DRIVING || deviceState == DeviceState.STOPPED
    val isEstop get() = deviceState == DeviceState.EMERGENCY_STOP
    val isFault get() = deviceState == DeviceState.FAULT
    fun flag(bit: Int) = telemetry?.let { it.flags and bit != 0 } ?: false
    fun cap(bit: Int) = deviceInfo?.let { it.capabilities and bit != 0 } ?: false
    val simulatedData get() = isDemo || flag(StateFlagBit.SIMULATED) || cap(CapBit.SIMULATED_DATA)

    val distanceCm: Double? get() = sensors?.distanceMm?.takeIf { it != ProtocolDefs.Special.DISTANCE_NA }?.let { it / 10.0 }
    val currentMa: Int? get() = sensors?.currentMa?.takeIf { it != ProtocolDefs.Special.CURRENT_NA }
    val voltageV: Double? get() = sensors?.voltageMv?.takeIf { it != ProtocolDefs.Special.VOLTAGE_NA }?.let { it / 1000.0 }
    val servoAngle: Int? get() = sensors?.servoAngle?.takeIf { it != 255 }

    // ---------------------------------------------------------------- v1.1
    fun hw(bit: Int) = power?.let { it.hwFlags and bit != 0 } ?: false
    fun prot(bit: Int) = power?.let { it.protectionFlags and bit != 0 } ?: false
    val imuOk get() = imuAttitude?.status == SensorStatus.OK.code
    private fun imuVal(v: Int?, k: Double) = v?.takeIf { it != ProtocolDefs.Special.IMU_NA && imuOk }?.let { it / k }
    val rollDeg: Double? get() = imuVal(imuAttitude?.roll10, 10.0)
    val pitchDeg: Double? get() = imuVal(imuAttitude?.pitch10, 10.0)
    val yawDeg: Double? get() = imuVal(imuAttitude?.yaw10, 10.0)
    val imuTempC: Double? get() = imuVal(imuAttitude?.temp10, 10.0)
    val accelG: Triple<Double, Double, Double>? get() = imuMotion?.takeIf { imuOk && it.axMg != ProtocolDefs.Special.IMU_NA }
        ?.let { Triple(it.axMg / 1000.0, it.ayMg / 1000.0, it.azMg / 1000.0) }
    val gyroDps: Triple<Double, Double, Double>? get() = imuMotion?.takeIf { imuOk && it.gxDps10 != ProtocolDefs.Special.IMU_NA }
        ?.let { Triple(it.gxDps10 / 10.0, it.gyDps10 / 10.0, it.gzDps10 / 10.0) }
    val avgCurrentMa: Int? get() = power?.avgCurrentMa?.takeIf { it != ProtocolDefs.Special.CURRENT_NA }
    val peakCurrentMa: Int? get() = power?.peakCurrentMa?.takeIf { it != ProtocolDefs.Special.CURRENT_NA }
    val activeDtcCount get() = dtcs.values.count { it.status and DtcStatusBit.ACTIVE != 0 }

    /** Качество на измерване спрямо статуса на сензора и дали данните са симулирани. */
    fun quality(sensorStatus: Int?, hasValue: Boolean): DataQuality = when {
        sensorStatus == SensorStatus.NOT_CALIBRATED.code -> DataQuality.NOT_CALIBRATED
        !hasValue || sensorStatus == null || sensorStatus == SensorStatus.NOT_INSTALLED.code -> DataQuality.UNAVAILABLE
        simulatedData || hw(HwFlagBit.SIMULATED) -> DataQuality.SIMULATED
        else -> DataQuality.MEASURED
    }
}
