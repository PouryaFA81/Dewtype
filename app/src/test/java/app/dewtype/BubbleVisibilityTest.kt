package app.dewtype

import app.dewtype.service.BubbleVisibility
import app.dewtype.service.KeyboardVisibilityDebounce
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class BubbleVisibilityTest {

    private fun show(
        keyboardVisible: Boolean = true,
        accessibilityConnected: Boolean = true,
        autoHide: Boolean = true,
        sensitiveFocused: Boolean = false,
        protectSensitive: Boolean = true,
        isIdle: Boolean = true,
    ): Boolean = BubbleVisibility.shouldShow(
        keyboardVisible = keyboardVisible,
        accessibilityConnected = accessibilityConnected,
        autoHide = autoHide,
        sensitiveFocused = sensitiveFocused,
        protectSensitive = protectSensitive,
        isIdle = isIdle,
    )

    @Test
    fun keyboardShown_showsBubble() {
        assertTrue(show(keyboardVisible = true))
    }

    @Test
    fun keyboardHidden_hidesBubbleWhenAutoHideOn() {
        assertFalse(show(keyboardVisible = false, autoHide = true))
    }

    @Test
    fun keyboardHidden_keepsBubbleWhenAutoHideOff() {
        assertTrue(show(keyboardVisible = false, autoHide = false))
    }

    @Test
    fun accessibilityDisconnected_keepsBubble() {
        assertTrue(show(keyboardVisible = false, accessibilityConnected = false, autoHide = true))
    }

    @Test
    fun sensitiveField_hidesIdleBubbleEvenIfKeyboardIsUp() {
        assertFalse(show(keyboardVisible = true, sensitiveFocused = true, isIdle = true))
    }

    @Test
    fun sensitiveField_staysHiddenWhenProtectionIsOnAndAutoHideIsOff() {
        assertFalse(show(keyboardVisible = true, autoHide = false, sensitiveFocused = true))
    }

    @Test
    fun sensitiveField_isIgnoredWhenProtectionIsOff() {
        assertTrue(show(keyboardVisible = true, sensitiveFocused = true, protectSensitive = false))
    }

    @Test
    fun recordingOrProcessing_keepsBubbleIfKeyboardHides() {
        assertTrue(show(keyboardVisible = false, autoHide = true, isIdle = false))
    }

    @Test
    fun imePresent_readsInputMethodWindowType() {
        assertTrue(BubbleVisibility.imePresent(listOf(1, BubbleVisibility.TYPE_INPUT_METHOD, 3)) == true)
        assertFalse(BubbleVisibility.imePresent(emptyList()) == true)
        assertEquals(false, BubbleVisibility.imePresent(listOf(1, 3)))
        assertNull(BubbleVisibility.imePresent(null))
    }

    @Test
    fun fallbackUsesShorterAppWindowAsKeyboard() {
        assertTrue(BubbleVisibility.fallbackFromWindowHeight(1000, 600))
        assertFalse(BubbleVisibility.fallbackFromWindowHeight(1000, 950))
        assertFalse(BubbleVisibility.fallbackFromWindowHeight(1000, null))
        assertFalse(BubbleVisibility.fallbackFromWindowHeight(0, 100))
    }

    @Test
    fun resolvedKeyboardUsesImeWindowOrHeightFallback() {
        // IME window is enough, even if the app window was not resized (adjustPan).
        assertTrue(
            BubbleVisibility.resolvedKeyboardVisible(
                windowTypes = listOf(1, BubbleVisibility.TYPE_INPUT_METHOD),
                screenHeight = 1000,
                appWindowHeight = 1000,
            )
        )
        // No IME type, but the app window is short: fallback (some IMEs omit the type).
        assertTrue(
            BubbleVisibility.resolvedKeyboardVisible(
                windowTypes = listOf(1),
                screenHeight = 1000,
                appWindowHeight = 600,
            )
        )
        // Windows list unavailable: use height.
        assertTrue(
            BubbleVisibility.resolvedKeyboardVisible(
                windowTypes = null,
                screenHeight = 1000,
                appWindowHeight = 600,
            )
        )
        // No IME type and a full-height app window: hidden.
        assertFalse(
            BubbleVisibility.resolvedKeyboardVisible(
                windowTypes = listOf(1),
                screenHeight = 1000,
                appWindowHeight = 1000,
            )
        )
        // Nothing to go on: treat as hidden.
        assertFalse(
            BubbleVisibility.resolvedKeyboardVisible(
                windowTypes = null,
                screenHeight = 1000,
                appWindowHeight = null,
            )
        )
    }

    @Test
    fun rotation_briefImeGapWithinDebounceKeepsBubbleShown() {
        val debounce = KeyboardVisibilityDebounce(debounceMs = 150L)
        debounce.observe(true, nowMs = 0)
        assertTrue(debounce.applyDue(150))
        assertTrue(debounce.visible)

        // Rotation rebuilds windows: IME vanishes, then returns before the hide applies.
        debounce.observe(false, nowMs = 200)
        assertFalse(debounce.applyDue(280))
        assertTrue(debounce.visible)
        debounce.observe(true, nowMs = 280)
        assertTrue(debounce.applyDue(430))
        assertTrue(debounce.visible)
    }

    @Test
    fun appSwitch_imeGonePastDebounceHidesBubble() {
        val debounce = KeyboardVisibilityDebounce(debounceMs = 150L)
        debounce.observe(true, nowMs = 0)
        assertTrue(debounce.applyDue(150))
        assertTrue(debounce.visible)

        debounce.observe(false, nowMs = 400)
        assertFalse(debounce.applyDue(500))
        assertTrue(debounce.visible)
        assertTrue(debounce.applyDue(550))
        assertFalse(debounce.visible)
    }
}
