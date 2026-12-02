package com.bulgariadigitalservices.smartdrive.domain

import com.bulgariadigitalservices.smartdrive.protocol.Channel
import com.bulgariadigitalservices.smartdrive.protocol.Codec
import com.bulgariadigitalservices.smartdrive.protocol.DeviceMessage
import com.bulgariadigitalservices.smartdrive.protocol.DeviceState
import com.bulgariadigitalservices.smartdrive.protocol.MsgType
import com.bulgariadigitalservices.smartdrive.transport.DemoTransport
import com.bulgariadigitalservices.smartdrive.transport.IncomingFrame
import com.bulgariadigitalservices.smartdrive.transport.LinkState
import com.bulgariadigitalservices.smartdrive.transport.ScannedDevice
import com.bulgariadigitalservices.smartdrive.transport.SmartDriveTransport
import com.bulgariadigitalservices.smartdrive.transport.TransportKind
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.test.TestScope
import kotlinx.coroutines.test.advanceTimeBy
import kotlinx.coroutines.test.runCurrent
import kotlinx.coroutines.test.runTest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** Фалшив BLE транспорт (без Android) — записва изпратените кадри. */
class FakeBleTransport : SmartDriveTransport {
    override val kind = TransportKind.BLE
    override val linkState = MutableStateFlow<LinkState>(LinkState.Idle)
    override val scanResults = MutableStateFlow<List<ScannedDevice>>(emptyList())
    override val incoming = MutableSharedFlow<IncomingFrame>(extraBufferCapacity = 64)
    val sent = mutableListOf<ByteArray>()
    override fun startScan() = Unit
    override fun stopScan() = Unit
    override fun connect(device: ScannedDevice) { linkState.value = LinkState.Connected(device.name, 23) }
    override fun disconnect() { linkState.value = LinkState.Idle }
    override fun send(channel: Channel, bytes: ByteArray, priority: Boolean): Boolean { sent += bytes; return true }
    override fun close() = Unit
}

@OptIn(ExperimentalCoroutinesApi::class)
class SmartDriveControllerTest {

    private class Rig(scope: TestScope) {
        val fake = FakeBleTransport()
        var demo: DemoTransport? = null
        val c = SmartDriveController(scope.backgroundScope, { scope.testScheduler.currentTime }) { kind ->
            when (kind) {
                TransportKind.BLE -> fake
                TransportKind.DEMO -> DemoTransport(scope.backgroundScope) { scope.testScheduler.currentTime }.also { demo = it }
            }
        }
        val device get() = demo!!.device
        fun connectDemo() {
            c.useTransport(TransportKind.DEMO)
            c.startScan()
            c.connect(demo!!.scanResults.value.first())
        }
    }

    private fun TestScope.settle(ms: Long = 300) { advanceTimeBy(ms); runCurrent() }

