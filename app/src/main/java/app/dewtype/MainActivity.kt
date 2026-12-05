package app.dewtype

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.compose.runtime.saveable.rememberSaveable
import app.dewtype.ui.BubbleAppearanceScreen
import app.dewtype.data.LastDictationDebugStore
import app.dewtype.ui.CleanupRulesScreen
import app.dewtype.ui.StylesScreen
import app.dewtype.ui.HistoryScreen
import app.dewtype.ui.BackupScreen
import app.dewtype.ui.LanguagesScreen
import app.dewtype.ui.DictionaryScreen
import app.dewtype.ui.Route
import app.dewtype.ui.TipScreen
import app.dewtype.ui.SnippetsScreen
import androidx.activity.enableEdgeToEdge
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.togetherWith
import app.dewtype.ui.theme.HdMotion
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import app.dewtype.data.AppSettings
import app.dewtype.ui.OnboardingScreen
import app.dewtype.ui.SettingsScreen
import app.dewtype.ui.theme.DewtypeTheme
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()

        val repository = (application as DewtypeApp).settingsRepository

        setContent {
            DewtypeTheme {
                val settings by repository.settingsFlow.collectAsStateWithLifecycle(initialValue = AppSettings())
                val scope = rememberCoroutineScope()
                var forceOnboarding by remember { mutableStateOf(false) }

                val showOnboarding = forceOnboarding || !settings.onboardingCompleted
                var route by rememberSaveable { mutableStateOf(Route.HOME) }
                var languagesProfileId by rememberSaveable { mutableStateOf<String?>(null) }
                BackHandler(enabled = !showOnboarding && route != Route.HOME) { route = Route.HOME }

                AnimatedContent(
                    targetState = if (showOnboarding) null else route,
                    transitionSpec = {
                        (fadeIn(tween(220, delayMillis = 60)) + scaleIn(HdMotion.gentle(), initialScale = 0.97f))
                            .togetherWith(fadeOut(tween(120)))
                    },
                    label = "screen"
                ) { target ->
                    if (target == null) {
                        OnboardingScreen(
                            onFinished = {
                                forceOnboarding = false
                                if (!settings.tipShown) route = Route.TIP
                                scope.launch { repository.setOnboardingCompleted(true) }
                            }
                        )
                    } else when (target) {
                        Route.BUBBLE -> BubbleAppearanceScreen(
                            appearance = settings.bubble,
                            onChange = { scope.launch { repository.setBubbleAppearance(it) } },
                            onBack = { route = Route.HOME }
                        )
                        Route.LANGUAGES -> {
                            val profile = settings.profiles.firstOrNull { it.id == languagesProfileId }
                                ?: settings.activeProfile
                            LanguagesScreen(
                                selected = profile?.languageCodes ?: emptySet(),
                                onSave = { chosen ->
                                    scope.launch { profile?.let { repository.setProfileLanguages(it.id, chosen) } }
                                    route = Route.HOME
                                },
                                onBack = { route = Route.HOME }
                            )
                        }
                        Route.BACKUP -> {
                            val context = androidx.compose.ui.platform.LocalContext.current
                            var message by remember { mutableStateOf<String?>(null) }
                            var pendingSecrets by remember { mutableStateOf(false) }
                            val exportLauncher = androidx.activity.compose.rememberLauncherForActivityResult(
                                androidx.activity.result.contract.ActivityResultContracts.CreateDocument("application/json")
                            ) { uri ->
                                if (uri != null) scope.launch {
                                    message = runCatching {
                                        val text = repository.exportBackup(pendingSecrets)
                                        context.contentResolver.openOutputStream(uri)?.use { it.write(text.toByteArray()) }
                                        "Exported" + if (pendingSecrets) " with keys and passwords. Keep the file private." else " without keys or passwords."
                                    }.getOrElse { "Could not write the file." }
                                }
                            }
                            val importLauncher = androidx.activity.compose.rememberLauncherForActivityResult(
                                androidx.activity.result.contract.ActivityResultContracts.OpenDocument()
                            ) { uri ->
                                if (uri != null) scope.launch {
                                    val text = runCatching {
                                        context.contentResolver.openInputStream(uri)?.use { it.readBytes().toString(Charsets.UTF_8) }
                                    }.getOrNull()
                                    message = if (text == null) "Could not read the file." else repository.importBackup(text, restoreSecrets = true)
                                        .fold({ it.describe() }, { it.message ?: "Import failed." })
                                }
                            }
                            BackupScreen(
                                message = message,
                                onExport = { pendingSecrets = it; exportLauncher.launch("dewtype-backup.json") },
                                onImport = { importLauncher.launch(arrayOf("application/json", "text/plain", "*/*")) },
                                onBack = { route = Route.HOME }
                            )
                        }
                        Route.HISTORY -> {
                            val app = application as DewtypeApp
                            val entries by app.historyStore.entries.collectAsStateWithLifecycle()
                            val context = androidx.compose.ui.platform.LocalContext.current
                            HistoryScreen(
                                enabled = settings.historyEnabled,
                                entries = entries,
                                onEnabledChange = { scope.launch { repository.setHistoryEnabled(it) } },
                                onCopy = {
                                    val cm = context.getSystemService(android.content.Context.CLIPBOARD_SERVICE) as android.content.ClipboardManager
                                    cm.setPrimaryClip(android.content.ClipData.newPlainText("Dewtype dictation", it.text))
                                },
                                onDelete = { app.historyStore.remove(it) },
                                onClear = { app.historyStore.clear() },
                                onBack = { route = Route.HOME }
                            )
                        }
                        Route.STYLES -> {
                            val lastDebug by LastDictationDebugStore.lastDebug.collectAsStateWithLifecycle()
                            StylesScreen(
                                styles = settings.styles,
                                lastDictatedApp = lastDebug?.nodeInfo?.packageName,
                                onChange = { scope.launch { repository.setStyles(it) } },
                                onBack = { route = Route.HOME }
                            )
                        }
                        Route.CLEANUP -> CleanupRulesScreen(
                            options = settings.cleanup,
                            onChange = { scope.launch { repository.setCleanupOptions(it) } },
                            onBack = { route = Route.HOME }
                        )
                        Route.TIP -> TipScreen(onDone = {
                            route = Route.HOME
                            scope.launch { repository.setTipShown(true) }
                        })
                        Route.DICTIONARY -> DictionaryScreen(
                            terms = settings.dictionaryTerms,
                            onTermsChange = { scope.launch { repository.saveDictionaryTerms(it) } },
                            onBack = { route = Route.HOME }
                        )
                        Route.SNIPPETS -> SnippetsScreen(
                            snippets = settings.snippets,
                            onSnippetsChange = { scope.launch { repository.saveSnippets(it) } },
                            onBack = { route = Route.HOME }
                        )
                        else -> SettingsScreen(
                            repository = repository,
                            onOpenOnboarding = { forceOnboarding = true },
                            onNavigate = { route = it },
                            onEditLanguages = { id -> languagesProfileId = id; route = Route.LANGUAGES }
                        )
                    }
                }
            }
        }
    }
}
