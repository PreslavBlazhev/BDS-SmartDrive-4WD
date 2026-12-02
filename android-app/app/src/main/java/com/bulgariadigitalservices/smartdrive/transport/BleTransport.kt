package com.bulgariadigitalservices.smartdrive.transport

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import android.os.SystemClock
import android.util.Log
import com.bulgariadigitalservices.smartdrive.protocol.Channel
import com.bulgariadigitalservices.smartdrive.protocol.MsgType
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import kotlinx.coroutines.channels.BufferOverflow
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow
import java.util.ArrayDeque
import java.util.UUID

/**
 * BLE central (Android). Всички GATT операции се сериализират през опашка в главната нишка
 * (Android позволява само една чакаща GATT операция).
 */
@SuppressLint("MissingPermission") // разрешенията се проверяват от UI слоя преди scan/connect
class BleTransport(context: Context) : SmartDriveTransport {

    override val kind = TransportKind.BLE
    private val app = context.applicationContext
    private val manager = app.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
    private val adapter get() = manager?.adapter
    private val main = Handler(Looper.getMainLooper())

    private val _link = MutableStateFlow<LinkState>(LinkState.Idle)
    override val linkState: StateFlow<LinkState> = _link
    private val _scan = MutableStateFlow<List<ScannedDevice>>(emptyList())
    override val scanResults: StateFlow<List<ScannedDevice>> = _scan
    private val _incoming = MutableSharedFlow<IncomingFrame>(extraBufferCapacity = 256, onBufferOverflow = BufferOverflow.DROP_OLDEST)
    override val incoming: SharedFlow<IncomingFrame> = _incoming

    private var gatt: BluetoothGatt? = null
    private var userDisconnect = false
    private var connectedName = ""
    private var mtu = 23
    private val chars = mutableMapOf<Channel, BluetoothGattCharacteristic>()
    private val scanStop = Runnable { stopScan() }

    // ------------------------------------------------------------------ GATT опашка
    private sealed class Op {
        data class Write(val channel: Channel, val bytes: ByteArray, val isDrive: Boolean) : Op()
        data class EnableNotify(val channel: Channel) : Op()
    }
    private val queue = ArrayDeque<Op>()
    private var busy = false
    private var busySince = 0L
    private var pendingSubscriptions = 0

    fun isBluetoothEnabled() = adapter?.isEnabled == true
    fun hasBle() = adapter != null

