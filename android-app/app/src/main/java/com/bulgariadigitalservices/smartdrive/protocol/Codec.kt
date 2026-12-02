package com.bulgariadigitalservices.smartdrive.protocol

/**
 * Кодек за протокола BDS SmartDrive (v1). Формат: [ver u8][type u8][seq u16 LE][payload][crc8].
 * Спецификация: protocol/protocol.json, docs/13_SYSTEM_ARCHITECTURE_BG.md.
 */
object Codec {

    fun crc8(data: ByteArray, len: Int = data.size): Int {
        var crc = 0
        for (i in 0 until len) {
            crc = crc xor (data[i].toInt() and 0xFF)
            repeat(8) {
                crc = if (crc and 0x80 != 0) ((crc shl 1) xor 0x07) and 0xFF else (crc shl 1) and 0xFF
            }
        }
        return crc
    }

    /** RFC 1982 serial arithmetic върху u16. */
    fun seqIsNewer(last: Int, incoming: Int): Boolean {
        val diff = (incoming - last) and 0xFFFF
        return diff != 0 && diff < 0x8000
    }

    private class Writer(type: Int, seq: Int, version: Int) {
        val out = ByteArray(ProtocolDefs.frameLength(type))
        var pos = 0
        init {
            require(out.isNotEmpty()) { "unknown message type $type" }
            u8(version); u8(type); u16(seq)
        }
        fun u8(v: Int) = apply { out[pos++] = (v and 0xFF).toByte() }
        fun i8(v: Int) = u8(v)
        fun u16(v: Int) = apply { u8(v); u8(v shr 8) }
        fun i16(v: Int) = u16(v)
        fun u32(v: Long) = apply { u16((v and 0xFFFF).toInt()); u16(((v shr 16) and 0xFFFF).toInt()) }
        fun finish(): ByteArray {
            check(pos == out.size - 1) { "payload size mismatch" }
            out[pos] = crc8(out, pos).toByte()
            return out
        }
    }

    // ------------------------------------------------------------------ app -> device
    fun encode(cmd: Command, seq: Int, version: Int = ProtocolDefs.PROTOCOL_VERSION): ByteArray {
        val w = Writer(cmd.type, seq and 0xFFFF, version)
        when (cmd) {
            is Command.Hello -> w.u8(cmd.clientKind)
            is Command.GetConfiguration -> w.u8(cmd.param)
            is Command.SetConfiguration -> w.u8(cmd.param).i16(cmd.value)
            is Command.SetServoAngle -> w.u8(cmd.angle)
            is Command.SensorScan -> w.u8(cmd.action)
            is Command.ActuatorTest -> w.u8(cmd.test).i8(cmd.value)
            is Command.Drive -> {
                require(cmd.left in -100..100 && cmd.right in -100..100) { "speed out of range" }
                w.i8(cmd.left).i8(cmd.right).u8(cmd.flags)
            }
            else -> Unit
        }
        return w.finish()
    }

    // ------------------------------------------------------------------ device -> app
    sealed class Decoded {
        data class Ok(val seq: Int, val message: DeviceMessage) : Decoded()
        data class Fail(val error: ErrorCode, val type: Int = -1, val seq: Int = -1) : Decoded()
    }

