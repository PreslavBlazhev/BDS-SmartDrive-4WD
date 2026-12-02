package com.bulgariadigitalservices.smartdrive.transport

import com.bulgariadigitalservices.smartdrive.protocol.CapBit
import com.bulgariadigitalservices.smartdrive.protocol.Channel
import com.bulgariadigitalservices.smartdrive.protocol.Codec
import com.bulgariadigitalservices.smartdrive.protocol.Command
import com.bulgariadigitalservices.smartdrive.protocol.ConfigParams
import com.bulgariadigitalservices.smartdrive.protocol.DtcStatusBit
import com.bulgariadigitalservices.smartdrive.protocol.DeviceMessage
import com.bulgariadigitalservices.smartdrive.protocol.DeviceState
import com.bulgariadigitalservices.smartdrive.protocol.ErrorCode
import com.bulgariadigitalservices.smartdrive.protocol.FaultCode
import com.bulgariadigitalservices.smartdrive.protocol.HwProfile
import com.bulgariadigitalservices.smartdrive.protocol.MsgType
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import com.bulgariadigitalservices.smartdrive.protocol.SafetyEventCode
import com.bulgariadigitalservices.smartdrive.protocol.ScanAction
import com.bulgariadigitalservices.smartdrive.protocol.SensorStatus
import com.bulgariadigitalservices.smartdrive.protocol.StateFlagBit
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sign
import kotlin.math.sin

/**
 * Виртуален ESP32 за DEMO режима. Същата логика за безопасност като firmware
 * (lib/smartdrive_core) и симулатора (simulator/js/virtual-device.js), говори само с протоколни кадри.
 * ВСИЧКИ данни са симулирани (флаг SIMULATED в телеметрията).
 */
class VirtualDevice(private val out: (Channel, ByteArray) -> Unit, startMs: Long = 0) {

    // ----- 2D свят (за симулирано разстояние)
    var x = 0.8; var y = 1.3; var heading = 0.0
    private val roomW = 4.0
    private val roomH = 2.6
    private val obstacles = listOf(doubleArrayOf(2.6, 0.9, 0.35, 0.8), doubleArrayOf(1.4, 0.2, 0.3, 0.3))
    var batteryV = 6.0

    // ----- инжектирани аварии (за тестове и демонстрация)
    var linkDown = false
    var sensorFailure = false
    var motorFault = false
    var imuFailure = false
    var tiltPitchDeg = 0.0

    // ----- v1.1: IMU, ток, DTC (всичко симулирано)
    private val dtcs = linkedMapOf<Int, DeviceMessage.DtcEntry>()
    private val freezes = mutableMapOf<Int, DeviceMessage.FreezeFrame>()
    private var vReal = 0.0
    private var axG = 0.0
    private var gzDps = 0.0
    private var pitch = 0.0
    private var yaw = 0.0
    private var tImu = 0L
    private var tPower = 0L
    private var avgMa = 0.0
    private var imuLostSeen = false
    private var tiltStopSeen = false

    var state = DeviceState.BOOTING; private set
    var fault = FaultCode.NONE; private set
    private var now = startMs
    private var bootMs = startMs
    var connected = false; private set
    private var handshake = false
    private var haveSeq = false
    private var lastSeq = 0
    private var lastRx = startMs
    private var linkTimedOut = false
    private var cmdL = 0
    private var cmdR = 0
    private val target = DoubleArray(2)
    val out2 = DoubleArray(2)
    private val lastSign = IntArray(2)
    private val zeroSince = LongArray(2)
    private val dirWait = BooleanArray(2)
    private var enabled = false
    private var wdLast = 0L
    private var txSeq = 0
    private val settings = mutableMapOf<Int, Int>()
    private var rxOk = 0; private var rxRej = 0; private var wdTrips = 0; private var estops = 0; private var linkTo = 0
    private var lastError = 0
    private val usWin = ArrayDeque<Double>()
    private var usMedian = -1.0
    private var usLastValid = -1_000_000L
    private var usTimeouts = 0
    private var servoCur = 90.0
    private var servoTarget = 90
    private var scanning = false
    private var scanDir = 1
    private var scanPasses = 0
    private var settling = false
    private var settleStart = 0L
    private var pointTaken = false
    private var blocking = false
    private var warning = false
    private var tState = 0L; private var tSensors = 0L; private var tDiag = 0L; private var tUs = 0L
    private var lastDriveErr = -1_000L
    private var currentMa = 0.0
    private var peakMa = 0.0

