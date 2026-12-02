package com.bulgariadigitalservices.smartdrive.domain

import com.bulgariadigitalservices.smartdrive.protocol.Codec
import com.bulgariadigitalservices.smartdrive.protocol.Command
import com.bulgariadigitalservices.smartdrive.protocol.ConfigParams
import com.bulgariadigitalservices.smartdrive.protocol.DeviceMessage
import com.bulgariadigitalservices.smartdrive.protocol.ErrorCode
import com.bulgariadigitalservices.smartdrive.protocol.MsgType
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import com.bulgariadigitalservices.smartdrive.protocol.SafetyEventCode
import com.bulgariadigitalservices.smartdrive.protocol.ScanAction
import com.bulgariadigitalservices.smartdrive.protocol.SensorStatus
import com.bulgariadigitalservices.smartdrive.transport.IncomingFrame
import com.bulgariadigitalservices.smartdrive.transport.LinkState
import com.bulgariadigitalservices.smartdrive.transport.ScannedDevice
import com.bulgariadigitalservices.smartdrive.transport.SmartDriveTransport
import com.bulgariadigitalservices.smartdrive.transport.TransportKind
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch

/**
 * Сесия към количката: HELLO -> конфигурация -> (ARM от потребителя) -> DRIVE на всеки 50 ms.
 *
 * Правила за безопасност в приложението (firmware watchdog остава последната защита):
 *  - никога не се прави автоматичен ARM (и след reconnect);
 *  - DRIVE се изпраща само докато устройството е ARMED и телеметрията е актуална;
 *  - background / заключен екран / отменен pointer -> STOP и спиране на DRIVE;
 *  - EMERGENCY_STOP се изпраща с приоритет по двата канала.
 */