    // ------------------------------------------------------------------ scan
    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) = handleScan(result)
        override fun onBatchScanResults(results: MutableList<ScanResult>) = results.forEach(::handleScan)
        override fun onScanFailed(errorCode: Int) {
            _link.value = LinkState.Failed(LinkError.SCAN_FAILED, "code $errorCode")
        }
    }

    private fun handleScan(r: ScanResult) {
        val uuids = r.scanRecord?.serviceUuids.orEmpty()
        val hasService = uuids.contains(ParcelUuid(ProtocolDefs.UUID_SERVICE))
        val name = r.scanRecord?.deviceName ?: safeName(r.device) ?: ""
        if (!hasService && !name.startsWith("BDS-SmartDrive")) return
        val dev = ScannedDevice(r.device.address, name.ifEmpty { ProtocolDefs.DEVICE_NAME }, r.rssi, hasService)
        _scan.value = (_scan.value.filterNot { it.address == dev.address } + dev).sortedByDescending { it.rssi ?: -127 }
    }

    private fun safeName(d: BluetoothDevice): String? = try { d.name } catch (_: SecurityException) { null }

    override fun startScan() {
        val a = adapter ?: run { _link.value = LinkState.Failed(LinkError.NO_BLE_SUPPORT); return }
        if (!a.isEnabled) { _link.value = LinkState.Failed(LinkError.BLUETOOTH_OFF); return }
        val scanner = a.bluetoothLeScanner ?: run { _link.value = LinkState.Failed(LinkError.BLUETOOTH_OFF); return }
        _scan.value = emptyList()
        try {
            val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
            scanner.startScan(null, settings, scanCallback)
            if (!_link.value.isConnected) _link.value = LinkState.Scanning
            main.removeCallbacks(scanStop)
            main.postDelayed(scanStop, SCAN_DURATION_MS)
        } catch (e: SecurityException) {
            _link.value = LinkState.Failed(LinkError.PERMISSION_DENIED, e.message ?: "")
        }
    }

    override fun stopScan() {
        main.removeCallbacks(scanStop)
        try { adapter?.bluetoothLeScanner?.stopScan(scanCallback) } catch (_: Exception) { }
        if (_link.value is LinkState.Scanning) {
            _link.value = if (_scan.value.isEmpty()) LinkState.Failed(LinkError.DEVICE_NOT_FOUND) else LinkState.Idle
        }
    }

    // ------------------------------------------------------------------ connect
    override fun connect(device: ScannedDevice) {
        stopScan()
        val a = adapter ?: run { _link.value = LinkState.Failed(LinkError.NO_BLE_SUPPORT); return }
        if (!a.isEnabled) { _link.value = LinkState.Failed(LinkError.BLUETOOTH_OFF); return }
        closeGatt()
        userDisconnect = false
        connectedName = device.name
        _link.value = LinkState.Connecting(LinkState.Stage.GATT_CONNECT)
        try {
            val remote = a.getRemoteDevice(device.address)
            gatt = remote.connectGatt(app, false, callback, BluetoothDevice.TRANSPORT_LE)
            main.postDelayed(timeoutRunnable, CONNECT_TIMEOUT_MS)
        } catch (e: SecurityException) {
            _link.value = LinkState.Failed(LinkError.PERMISSION_DENIED, e.message ?: "")
        } catch (e: IllegalArgumentException) {
            _link.value = LinkState.Failed(LinkError.DEVICE_NOT_FOUND, e.message ?: "")
        }
    }

    private val timeoutRunnable = Runnable {
        if (_link.value is LinkState.Connecting) {
            Log.w(TAG, "connection timeout")
            closeGatt()
            _link.value = LinkState.Failed(LinkError.CONNECTION_TIMEOUT)
        }
    }

    override fun disconnect() {
        userDisconnect = true
        main.removeCallbacks(timeoutRunnable)
        val g = gatt
        if (g == null) { _link.value = LinkState.Idle; return }
        try { g.disconnect() } catch (_: SecurityException) { }
        // Ако callback не дойде, затваряме принудително.
        main.postDelayed({ if (gatt === g) { closeGatt(); _link.value = LinkState.Idle } }, 1500)
    }

    private fun closeGatt() {
        synchronized(queue) { queue.clear(); busy = false }
        chars.clear()
        try { gatt?.close() } catch (_: SecurityException) { }
        gatt = null
    }

    override fun close() {
        stopScan()
        disconnect()
        main.postDelayed({ closeGatt() }, 200)
    }

    // ------------------------------------------------------------------ send
    override fun send(channel: Channel, bytes: ByteArray, priority: Boolean): Boolean {
        if (!_link.value.isConnected) return false
        val isDrive = bytes.size > 1 && (bytes[1].toInt() and 0xFF) == MsgType.DRIVE
        synchronized(queue) {
            if (isDrive) queue.removeAll { it is Op.Write && it.isDrive }  // само най-новата DRIVE команда
            val op = Op.Write(channel, bytes, isDrive)
            if (priority) queue.addFirst(op) else queue.addLast(op)
            if (queue.size > 64) queue.pollLast()
        }
        main.post { pump() }
        return true
    }

    private fun pump() {
        val g = gatt ?: return
        val op: Op
        synchronized(queue) {
            if (busy && SystemClock.elapsedRealtime() - busySince < OP_TIMEOUT_MS) return
            op = queue.pollFirst() ?: run { busy = false; return }
            busy = true
            busySince = SystemClock.elapsedRealtime()
        }
        val ok = try {
            when (op) {
                is Op.Write -> writeChar(g, op)
                is Op.EnableNotify -> enableNotify(g, op.channel)
            }
        } catch (e: SecurityException) {
            _link.value = LinkState.Failed(LinkError.PERMISSION_DENIED, e.message ?: ""); false
        }
        if (!ok) {
            if (op is Op.EnableNotify) failSubscribe("enable ${op.channel}")
            opDone()
        }
    }

    private fun opDone() {
        synchronized(queue) { busy = false }
        main.post { pump() }
    }

    @Suppress("DEPRECATION")
    private fun writeChar(g: BluetoothGatt, op: Op.Write): Boolean {
        val c = chars[op.channel] ?: return false
        val type = if (op.channel == Channel.DRIVE) BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
        else BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        return if (Build.VERSION.SDK_INT >= 33) {
            g.writeCharacteristic(c, op.bytes, type) == BluetoothGatt.GATT_SUCCESS
        } else {
            c.writeType = type
            c.value = op.bytes
            g.writeCharacteristic(c)
        }
    }

    @Suppress("DEPRECATION")
    private fun enableNotify(g: BluetoothGatt, ch: Channel): Boolean {
        val c = chars[ch] ?: return false
        if (!g.setCharacteristicNotification(c, true)) return false
        val d = c.getDescriptor(ProtocolDefs.UUID_CCCD) ?: return false
        val v = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
        return if (Build.VERSION.SDK_INT >= 33) g.writeDescriptor(d, v) == BluetoothGatt.GATT_SUCCESS
        else { d.value = v; g.writeDescriptor(d) }
    }

    private fun failSubscribe(detail: String) {
        main.removeCallbacks(timeoutRunnable)
        closeGatt()
        _link.value = LinkState.Failed(LinkError.NOTIFICATION_FAILED, detail)
    }

    // ------------------------------------------------------------------ callbacks
    private val callback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) = main.post {
            if (g !== gatt) return@post
            if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                _link.value = LinkState.Connecting(LinkState.Stage.MTU)
                val requested = try { g.requestMtu(DESIRED_MTU) } catch (_: SecurityException) { false }
                if (!requested) discover(g)
            } else {
                main.removeCallbacks(timeoutRunnable)
                val wasConnected = _link.value.isConnected || _link.value is LinkState.Connecting
                closeGatt()
                _link.value = when {
                    userDisconnect -> LinkState.Idle
                    wasConnected -> LinkState.Failed(LinkError.UNEXPECTED_DISCONNECT, "status $status")
                    else -> LinkState.Failed(LinkError.GATT_ERROR, "status $status")
                }
            }
        }.let { }

        override fun onMtuChanged(g: BluetoothGatt, newMtu: Int, status: Int) = main.post {
            if (g !== gatt) return@post
            mtu = if (status == BluetoothGatt.GATT_SUCCESS) newMtu else 23
            discover(g)
        }.let { }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) = main.post {
            if (g !== gatt) return@post
            val svc = g.getService(ProtocolDefs.UUID_SERVICE)
            if (status != BluetoothGatt.GATT_SUCCESS || svc == null) {
                main.removeCallbacks(timeoutRunnable)
                closeGatt()
                _link.value = LinkState.Failed(LinkError.SERVICE_DISCOVERY_FAILED, "status $status")
                return@post
            }
            val map = mapOf(
                Channel.DRIVE to ProtocolDefs.UUID_DRIVE, Channel.SYSTEM to ProtocolDefs.UUID_SYSTEM,
                Channel.TELEMETRY to ProtocolDefs.UUID_TELEMETRY, Channel.CONFIGURATION to ProtocolDefs.UUID_CONFIGURATION,
                Channel.DEVICE_INFO to ProtocolDefs.UUID_DEVICE_INFO, Channel.EVENTS to ProtocolDefs.UUID_EVENTS,
            )
            for ((ch, uuid) in map) {
                val c = svc.getCharacteristic(uuid)
                if (c == null) {
                    main.removeCallbacks(timeoutRunnable)
                    closeGatt()
                    _link.value = LinkState.Failed(LinkError.SERVICE_DISCOVERY_FAILED, "missing $ch")
                    return@post
                }
                chars[ch] = c
            }
            _link.value = LinkState.Connecting(LinkState.Stage.SUBSCRIBE)
            val subs = listOf(Channel.EVENTS, Channel.DEVICE_INFO, Channel.CONFIGURATION, Channel.TELEMETRY)
            pendingSubscriptions = subs.size
            synchronized(queue) { subs.forEach { queue.addLast(Op.EnableNotify(it)) } }
            pump()
        }.let { }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) = main.post {
            if (g !== gatt) return@post
            if (status != BluetoothGatt.GATT_SUCCESS) {
                failSubscribe("status $status")
                return@post
            }
            pendingSubscriptions--
            if (pendingSubscriptions == 0) {
                main.removeCallbacks(timeoutRunnable)
                _link.value = LinkState.Connected(connectedName, mtu)
            }
            opDone()
        }.let { }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) = main.post {
            if (g === gatt) opDone()
        }.let { }

        @Deprecated("Deprecated in API 33")
        @Suppress("DEPRECATION")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            if (Build.VERSION.SDK_INT < 33) emit(c.uuid, c.value?.copyOf() ?: return)
        }

        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            emit(c.uuid, value.copyOf())
        }
    }

    private fun discover(g: BluetoothGatt) {
        _link.value = LinkState.Connecting(LinkState.Stage.SERVICE_DISCOVERY)
        val ok = try { g.discoverServices() } catch (_: SecurityException) { false }
        if (!ok) {
            main.removeCallbacks(timeoutRunnable)
            closeGatt()
            _link.value = LinkState.Failed(LinkError.SERVICE_DISCOVERY_FAILED)
        }
    }

    private fun emit(uuid: UUID, bytes: ByteArray) {
        val ch = when (uuid) {
            ProtocolDefs.UUID_TELEMETRY -> Channel.TELEMETRY
            ProtocolDefs.UUID_CONFIGURATION -> Channel.CONFIGURATION
            ProtocolDefs.UUID_DEVICE_INFO -> Channel.DEVICE_INFO
            ProtocolDefs.UUID_EVENTS -> Channel.EVENTS
            else -> return
        }
        _incoming.tryEmit(IncomingFrame(ch, bytes, SystemClock.elapsedRealtime()))
    }

    companion object {
        private const val TAG = "BleTransport"
        private const val SCAN_DURATION_MS = 10_000L
        private const val CONNECT_TIMEOUT_MS = 12_000L
        private const val OP_TIMEOUT_MS = 1_000L
        private const val DESIRED_MTU = 185

    }
}
