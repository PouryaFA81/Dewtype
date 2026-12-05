package app.dewtype

import android.content.Context
import androidx.activity.ComponentActivity
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.test.core.app.ApplicationProvider
import app.dewtype.data.SettingsRepository
import app.dewtype.ui.TipScreen
import app.dewtype.ui.theme.DewtypeTheme
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34], qualifiers = "w411dp-h891dp-xxhdpi")
class TipScreenTest {
    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

    @Test fun tipExplainsFocusTapSpeakAndDismisses() {
        var done = false
        rule.setContent { DewtypeTheme(true) { TipScreen { done = true } } }
        rule.onNodeWithText("Focus a field").assertIsDisplayed()
        rule.onNodeWithText("Tap the droplet").assertIsDisplayed()
        rule.onNodeWithText("Speak").assertIsDisplayed()
        rule.onNodeWithText("Got it").performClick()
        assertEquals(true, done)
    }

    @Test fun tipShownFlagPersists() = runBlocking {
        val repo = SettingsRepository(ApplicationProvider.getApplicationContext<Context>())
        assertEquals(false, repo.getSettings().tipShown)
        repo.setTipShown(true)
        assertEquals(true, repo.getSettings().tipShown)
    }

    @Test fun holdToTalkDefaultsOffAndPersists() = runBlocking {
        val repo = SettingsRepository(ApplicationProvider.getApplicationContext<Context>())
        assertEquals(false, repo.getSettings().holdToTalk)
        repo.setHoldToTalk(true)
        assertEquals(true, repo.getSettings().holdToTalk)
    }
}