    init { boot(startMs) }

    fun boot(at: Long) {
        now = at; bootMs = at
        ConfigParams.ALL.forEach { settings[it.id] = it.default }
        // Симулираният ACS712 е предварително конфигуриран (20A, нула 1667 mV) — данните са маркирани SIM.
        settings[ConfigParams.CURRENT_VARIANT] = 2
        settings[ConfigParams.CURRENT_ZERO_MV] = 1667
        state = DeviceState.DISARMED; fault = FaultCode.NONE
        connected = false; handshake = false; enabled = false
        cmdL = 0; cmdR = 0; target.fill(0.0); out2.fill(0.0)
        servoCur = cfg(ConfigParams.SERVO_CENTER).toDouble(); servoTarget = cfg(ConfigParams.SERVO_CENTER)
        scanning = false
    }

    private fun cfg(id: Int) = settings[id] ?: 0
    private val armed get() = state == DeviceState.ARMED || state == DeviceState.DRIVING || state == DeviceState.STOPPED

    // ----------------------------------------------------------------- output
    private fun emit(ch: Channel, m: DeviceMessage) {
        val bytes = Codec.encodeDevice(m, txSeq++)
        if (connected && !linkDown) out(ch, bytes)
    }
    private fun event(e: SafetyEventCode) = emit(Channel.EVENTS, DeviceMessage.SafetyEvent(e.code, state.code, fault.code))
    private fun ack(type: Int, seq: Int) = emit(Channel.EVENTS, DeviceMessage.Ack(type, seq, 0))
    private fun reject(type: Int, seq: Int, e: ErrorCode) {
        rxRej++; lastError = e.code
        if (type == MsgType.DRIVE) {
            if (now - lastDriveErr < 250) return
            lastDriveErr = now
        }
        emit(Channel.EVENTS, DeviceMessage.Error(type, seq, e.code))
    }

    // ----------------------------------------------------------------- BLE lifecycle
    fun clientConnected() {
        connected = true; handshake = false; haveSeq = false; lastRx = now; linkTimedOut = false
        if (state == DeviceState.DISARMED) state = DeviceState.CONNECTED
        event(SafetyEventCode.CLIENT_CONNECTED)
    }

    fun clientDisconnected() {
        connected = false; handshake = false; haveSeq = false
        scanning = false; servoTarget = cfg(ConfigParams.SERVO_CENTER)
        if (armed) { raiseDtc(1, false); disarm(DeviceState.DISARMED, SafetyEventCode.DISCONNECT_STOP) }
        else if (state == DeviceState.CONNECTED) state = DeviceState.DISARMED
    }

    fun receive(channel: Channel, bytes: ByteArray) {
        if (linkDown) return
        when (val d = Codec.decodeCommand(bytes)) {
            is Codec.DecodedCommand.Fail -> {
                rxRej++; lastError = d.error.code
                emit(Channel.EVENTS, DeviceMessage.Error(d.type, d.seq, d.error.code))
            }
            is Codec.DecodedCommand.Ok -> {
                lastRx = now; linkTimedOut = false
                val c = d.command
                val okCh = if (channel == Channel.DRIVE) c is Command.Drive || c == Command.Stop || c == Command.EmergencyStop || c == Command.Heartbeat
                else channel == Channel.SYSTEM && c !is Command.Drive
                if (!okCh && c != Command.EmergencyStop) return reject(c.type, d.seq, ErrorCode.WRONG_CHANNEL)
                rxOk++
                handle(c, d.seq)
            }
        }
    }

