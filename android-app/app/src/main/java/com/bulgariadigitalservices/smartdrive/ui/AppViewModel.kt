package com.bulgariadigitalservices.smartdrive.ui

import android.app.Application
import android.content.Context
import android.os.SystemClock
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.bulgariadigitalservices.smartdrive.domain.SmartDriveController
import com.bulgariadigitalservices.smartdrive.transport.BleTransport
import com.bulgariadigitalservices.smartdrive.transport.DemoTransport
import com.bulgariadigitalservices.smartdrive.transport.TransportKind
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

enum class Screen { SPLASH, CONNECTION, DASHBOARD, DRIVE, RADAR, DIAGNOSTICS, SETTINGS, ABOUT }

data class AppPrefs(val dpadMode: Boolean = false, val demoMode: Boolean = false)

/** Оцелява при завъртане на екрана (configuration change). */
class AppViewModel(app: Application) : AndroidViewModel(app) {

    private val prefs = app.getSharedPreferences("bds_smartdrive", Context.MODE_PRIVATE)
    private val clock: () -> Long = { SystemClock.elapsedRealtime() }

    val controller = SmartDriveController(viewModelScope, clock) { kind ->
        when (kind) {
            TransportKind.BLE -> BleTransport(app)
            TransportKind.DEMO -> DemoTransport(viewModelScope, clock)
        }
    }

    private val _screen = MutableStateFlow(Screen.SPLASH)
    val screen: StateFlow<Screen> = _screen

    private val _prefs = MutableStateFlow(AppPrefs(prefs.getBoolean("dpad", false), prefs.getBoolean("demo", false)))
    val appPrefs: StateFlow<AppPrefs> = _prefs

    init {
        controller.setSpeed(prefs.getInt("speed", 60))
        if (_prefs.value.demoMode) controller.useTransport(TransportKind.DEMO)
    }

    fun navigate(s: Screen) {
        if (_screen.value == Screen.DRIVE && s != Screen.DRIVE) controller.cancelInputs("напуснат екран за управление")
        _screen.value = s
    }

    fun setDemoMode(on: Boolean) {
        if (controller.state.value.connected) controller.disconnect()
        controller.useTransport(if (on) TransportKind.DEMO else TransportKind.BLE)
        _prefs.value = _prefs.value.copy(demoMode = on)
        prefs.edit().putBoolean("demo", on).apply()
    }

    fun setDpadMode(on: Boolean) {
        controller.cancelInputs("смяна на режима на управление")
        _prefs.value = _prefs.value.copy(dpadMode = on)
        prefs.edit().putBoolean("dpad", on).apply()
    }

    fun setSpeed(v: Int) {
        controller.setSpeed(v)
        prefs.edit().putInt("speed", v).apply()
    }

    fun simulateLinkLoss() {
        (controller.transport as? DemoTransport)?.simulateLinkLoss()
    }

    override fun onCleared() {
        controller.close()
    }
}