    @Test fun T02_T23_connectDoesNotArmAutomatically() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle()
        val s = r.c.state.value
        assertEquals(ProtocolCompat.OK, s.protocol)
        assertEquals(DeviceState.CONNECTED, s.deviceState)
        assertFalse(s.isArmed)
        assertTrue(s.config.isNotEmpty())
    }

    @Test fun T04_T09_armAndDriveForward() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle()
        assertTrue(r.c.arm()); settle()
        assertEquals(DeviceState.ARMED, r.c.state.value.deviceState)
        r.c.press(DriveControl.LEFT_FWD); r.c.press(DriveControl.RIGHT_FWD)
        settle(1500)
        assertEquals(DeviceState.DRIVING, r.c.state.value.deviceState)
        assertTrue(r.device.out2[0] > 10 && r.device.out2[1] > 10)
    }

    @Test fun T24_appBackgroundStopsAndStopsSendingDrive() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle(); r.c.arm(); settle()
        r.c.press(DriveControl.LEFT_FWD); settle(800)
        r.c.onAppBackground(); settle(100)
        val sentAfter = r.c.state.value.counters.txDrive
        settle(1000)
        assertEquals(sentAfter, r.c.state.value.counters.txDrive)
        assertFalse(r.c.state.value.isArmed)
        assertEquals(0.0, r.device.out2[0], 0.001)
    }

    @Test fun T25_pointerCancellationSendsStop() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle(); r.c.arm(); settle()
        r.c.press(DriveControl.LEFT_FWD); r.c.press(DriveControl.RIGHT_REV); settle(800)
        r.c.cancelInputs("test"); settle(1000)
        assertEquals(SideCommands.ZERO, r.c.state.value.commanded)
        assertEquals(0.0, r.device.out2[0], 0.001)
        assertEquals(0.0, r.device.out2[1], 0.001)
        assertTrue(r.c.state.value.logs.any { it.text.contains("STOP") })
    }

    @Test fun T19_T36_staleTelemetryStopsDriveAndWatchdogStopsDevice() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle(); r.c.arm(); settle()
        r.c.press(DriveControl.LEFT_FWD); settle(800)
        r.device.linkDown = true  // кадрите вече не преминават
        settle(1500)
        assertTrue(r.c.state.value.telemetryStale)
        val sent = r.c.state.value.counters.txDrive
        settle(500)
        assertEquals(sent, r.c.state.value.counters.txDrive)
        assertEquals(0.0, r.device.out2[0], 0.001)           // firmware watchdog (виртуален)
        assertEquals(DeviceState.CONNECTED, r.device.state)
    }

    @Test fun T20_linkLossDisarmsDevice() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle(); r.c.arm(); settle()
        r.c.press(DriveControl.RIGHT_FWD); settle(800)
        r.demo!!.simulateLinkLoss(); settle()
        assertFalse(r.c.state.value.connected)
        assertEquals(DeviceState.DISARMED, r.device.state)
        assertEquals(0.0, r.device.out2[1], 0.001)
        // reconnect: без автоматично движение
        r.c.connect(r.demo!!.scanResults.value.first()); settle()
        assertFalse(r.c.state.value.isArmed)
        assertEquals(0.0, r.device.out2[1], 0.001)
    }

    @Test fun T21_T22_emergencyStopLatches() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle(); r.c.arm(); settle()
        r.c.press(DriveControl.LEFT_FWD); settle(800)
        r.c.emergencyStop(); runCurrent()
        assertEquals(0.0, r.device.out2[0], 0.001)
        settle()
        assertEquals(DeviceState.EMERGENCY_STOP, r.c.state.value.deviceState)
        r.c.arm(); settle()
        assertEquals(DeviceState.EMERGENCY_STOP, r.c.state.value.deviceState)
        r.c.clearFault(); settle()
        assertEquals(DeviceState.CONNECTED, r.c.state.value.deviceState)
    }

    @Test fun T31_configRejectedLocallyWhileArmed() = runTest {
        val r = Rig(this)
        r.connectDemo(); settle(); r.c.arm(); settle()
        assertFalse(r.c.setConfig(1, 100))
        r.c.disarm(); settle()
        assertTrue(r.c.setConfig(1, 100)); settle()
        assertEquals(100, r.c.state.value.config[1])
    }

    @Test fun T37_demoAndRealDataAreSeparated() = runTest {
        val r = Rig(this)
        r.fake.connect(ScannedDevice("AA:BB", "BDS-SmartDrive-4WD", -50, true)); settle()
        assertFalse(r.c.state.value.isDemo)
        assertFalse(r.c.state.value.simulatedData)
        r.connectDemo(); settle()
        assertTrue(r.c.state.value.isDemo)
        assertTrue(r.c.state.value.simulatedData)
    }

    @Test fun T18_protocolMismatchBlocksArm() = runTest {
        val r = Rig(this)
        r.fake.connect(ScannedDevice("AA:BB", "BDS-SmartDrive-4WD", -50, true)); settle()
        val info = Codec.encodeDevice(DeviceMessage.DeviceInfo(2, 2, 0, 0, 1, 0, 1L), 1)
        info[0] = 2  // кадър от бъдеща версия на протокола
        r.fake.incoming.emit(IncomingFrame(Channel.DEVICE_INFO, info, 0)); settle()
        assertEquals(ProtocolCompat.MISMATCH, r.c.state.value.protocol)
        val before = r.fake.sent.size
        assertFalse(r.c.arm())
        assertTrue(r.fake.sent.drop(before).none { (it[1].toInt() and 0xFF) == MsgType.ARM })
    }

    @Test fun T03_noDriveSentWhileNotArmed() = runTest {
        val r = Rig(this)
        r.fake.connect(ScannedDevice("AA:BB", "BDS-SmartDrive-4WD", -50, true)); settle()
        r.c.press(DriveControl.LEFT_FWD); settle(1000)
        assertTrue(r.fake.sent.none { (it[1].toInt() and 0xFF) == MsgType.DRIVE })
        assertTrue(r.fake.sent.any { (it[1].toInt() and 0xFF) == MsgType.HELLO })
        assertTrue(r.fake.sent.any { (it[1].toInt() and 0xFF) == MsgType.HEARTBEAT })
    }
}