    private fun handle(c: Command, seq: Int) {
        when (c) {
            Command.EmergencyStop -> { if (state != DeviceState.EMERGENCY_STOP) raiseDtc(18, true); emergencyStop(); return ack(c.type, seq) }
            Command.Heartbeat -> return
            is Command.Hello -> {
                handshake = true; haveSeq = false
                if (armed) disarm(DeviceState.CONNECTED, SafetyEventCode.DISARMED)
                emit(Channel.DEVICE_INFO, DeviceMessage.DeviceInfo(ProtocolDefs.PROTOCOL_VERSION, 1, 0, 0, HwProfile.SIMULATION.code, capabilities(), 0xDE40_0001L))
                ack(c.type, seq); sendState(); sendSensors(); return
            }
            Command.GetStatus -> { sendState(); sendSensors(); sendDiag(); return ack(c.type, seq) }
            Command.Stop -> {
                if (armed) { cmdL = 0; cmdR = 0; state = DeviceState.STOPPED; event(SafetyEventCode.STOP_REQUESTED) }
                return ack(c.type, seq)
            }
            Command.Disarm -> { if (armed) disarm(DeviceState.CONNECTED, SafetyEventCode.DISARMED); return ack(c.type, seq) }
            else -> Unit
        }
        if (!handshake) return reject(c.type, seq, ErrorCode.NO_HELLO)
        when (c) {
            Command.Arm -> {
                if (state == DeviceState.EMERGENCY_STOP) return reject(c.type, seq, ErrorCode.ESTOP_LATCHED)
                if (state == DeviceState.FAULT) return reject(c.type, seq, ErrorCode.FAULT_ACTIVE)
                if (armed) return ack(c.type, seq)
                if (state != DeviceState.CONNECTED) return reject(c.type, seq, ErrorCode.INVALID_STATE)
                cmdL = 0; cmdR = 0; haveSeq = false; enabled = true; wdLast = now
                state = DeviceState.ARMED; event(SafetyEventCode.ARMED); ack(c.type, seq)
            }
            Command.ClearFault -> {
                if (state != DeviceState.EMERGENCY_STOP && state != DeviceState.FAULT) return reject(c.type, seq, ErrorCode.INVALID_STATE)
                if (state == DeviceState.FAULT && motorFault) return reject(c.type, seq, ErrorCode.FAULT_ACTIVE)
                fault = FaultCode.NONE
                state = if (connected) DeviceState.CONNECTED else DeviceState.DISARMED
                event(SafetyEventCode.FAULT_CLEARED); ack(c.type, seq)
            }
            is Command.GetConfiguration -> {
                if (c.param == ProtocolDefs.Special.PARAM_ALL) ConfigParams.ALL.forEach { sendConfig(it.id) }
                else if (settings.containsKey(c.param)) sendConfig(c.param)
                else return reject(c.type, seq, ErrorCode.UNKNOWN_PARAM)
                ack(c.type, seq)
            }
            is Command.SetConfiguration -> setConfig(c, seq)
            is Command.SetServoAngle -> {
                if (state == DeviceState.EMERGENCY_STOP) return reject(c.type, seq, ErrorCode.ESTOP_LATCHED)
                if (state == DeviceState.DRIVING) return reject(c.type, seq, ErrorCode.INVALID_STATE)
                if (scanning) return reject(c.type, seq, ErrorCode.SCAN_ACTIVE)
                if (c.angle !in cfg(ConfigParams.SERVO_MIN_ANGLE)..cfg(ConfigParams.SERVO_MAX_ANGLE)) return reject(c.type, seq, ErrorCode.OUT_OF_RANGE)
                servoTarget = c.angle; ack(c.type, seq)
            }
            is Command.SensorScan -> {
                if (c.action == ScanAction.START.code) {
                    if (state == DeviceState.EMERGENCY_STOP) return reject(c.type, seq, ErrorCode.ESTOP_LATCHED)
                    if (state == DeviceState.FAULT) return reject(c.type, seq, ErrorCode.FAULT_ACTIVE)
                    if (state == DeviceState.DRIVING || !idle() || cmdL != 0 || cmdR != 0) return reject(c.type, seq, ErrorCode.INVALID_STATE)
                    scanning = true; scanDir = 1; scanPasses = 0; settling = false; pointTaken = false
                    servoTarget = cfg(ConfigParams.SERVO_MIN_ANGLE)
                    event(SafetyEventCode.SCAN_STARTED)
                } else stopScan()
                ack(c.type, seq)
            }
            is Command.Drive -> drive(c, seq)
            Command.GetDtc -> { dtcs.keys.forEach { sendDtc(it) }; ack(c.type, seq) }
            Command.ClearDtc -> {
                if (armed) return reject(c.type, seq, ErrorCode.REQUIRES_DISARMED)
                dtcs.clear(); freezes.clear(); event(SafetyEventCode.DTC_CLEARED); ack(c.type, seq)
            }
            // Виртуален драйвер -> тестовете на изпълнителните механизми са хардуерно заключени.
            is Command.ActuatorTest -> reject(c.type, seq, ErrorCode.HARDWARE_LOCKED)
            else -> reject(c.type, seq, ErrorCode.UNKNOWN_TYPE)
        }
    }

