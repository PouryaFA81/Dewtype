package app.dewtype.text

object PersianTextNormalizer {
    private const val ARABIC_YEH = '\u064A'
    private const val ARABIC_ALEF_MAKSURA = '\u0649'
    private const val PERSIAN_YEH = '\u06CC'
    private const val ARABIC_KAF = '\u0643'
    private const val PERSIAN_KAF = '\u06A9'

    fun containsPersianOrArabicScript(text: String): Boolean {
        for (ch in text) {
            if (ch in '\u0600'..'\u06FF' || ch in '\uFB50'..'\uFDFF' || ch in '\uFE70'..'\uFEFF') {
                return true
            }
        }
        return false
    }

    fun normalize(text: String, forcePersian: Boolean = false): String {
        if (text.isEmpty()) return text
        if (!forcePersian && !containsPersianOrArabicScript(text)) return text

        val sb = StringBuilder(text.length)
        for (ch in text) {
            when (ch) {
                ARABIC_YEH, ARABIC_ALEF_MAKSURA -> sb.append(PERSIAN_YEH)
                ARABIC_KAF -> sb.append(PERSIAN_KAF)
                else -> sb.append(ch)
            }
        }
        return sb.toString()
    }
}
