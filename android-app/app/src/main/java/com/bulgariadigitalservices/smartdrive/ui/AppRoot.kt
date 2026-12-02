package com.bulgariadigitalservices.smartdrive.ui

import android.content.res.Configuration
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Build
import androidx.compose.material.icons.filled.Home
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.LocationOn
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.NavigationRail
import androidx.compose.material3.NavigationRailItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.bulgariadigitalservices.smartdrive.R
import com.bulgariadigitalservices.smartdrive.domain.VehicleUiState
import com.bulgariadigitalservices.smartdrive.ui.components.BrandMark
import com.bulgariadigitalservices.smartdrive.ui.components.DemoBanner
import com.bulgariadigitalservices.smartdrive.ui.components.StatusDot
import com.bulgariadigitalservices.smartdrive.ui.screens.AboutScreen
import com.bulgariadigitalservices.smartdrive.ui.screens.ConnectionScreen
import com.bulgariadigitalservices.smartdrive.ui.screens.DashboardScreen
import com.bulgariadigitalservices.smartdrive.ui.screens.DiagnosticsScreen
import com.bulgariadigitalservices.smartdrive.ui.screens.DriveScreen
import com.bulgariadigitalservices.smartdrive.ui.screens.RadarScreen
import com.bulgariadigitalservices.smartdrive.ui.screens.SettingsScreen
import com.bulgariadigitalservices.smartdrive.ui.screens.SplashScreen
import com.bulgariadigitalservices.smartdrive.ui.theme.BdsColors
import kotlinx.coroutines.delay

private data class NavItem(val screen: Screen, val label: Int, val icon: ImageVector)

private val navItems = listOf(
    NavItem(Screen.DASHBOARD, R.string.nav_dashboard, Icons.Filled.Home),
    NavItem(Screen.DRIVE, R.string.nav_drive, Icons.Filled.PlayArrow),
    NavItem(Screen.RADAR, R.string.nav_radar, Icons.Filled.LocationOn),
    NavItem(Screen.DIAGNOSTICS, R.string.nav_diagnostics, Icons.Filled.Build),
    NavItem(Screen.SETTINGS, R.string.nav_settings, Icons.Filled.Settings),
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun AppRoot(vm: AppViewModel) {
    val screen by vm.screen.collectAsStateWithLifecycle()
    val state by vm.controller.state.collectAsStateWithLifecycle()
    val prefs by vm.appPrefs.collectAsStateWithLifecycle()

    if (screen == Screen.SPLASH) {
        LaunchedEffect(Unit) {
            delay(1400)
            vm.navigate(Screen.CONNECTION)
        }
        SplashScreen()
        return
    }
    BackHandler(enabled = screen != Screen.CONNECTION && screen != Screen.DASHBOARD) {
        vm.navigate(if (state.connected) Screen.DASHBOARD else Screen.CONNECTION)
    }

    val landscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE
    val compactTop = landscape && screen == Screen.DRIVE

    Scaffold(
        containerColor = BdsColors.Background,
        topBar = {
            Column {
                if (state.simulatedData) DemoBanner(Modifier.padding(top = if (compactTop) 0.dp else 0.dp))
                if (!compactTop) {
                    TopAppBar(
                        colors = TopAppBarDefaults.topAppBarColors(containerColor = BdsColors.Background),
                        title = {
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                BrandMark(Modifier.size(30.dp))
                                Spacer(Modifier.width(10.dp))
                                Column {
                                    Text("BDS SmartDrive", fontWeight = FontWeight.Bold, fontSize = 18.sp)
                                    Text(stringResource(R.string.brand_subtitle_short), color = BdsColors.Muted, fontSize = 11.sp)
                                }
                            }
                        },
                        actions = {
                            ConnectionPill(state) { vm.navigate(Screen.CONNECTION) }
                            IconButton(onClick = { vm.navigate(Screen.ABOUT) }) {
                                Icon(Icons.Filled.Info, contentDescription = stringResource(R.string.nav_about))
                            }
                        },
                    )
                }
            }
        },
        bottomBar = {
            if (!landscape) {
                NavigationBar(containerColor = BdsColors.Surface) {
                    navItems.forEach { item ->
                        NavigationBarItem(
                            selected = screen == item.screen,
                            onClick = { vm.navigate(item.screen) },
                            icon = { Icon(item.icon, contentDescription = null) },
                            label = { Text(stringResource(item.label), fontSize = 11.sp, maxLines = 1) },
                        )
                    }
                }
            }
        },
    ) { padding ->
        Row(Modifier.fillMaxSize().padding(padding)) {
            if (landscape) {
                NavigationRail(containerColor = BdsColors.Surface) {
                    navItems.forEach { item ->
                        NavigationRailItem(
                            selected = screen == item.screen,
                            onClick = { vm.navigate(item.screen) },
                            icon = { Icon(item.icon, contentDescription = stringResource(item.label)) },
                            label = if (compactTop) null else ({ Text(stringResource(item.label), fontSize = 10.sp, maxLines = 1) }),
                        )
                    }
                    if (compactTop) {
                        IconButton(onClick = { vm.navigate(Screen.CONNECTION) }) {
                            StatusDot(linkColor(state))
                        }
                    }
                }
            }
            Box(Modifier.weight(1f).fillMaxSize()) {
                when (screen) {
                    Screen.CONNECTION -> ConnectionScreen(state, prefs, vm)
                    Screen.DASHBOARD -> DashboardScreen(state, vm)
                    Screen.DRIVE -> DriveScreen(state, prefs, vm)
                    Screen.RADAR -> RadarScreen(state, vm)
                    Screen.DIAGNOSTICS -> DiagnosticsScreen(state, vm)
                    Screen.SETTINGS -> SettingsScreen(state, prefs, vm)
                    Screen.ABOUT -> AboutScreen(state)
                    Screen.SPLASH -> Unit
                }
            }
        }
    }
}

fun linkColor(s: VehicleUiState) = when {
    !s.connected -> BdsColors.Metal
    s.telemetryStale -> BdsColors.Warning
    s.isEstop || s.isFault -> BdsColors.Danger
    else -> BdsColors.Success
}

@Composable
private fun ConnectionPill(s: VehicleUiState, onClick: () -> Unit) {
    Surface(
        color = BdsColors.SurfaceHigh,
        shape = RoundedCornerShape(50),
        modifier = Modifier.clickable(onClick = onClick),
    ) {
        Row(Modifier.padding(horizontal = 10.dp, vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
            StatusDot(linkColor(s))
            Spacer(Modifier.width(6.dp))
            Text(
                text = if (s.connected) stateLabel(s.deviceState) else stringResource(R.string.link_disconnected),
                style = MaterialTheme.typography.labelMedium,
            )
        }
    }
}