    private fun drive(c: Command.Drive, seq: Int) {
        if (state == DeviceState.EMERGENCY_STOP) return reject(c.type, seq, ErrorCode.ESTOP_LATCHED)
        if (state == DeviceState.FAULT) return reject(c.type, seq, ErrorCode.FAULT_ACTIVE)
        if (!armed) return reject(c.type, seq, ErrorCode.NOT_ARMED)
        if (haveSeq && !Codec.seqIsNewer(lastSeq, seq)) return reject(c.type, seq, ErrorCode.STALE_SEQUENCE)
        haveSeq = true; lastSeq = seq; wdLast = now
        if (state == DeviceState.STOPPED) {
            if (c.left == 0 && c.right == 0) { state = DeviceState.ARMED; cmdL = 0; cmdR = 0; return }
            return reject(c.type, seq, ErrorCode.NEUTRAL_REQUIRED)
        }
        if (scanning && (c.left != 0 || c.right != 0)) stopScan()
        cmdL = c.left; cmdR = c.right
    }

    private fun setConfig(c: Command.SetConfiguration, seq: Int) {
        if (armed) return reject(c.type, seq, ErrorCode.REQUIRES_DISARMED)
        when (c.param) {
            ProtocolDefs.Special.ACTION_CALIBRATE_CURRENT_ZERO -> {
                settings[ConfigParams.CURRENT_ZERO_MV] = 1667
                sendConfig(ConfigParams.CURRENT_ZERO_MV); event(SafetyEventCode.CONFIG_CHANGED); return ack(c.type, seq)
            }
            ProtocolDefs.Special.ACTION_CALIBRATE_IMU -> {
                settings[ConfigParams.IMU_CALIBRATED] = 1; yaw = 0.0
                sendConfig(ConfigParams.IMU_CALIBRATED); event(SafetyEventCode.CONFIG_CHANGED); return ack(c.type, seq)
            }
            ProtocolDefs.Special.ACTION_FACTORY_RESET -> {
                ConfigParams.ALL.forEach { settings[it.id] = it.default; sendConfig(it.id) }
                event(SafetyEventCode.CONFIG_DEFAULTS_LOADED); return ack(c.type, seq)
            }
        }
        val spec = ConfigParams.byId(c.param) ?: return reject(c.type, seq, ErrorCode.UNKNOWN_PARAM)
        if (c.value !in spec.min..spec.max) return reject(c.type, seq, ErrorCode.OUT_OF_RANGE)
        val cand = settings.toMutableMap().also { it[c.param] = c.value }
        val valid = cand[10]!! > cand[9]!! && cand[11]!! < cand[13]!! && cand[13]!! < cand[12]!! && cand[14]!! < cand[15]!! &&
            cand[22]!! < cand[23]!! && cand[23]!! < cand[24]!! && cand[28]!! < cand[29]!!
        if (!valid) return reject(c.type, seq, ErrorCode.INVALID_COMBINATION)
        settings[c.param] = c.value
        sendConfig(c.param); event(SafetyEventCode.CONFIG_CHANGED); ack(c.type, seq)
    }

    private fun sendConfig(id: Int) = emit(Channel.CONFIGURATION, DeviceMessage.ConfigValue(id, cfg(id), 1))

    // ----------------------------------------------------------------- safety
    private fun emergencyStop() {
        cut(); cmdL = 0; cmdR = 0; if (scanning) stopScan(); if (state != DeviceState.EMERGENCY_STOP) estops++
        if (state != DeviceState.FAULT && state != DeviceState.BOOTING) state = DeviceState.EMERGENCY_STOP
        event(SafetyEventCode.EMERGENCY_STOP)
    }
    private fun disarm(to: DeviceState, e: SafetyEventCode) { cut(); cmdL = 0; cmdR = 0; state = to; event(e) }
    private fun cut() { target.fill(0.0); out2.fill(0.0); enabled = false; dirWait.fill(false) }
    private fun idle() = out2[0] == 0.0 && out2[1] == 0.0 && target[0] == 0.0 && target[1] == 0.0
    private fun stopScan() { scanning = false; servoTarget = cfg(ConfigParams.SERVO_CENTER); event(SafetyEventCode.SCAN_FINISHED) }

