package com.bulgariadigitalservices.smartdrive

import android.os.Bundle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.viewModels
import androidx.appcompat.app.AppCompatActivity
import com.bulgariadigitalservices.smartdrive.ui.AppRoot
import com.bulgariadigitalservices.smartdrive.ui.AppViewModel
import com.bulgariadigitalservices.smartdrive.ui.theme.SmartDriveTheme

class MainActivity : AppCompatActivity() {

    private val vm: AppViewModel by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent { SmartDriveTheme { AppRoot(vm) } }
    }

    override fun onStart() {
        super.onStart()
        vm.controller.onAppForeground()
    }

    override fun onStop() {
        // Завъртане на екрана: само отменяме натиснатите бутони (STOP), без DISARM.
        // Истински фонов режим / заключен екран: STOP + DISARM и спиране на DRIVE.
        if (isChangingConfigurations) vm.controller.cancelInputs("смяна на ориентацията")
        else vm.controller.onAppBackground()
        super.onStop()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        // Изгубен фокус (диалог, известие, системен жест) -> пръстите вече не са "наши".
        if (!hasFocus) vm.controller.cancelInputs("изгубен фокус на прозореца")
    }
}
