package com.bulgariadigitalservices.smartdrive.ui.screens

import android.Manifest
import android.app.Activity
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.provider.Settings
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import com.bulgariadigitalservices.smartdrive.R
import com.bulgariadigitalservices.smartdrive.domain.ProtocolCompat
import com.bulgariadigitalservices.smartdrive.domain.VehicleUiState
import com.bulgariadigitalservices.smartdrive.protocol.ProtocolDefs
import com.bulgariadigitalservices.smartdrive.transport.LinkState
import com.bulgariadigitalservices.smartdrive.transport.TransportKind
import com.bulgariadigitalservices.smartdrive.ui.AppPrefs
import com.bulgariadigitalservices.smartdrive.ui.AppViewModel
import com.bulgariadigitalservices.smartdrive.ui.Screen
import com.bulgariadigitalservices.smartdrive.ui.components.Badge
import com.bulgariadigitalservices.smartdrive.ui.components.BrandMark
import com.bulgariadigitalservices.smartdrive.ui.components.InfoRow
import com.bulgariadigitalservices.smartdrive.ui.components.SectionCard
import com.bulgariadigitalservices.smartdrive.ui.linkLabel
import com.bulgariadigitalservices.smartdrive.ui.theme.BdsColors

@Composable
fun SplashScreen() {
    Box(
        Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(BdsColors.Background, androidx.compose.ui.graphics.Color(0xFF0D1B33), BdsColors.Background))),
        contentAlignment = Alignment.Center,
    ) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            BrandMark(Modifier.size(96.dp))
            Spacer(Modifier.height(24.dp))
            Text("BDS SmartDrive", fontSize = 34.sp, fontWeight = FontWeight.Black, color = BdsColors.Text)
            Text("4WD Robotic Control System", fontSize = 16.sp, color = BdsColors.Accent, letterSpacing = 2.sp)
            Spacer(Modifier.height(28.dp))
            Text("Bulgaria Digital Services × TU Varna", fontSize = 13.sp, color = BdsColors.Muted)
        }
    }
}

/** Разрешенията според API нивото (Android 12+ има отделни BLUETOOTH_SCAN/CONNECT). */
fun requiredBlePermissions(): Array<String> =
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
    else arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)

fun hasBlePermissions(ctx: Context) = requiredBlePermissions().all { ContextCompat.checkSelfPermission(ctx, it) == PackageManager.PERMISSION_GRANTED }

private enum class PermState { UNKNOWN, GRANTED, DENIED, PERMANENTLY_DENIED }