    private fun usStatus(): SensorStatus = when {
        usTimeouts >= 5 -> SensorStatus.TIMEOUT
        usMedian < 0 -> SensorStatus.WAITING
        now - usLastValid > 300 -> SensorStatus.STALE
        else -> SensorStatus.OK
    }
    private fun forward() = abs(servoCur.roundToInt() - cfg(ConfigParams.SERVO_CENTER)) <= 10 && servoCur.roundToInt() == servoTarget

    // ----------------------------------------------------------------- simulation
    fun tick(at: Long) {
        val dt = ((at - now).coerceAtLeast(0)).coerceAtMost(100) / 1000.0
        now = at
        if (motorFault && state != DeviceState.FAULT) {
            cut(); cmdL = 0; cmdR = 0; fault = FaultCode.MOTOR_DRIVER_FAULT; state = DeviceState.FAULT; event(SafetyEventCode.FAULT)
        }
        if (connected && !linkTimedOut && now - lastRx > ProtocolDefs.Timing.LINK_TIMEOUT_MS) {
            linkTimedOut = true; linkTo++
            if (armed) disarm(DeviceState.CONNECTED, SafetyEventCode.LINK_TIMEOUT) else event(SafetyEventCode.LINK_TIMEOUT)
        }
        if (armed && now - wdLast > cfg(ConfigParams.WATCHDOG_MS)) {
            wdTrips++; raiseDtc(2, false); disarm(DeviceState.CONNECTED, SafetyEventCode.WATCHDOG_TIMEOUT)
        }
        if (now - tUs >= 60) { tUs = now; usSample(if (sensorFailure) -1.0 else rangeCm((servoCur - cfg(ConfigParams.SERVO_CENTER)) * Math.PI / 180)) }

        if (armed) {
            if (state == DeviceState.STOPPED) { setTargets(0, 0); blocking = false; warning = false }
            else {
                var l = cmdL; var r = cmdR; var b = false; var w = false
                if (cfg(ConfigParams.OBSTACLE_PROTECTION) == 1 && l + r > 0) {
                    val fresh = usStatus() == SensorStatus.OK && forward()
                    if (!fresh || usMedian < cfg(ConfigParams.OBSTACLE_STOP_CM)) { l = min(l, 0); r = min(r, 0); b = true }
                    else if (usMedian < cfg(ConfigParams.OBSTACLE_WARN_CM)) { l = min(l, 50); r = min(r, 50); w = true }
                }
                if (b != blocking) event(if (b) SafetyEventCode.OBSTACLE_BLOCK else SafetyEventCode.OBSTACLE_CLEAR)
                blocking = b; warning = w
                setTargets(l, r)
            }
        } else { blocking = false; warning = false }

        servoStep(dt)
        motorStep(dt)
        worldStep(applied(0), applied(1), dt)
        currentMa = 120 + (abs(applied(0)) + abs(applied(1))) * 4
        peakMa = max(peakMa, currentMa)
        avgMa += 0.05 * (currentMa - avgMa)
        imuStep(dt)
        if (state == DeviceState.ARMED && !idle()) state = DeviceState.DRIVING
        else if (state == DeviceState.DRIVING && idle()) state = DeviceState.ARMED

        if (connected) {
            if (now - tState >= ProtocolDefs.Timing.TELEMETRY_INTERVAL_MS) sendState()
            if (now - tSensors >= ProtocolDefs.Timing.SENSOR_TELEMETRY_INTERVAL_MS) sendSensors()
            if (now - tDiag >= ProtocolDefs.Timing.DIAGNOSTICS_INTERVAL_MS) { tDiag = now; sendDiag() }
            if (now - tImu >= ProtocolDefs.Timing.IMU_TELEMETRY_INTERVAL_MS) sendImu()
            if (now - tPower >= ProtocolDefs.Timing.POWER_TELEMETRY_INTERVAL_MS) sendPower()
        }
    }

    private fun usSample(cm: Double) {
        if (cm < 0) { usTimeouts++; return }
        usTimeouts = 0
        if (cm < 2 || cm > 400) return
        usWin.addLast(cm); if (usWin.size > 5) usWin.removeFirst()
        val s = usWin.sorted()
        usMedian = if (s.size % 2 == 1) s[s.size / 2] else (s[s.size / 2 - 1] + s[s.size / 2]) / 2
        usLastValid = now
    }