    fun decodeDeviceFrame(b: ByteArray): Decoded {
        if (b.size < 5 || b.size > ProtocolDefs.MAX_FRAME_SIZE) return Decoded.Fail(ErrorCode.BAD_LENGTH)
        val version = b[0].toInt() and 0xFF
        val type = b[1].toInt() and 0xFF
        val seq = u16(b, 2)
        if (version != ProtocolDefs.PROTOCOL_VERSION) return Decoded.Fail(ErrorCode.UNSUPPORTED_VERSION, type, seq)
        val expected = ProtocolDefs.frameLength(type)
        if (expected == 0 || type < 0x80) {
            return if (crc8(b, b.size - 1) != (b.last().toInt() and 0xFF)) Decoded.Fail(ErrorCode.BAD_CRC, type, seq)
            else Decoded.Fail(ErrorCode.UNKNOWN_TYPE, type, seq)
        }
        if (b.size != expected) return Decoded.Fail(ErrorCode.BAD_LENGTH, type, seq)
        if (crc8(b, b.size - 1) != (b.last().toInt() and 0xFF)) return Decoded.Fail(ErrorCode.BAD_CRC, type, seq)
        val p = 4
        val msg: DeviceMessage = when (type) {
            MsgType.TELEMETRY_STATE -> DeviceMessage.TelemetryState(
                state = u8(b, p), fault = u8(b, p + 1), leftCmd = i8(b, p + 2), rightCmd = i8(b, p + 3),
                leftOut = i8(b, p + 4), rightOut = i8(b, p + 5), maxSpeed = u8(b, p + 6), flags = u8(b, p + 7),
                uptimeS = u32(b, p + 8),
            )
            MsgType.TELEMETRY_SENSORS -> DeviceMessage.TelemetrySensors(
                distanceMm = u16(b, p), distanceStatus = u8(b, p + 2), servoAngle = u8(b, p + 3),
                currentMa = i16(b, p + 4), currentStatus = u8(b, p + 6), voltageMv = u16(b, p + 7),
                peakCurrentMa = i16(b, p + 9), distanceAgeMs = u16(b, p + 11),
            )
            MsgType.RADAR_POINT -> DeviceMessage.RadarPoint(u8(b, p), u16(b, p + 1), u8(b, p + 3))
            MsgType.DIAGNOSTICS -> DeviceMessage.Diagnostics(
                u16(b, p), u16(b, p + 2), u16(b, p + 4), u16(b, p + 6), u8(b, p + 8), u8(b, p + 9), u8(b, p + 10),
            )
            MsgType.DEVICE_INFO -> DeviceMessage.DeviceInfo(
                u8(b, p), u8(b, p + 1), u8(b, p + 2), u8(b, p + 3), u8(b, p + 4), u8(b, p + 5), u32(b, p + 6),
            )
            MsgType.CONFIG_VALUE -> DeviceMessage.ConfigValue(u8(b, p), i16(b, p + 1), u8(b, p + 3))
            MsgType.ACK -> DeviceMessage.Ack(u8(b, p), u16(b, p + 1), u8(b, p + 3))
            MsgType.ERROR -> DeviceMessage.Error(u8(b, p), u16(b, p + 1), u8(b, p + 3))
            MsgType.SAFETY_EVENT -> DeviceMessage.SafetyEvent(u8(b, p), u8(b, p + 1), u8(b, p + 2))
            MsgType.IMU_MOTION -> DeviceMessage.ImuMotion(
                i16(b, p), i16(b, p + 2), i16(b, p + 4), i16(b, p + 6), i16(b, p + 8), i16(b, p + 10), u8(b, p + 12),
            )
            MsgType.IMU_ATTITUDE -> DeviceMessage.ImuAttitude(i16(b, p), i16(b, p + 2), i16(b, p + 4), i16(b, p + 6), u8(b, p + 8), u8(b, p + 9))
            MsgType.TELEMETRY_POWER -> DeviceMessage.Power(
                i16(b, p), i16(b, p + 2), u8(b, p + 4), u16(b, p + 5), u8(b, p + 7), u8(b, p + 8), u8(b, p + 9), u8(b, p + 10),
            )
            MsgType.DTC_ENTRY -> DeviceMessage.DtcEntry(u8(b, p), u8(b, p + 1), u8(b, p + 2), u32(b, p + 3), u32(b, p + 7))
            MsgType.FREEZE_FRAME -> DeviceMessage.FreezeFrame(
                u8(b, p), u32(b, p + 1), u8(b, p + 5), i8(b, p + 6), i8(b, p + 7), u16(b, p + 8), i16(b, p + 10), i8(b, p + 12), i8(b, p + 13),
            )
            else -> return Decoded.Fail(ErrorCode.UNKNOWN_TYPE, type, seq)
        }
        return Decoded.Ok(seq, msg)
    }

    /** Декодиране на команда (използва се от Demo устройството и тестовете). */
    sealed class DecodedCommand {
        data class Ok(val seq: Int, val command: Command) : DecodedCommand()
        data class Fail(val error: ErrorCode, val type: Int = 0, val seq: Int = 0) : DecodedCommand()
    }

