package com.bulgariadigitalservices.smartdrive.domain

import com.bulgariadigitalservices.smartdrive.protocol.Channel
import com.bulgariadigitalservices.smartdrive.protocol.Codec
import com.bulgariadigitalservices.smartdrive.protocol.ConfigParams
import com.bulgariadigitalservices.smartdrive.protocol.DeviceMessage
import com.bulgariadigitalservices.smartdrive.protocol.DeviceState
import com.bulgariadigitalservices.smartdrive.protocol.Dtcs
import com.bulgariadigitalservices.smartdrive.protocol.ErrorCode
import com.bulgariadigitalservices.smartdrive.protocol.HwFlagBit
import com.bulgariadigitalservices.smartdrive.protocol.MsgType
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import com.bulgariadigitalservices.smartdrive.protocol.SafetyEventCode
import com.bulgariadigitalservices.smartdrive.protocol.SensorStatus
import com.bulgariadigitalservices.smartdrive.transport.DemoTransport
import com.bulgariadigitalservices.smartdrive.transport.IncomingFrame
import com.bulgariadigitalservices.smartdrive.transport.ScannedDevice
import com.bulgariadigitalservices.smartdrive.transport.TransportKind
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.test.TestScope
import kotlinx.coroutines.test.advanceTimeBy
import kotlinx.coroutines.test.runCurrent
import kotlinx.coroutines.test.runTest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** v1.1: Live Data, DTC, Freeze Frame, Actuator Tests, качество на данните, история на събитията. */
@OptIn(ExperimentalCoroutinesApi::class)
class V11Test {

    private class Rig(scope: TestScope) {
        val fake = FakeBleTransport()
        var demo: DemoTransport? = null
        val c = SmartDriveController(scope.backgroundScope, { scope.testScheduler.currentTime }) { kind ->
            when (kind) {
                TransportKind.BLE -> fake
                TransportKind.DEMO -> DemoTransport(scope.backgroundScope) { scope.testScheduler.currentTime }.also { demo = it }
            }
        }
        fun connectDemo() {
            c.useTransport(TransportKind.DEMO)
            c.startScan()
            c.connect(demo!!.scanResults.value.first())
        }
        fun connectFake() = fake.connect(ScannedDevice("AA:BB", "BDS-SmartDrive-4WD", -50, true))
        suspend fun push(m: DeviceMessage, ch: Channel = Channel.TELEMETRY) = fake.incoming.emit(IncomingFrame(ch, Codec.encodeDevice(m, 1), 0))
    }

    private fun TestScope.settle(ms: Long = 300) { advanceTimeBy(ms); runCurrent() }

    @Test fun dataQualityClassification() {
        val real = VehicleUiState()
        assertEquals(DataQuality.UNAVAILABLE, real.quality(SensorStatus.NOT_INSTALLED.code, false))
        assertEquals(DataQuality.UNAVAILABLE, real.quality(null, false))
        assertEquals(DataQuality.NOT_CALIBRATED, real.quality(SensorStatus.NOT_CALIBRATED.code, false))
        assertEquals(DataQuality.MEASURED, real.quality(SensorStatus.OK.code, true))
        val demo = VehicleUiState(transport = TransportKind.DEMO)
        assertEquals(DataQuality.SIMULATED, demo.quality(SensorStatus.OK.code, true))
        // Реален транспорт, но устройството съобщава симулирани данни (SIMULATION профил на ESP32)
        val simFw = VehicleUiState(power = DeviceMessage.Power(0, 0, 1, 0xFFFF, HwFlagBit.SIMULATED, 0, 0, 0))
        assertEquals(DataQuality.SIMULATED, simFw.quality(SensorStatus.OK.code, true))
    }

    @Test fun liveDataFromRealFramesWithNaHandling() = runTest {
        val r = Rig(this)
        r.connectFake(); settle()
        r.push(DeviceMessage.ImuMotion(ProtocolDefs.Special.IMU_NA, 0, 0, 0, 0, 0, SensorStatus.STALE.code))
        r.push(DeviceMessage.ImuAttitude(ProtocolDefs.Special.IMU_NA, 0, 0, 0, SensorStatus.STALE.code, 0))
        settle()
        assertNull(r.c.state.value.rollDeg)  // остаряло -> N/A, не нула
        assertNull(r.c.state.value.accelG)
        r.push(DeviceMessage.ImuMotion(10, -20, 998, 5, 0, -120, SensorStatus.OK.code))
        r.push(DeviceMessage.ImuAttitude(-35, 125, 900, 285, SensorStatus.OK.code, 0x40))
        r.push(DeviceMessage.Power(640, 1450, SensorStatus.OK.code, 0xFFFF, HwFlagBit.MOTORS_LOCKED, 3, 1, 0))
        settle()
        val s = r.c.state.value
        assertEquals(-3.5, s.rollDeg!!, 0.01)
        assertEquals(12.5, s.pitchDeg!!, 0.01)
        assertEquals(28.5, s.imuTempC!!, 0.01)
        assertEquals(0.998, s.accelG!!.third, 0.001)
        assertEquals(640, s.avgCurrentMa)
        assertTrue(s.hw(HwFlagBit.MOTORS_LOCKED))
        assertEquals(DataQuality.MEASURED, s.quality(s.imuAttitude?.status, s.rollDeg != null))
        assertNull(s.voltageV)
        assertEquals(1, s.currentHistory.size)
    }