    private fun servoStep(dt: Double) {
        val prev = servoTarget
        val step = 180 * dt
        servoCur = if (servoCur < servoTarget) min(servoTarget.toDouble(), servoCur + step) else max(servoTarget.toDouble(), servoCur - step)
        if (scanning) {
            if (servoCur.roundToInt() != servoTarget) settling = false
            else if (!settling) { settling = true; pointTaken = false; settleStart = now }
            else {
                val fresh = usStatus() == SensorStatus.OK && usLastValid >= settleStart + 125
                if (!pointTaken && now - settleStart >= 250 && fresh) {
                    pointTaken = true
                    emit(Channel.TELEMETRY, DeviceMessage.RadarPoint(servoCur.roundToInt(), (usMedian * 10).roundToInt(), SensorStatus.OK.code))
                } else if (pointTaken || now - settleStart >= 750) {
                    var next = servoTarget + scanDir * 15
                    if (next > cfg(ConfigParams.SERVO_MAX_ANGLE) || next < cfg(ConfigParams.SERVO_MIN_ANGLE)) {
                        scanPasses++
                        if (scanPasses >= 2) { stopScan(); next = servoTarget } else { scanDir = -scanDir; next = servoTarget + scanDir * 15 }
                    }
                    if (scanning) servoTarget = next.coerceIn(cfg(ConfigParams.SERVO_MIN_ANGLE), cfg(ConfigParams.SERVO_MAX_ANGLE))
                    settling = false
                }
            }
        }
        if (servoTarget != prev) { usWin.clear(); usMedian = -1.0; usTimeouts = 0 }
    }

    private fun setTargets(l: Int, r: Int) {
        val maxS = cfg(ConfigParams.MAX_SPEED); val trim = cfg(ConfigParams.TRIM)
        var lv = l.coerceIn(-100, 100) * maxS / 100.0
        var rv = r.coerceIn(-100, 100) * maxS / 100.0
        if (trim > 0) rv *= (100 - trim) / 100.0
        if (trim < 0) lv *= (100 + trim) / 100.0
        target[0] = lv; target[1] = rv
    }

    private fun motorStep(dt: Double) {
        if (!enabled) { out2.fill(0.0); return }
        val acc = cfg(ConfigParams.ACCEL_RATE); val dec = cfg(ConfigParams.DECEL_RATE); val delay = cfg(ConfigParams.DIRECTION_DELAY_MS)
        for (i in 0..1) {
            var o = out2[i]; val t = target[i]
            val ts = sign(t).toInt(); val os = sign(o).toInt()
            if (os != 0 && ts != 0 && ts != os) {
                o = if (abs(o) <= dec * dt) 0.0 else o - os * dec * dt
                if (o == 0.0) { lastSign[i] = os; zeroSince[i] = now }
                dirWait[i] = true
            } else if (os == 0) {
                if (ts == 0) dirWait[i] = false
                else if (lastSign[i] != 0 && ts != lastSign[i] && now - zeroSince[i] < delay) dirWait[i] = true
                else { dirWait[i] = false; o = if (abs(t) <= acc * dt) t else ts * acc * dt }
            } else {
                dirWait[i] = false
                val up = abs(t) > abs(o); val st = (if (up) acc else dec) * dt; val diff = t - o
                o = if (abs(diff) <= st) t else o + sign(diff) * st
                if (o == 0.0) { lastSign[i] = os; zeroSince[i] = now }
            }
            out2[i] = o
        }
    }

    private fun applied(i: Int): Double {
        val o = out2[i]; val m = cfg(ConfigParams.MIN_EFFECTIVE)
        return if (abs(o) < 0.5) 0.0 else sign(o) * (m + abs(o) * (100 - m) / 100)
    }

    private fun blocked(px: Double, py: Double): Boolean {
        if (px < 0.07 || px > roomW - 0.07 || py < 0.07 || py > roomH - 0.07) return true
        return obstacles.any { px > it[0] && px < it[0] + it[2] && py > it[1] && py < it[1] + it[3] }
    }