    fun decodeCommand(b: ByteArray): DecodedCommand {
        if (b.size < 5 || b.size > ProtocolDefs.MAX_FRAME_SIZE) return DecodedCommand.Fail(ErrorCode.BAD_LENGTH)
        val version = u8(b, 0)
        val type = u8(b, 1)
        val seq = u16(b, 2)
        if (version != ProtocolDefs.PROTOCOL_VERSION) return DecodedCommand.Fail(ErrorCode.UNSUPPORTED_VERSION, type, seq)
        val expected = ProtocolDefs.frameLength(type)
        if (expected == 0 || type >= 0x80) {
            return if (crc8(b, b.size - 1) != u8(b, b.size - 1)) DecodedCommand.Fail(ErrorCode.BAD_CRC, type, seq)
            else DecodedCommand.Fail(ErrorCode.UNKNOWN_TYPE, type, seq)
        }
        if (b.size != expected) return DecodedCommand.Fail(ErrorCode.BAD_LENGTH, type, seq)
        if (crc8(b, b.size - 1) != u8(b, b.size - 1)) return DecodedCommand.Fail(ErrorCode.BAD_CRC, type, seq)
        val p = 4
        val cmd: Command = when (type) {
            MsgType.HELLO -> Command.Hello(u8(b, p))
            MsgType.ARM -> Command.Arm
            MsgType.DISARM -> Command.Disarm
            MsgType.STOP -> Command.Stop
            MsgType.EMERGENCY_STOP -> Command.EmergencyStop
            MsgType.HEARTBEAT -> Command.Heartbeat
            MsgType.GET_STATUS -> Command.GetStatus
            MsgType.GET_CONFIGURATION -> Command.GetConfiguration(u8(b, p))
            MsgType.SET_CONFIGURATION -> Command.SetConfiguration(u8(b, p), i16(b, p + 1))
            MsgType.CLEAR_FAULT -> Command.ClearFault
            MsgType.SET_SERVO_ANGLE -> {
                val a = u8(b, p)
                if (a > 180) return DecodedCommand.Fail(ErrorCode.OUT_OF_RANGE, type, seq)
                Command.SetServoAngle(a)
            }
            MsgType.SENSOR_SCAN -> {
                val a = u8(b, p)
                if (a > ScanAction.CENTER.code) return DecodedCommand.Fail(ErrorCode.OUT_OF_RANGE, type, seq)
                Command.SensorScan(a)
            }
            MsgType.GET_DTC -> Command.GetDtc
            MsgType.CLEAR_DTC -> Command.ClearDtc
            MsgType.ACTUATOR_TEST -> {
                val t = u8(b, p)
                val v = i8(b, p + 1)
                if (t !in 1..4 || v !in -100..100) return DecodedCommand.Fail(ErrorCode.OUT_OF_RANGE, type, seq)
                Command.ActuatorTest(t, v)
            }
            MsgType.DRIVE -> {
                val l = i8(b, p)
                val r = i8(b, p + 1)
                val f = u8(b, p + 2)
                if (l !in -100..100 || r !in -100..100 || f and DriveFlagBit.BRAKE_ON_ZERO.inv() != 0) {
                    return DecodedCommand.Fail(ErrorCode.OUT_OF_RANGE, type, seq)
                }
                Command.Drive(l, r, f)
            }
            else -> return DecodedCommand.Fail(ErrorCode.UNKNOWN_TYPE, type, seq)
        }
        return DecodedCommand.Ok(seq, cmd)
    }

