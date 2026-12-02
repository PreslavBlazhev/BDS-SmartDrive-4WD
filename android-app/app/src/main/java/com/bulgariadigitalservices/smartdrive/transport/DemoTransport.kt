package com.bulgariadigitalservices.smartdrive.transport

import com.bulgariadigitalservices.smartdrive.protocol.Channel
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.channels.BufferOverflow
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch

/**
 * DEMO транспорт: същият интерфейс като BLE, но отсреща е [VirtualDevice] в паметта.
 * Работи без ESP32 и без Bluetooth. Всички данни са симулирани и UI показва постоянен DEMO индикатор.
 */
class DemoTransport(
    private val scope: CoroutineScope,
    private val clock: () -> Long,
) : SmartDriveTransport {

    override val kind = TransportKind.DEMO
    private val _link = MutableStateFlow<LinkState>(LinkState.Idle)
    override val linkState: StateFlow<LinkState> = _link
    private val _scan = MutableStateFlow<List<ScannedDevice>>(emptyList())
    override val scanResults: StateFlow<List<ScannedDevice>> = _scan
    private val _incoming = MutableSharedFlow<IncomingFrame>(extraBufferCapacity = 512, onBufferOverflow = BufferOverflow.DROP_OLDEST)
    override val incoming: SharedFlow<IncomingFrame> = _incoming

    val device = VirtualDevice({ ch, bytes -> _incoming.tryEmit(IncomingFrame(ch, bytes, clock())) }, clock())
    private var ticker: Job? = null

    init {
        ticker = scope.launch {
            while (isActive) {
                device.tick(clock())
                delay(TICK_MS)
            }
        }
    }

    override fun startScan() {
        _link.value = LinkState.Scanning
        _scan.value = listOf(ScannedDevice(DEMO_ADDRESS, ProtocolDefs.DEVICE_NAME + " (DEMO)", -42, true))
        _link.value = LinkState.Idle
    }

    override fun stopScan() = Unit

    override fun connect(device: ScannedDevice) {
        _link.value = LinkState.Connecting(LinkState.Stage.GATT_CONNECT)
        this.device.clientConnected()
        _link.value = LinkState.Connected(device.name, 185)
    }

    override fun disconnect() {
        if (_link.value.isConnected) device.clientDisconnected()
        _link.value = LinkState.Idle
    }

    override fun send(channel: Channel, bytes: ByteArray, priority: Boolean): Boolean {
        if (!_link.value.isConnected) return false
        device.receive(channel, bytes)
        return true
    }

    /** Симулира внезапно прекъсване на BLE връзката (демонстрация на автоматичното спиране). */
    fun simulateLinkLoss() {
        if (!_link.value.isConnected) return
        device.clientDisconnected()
        _link.value = LinkState.Failed(LinkError.UNEXPECTED_DISCONNECT, "simulated")
    }

    override fun close() {
        disconnect()
        ticker?.cancel()
    }

    companion object {
        const val DEMO_ADDRESS = "DE:M0:00:00:00:01"
        const val TICK_MS = 10L
    }
}