    private fun worldStep(lp: Double, rp: Double, dt: Double) {
        val vl = lp / 100 * 0.6; val vr = rp / 100 * 0.6
        val v = (vl + vr) / 2; val w = (vr - vl) / 0.13 * 0.5  // приплъзване при skid steering
        heading += w * dt
        val nx = x + v * cos(heading) * dt; val ny = y + v * sin(heading) * dt
        if (!blocked(nx, ny)) { x = nx; y = ny }
        batteryV = max(4.4, batteryV - (0.0004 + (abs(lp) + abs(rp)) / 200 * 0.004) * dt)
    }

    fun rangeCm(offsetRad: Double): Double {
        val a = heading + offsetRad; val dx = cos(a); val dy = sin(a)
        val sx = x + dx * 0.09; val sy = y + dy * 0.09
        var d = 0.02
        while (d < 4.0) { if (blocked(sx + dx * d, sy + dy * d)) return d * 100; d += 0.005 }
        return -1.0
    }

    private fun capabilities() = CapBit.SIMULATED_DATA or CapBit.BRAKE_MODE or CapBit.ULTRASONIC or CapBit.SERVO or
        CapBit.CURRENT_SENSOR or CapBit.VOLTAGE_SENSOR or CapBit.IMU

    // ----------------------------------------------------------------- v1.1
    private fun raiseDtc(id: Int, active: Boolean = true) {
        val old = dtcs[id]
        if (old == null) {
            freezes[id] = DeviceMessage.FreezeFrame(id, (now - bootMs) / 1000, state.code, out2[0].roundToInt(), out2[1].roundToInt(),
                if (usStatus() == SensorStatus.OK) usMedian.roundToInt() else 0xFFFF, currentMa.roundToInt(), 0, pitch.roundToInt().coerceIn(-126, 126))
            event(SafetyEventCode.DTC_SET)
        }
        val st = (if (active) DtcStatusBit.ACTIVE else 0) or DtcStatusBit.LATCHED or DtcStatusBit.HAS_FREEZE_FRAME
        dtcs[id] = DeviceMessage.DtcEntry(id, st, min(255, (old?.count ?: 0) + 1), old?.firstS ?: ((now - bootMs) / 1000), (now - bootMs) / 1000)
        sendDtc(id)
    }

    private fun sendDtc(id: Int) {
        dtcs[id]?.let { emit(Channel.EVENTS, it) }
        freezes[id]?.let { emit(Channel.EVENTS, it) }
    }

    private fun imuStep(dt: Double) {
        val vCmd = (applied(0) + applied(1)) / 200 * 0.6
        val v = vReal + (vCmd - vReal) * min(1.0, dt / 0.15)
        axG = if (dt > 0) (v - vReal) / dt / 9.81 else 0.0
        vReal = v
        gzDps = (applied(1) - applied(0)) / 100 * 0.6 / 0.13 * 0.5 * 57.3
        yaw += gzDps * dt
        if (yaw > 180) yaw -= 360
        if (yaw < -180) yaw += 360
        pitch += (tiltPitchDeg - pitch) * min(1.0, dt * 4)
        val lost = imuFailure
        if (lost && !imuLostSeen) {
            raiseDtc(12)
            if (cfg(ConfigParams.IMU_PROTECTION) == 1 && armed) disarm(DeviceState.CONNECTED, SafetyEventCode.IMU_LOST) else event(SafetyEventCode.IMU_LOST)
        }
        imuLostSeen = lost
        if (lost) return
        val ts = abs(pitch) >= cfg(ConfigParams.IMU_TILT_STOP_DEG)
        if (ts && !tiltStopSeen) {
            raiseDtc(13)
            if (cfg(ConfigParams.IMU_PROTECTION) == 1 && armed) { emergencyStop() } else event(SafetyEventCode.TILT_STOP)
        }
        tiltStopSeen = ts
    }

    private fun sendImu() {
        tImu = now
        val ok = !imuFailure
        val na = ProtocolDefs.Special.IMU_NA
        val st = if (ok) SensorStatus.OK.code else SensorStatus.SENSOR_FAULT.code
        val p = Math.toRadians(pitch)
        fun v(x: Double) = if (ok) x.roundToInt().coerceIn(-32000, 32000) else na
        emit(Channel.TELEMETRY, DeviceMessage.ImuMotion(v((axG - sin(p)) * 1000), v(0.0), v(cos(p) * 1000), v(0.0), v(0.0), v(gzDps * 10), st))
        var fl = com.bulgariadigitalservices.smartdrive.protocol.ImuFlagBit.YAW_RELATIVE
        if (abs(pitch) >= cfg(ConfigParams.IMU_TILT_WARN_DEG)) fl = fl or com.bulgariadigitalservices.smartdrive.protocol.ImuFlagBit.TILT_WARNING
        if (cfg(ConfigParams.IMU_CALIBRATED) == 1) fl = fl or com.bulgariadigitalservices.smartdrive.protocol.ImuFlagBit.CALIBRATED
        emit(Channel.TELEMETRY, DeviceMessage.ImuAttitude(v(0.0), v(pitch * 10), v(yaw * 10), v(275.0), st, if (ok) fl else 0))
    }

