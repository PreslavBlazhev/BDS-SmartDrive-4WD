package com.bulgariadigitalservices.smartdrive.domain

import com.bulgariadigitalservices.smartdrive.domain.DriveControl.DPAD_LEFT
import com.bulgariadigitalservices.smartdrive.domain.DriveControl.DPAD_UP
import com.bulgariadigitalservices.smartdrive.domain.DriveControl.LEFT_FWD
import com.bulgariadigitalservices.smartdrive.domain.DriveControl.LEFT_REV
import com.bulgariadigitalservices.smartdrive.domain.DriveControl.RIGHT_FWD
import com.bulgariadigitalservices.smartdrive.domain.DriveControl.RIGHT_REV
import org.junit.Assert.assertEquals
import org.junit.Test

/** T26 Multi-touch control, T25 Pointer cancellation (логическа част), независимо ляво/дясно. */
class DriveInputModelTest {
    private val m = DriveInputModel()

    @Test fun T26_multiTouchCombinations() {
        m.press(LEFT_FWD); m.press(RIGHT_FWD); assertEquals(SideCommands(80, 80), m.commands(80))
        m.releaseAll(); m.press(LEFT_REV); m.press(RIGHT_REV); assertEquals(SideCommands(-80, -80), m.commands(80))
        m.releaseAll(); m.press(LEFT_FWD); m.press(RIGHT_REV); assertEquals(SideCommands(80, -80), m.commands(80))
        m.releaseAll(); m.press(LEFT_REV); m.press(RIGHT_FWD); assertEquals(SideCommands(-80, 80), m.commands(80))
    }

    @Test fun releasingOneSideZeroesOnlyThatSide() {
        m.press(LEFT_FWD); m.press(RIGHT_FWD)
        m.release(LEFT_FWD)
        assertEquals(SideCommands(0, 100), m.commands(100))
        m.release(RIGHT_FWD)
        assertEquals(SideCommands.ZERO, m.commands(100))
    }

    @Test fun T25_pointerCancellationZeroesEverything() {
        m.press(LEFT_FWD); m.press(RIGHT_REV)
        m.releaseAll()
        assertEquals(SideCommands.ZERO, m.commands(100))
    }

    @Test fun conflictingButtonsOnOneSideAreSafeZero() {
        m.press(LEFT_FWD); m.press(LEFT_REV)
        assertEquals(0, m.commands(100).left)
    }

    @Test fun sideStopSuppressesUntilRepressed() {
        m.press(LEFT_FWD); m.press(RIGHT_FWD)
        m.stopSide(left = true)
        assertEquals(SideCommands(0, 50), m.commands(50))
        m.release(LEFT_FWD); m.press(LEFT_FWD)
        assertEquals(SideCommands(50, 50), m.commands(50))
    }

    @Test fun dpad() {
        m.press(DPAD_UP); assertEquals(SideCommands(60, 60), m.commands(60))
        m.press(DPAD_LEFT); assertEquals(SideCommands(0, 60), m.commands(60))
        m.release(DPAD_UP); assertEquals(SideCommands(-60, 60), m.commands(60))
    }

    @Test fun speedIsClamped() {
        m.press(LEFT_FWD)
        assertEquals(100, m.commands(150).left)
        assertEquals(0, m.commands(-5).left)
    }
}
