package app.dewtype.service

/**
 * Pure rules for when the floating bubble is shown.
 *
 * The trigger is soft-keyboard (IME) visibility, not a focused editable field.
 * Web text boxes (contenteditable, WebView, Chrome custom inputs) often never
 * report `isEditable`, which is why field detection missed them.
 */
object BubbleVisibility {

    /** Coalesce window-change bursts (IME animation, rotation, app switch). */
    const val DEBOUNCE_MS = 150L

    /**
     * If [getWindows] is unavailable, treat the keyboard as visible when the
     * active app window is shorter than the screen by at least this fraction.
     */
    const val IME_HEIGHT_FRACTION = 0.15f

    /** Same value as [android.view.accessibility.AccessibilityWindowInfo.TYPE_INPUT_METHOD]. */
    const val TYPE_INPUT_METHOD = 2

    fun shouldShow(
        keyboardVisible: Boolean,
        accessibilityConnected: Boolean,
        autoHide: Boolean,
        sensitiveFocused: Boolean,
        protectSensitive: Boolean,
        isIdle: Boolean,
    ): Boolean {
        if (protectSensitive && sensitiveFocused && isIdle) return false
        if (!autoHide || !accessibilityConnected) return true
        return keyboardVisible || !isIdle
    }

    /**
     * @return true if an IME window is in the list, false if the list is usable
     *         and has none, or null if the windows list could not be read.
     */
    fun imePresent(windowTypes: List<Int>?): Boolean? {
        if (windowTypes == null) return null
        return windowTypes.any { it == TYPE_INPUT_METHOD }
    }

    fun fallbackFromWindowHeight(screenHeight: Int, appWindowHeight: Int?): Boolean {
        if (appWindowHeight == null || screenHeight <= 0) return false
        val covered = screenHeight - appWindowHeight
        return covered >= screenHeight * IME_HEIGHT_FRACTION
    }

    /**
     * The keyboard is visible if an IME window is in the accessibility windows
     * list, or — when that list is missing, empty, or has no IME type — if the
     * active app window is substantially shorter than the screen.
     */
    fun resolvedKeyboardVisible(
        windowTypes: List<Int>?,
        screenHeight: Int,
        appWindowHeight: Int?,
    ): Boolean {
        if (imePresent(windowTypes) == true) return true
        return fallbackFromWindowHeight(screenHeight, appWindowHeight)
    }
}

/**
 * Trailing debounce so brief IME disappearances (rotation, window rebuilds)
 * do not hide the bubble, while a lasting hide after an app switch still wins.
 */
class KeyboardVisibilityDebounce(
    private val debounceMs: Long = BubbleVisibility.DEBOUNCE_MS,
) {
    var visible: Boolean = false
        private set

    private var pending: Boolean? = null
    private var applyAtMs: Long = 0

    /** Record an observation and return the timestamp at which it should be applied. */
    fun observe(keyboardVisible: Boolean, nowMs: Long): Long {
        pending = keyboardVisible
        applyAtMs = nowMs + debounceMs
        return applyAtMs
    }

    /** Apply a due pending value. Returns true if a pending observation was applied. */
    fun applyDue(nowMs: Long): Boolean {
        val value = pending ?: return false
        if (nowMs < applyAtMs) return false
        visible = value
        pending = null
        return true
    }
}