    private fun sendPower() {
        tPower = now
        var hw = com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit.MOTORS_LOCKED or
            com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit.SIMULATED or com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit.IMU_INSTALLED or
            com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit.CURRENT_CALIBRATED
        if (cfg(ConfigParams.IMU_CALIBRATED) == 1) hw = hw or com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit.IMU_CALIBRATED
        var pf = 0
        if (cfg(ConfigParams.OBSTACLE_PROTECTION) == 1) pf = pf or com.bulgariadigitalservices.smartdrive.protocol.ProtFlagBit.OBSTACLE_ACTIVE
        if (cfg(ConfigParams.IMU_PROTECTION) == 1 && !imuFailure) pf = pf or com.bulgariadigitalservices.smartdrive.protocol.ProtFlagBit.IMU_PROTECTION_ACTIVE
        emit(Channel.TELEMETRY, DeviceMessage.Power(avgMa.roundToInt(), peakMa.roundToInt(), SensorStatus.OK.code, (batteryV * 1000).roundToInt(),
            hw, com.bulgariadigitalservices.smartdrive.protocol.DriverStatus.VIRTUAL.code, dtcs.size, pf))
    }

    private fun sendState() {
        tState = now
        var f = StateFlagBit.SIMULATED
        if (handshake) f = f or StateFlagBit.HANDSHAKE_OK
        if (cfg(ConfigParams.OBSTACLE_PROTECTION) == 1) f = f or StateFlagBit.OBSTACLE_PROTECTION
        if (blocking) f = f or StateFlagBit.OBSTACLE_BLOCKING
        if (warning) f = f or StateFlagBit.OBSTACLE_WARNING
        if (scanning) f = f or StateFlagBit.SCAN_ACTIVE
        if (dirWait[0] || dirWait[1]) f = f or StateFlagBit.DIRECTION_CHANGE
        emit(Channel.TELEMETRY, DeviceMessage.TelemetryState(
            state.code, fault.code, cmdL, cmdR, out2[0].roundToInt().coerceIn(-100, 100), out2[1].roundToInt().coerceIn(-100, 100),
            cfg(ConfigParams.MAX_SPEED), f, (now - bootMs) / 1000,
        ))
    }

    private fun sendSensors() {
        tSensors = now
        var st = usStatus()
        var dist = ProtocolDefs.Special.DISTANCE_NA
        if (st == SensorStatus.OK && usMedian > 0) { dist = (usMedian * 10).roundToInt(); if (!forward()) st = SensorStatus.NOT_FORWARD }
        val curOk = cfg(ConfigParams.CURRENT_VARIANT) != 0 && cfg(ConfigParams.CURRENT_ZERO_MV) != 0
        emit(Channel.TELEMETRY, DeviceMessage.TelemetrySensors(
            distanceMm = dist, distanceStatus = st.code, servoAngle = servoCur.roundToInt(),
            currentMa = if (curOk) currentMa.roundToInt() else ProtocolDefs.Special.CURRENT_NA,
            currentStatus = if (curOk) SensorStatus.OK.code else SensorStatus.NOT_CALIBRATED.code,
            voltageMv = (batteryV * 1000).roundToInt(),
            peakCurrentMa = if (curOk) peakMa.roundToInt() else ProtocolDefs.Special.CURRENT_NA,
            distanceAgeMs = if (usLastValid > 0) min(65535L, now - usLastValid).toInt() else 65535,
        ))
    }

    private fun sendDiag() = emit(Channel.TELEMETRY, DeviceMessage.Diagnostics(
        min(rxOk, 65535), min(rxRej, 65535), min(wdTrips, 65535), min(estops, 65535), min(linkTo, 255), lastError, fault.code,
    ))

    @Suppress("unused")
    fun distanceToStart() = hypot(x - 0.8, y - 1.3)
}
