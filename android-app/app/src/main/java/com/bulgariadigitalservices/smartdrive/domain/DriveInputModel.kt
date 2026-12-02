package com.bulgariadigitalservices.smartdrive.domain

/**
 * Модел на управлението (чиста логика, тества се без Android).
 *
 * Всеки бутон е "момент": активен САМО докато е натиснат. Няколко пръста могат да държат
 * различни бутони едновременно (multi-touch). Отпускане/отмяна на pointer -> съответната страна = 0.
 */
enum class DriveControl { LEFT_FWD, LEFT_REV, RIGHT_FWD, RIGHT_REV, DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT }

data class SideCommands(val left: Int, val right: Int) {
    val isZero get() = left == 0 && right == 0
    companion object { val ZERO = SideCommands(0, 0) }
}

class DriveInputModel {
    private val pressed = mutableSetOf<DriveControl>()
    // Бутон, "потиснат" от STOP за страната: игнорира се до следващо ново натискане.
    private val suppressed = mutableSetOf<DriveControl>()

    @Synchronized fun press(c: DriveControl) {
        suppressed.remove(c)
        pressed.add(c)
    }

    @Synchronized fun release(c: DriveControl) {
        pressed.remove(c)
        suppressed.remove(c)
    }

    /** LEFT STOP / RIGHT STOP: веднага нулира страната, дори ако пръстът още е на бутона. */
    @Synchronized fun stopSide(left: Boolean) {
        val sideControls = if (left) listOf(DriveControl.LEFT_FWD, DriveControl.LEFT_REV)
        else listOf(DriveControl.RIGHT_FWD, DriveControl.RIGHT_REV)
        sideControls.filter { it in pressed }.forEach { suppressed.add(it) }
        // D-pad засяга и двете страни — при STOP на страна го нулираме изцяло.
        pressed.filter { it.name.startsWith("DPAD") }.forEach { suppressed.add(it) }
    }

    /** Отмяна на всички пръсти (pointer cancel, загуба на фокус, background, навигация). */
    @Synchronized fun releaseAll() {
        pressed.clear()
        suppressed.clear()
    }

    @Synchronized fun active(): Set<DriveControl> = pressed - suppressed

    /** speed: 0..100 (%) — плъзгачът в приложението. */
    @Synchronized fun commands(speed: Int): SideCommands {
        val s = speed.coerceIn(0, 100)
        val a = pressed - suppressed
        val dUp = DriveControl.DPAD_UP in a
        val dDown = DriveControl.DPAD_DOWN in a
        val dLeft = DriveControl.DPAD_LEFT in a
        val dRight = DriveControl.DPAD_RIGHT in a
        if (dUp || dDown || dLeft || dRight) return dpad(dUp, dDown, dLeft, dRight, s)

        fun side(fwd: DriveControl, rev: DriveControl): Int {
            val f = fwd in a
            val r = rev in a
            return when {
                f && r -> 0  // конфликт на една страна -> безопасно 0
                f -> s
                r -> -s
                else -> 0
            }
        }
        return SideCommands(side(DriveControl.LEFT_FWD, DriveControl.LEFT_REV), side(DriveControl.RIGHT_FWD, DriveControl.RIGHT_REV))
    }

    private fun dpad(up: Boolean, down: Boolean, left: Boolean, right: Boolean, s: Int): SideCommands = when {
        up && down -> SideCommands.ZERO
        left && right -> SideCommands.ZERO
        up && left -> SideCommands(0, s)       // завой наляво
        up && right -> SideCommands(s, 0)      // завой надясно
        down && left -> SideCommands(0, -s)
        down && right -> SideCommands(-s, 0)
        up -> SideCommands(s, s)
        down -> SideCommands(-s, -s)
        left -> SideCommands(-s, s)            // завъртане на място наляво
        right -> SideCommands(s, -s)           // завъртане на място надясно
        else -> SideCommands.ZERO
    }
}