    /** Кодиране на device -> app кадри (Demo устройство и тестове). */
    fun encodeDevice(msg: DeviceMessage, seq: Int): ByteArray {
        val w = Writer(msg.type, seq and 0xFFFF, ProtocolDefs.PROTOCOL_VERSION)
        when (msg) {
            is DeviceMessage.TelemetryState -> w.u8(msg.state).u8(msg.fault).i8(msg.leftCmd).i8(msg.rightCmd)
                .i8(msg.leftOut).i8(msg.rightOut).u8(msg.maxSpeed).u8(msg.flags).u32(msg.uptimeS)
            is DeviceMessage.TelemetrySensors -> w.u16(msg.distanceMm).u8(msg.distanceStatus).u8(msg.servoAngle)
                .i16(msg.currentMa).u8(msg.currentStatus).u16(msg.voltageMv).i16(msg.peakCurrentMa).u16(msg.distanceAgeMs)
            is DeviceMessage.RadarPoint -> w.u8(msg.angle).u16(msg.distanceMm).u8(msg.status)
            is DeviceMessage.Diagnostics -> w.u16(msg.rxOk).u16(msg.rxRejected).u16(msg.watchdogTrips)
                .u16(msg.estopCount).u8(msg.linkTimeouts).u8(msg.lastError).u8(msg.lastFault)
            is DeviceMessage.DeviceInfo -> w.u8(msg.protocolVersion).u8(msg.fwMajor).u8(msg.fwMinor).u8(msg.fwPatch)
                .u8(msg.hwProfile).u8(msg.capabilities).u32(msg.deviceId)
            is DeviceMessage.ConfigValue -> w.u8(msg.param).i16(msg.value).u8(msg.flags)
            is DeviceMessage.Ack -> w.u8(msg.refType).u16(msg.refSeq).u8(msg.code)
            is DeviceMessage.Error -> w.u8(msg.refType).u16(msg.refSeq).u8(msg.code)
            is DeviceMessage.SafetyEvent -> w.u8(msg.event).u8(msg.state).u8(msg.fault)
            is DeviceMessage.ImuMotion -> w.i16(msg.axMg).i16(msg.ayMg).i16(msg.azMg).i16(msg.gxDps10).i16(msg.gyDps10).i16(msg.gzDps10).u8(msg.status)
            is DeviceMessage.ImuAttitude -> w.i16(msg.roll10).i16(msg.pitch10).i16(msg.yaw10).i16(msg.temp10).u8(msg.status).u8(msg.flags)
            is DeviceMessage.Power -> w.i16(msg.avgCurrentMa).i16(msg.peakCurrentMa).u8(msg.currentStatus).u16(msg.voltageMv)
                .u8(msg.hwFlags).u8(msg.driverStatus).u8(msg.dtcCount).u8(msg.protectionFlags)
            is DeviceMessage.DtcEntry -> w.u8(msg.dtc).u8(msg.status).u8(msg.count).u32(msg.firstS).u32(msg.lastS)
            is DeviceMessage.FreezeFrame -> w.u8(msg.dtc).u32(msg.uptimeS).u8(msg.state).i8(msg.leftOut).i8(msg.rightOut)
                .u16(msg.distanceCm).i16(msg.currentMa).i8(msg.rollDeg).i8(msg.pitchDeg)
        }
        return w.finish()
    }

    private fun u8(b: ByteArray, i: Int) = b[i].toInt() and 0xFF
    private fun i8(b: ByteArray, i: Int) = b[i].toInt()
    private fun u16(b: ByteArray, i: Int) = u8(b, i) or (u8(b, i + 1) shl 8)
    private fun i16(b: ByteArray, i: Int) = u16(b, i).toShort().toInt()
    private fun u32(b: ByteArray, i: Int): Long = u16(b, i).toLong() or (u16(b, i + 2).toLong() shl 16)

    fun toHex(b: ByteArray) = b.joinToString("") { "%02X".format(it.toInt() and 0xFF) }
    fun fromHex(h: String) = ByteArray(h.length / 2) { h.substring(it * 2, it * 2 + 2).toInt(16).toByte() }
}

sealed class Command(val type: Int) {
    data class Hello(val clientKind: Int = ClientKind.ANDROID.code) : Command(MsgType.HELLO)
    data object Arm : Command(MsgType.ARM)
    data object Disarm : Command(MsgType.DISARM)
    data object Stop : Command(MsgType.STOP)
    data object EmergencyStop : Command(MsgType.EMERGENCY_STOP)
    data object Heartbeat : Command(MsgType.HEARTBEAT)
    data object GetStatus : Command(MsgType.GET_STATUS)
    data class GetConfiguration(val param: Int) : Command(MsgType.GET_CONFIGURATION)
    data class SetConfiguration(val param: Int, val value: Int) : Command(MsgType.SET_CONFIGURATION)
    data object ClearFault : Command(MsgType.CLEAR_FAULT)
    data class SetServoAngle(val angle: Int) : Command(MsgType.SET_SERVO_ANGLE)
    data class SensorScan(val action: Int) : Command(MsgType.SENSOR_SCAN)
    data class Drive(val left: Int, val right: Int, val flags: Int = 0) : Command(MsgType.DRIVE)
    data object GetDtc : Command(MsgType.GET_DTC)
    data object ClearDtc : Command(MsgType.CLEAR_DTC)
    data class ActuatorTest(val test: Int, val value: Int) : Command(MsgType.ACTUATOR_TEST)

