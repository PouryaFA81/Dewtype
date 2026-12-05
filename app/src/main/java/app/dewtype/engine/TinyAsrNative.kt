// SPDX-License-Identifier: GPL-3.0-or-later
package app.dewtype.engine

/** JNI entry points of libdewtype_asr.so (native/jni/dewtype_asr.c), a thin layer over tinyasr's C API. */
object TinyAsrNative {
    /** Null when the native library loaded; otherwise why it did not. */
    val loadError: String? by lazy {
        try {
            System.loadLibrary("dewtype_asr")
            null
        } catch (e: Throwable) {
            e.message ?: e.javaClass.simpleName
        }
    }

    val isAvailable: Boolean get() = loadError == null

    @JvmStatic external fun nativeVersion(): Int
    /** Loads a pack and the VAD from files. Throws IOException with the reason on failure. */
    @JvmStatic external fun nativeLoad(asrPath: String, vadPath: String, threads: Int): Long
    @JvmStatic external fun nativeFree(handle: Long)
    @JvmStatic external fun nativeLanguages(handle: Long): Array<String>
    /** Pins the calling thread to the big cores; returns how many (0: unknown). */
    @JvmStatic external fun nativePinBigCores(): Int
    /** Returns "<language>\n[{"text":..,"start":..,"end":..,"join":true?}, ...]". */
    @JvmStatic external fun nativeTranscribe(handle: Long, pcm: FloatArray, langs: String?, beam: Int): String
}
