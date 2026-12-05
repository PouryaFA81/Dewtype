package app.dewtype

import android.app.Application
import app.dewtype.data.HistoryStore
import app.dewtype.data.SettingsRepository

class DewtypeApp : Application() {
    val historyStore: HistoryStore by lazy { HistoryStore(java.io.File(filesDir, "history.json")) }

    val settingsRepository: SettingsRepository by lazy {
        SettingsRepository(this)
    }
}