    @Test fun dtcAndFreezeFrameParsing() = runTest {
        val r = Rig(this)
        r.connectFake(); settle()
        r.push(DeviceMessage.DtcEntry(13, 0x07, 2, 10, 40), Channel.EVENTS)
        r.push(DeviceMessage.FreezeFrame(13, 10, DeviceState.DRIVING.code, 55, -10, 87, 900, -3, 41), Channel.EVENTS)
        settle()
        val s = r.c.state.value
        assertEquals(1, s.dtcs.size)
        assertEquals(1, s.activeDtcCount)
        assertEquals(41, s.freezeFrames[13]!!.pitchDeg)
        assertEquals("C0301", Dtcs.byId(13)!!.code)
        assertTrue(r.c.clearDtc())
        assertTrue(r.fake.sent.any { (it[1].toInt() and 0xFF) == MsgType.CLEAR_DTC })
        assertTrue(r.c.state.value.dtcs.isEmpty())
    }

    @Test fun getDtcIsRequestedOnConnect() = runTest {
        val r = Rig(this)
        r.connectFake(); settle()
        assertTrue(r.fake.sent.any { (it[1].toInt() and 0xFF) == MsgType.GET_DTC })
    }

    @Test fun demoProducesImuPowerAndDtcAfterEstop() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle(600)
        var s = r.c.state.value
        assertNotNull(s.rollDeg)
        assertEquals(DataQuality.SIMULATED, s.quality(s.imuAttitude?.status, true))
        assertTrue(s.hw(HwFlagBit.SIMULATED))
        r.c.arm(); settle()
        r.c.emergencyStop(); settle()
        s = r.c.state.value
        assertTrue(s.dtcs.containsKey(18))           // B0400 аварийно спиране от потребителя
        assertNotNull(s.freezeFrames[18])
        assertTrue(s.events.any { it.event == SafetyEventCode.EMERGENCY_STOP.code })
    }

    @Test fun actuatorTestsRejectedAsHardwareLocked() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle()
        r.c.arm(); settle()
        r.c.actuatorTest(3, 30); settle()
        assertEquals(ErrorCode.HARDWARE_LOCKED.code, r.c.state.value.lastActuatorResult)
        assertEquals(0.0, r.demo!!.device.out2[0], 0.001)
    }

    @Test fun demoTiltStopAndImuLossProtections() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle()
        r.c.arm(); settle()
        r.c.press(DriveControl.LEFT_FWD); r.c.press(DriveControl.RIGHT_FWD); settle(500)
        r.demo!!.device.tiltPitchDeg = 50.0
        settle(1500)
        assertEquals(DeviceState.EMERGENCY_STOP, r.c.state.value.deviceState)
        assertTrue(r.c.state.value.dtcs.containsKey(13))
        r.c.clearFault(); settle()
        r.demo!!.device.tiltPitchDeg = 0.0; settle(1500)
        r.c.arm(); settle()
        r.demo!!.device.imuFailure = true; settle(300)
        assertFalse(r.c.state.value.isArmed)
        assertTrue(r.c.state.value.dtcs.containsKey(12))
    }

    @Test fun clearDtcRefusedLocallyWhileArmed() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle()
        r.c.arm(); settle()
        assertFalse(r.c.clearDtc())
    }

    @Test fun newConfigParamsAreKnownAndValidatedLocally() = runTest {
        assertNotNull(ConfigParams.byId(ConfigParams.IMU_TILT_STOP_DEG))
        val r = Rig(this)
        r.connectDemo(); settle()
        assertFalse(r.c.setConfig(ConfigParams.IMU_TILT_STOP_DEG, 500))  // извън обхват
        assertTrue(r.c.setConfig(ConfigParams.IMU_TILT_STOP_DEG, 40)); settle()
        assertEquals(40, r.c.state.value.config[ConfigParams.IMU_TILT_STOP_DEG])
    }
}
