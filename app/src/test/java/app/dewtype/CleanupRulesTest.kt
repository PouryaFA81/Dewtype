package app.dewtype

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import app.dewtype.data.CleanupOptions
import app.dewtype.data.LanguageOption
import app.dewtype.data.SettingsRepository
import app.dewtype.text.CleanupRules
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class CleanupRulesTest {
    @Test fun defaultsAreEnglishOnly() {
        val o = CleanupOptions()
        assertTrue(o.allows("en"))
        assertFalse(o.allows("fa"))
    }

    @Test fun detectsPersianScriptInAutoMode() {
        assertEquals("fa", CleanupRules.detectLanguage("سلام، حالت چطور است؟", LanguageOption.AUTO))
        assertEquals("en", CleanupRules.detectLanguage("hello there", LanguageOption.AUTO))
        assertEquals("en", CleanupRules.detectLanguage("12345 !!", LanguageOption.AUTO))
    }

    @Test fun explicitLanguageWinsOverDetection() {
        assertEquals("fa", CleanupRules.detectLanguage("hello", LanguageOption.PERSIAN))
        assertEquals("en", CleanupRules.detectLanguage("سلام", LanguageOption.ENGLISH))
    }

    @Test fun persianTextIsNotCleanedUnlessEnabled() {
        val text = "سلام دنیا"
        assertFalse(CleanupRules.shouldClean(CleanupOptions(), text, LanguageOption.AUTO))
        assertTrue(CleanupRules.shouldClean(CleanupOptions().withLanguage("fa", true), text, LanguageOption.AUTO))
        assertTrue(CleanupRules.shouldClean(CleanupOptions(), "hello", LanguageOption.AUTO))
    }

    @Test fun englishAddendumContainsEnabledRulesOnly() {
        val all = CleanupRules.addendum(CleanupOptions(), "en")
        assertTrue(all.contains("scratch that"))
        assertTrue(all.contains("new line"))
        assertTrue(all.contains("numbered list"))
        val onlyLists = CleanupRules.addendum(CleanupOptions(selfCorrection = false, spokenPunctuation = false), "en")
        assertFalse(onlyLists.contains("scratch that"))
        assertTrue(onlyLists.contains("numbered list"))
        assertEquals("", CleanupRules.addendum(CleanupOptions(setOf("en"), false, false, false), "en"))
    }

    @Test fun persianAddendumUsesPersianExamples() {
        assertTrue(CleanupRules.addendum(CleanupOptions(), "fa").contains("ویرگول"))
    }

    @Test fun optionsPersist() = runBlocking {
        val repo = SettingsRepository(ApplicationProvider.getApplicationContext<Context>())
        assertEquals(CleanupOptions(), repo.getSettings().cleanup)
        val changed = CleanupOptions(setOf("en", "fa"), selfCorrection = false, spokenPunctuation = true, numberedLists = false)
        repo.setCleanupOptions(changed)
        assertEquals(changed, repo.getSettings().cleanup)
        repo.setCleanupOptions(changed.copy(languages = emptySet()))
        assertEquals(emptySet<String>(), repo.getSettings().cleanup.languages)
    }
}
