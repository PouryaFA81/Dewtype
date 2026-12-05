package app.dewtype

import app.dewtype.engine.AsrText
import app.dewtype.engine.ModelPacks
import app.dewtype.engine.TinyAsrNative
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test
import java.io.File

/**
 * Loads the real JNI library and a real pack, and transcribes a WAV. Skipped unless native/host-smoke.sh
 * passes -Ddewtype.asr.hostLibDir, -Ddewtype.asr.models and -Ddewtype.asr.wav.
 */
class TinyAsrHostSmokeTest {
    @Test
    fun loadsLibraryAndTranscribes() {
        val models = System.getProperty("dewtype.asr.models").orEmpty()
        val wav = System.getProperty("dewtype.asr.wav").orEmpty()
        assumeTrue(models.isNotEmpty() && wav.isNotEmpty())

        assertNull(TinyAsrNative.loadError)
        assertEquals(ModelPacks.LIBRARY_VERSION, TinyAsrNative.nativeVersion())
        val pack = File(models).listFiles { f -> f.name.endsWith(".tzf") }!!.sorted().first()
        val handle = TinyAsrNative.nativeLoad(pack.path, File(models, "silero_vad.onnx").path, 1)
        try {
            val langs = TinyAsrNative.nativeLanguages(handle).toList()
            assertTrue(langs.isNotEmpty())
            val (lang, text) = AsrText.parse(
                TinyAsrNative.nativeTranscribe(handle, AsrText.wavToFloats(File(wav).readBytes()), null, 0)
            )
            println("tinyasr ${pack.name} $langs -> [$lang] $text")
            assertTrue(lang in langs)
            assertTrue(text.isNotBlank())
        } finally {
            TinyAsrNative.nativeFree(handle)
        }
    }
}
