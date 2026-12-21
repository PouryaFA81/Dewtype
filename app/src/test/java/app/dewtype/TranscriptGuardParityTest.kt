// SPDX-License-Identifier: GPL-3.0-or-later
package app.dewtype

import app.dewtype.text.TranscriptGuard
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class TranscriptGuardParityTest {
    @Test
    fun sharedDesktopExamples() {
        val resource = requireNotNull(javaClass.getResourceAsStream("/transcript-guard.tsv"))
        resource.bufferedReader(Charsets.UTF_8).use { reader ->
            val rows = reader.readLines()
            assertTrue(rows.isNotEmpty())
            rows.forEach { row ->
                val (language, input, expected) = row.split('\t')
                assertEquals(row, expected, TranscriptGuard.clean(input, setOf(language)))
                assertEquals(row, input, TranscriptGuard.clean(input, setOf(language), enabled = false))
            }
        }
    }
}