class SmartDriveController(
    private val scope: CoroutineScope,
    private val clock: () -> Long,
    private val transportFactory: (TransportKind) -> SmartDriveTransport,
) {
    private val _state = MutableStateFlow(VehicleUiState())
    val state: StateFlow<VehicleUiState> = _state

    val input = DriveInputModel()
    var transport: SmartDriveTransport = transportFactory(TransportKind.BLE)
        private set

    private var jobs = mutableListOf<Job>()
    private var loopJob: Job? = null
    private var seq = 1
    private var lastHeartbeat = 0L
    private var connectedAt = 0L
    private var armAckAt: Long? = null

    init {
        attach(transport)
        startLoop()
    }

    // ------------------------------------------------------------------ transport
    fun useTransport(kind: TransportKind) {
        if (transport.kind == kind) return
        input.releaseAll()
        jobs.forEach { it.cancel() }
        jobs.clear()
        transport.close()
        transport = transportFactory(kind)
        _state.value = VehicleUiState(transport = kind, speedPercent = _state.value.speedPercent)
        attach(transport)
        log(LogEntry.Level.INFO, if (kind == TransportKind.DEMO) "DEMO режим (симулация)" else "BLE режим")
    }

    private fun attach(t: SmartDriveTransport) {
        _state.update { it.copy(transport = t.kind) }
        // Редът е важен: първо абонамент за входящите кадри, после за връзката — иначе отговорът
        // на HELLO може да пристигне преди да има абонат и SharedFlow ще го изпусне.
        jobs += scope.launch { t.incoming.collect { onFrame(it) } }
        jobs += scope.launch { t.scanResults.collect { list -> _state.update { it.copy(scan = list) } } }
        jobs += scope.launch { t.linkState.collect { onLink(it) } }
    }

    fun startScan() = transport.startScan()
    fun stopScan() = transport.stopScan()
    fun connect(d: ScannedDevice) = transport.connect(d)
    fun disconnect() {
        input.releaseAll()
        if (_state.value.isArmed) sendCommand(Command.Disarm)
        transport.disconnect()
    }

    private fun onLink(link: LinkState) {
        val wasConnected = _state.value.connected
        _state.update { it.copy(link = link) }
        if (link is LinkState.Connected && !wasConnected) {
            seq = 1
            connectedAt = clock()
            armAckAt = null
            input.releaseAll()
            _state.update {
                it.copy(telemetry = null, sensors = null, diagnostics = null, deviceInfo = null, lastTelemetryAtMs = null,
                    protocol = com.bulgariadigitalservices.smartdrive.domain.ProtocolCompat.UNKNOWN, radar = emptyMap(),
                    imuMotion = null, imuAttitude = null, power = null, dtcs = emptyMap(), freezeFrames = emptyMap(),
                    currentHistory = emptyList(),
                    driveSuspended = false, lastDeviceError = null, telemetryStale = false)
            }
            log(LogEntry.Level.INFO, "Свързан: ${link.deviceName} (MTU ${link.mtu})")
            sendCommand(Command.Hello())
            sendCommand(Command.GetConfiguration(ProtocolDefs.Special.PARAM_ALL))
            sendCommand(Command.GetDtc)
        } else if (!link.isConnected && wasConnected) {
            input.releaseAll()
            armAckAt = null
            _state.update { it.copy(telemetry = null, commanded = SideCommands.ZERO) }
            log(LogEntry.Level.WARN, "Връзката е прекъсната — моторите се спират от firmware")
        }
        if (link is LinkState.Failed) log(LogEntry.Level.ERROR, "BLE: ${link.error} ${link.detail}")
    }

    // ------------------------------------------------------------------ RX
    private fun onFrame(f: IncomingFrame) {
        when (val d = Codec.decodeDeviceFrame(f.bytes)) {
            is Codec.Decoded.Fail -> {
                _state.update { it.copy(counters = it.counters.copy(rxInvalid = it.counters.rxInvalid + 1)) }
                if (d.error == ErrorCode.UNSUPPORTED_VERSION) {
                    _state.update { it.copy(protocol = ProtocolCompat.MISMATCH) }
                }
                log(LogEntry.Level.ERROR, "Невалиден кадър: ${d.error}")
            }
            is Codec.Decoded.Ok -> handle(d.message, f.atMs)
        }
    }

    private fun handle(m: DeviceMessage, at: Long) {
        _state.update { it.copy(counters = it.counters.copy(rxFrames = it.counters.rxFrames + 1)) }
        when (m) {
            is DeviceMessage.TelemetryState -> _state.update {
                it.copy(telemetry = m, lastTelemetryAtMs = clock(), telemetryStale = false)
            }
            is DeviceMessage.TelemetrySensors -> _state.update { it.copy(sensors = m) }
            is DeviceMessage.Diagnostics -> _state.update { it.copy(diagnostics = m) }
            is DeviceMessage.DeviceInfo -> {
                val compat = if (m.protocolVersion == ProtocolDefs.PROTOCOL_VERSION) ProtocolCompat.OK else ProtocolCompat.MISMATCH
                _state.update { it.copy(deviceInfo = m, protocol = compat) }
                log(LogEntry.Level.RX, "Устройство: fw ${m.fwMajor}.${m.fwMinor}.${m.fwPatch}, протокол v${m.protocolVersion}")
                if (compat == ProtocolCompat.MISMATCH) log(LogEntry.Level.ERROR, "Несъвместима версия на протокола")
            }
            is DeviceMessage.ConfigValue -> _state.update { it.copy(config = it.config + (m.param to m.value)) }
            is DeviceMessage.RadarPoint -> _state.update {
                val cm = m.distanceMm.takeIf { d -> d != ProtocolDefs.Special.DISTANCE_NA && m.status == SensorStatus.OK.code }?.div(10.0)
                it.copy(radar = it.radar + (m.angle to RadarSample(m.angle, cm, at)))
            }
            is DeviceMessage.ImuMotion -> _state.update { it.copy(imuMotion = m) }
            is DeviceMessage.ImuAttitude -> _state.update { it.copy(imuAttitude = m) }
            is DeviceMessage.Power -> _state.update {
                val hist = if (m.avgCurrentMa != ProtocolDefs.Special.CURRENT_NA) (it.currentHistory + CurrentPoint(clock(), m.avgCurrentMa)).takeLast(240)
                else it.currentHistory
                it.copy(power = m, currentHistory = hist)
            }
            is DeviceMessage.DtcEntry -> _state.update { it.copy(dtcs = it.dtcs + (m.dtc to m)) }
            is DeviceMessage.FreezeFrame -> _state.update { it.copy(freezeFrames = it.freezeFrames + (m.dtc to m)) }
            is DeviceMessage.Ack -> {
                if (m.refType == MsgType.ACTUATOR_TEST) _state.update { it.copy(lastActuatorResult = 0) }
                if (m.refType == MsgType.ARM) armAckAt = clock()
                if (m.refType != MsgType.HEARTBEAT) log(LogEntry.Level.RX, "ACK ${MsgType.name(m.refType)}")
            }
            is DeviceMessage.Error -> {
                val e = ErrorCode.of(m.code)
                if (e == ErrorCode.UNSUPPORTED_VERSION) _state.update { it.copy(protocol = ProtocolCompat.MISMATCH) }
                if (m.refType == MsgType.ACTUATOR_TEST) _state.update { it.copy(lastActuatorResult = m.code) }
                _state.update { it.copy(lastDeviceError = m.code, counters = it.counters.copy(deviceErrors = it.counters.deviceErrors + 1)) }
                log(LogEntry.Level.WARN, "Отказ: ${MsgType.name(m.refType)} -> ${e ?: m.code}")
            }
            is DeviceMessage.SafetyEvent -> {
                val e = SafetyEventCode.of(m.event)
                if (e == SafetyEventCode.EMERGENCY_STOP || e == SafetyEventCode.WATCHDOG_TIMEOUT || e == SafetyEventCode.DISARMED ||
                    e == SafetyEventCode.FAULT || e == SafetyEventCode.LINK_TIMEOUT) {
                    armAckAt = null
                }
                _state.update {
                    it.copy(lastEvent = m.event, counters = it.counters.copy(safetyEvents = it.counters.safetyEvents + 1),
                        events = (it.events + EventRecord(clock(), m.event, m.state)).takeLast(300))
                }
                log(if (e == SafetyEventCode.EMERGENCY_STOP || e == SafetyEventCode.FAULT || e == SafetyEventCode.WATCHDOG_TIMEOUT) LogEntry.Level.WARN else LogEntry.Level.INFO,
                    "Събитие: ${e ?: m.event}")
            }
        }
    }

    // ------------------------------------------------------------------ TX
    private fun sendCommand(c: Command, priority: Boolean = false): Boolean {
        val bytes = Codec.encode(c, seq)
        seq = (seq + 1) and 0xFFFF
        val ok = transport.send(c.channel, bytes, priority)
        _state.update {
            val cn = it.counters
            it.copy(counters = if (c is Command.Drive) cn.copy(txDrive = cn.txDrive + 1) else cn.copy(txOther = cn.txOther + 1))
        }
        if (c !is Command.Drive && c != Command.Heartbeat) log(LogEntry.Level.TX, MsgType.name(c.type) + if (!ok) " (не е изпратено)" else "")
        return ok
    }

    fun arm(): Boolean {
        val s = _state.value
        if (!s.connected || s.protocol != ProtocolCompat.OK) return false
        input.releaseAll()
        return sendCommand(Command.Arm)
    }

    fun disarm() {
        input.releaseAll()
        armAckAt = null
        sendCommand(Command.Disarm)
    }

    fun stop() {
        input.releaseAll()
        sendCommand(Command.Stop, priority = true)
    }

    fun emergencyStop() {
        input.releaseAll()
        armAckAt = null
        // По двата канала: DRIVE (без потвърждение, най-бързо) и SYSTEM (с потвърждение).
        sendCommand(Command.EmergencyStop, priority = true)
        val bytes = Codec.encode(Command.EmergencyStop, seq)
        seq = (seq + 1) and 0xFFFF
        transport.send(com.bulgariadigitalservices.smartdrive.protocol.Channel.SYSTEM, bytes, priority = true)
    }

    fun clearFault() = sendCommand(Command.ClearFault)
    fun requestStatus() = sendCommand(Command.GetStatus)
    fun refreshConfig() = sendCommand(Command.GetConfiguration(ProtocolDefs.Special.PARAM_ALL))
    fun setServoAngle(angle: Int) = sendCommand(Command.SetServoAngle(angle.coerceIn(0, 180)))
    fun startScan(action: ScanAction) {
        if (action == ScanAction.START) _state.update { it.copy(radar = emptyMap()) }
        sendCommand(Command.SensorScan(action.code))
    }

    /** false = отказано локално (въоръжено или невалидна стойност). Firmware проверява отново. */
    fun setConfig(param: Int, value: Int): Boolean {
        if (_state.value.isArmed) {
            log(LogEntry.Level.WARN, "Настройките се променят само в DISARMED")
            return false
        }
        val spec = ConfigParams.byId(param)
        if (spec != null && value !in spec.min..spec.max) return false
        return sendCommand(Command.SetConfiguration(param, value))
    }

    fun readDtc() {
        _state.update { it.copy(dtcs = emptyMap(), freezeFrames = emptyMap()) }
        sendCommand(Command.GetDtc)
    }

    fun clearDtc(): Boolean {
        if (_state.value.isArmed) return false
        sendCommand(Command.ClearDtc)
        _state.update { it.copy(dtcs = emptyMap(), freezeFrames = emptyMap()) }
        return true
    }

    /** Actuator tests: firmware ги отказва (HARDWARE_LOCKED), освен ако не са изрично отключени при компилация. */
    fun actuatorTest(test: Int, value: Int) {
        _state.update { it.copy(lastActuatorResult = null) }
        sendCommand(Command.ActuatorTest(test, value.coerceIn(-100, 100)))
    }

    fun calibrateImu() = sendCommand(Command.SetConfiguration(ProtocolDefs.Special.ACTION_CALIBRATE_IMU, 1))

    fun calibrateCurrentZero() = sendCommand(Command.SetConfiguration(ProtocolDefs.Special.ACTION_CALIBRATE_CURRENT_ZERO, 1))
    fun factoryReset() = sendCommand(Command.SetConfiguration(ProtocolDefs.Special.ACTION_FACTORY_RESET, 1))

    fun setSpeed(percent: Int) = _state.update { it.copy(speedPercent = percent.coerceIn(0, 100)) }

    // ------------------------------------------------------------------ вход и жизнен цикъл
    fun press(c: DriveControl) = input.press(c)
    fun release(c: DriveControl) = input.release(c)
    fun stopSide(left: Boolean) = input.stopSide(left)

    /** Отменен pointer / загубен фокус / напускане на екрана за управление. */
    fun cancelInputs(reason: String) {
        val wasActive = input.active().isNotEmpty()
        input.releaseAll()
        if (_state.value.isArmed && wasActive) {
            sendCommand(Command.Stop, priority = true)
            log(LogEntry.Level.WARN, "STOP: $reason")
        }
    }

    /** Приложението отива във фонов режим или екранът се заключва. */
    fun onAppBackground() {
        input.releaseAll()
        _state.update { it.copy(driveSuspended = true) }
        if (_state.value.connected && _state.value.isArmed) {
            sendCommand(Command.Stop, priority = true)
            sendCommand(Command.Disarm)
            log(LogEntry.Level.WARN, "Фонов режим: STOP + DISARM")
        }
    }

    fun onAppForeground() {
        input.releaseAll()
        _state.update { it.copy(driveSuspended = false) }
    }

    // ------------------------------------------------------------------ periodic loop
    private fun startLoop() {
        loopJob?.cancel()
        loopJob = scope.launch {
            while (isActive) {
                tickLoop()
                delay(ProtocolDefs.Timing.DRIVE_INTERVAL_MS)
            }
        }
    }

    internal fun tickLoop() {
        val s = _state.value
        val now = clock()
        if (!s.connected) {
            if (!s.commanded.isZero) _state.update { it.copy(commanded = SideCommands.ZERO) }
            return
        }
        val ref = s.lastTelemetryAtMs ?: connectedAt
        val stale = now - ref > ProtocolDefs.Timing.TELEMETRY_STALE_MS
        if (stale != s.telemetryStale) {
            _state.update { it.copy(telemetryStale = stale) }
            if (stale) log(LogEntry.Level.WARN, "Телеметрията е остаряла — DRIVE командите са спрени")
        }
        val armedKnown = s.isArmed || (armAckAt?.let { now - it < 500 } ?: false)
        val mayDrive = armedKnown && !stale && !s.driveSuspended && s.protocol == ProtocolCompat.OK && !s.isEstop && !s.isFault
        val cmd = if (mayDrive) input.commands(s.speedPercent) else SideCommands.ZERO
        if (cmd != s.commanded) _state.update { it.copy(commanded = cmd) }
        if (mayDrive) {
            sendCommand(Command.Drive(cmd.left, cmd.right))
        }
        if (now - lastHeartbeat >= ProtocolDefs.Timing.HEARTBEAT_INTERVAL_MS) {
            lastHeartbeat = now
            sendCommand(Command.Heartbeat)
        }
    }

    private fun log(level: LogEntry.Level, text: String) {
        _state.update { it.copy(logs = (it.logs + LogEntry(clock(), level, text)).takeLast(200)) }
    }

    fun close() {
        loopJob?.cancel()
        jobs.forEach { it.cancel() }
        transport.close()
    }
}