    /** Командите за движение отиват по DRIVE характеристиката (write without response). */
    val channel: Channel
        get() = when (this) {
            is Drive, Stop, EmergencyStop, Heartbeat -> Channel.DRIVE
            else -> Channel.SYSTEM
        }
}

sealed class DeviceMessage(val type: Int) {
    data class TelemetryState(
        val state: Int, val fault: Int, val leftCmd: Int, val rightCmd: Int, val leftOut: Int, val rightOut: Int,
        val maxSpeed: Int, val flags: Int, val uptimeS: Long,
    ) : DeviceMessage(MsgType.TELEMETRY_STATE)

    data class TelemetrySensors(
        val distanceMm: Int, val distanceStatus: Int, val servoAngle: Int, val currentMa: Int, val currentStatus: Int,
        val voltageMv: Int, val peakCurrentMa: Int, val distanceAgeMs: Int,
    ) : DeviceMessage(MsgType.TELEMETRY_SENSORS)

    data class RadarPoint(val angle: Int, val distanceMm: Int, val status: Int) : DeviceMessage(MsgType.RADAR_POINT)
    data class Diagnostics(
        val rxOk: Int, val rxRejected: Int, val watchdogTrips: Int, val estopCount: Int, val linkTimeouts: Int,
        val lastError: Int, val lastFault: Int,
    ) : DeviceMessage(MsgType.DIAGNOSTICS)

    data class DeviceInfo(
        val protocolVersion: Int, val fwMajor: Int, val fwMinor: Int, val fwPatch: Int, val hwProfile: Int,
        val capabilities: Int, val deviceId: Long,
    ) : DeviceMessage(MsgType.DEVICE_INFO)

    data class ConfigValue(val param: Int, val value: Int, val flags: Int) : DeviceMessage(MsgType.CONFIG_VALUE)
    data class Ack(val refType: Int, val refSeq: Int, val code: Int) : DeviceMessage(MsgType.ACK)
    data class Error(val refType: Int, val refSeq: Int, val code: Int) : DeviceMessage(MsgType.ERROR)
    data class SafetyEvent(val event: Int, val state: Int, val fault: Int) : DeviceMessage(MsgType.SAFETY_EVENT)
    data class ImuMotion(
        val axMg: Int, val ayMg: Int, val azMg: Int, val gxDps10: Int, val gyDps10: Int, val gzDps10: Int, val status: Int,
    ) : DeviceMessage(MsgType.IMU_MOTION)
    data class ImuAttitude(val roll10: Int, val pitch10: Int, val yaw10: Int, val temp10: Int, val status: Int, val flags: Int) :
        DeviceMessage(MsgType.IMU_ATTITUDE)
    data class Power(
        val avgCurrentMa: Int, val peakCurrentMa: Int, val currentStatus: Int, val voltageMv: Int, val hwFlags: Int,
        val driverStatus: Int, val dtcCount: Int, val protectionFlags: Int,
    ) : DeviceMessage(MsgType.TELEMETRY_POWER)
    data class DtcEntry(val dtc: Int, val status: Int, val count: Int, val firstS: Long, val lastS: Long) : DeviceMessage(MsgType.DTC_ENTRY)
    data class FreezeFrame(
        val dtc: Int, val uptimeS: Long, val state: Int, val leftOut: Int, val rightOut: Int, val distanceCm: Int,
        val currentMa: Int, val rollDeg: Int, val pitchDeg: Int,
    ) : DeviceMessage(MsgType.FREEZE_FRAME)
}
