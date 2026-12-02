package com.bulgariadigitalservices.smartdrive.protocol

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** T34 / T35 / T17 / T18 — същите вектори като firmware (C++) и симулатора (JS). */
class CodecTest {

    @Test fun crcCheckValue() {
        assertEquals(0xF4, Codec.crc8("123456789".toByteArray()))
    }

    private fun f(v: ValidVector, name: String) = v.fields.first { it.first == name }.second.toInt()

    @Test fun T34_validVectorsEncodeAndDecode() {
        for (v in ProtocolVectors.valid) {
            val bytes = Codec.fromHex(v.hex)
            assertEquals(v.desc, ProtocolDefs.frameLength(v.type), bytes.size)
            assertTrue(v.desc, bytes.size <= 20)
            if (v.type < 0x80) {
                val d = Codec.decodeCommand(bytes)
                assertTrue(v.desc, d is Codec.DecodedCommand.Ok)
                d as Codec.DecodedCommand.Ok
                assertEquals(v.seq, d.seq)
                assertEquals(v.desc, v.hex, Codec.toHex(Codec.encode(d.command, v.seq)))
                if (d.command is Command.Drive) {
                    assertEquals(f(v, "left"), d.command.left)
                    assertEquals(f(v, "right"), d.command.right)
                }
            } else {
                val d = Codec.decodeDeviceFrame(bytes)
                assertTrue(v.desc, d is Codec.Decoded.Ok)
                d as Codec.Decoded.Ok
                assertEquals(v.desc, v.hex, Codec.toHex(Codec.encodeDevice(d.message, v.seq)))
                when (val m = d.message) {
                    is DeviceMessage.TelemetryState -> { assertEquals(f(v, "leftCmd"), m.leftCmd); assertEquals(123456L, m.uptimeS) }
                    is DeviceMessage.TelemetrySensors -> { assertEquals(-350, m.currentMa); assertEquals(1234, m.distanceMm) }
                    is DeviceMessage.DeviceInfo -> assertEquals(0xA1B2C3D4L, m.deviceId)
                    else -> Unit
                }
            }
        }
    }

    @Test fun T17_T18_invalidVectorsRejected() {
        for (v in ProtocolVectors.invalid) {
            val d = Codec.decodeCommand(Codec.fromHex(v.hex))
            assertTrue(v.desc, d is Codec.DecodedCommand.Fail)
            assertEquals(v.desc, v.expectedError, (d as Codec.DecodedCommand.Fail).error.code)
        }
    }

    @Test fun T35_sequenceRollover() {
        for (v in ProtocolVectors.sequence) assertEquals("${v.last}->${v.incoming}", v.isNewer, Codec.seqIsNewer(v.last, v.incoming))
    }

    @Test fun criticalCommandsFitMinimumAttPayload() {
        listOf(MsgType.EMERGENCY_STOP, MsgType.STOP, MsgType.DRIVE, MsgType.ARM, MsgType.DISARM).forEach {
            assertTrue(ProtocolDefs.frameLength(it) <= 20)
        }
    }

    @Test fun driveRoutesToDriveCharacteristic() {
        assertEquals(Channel.DRIVE, Command.Drive(1, 1).channel)
        assertEquals(Channel.DRIVE, Command.EmergencyStop.channel)
        assertEquals(Channel.SYSTEM, Command.Arm.channel)
    }
}