@Composable
fun ConnectionScreen(s: VehicleUiState, prefs: AppPrefs, vm: AppViewModel) {
    val ctx = LocalContext.current
    val activity = ctx as? Activity
    var permState by remember { mutableStateOf(if (hasBlePermissions(ctx)) PermState.GRANTED else PermState.UNKNOWN) }
    var askedOnce by remember { mutableStateOf(false) }
    val launcher = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { result ->
        askedOnce = true
        permState = when {
            result.values.all { it } -> PermState.GRANTED
            activity != null && requiredBlePermissions().none { ActivityCompat.shouldShowRequestPermissionRationale(activity, it) } -> PermState.PERMANENTLY_DENIED
            else -> PermState.DENIED
        }
        if (permState == PermState.GRANTED) vm.controller.startScan()
    }
    val enableBt = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { }
    val btManager = ctx.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
    val btOn = btManager?.adapter?.isEnabled == true
    val isDemo = s.transport == TransportKind.DEMO

    fun scan() {
        if (isDemo || hasBlePermissions(ctx)) {
            permState = PermState.GRANTED
            vm.controller.startScan()
        } else launcher.launch(requiredBlePermissions())
    }

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
        SectionCard(stringResource(R.string.conn_title)) {
            InfoRow(stringResource(R.string.conn_bluetooth), when {
                isDemo -> stringResource(R.string.conn_bt_not_needed)
                btManager?.adapter == null -> stringResource(R.string.err_no_ble)
                btOn -> stringResource(R.string.conn_bt_on)
                else -> stringResource(R.string.conn_bt_off)
            }, if (btOn || isDemo) BdsColors.Success else BdsColors.Danger)
            InfoRow(stringResource(R.string.conn_status), linkLabel(s.link), when (s.link) {
                is LinkState.Connected -> BdsColors.Success
                is LinkState.Failed -> BdsColors.Danger
                else -> BdsColors.Text
            })
            InfoRow(stringResource(R.string.conn_protocol), when (s.protocol) {
                ProtocolCompat.OK -> stringResource(R.string.conn_protocol_ok, ProtocolDefs.PROTOCOL_VERSION)
                ProtocolCompat.MISMATCH -> stringResource(R.string.conn_protocol_mismatch, s.deviceInfo?.protocolVersion ?: -1, ProtocolDefs.PROTOCOL_VERSION)
                ProtocolCompat.UNKNOWN -> "—"
            }, when (s.protocol) { ProtocolCompat.OK -> BdsColors.Success; ProtocolCompat.MISMATCH -> BdsColors.Danger; else -> BdsColors.Muted })
            if (s.link is LinkState.Connecting || s.link is LinkState.Scanning) {
                Spacer(Modifier.height(8.dp))
                LinearProgressIndicator(Modifier.fillMaxWidth(), color = BdsColors.Accent)
            }
            if (!isDemo && !btOn && btManager?.adapter != null) {
                Spacer(Modifier.height(8.dp))
                Button(onClick = {
                    if (Build.VERSION.SDK_INT < 31 || hasBlePermissions(ctx)) enableBt.launch(Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE))
                    else launcher.launch(requiredBlePermissions())
                }) { Text(stringResource(R.string.conn_enable_bt)) }
            }
            when (permState) {
                PermState.DENIED -> Text(stringResource(R.string.perm_denied), color = BdsColors.Warning, modifier = Modifier.padding(top = 8.dp))
                PermState.PERMANENTLY_DENIED -> if (!isDemo) Column(Modifier.padding(top = 8.dp)) {
                    Text(stringResource(R.string.perm_permanent), color = BdsColors.Danger)
                    OutlinedButton(onClick = {
                        ctx.startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", ctx.packageName, null)))
                    }) { Text(stringResource(R.string.perm_open_settings)) }
                }
                else -> Unit
            }
            if (askedOnce && permState == PermState.GRANTED) Unit
        }

        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), modifier = Modifier.fillMaxWidth()) {
            Button(
                onClick = { if (s.link is LinkState.Scanning) vm.controller.stopScan() else scan() },
                enabled = !s.connected,
                modifier = Modifier.weight(1f).height(56.dp),
            ) { Text(stringResource(if (s.link is LinkState.Scanning) R.string.conn_stop_scan else R.string.conn_scan)) }
            OutlinedButton(
                onClick = { vm.controller.disconnect() },
                enabled = s.connected || s.link is LinkState.Connecting,
                modifier = Modifier.weight(1f).height(56.dp),
            ) { Text(stringResource(R.string.conn_disconnect)) }
        }

        SectionCard(stringResource(R.string.conn_devices)) {
            if (s.scan.isEmpty()) Text(stringResource(R.string.conn_no_devices), color = BdsColors.Muted)
            s.scan.forEach { d ->
                Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text(d.name, fontWeight = FontWeight.SemiBold)
                        Text("${d.address}  ·  RSSI ${d.rssi?.let { "$it dBm" } ?: "—"}", color = BdsColors.Muted, fontSize = 12.sp)
                        if (d.advertisesService) Badge(stringResource(R.string.conn_service_found), BdsColors.Success)
                    }
                    Button(
                        onClick = { vm.controller.connect(d) },
                        enabled = !s.connected && s.link !is LinkState.Connecting,
                        colors = ButtonDefaults.buttonColors(containerColor = BdsColors.Primary),
                        modifier = Modifier.height(48.dp),
                    ) { Text(stringResource(R.string.conn_connect)) }
                }
            }
        }

        if (s.connected) {
            Button(onClick = { vm.navigate(Screen.DRIVE) }, modifier = Modifier.fillMaxWidth().height(56.dp),
                colors = ButtonDefaults.buttonColors(containerColor = BdsColors.Success)) {
                Text(stringResource(R.string.conn_go_drive))
            }
        }

        SectionCard(stringResource(R.string.demo_title)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(stringResource(R.string.demo_desc), color = BdsColors.Muted, fontSize = 13.sp)
                }
                Spacer(Modifier.width(10.dp))
                Switch(checked = prefs.demoMode, onCheckedChange = { vm.setDemoMode(it) })
            }
        }
        Text(stringResource(R.string.conn_hint), color = BdsColors.Muted, fontSize = 12.sp, textAlign = TextAlign.Center, modifier = Modifier.fillMaxWidth())
    }
}
