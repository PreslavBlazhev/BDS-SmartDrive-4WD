package com.bulgariadigitalservices.smartdrive.transport

import com.bulgariadigitalservices.smartdrive.protocol.Channel
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow

enum class TransportKind { BLE, DEMO }

data class ScannedDevice(
    val address: String,
    val name: String,
    val rssi: Int?,
    val advertisesService: Boolean,
)

enum class LinkError {
    NO_BLE_SUPPORT,
    BLUETOOTH_OFF,
    PERMISSION_DENIED,
    DEVICE_NOT_FOUND,
    CONNECTION_TIMEOUT,
    SERVICE_DISCOVERY_FAILED,
    NOTIFICATION_FAILED,
    UNEXPECTED_DISCONNECT,
    GATT_ERROR,
    SCAN_FAILED,
}

sealed class LinkState {
    data object Idle : LinkState()
    data object Scanning : LinkState()
    data class Connecting(val stage: Stage) : LinkState()
    data class Connected(val deviceName: String, val mtu: Int) : LinkState()
    data class Failed(val error: LinkError, val detail: String = "") : LinkState()

    enum class Stage { GATT_CONNECT, MTU, SERVICE_DISCOVERY, SUBSCRIBE }

    val isConnected get() = this is Connected
}

data class IncomingFrame(val channel: Channel, val bytes: ByteArray, val atMs: Long) {
    override fun equals(other: Any?) = other is IncomingFrame && channel == other.channel && bytes.contentEquals(other.bytes)
    override fun hashCode() = 31 * channel.hashCode() + bytes.contentHashCode()
}

/** Общ интерфейс за BLE и DEMO транспорт. Контролерът не знае кой е използван. */
interface SmartDriveTransport {
    val kind: TransportKind
    val linkState: StateFlow<LinkState>
    val scanResults: StateFlow<List<ScannedDevice>>
    val incoming: SharedFlow<IncomingFrame>

    fun startScan()
    fun stopScan()
    fun connect(device: ScannedDevice)
    fun disconnect()

    /**
     * Изпраща кадър. priority=true -> пред всички чакащи (EMERGENCY_STOP).
     * DRIVE кадрите се обединяват: в опашката остава само най-новият.
     */
    fun send(channel: Channel, bytes: ByteArray, priority: Boolean = false): Boolean
    fun close()
}
