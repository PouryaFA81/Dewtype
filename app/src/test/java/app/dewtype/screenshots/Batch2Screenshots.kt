package app.dewtype.screenshots

import androidx.activity.ComponentActivity
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.background
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import app.dewtype.screenshots.ScreenshotSupport.shoot
import app.dewtype.ui.SessionLimitRow
import app.dewtype.ui.components.Card
import app.dewtype.ui.theme.Hd
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

/** Renders the batch-2 screens to PNG when `-Ddewtype.screenshots.dir` is set; otherwise skipped. */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34], qualifiers = "w411dp-h891dp-xxhdpi")
class Batch2Screenshots {
    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

    @Before fun check() = ScreenshotSupport.assumeEnabled()

    @androidx.compose.runtime.Composable
    private fun Frame(content: @androidx.compose.runtime.Composable () -> Unit) {
        Column(Modifier.fillMaxSize().background(Hd.colors.background).padding(16.dp)) { content() }
    }

    @Test fun sessionLimitDark() = rule.shoot("20-session-limit", true) { Frame { Card { SessionLimitRow(300) {} } } }
    @Test fun sessionLimitLight() = rule.shoot("20-session-limit", false) { Frame { Card { SessionLimitRow(300) {} } } }

    @Test fun cleanupRulesDark() = rule.shoot("21-cleanup-rules", true) { app.dewtype.ui.CleanupRulesScreen(app.dewtype.data.CleanupOptions(), {}, {}) }
    @Test fun cleanupRulesLight() = rule.shoot("21-cleanup-rules", false) { app.dewtype.ui.CleanupRulesScreen(app.dewtype.data.CleanupOptions(), {}, {}) }

    private fun styles() = app.dewtype.data.StyleSettings()
        .withStyle(app.dewtype.data.AppCategory.PERSONAL, app.dewtype.data.WritingStyle.VERY_CASUAL)
        .withStyle(app.dewtype.data.AppCategory.WORK, app.dewtype.data.WritingStyle.CASUAL)
        .withStyle(app.dewtype.data.AppCategory.EMAIL, app.dewtype.data.WritingStyle.FORMAL)
        .withApp("com.example.notes", app.dewtype.data.AppCategory.WORK)

    @Test fun stylesDark() = rule.shoot("22-styles", true) { app.dewtype.ui.StylesScreen(styles(), null, {}, {}) }
    @Test fun stylesLight() = rule.shoot("22-styles", false) { app.dewtype.ui.StylesScreen(styles(), null, {}, {}) }
    @Test fun stylePickerDark() = rule.shoot("23-style-picker", true) { app.dewtype.ui.StylesScreen(styles(), null, {}, {}, initialPicker = app.dewtype.data.AppCategory.EMAIL) }
    @Test fun stylePickerLight() = rule.shoot("23-style-picker", false) { app.dewtype.ui.StylesScreen(styles(), null, {}, {}, initialPicker = app.dewtype.data.AppCategory.EMAIL) }
    @Test fun addAppLight() = rule.shoot("24-style-add-app", false) { app.dewtype.ui.StylesScreen(styles(), "com.whatsapp", {}, {}, initialAddApp = app.dewtype.data.AppCategory.WORK) }

    private val hist = listOf(
        app.dewtype.data.HistoryEntry(1_764_000_000_000, "Hey, are we still on for lunch tomorrow? I can do noon."),
        app.dewtype.data.HistoryEntry(1_763_990_000_000, "سلام، فردا ناهار با هم می‌ریم؟"),
        app.dewtype.data.HistoryEntry(1_763_900_000_000, "Remind me to send the invoice on Monday."),
    )
    @Test fun historyDark() = rule.shoot("25-history", true) { app.dewtype.ui.HistoryScreen(true, hist, {}, {}, {}, {}, {}) }
    @Test fun historyLight() = rule.shoot("25-history", false) { app.dewtype.ui.HistoryScreen(true, hist, {}, {}, {}, {}, {}) }
    @Test fun historyOffLight() = rule.shoot("26-history-off", false) { app.dewtype.ui.HistoryScreen(false, emptyList(), {}, {}, {}, {}, {}) }

    @Test fun quietDark() = rule.shoot("27-quiet-speech", true) { Frame { Card { app.dewtype.ui.QuietSpeechRows(app.dewtype.audio.AudioTuning(200, 70)) {} } } }
    @Test fun quietLight() = rule.shoot("27-quiet-speech", false) { Frame { Card { app.dewtype.ui.QuietSpeechRows(app.dewtype.audio.AudioTuning(200, 70)) {} } } }

    @Test fun backupDark() = rule.shoot("28-export-import", true) { app.dewtype.ui.BackupScreen(null, {}, {}, {}) }
    @Test fun backupLight() = rule.shoot("28-export-import", false) { app.dewtype.ui.BackupScreen("Imported 6 words, 3 snippets, 1 profiles, settings.", {}, {}, {}, initialSecrets = true) }

    @Test fun languagesDark() = rule.shoot("29-languages", true) { app.dewtype.ui.LanguagesScreen(setOf("en", "fa"), {}, {}) }
    @Test fun languagesLight() = rule.shoot("29-languages", false) { app.dewtype.ui.LanguagesScreen(setOf("en", "fa"), {}, {}) }

    @Test fun settingsProfilesDark() = rule.shoot("30-settings-profiles", true) { app.dewtype.ui.SettingsProfilesPreview(expandedFirst = false) }
    @Test fun settingsProfilesLight() = rule.shoot("30-settings-profiles", false) { app.dewtype.ui.SettingsProfilesPreview(expandedFirst = false) }
    @Test fun settingsProfileExpandedDark() = rule.shoot("31-settings-profile-expanded", true) { app.dewtype.ui.SettingsProfilesPreview(expandedFirst = true) }
    @Test fun settingsProfileExpandedLight() = rule.shoot("31-settings-profile-expanded", false) { app.dewtype.ui.SettingsProfilesPreview(expandedFirst = true) }
}
