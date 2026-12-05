package app.dewtype

import android.app.Application
import app.dewtype.data.HistoryStore
import app.dewtype.data.SettingsRepository
import app.dewtype.engine.PackStore
import app.dewtype.engine.TinyAsrTranscriber

class DewtypeApp : Application() {
    val historyStore: HistoryStore by lazy { HistoryStore(java.io.File(filesDir, "history.json")) }

    val settingsRepository: SettingsRepository by lazy {
        SettingsRepository(this)
    }

    /** Downloaded tinyasr language packs, in app-private storage. */
    val packStore: PackStore by lazy { PackStore(java.io.File(filesDir, "asr-packs")) }

    /** The on-device speech engine (tinyasr through JNI). */
    val onDeviceEngine: TinyAsrTranscriber by lazy { TinyAsrTranscriber(packStore) }

    /** File transcription jobs (Files tab), with their decoded audio, in app-private storage. */
    val fileJobStore: app.dewtype.files.FileJobStore by lazy { app.dewtype.files.FileJobStore(java.io.File(filesDir, "file-jobs")) }
}
