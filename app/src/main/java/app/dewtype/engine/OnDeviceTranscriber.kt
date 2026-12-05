// SPDX-License-Identifier: GPL-3.0-or-later
package app.dewtype.engine

import app.dewtype.network.SttResult
import kotlinx.coroutines.asCoroutineDispatcher
import kotlinx.coroutines.withContext
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.Executors

/** Speech-to-text that runs on the phone with a downloaded pack. */
fun interface OnDeviceTranscriber {
    /**
     * @param languages app language codes to recognise in (the pack decides between several); empty: all of the pack's.
     * @return [SttResult.Success] with the pack's detected language as an app code, or [SttResult.Error].
     */
    suspend fun transcribe(wav: ByteArray, packId: String, languages: Set<String>): SttResult
}

@Serializable
internal data class AsrWord(val text: String, val start: Double = 0.0, val end: Double = 0.0, val join: Boolean = false)

object AsrText {
    private val json = Json { ignoreUnknownKeys = true }

    /** Joins tinyasr words: a space between words, none before a "join" word (Chinese, Khmer) or after a line break. */
    fun join(wordsJson: String): String {
        val words = runCatching { json.decodeFromString<List<AsrWord>>(wordsJson) }.getOrDefault(emptyList())
        val sb = StringBuilder()
        for (w in words) {
            val t = w.text
            if (t.isEmpty()) continue
            val needsSpace = sb.isNotEmpty() && !w.join && !sb.endsWith("\n") && !t.startsWith("\n")
            if (needsSpace) sb.append(' ')
            sb.append(t)
        }
        return sb.toString().trim()
    }

    /** Splits the native result "<lang>\n[words]" into the language code and the joined text. */
    fun parse(result: String): Pair<String?, String> {
        val nl = result.indexOf('\n')
        if (nl < 0) return null to ""
        val lang = result.substring(0, nl).trim().ifEmpty { null }
        return lang to join(result.substring(nl + 1))
    }

    /** 16-bit mono PCM WAV (44-byte header, as WavEncoder writes) to floats in [-1, 1]. */
    fun wavToFloats(wav: ByteArray): FloatArray {
        var offset = 12
        var dataStart = 44
        var dataLen = wav.size - 44
        // Walk the chunks to find "data", in case the header is not the plain 44 bytes.
        while (offset + 8 <= wav.size) {
            val id = String(wav, offset, 4, Charsets.US_ASCII)
            val len = ByteBuffer.wrap(wav, offset + 4, 4).order(ByteOrder.LITTLE_ENDIAN).int
            if (id == "data") { dataStart = offset + 8; dataLen = minOf(len, wav.size - dataStart); break }
            offset += 8 + len
        }
        if (dataLen <= 0) return FloatArray(0)
        val shorts = ByteBuffer.wrap(wav, dataStart, dataLen).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer()
        return FloatArray(shorts.remaining()) { shorts.get(it) / 32768f }
    }
}

/**
 * Runs tinyasr through JNI on one dedicated thread (pinned to the big cores, as tinyasr recommends), keeping the
 * most recently used packs loaded.
 */
class TinyAsrTranscriber(
    private val store: PackStore,
    private val maxLoaded: Int = 2,
) : OnDeviceTranscriber {
    private val executor = Executors.newSingleThreadExecutor { r -> Thread(r, "dewtype-asr").apply { isDaemon = true } }
    private val dispatcher = executor.asCoroutineDispatcher()
    private val loaded = LinkedHashMap<String, Long>()
    private var threads = 0

    override suspend fun transcribe(wav: ByteArray, packId: String, languages: Set<String>): SttResult =
        withContext(dispatcher) {
            val started = System.currentTimeMillis()
            val pack = ModelPacks.find(packId)
                ?: return@withContext SttResult.Error("Choose a language pack for this profile in Dewtype settings.")
            TinyAsrNative.loadError?.let {
                return@withContext SttResult.Error("The on-device engine is not available on this phone ($it).")
            }
            if (!store.isInstalled(pack)) {
                return@withContext SttResult.Error("Download the ${PackLabels.title(pack)} language pack in Dewtype settings.")
            }
            try {
                val handle = handleFor(pack)
                val modelCodes = languages.mapNotNull { pack.modelCode(it) }.joinToString(",").ifEmpty { null }
                val raw = TinyAsrNative.nativeTranscribe(handle, AsrText.wavToFloats(wav), modelCodes, 0)
                val (lang, text) = AsrText.parse(raw)
                val appCode = lang?.let { m -> pack.languages.firstOrNull { it.modelCode.equals(m, true) }?.code ?: m.substringBefore('-') }
                SttResult.Success(text = text, latencyMs = System.currentTimeMillis() - started, detectedLanguage = appCode)
            } catch (e: Exception) {
                SttResult.Error(e.message ?: "On-device transcription failed.")
            }
        }

    private fun handleFor(pack: ModelPack): Long {
        loaded.remove(pack.id)?.let { loaded[pack.id] = it; return it }
        if (threads == 0) threads = TinyAsrNative.nativePinBigCores().coerceIn(1, 4)
        while (loaded.size >= maxLoaded) {
            val oldest = loaded.keys.first()
            loaded.remove(oldest)?.let { TinyAsrNative.nativeFree(it) }
        }
        val handle = TinyAsrNative.nativeLoad(store.packFile(pack).path, store.vadFile.path, threads)
        loaded[pack.id] = handle
        return handle
    }

    /** Frees every loaded pack (after a delete, or when memory is low). */
    suspend fun release() = withContext(dispatcher) {
        loaded.values.forEach { TinyAsrNative.nativeFree(it) }
        loaded.clear()
    }
}
