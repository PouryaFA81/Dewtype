package app.dewtype.screenshots

import androidx.activity.ComponentActivity
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import app.dewtype.data.BubbleAppearance
import app.dewtype.screenshots.ScreenshotSupport.shoot
import app.dewtype.ui.BubbleAppearanceScreen
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import app.dewtype.data.Snippet
import app.dewtype.ui.DictionaryScreen
import app.dewtype.ui.SnippetsScreen
import app.dewtype.ui.components.CompactDialogCard
import app.dewtype.ui.components.ScrimBox
import app.dewtype.ui.components.themedFieldColors
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

/** Renders the batch-1 screens to PNG when `-Ddewtype.screenshots.dir` is set; otherwise skipped. */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34], qualifiers = "w411dp-h891dp-xxhdpi")
class Batch1Screenshots {
    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

    @Before fun check() = ScreenshotSupport.assumeEnabled()

    private fun appearance() = BubbleAppearance(120, 60, true)

    @Test fun bubbleAppearanceDark() = rule.shoot("08-bubble-appearance", true) { BubbleAppearanceScreen(appearance(), {}, {}) }

    @Test fun bubbleAppearanceLight() = rule.shoot("08-bubble-appearance", false) { BubbleAppearanceScreen(appearance(), {}, {}) }

    private val words = listOf("Dewtype", "Kubernetes", "Tailscale", "Whisper", "Ollama", "Qwen")
    private val snippets = listOf(
        Snippet("my email", "hello@example.com"),
        Snippet("sign off", "Best regards,\nAlex"),
        Snippet("meeting link", "https://meet.example.com/room")
    )

    @Test fun dictionaryDark() = rule.shoot("09-dictionary", true) { DictionaryScreen(words, {}, {}) }
    @Test fun dictionaryLight() = rule.shoot("09-dictionary", false) { DictionaryScreen(words, {}, {}) }
    @Test fun dictionaryEmptyDark() = rule.shoot("10-dictionary-empty", true) { DictionaryScreen(emptyList(), {}, {}) }
    @Test fun dictionaryEmptyLight() = rule.shoot("10-dictionary-empty", false) { DictionaryScreen(emptyList(), {}, {}) }
    @Test fun dictionarySearchLight() = rule.shoot("11-dictionary-search", false) { DictionaryScreen(words, {}, {}, initialQuery = "ol") }

    @Test fun addWordDialogDark() = rule.shoot("12-add-word-dialog", true) { AddWordPreview() }
    @Test fun addWordDialogLight() = rule.shoot("12-add-word-dialog", false) { AddWordPreview() }

    @Test fun snippetsDark() = rule.shoot("13-snippets", true) { SnippetsScreen(snippets, {}, {}) }
    @Test fun snippetsLight() = rule.shoot("13-snippets", false) { SnippetsScreen(snippets, {}, {}) }
    @Test fun snippetsEmptyLight() = rule.shoot("14-snippets-empty", false) { SnippetsScreen(emptyList(), {}, {}) }

    @Test fun addSnippetDialogDark() = rule.shoot("15-add-snippet-dialog", true) { AddSnippetPreview() }
    @Test fun addSnippetDialogLight() = rule.shoot("15-add-snippet-dialog", false) { AddSnippetPreview() }

    @Test fun tipDark() = rule.shoot("16-tip", true) { app.dewtype.ui.TipScreen {} }
    @Test fun tipLight() = rule.shoot("16-tip", false) { app.dewtype.ui.TipScreen {} }

    @Composable private fun AddWordPreview() {
        Box(Modifier.fillMaxSize()) {
            DictionaryScreen(words, {}, {})
            ScrimBox(Modifier.fillMaxSize()) {
                CompactDialogCard("Add word", "Add", false, {}, {}) {
                    OutlinedTextField("", {}, label = { Text("Word or name") }, singleLine = true, modifier = Modifier.fillMaxWidth(), colors = themedFieldColors())
                }
            }
        }
    }

    @Composable private fun AddSnippetPreview() {
        Box(Modifier.fillMaxSize()) {
            SnippetsScreen(snippets, {}, {})
            ScrimBox(Modifier.fillMaxSize()) {
                CompactDialogCard("Add snippet", "Add", true, {}, {}) {
                    OutlinedTextField("my address", {}, label = { Text("Trigger phrase") }, singleLine = true, modifier = Modifier.fillMaxWidth(), colors = themedFieldColors())
                    OutlinedTextField("12 Example Street", {}, label = { Text("Text to insert") }, minLines = 2, modifier = Modifier.fillMaxWidth(), colors = themedFieldColors())
                }
            }
        }
    }
}
