package app.dewtype.text

import app.dewtype.audio.SilenceGuard
import app.dewtype.audio.WavEncoder
import app.dewtype.data.AppSettings
import app.dewtype.data.LanguageOption
import app.dewtype.data.Languages
import app.dewtype.data.ProfileRouting
import app.dewtype.data.ProfileSecrets
import app.dewtype.data.RoutingPlan
import app.dewtype.data.ServerProfile
import app.dewtype.data.WritingStyle
import app.dewtype.network.AuthHeaderProvider
import app.dewtype.network.CleanupClient
import app.dewtype.network.SttClient
import app.dewtype.network.SttResult
import app.dewtype.network.SttTranscribeRequest
import app.dewtype.network.SttTranscriber

sealed class PipelineResult {
    data class Success(
        val finalText: String,
        val rawText: String,
        val textAfterCleanup: String,
        val sttLatencyMs: Long,
        val cleanupUsedFallback: Boolean = false
    ) : PipelineResult()

    data object NoSpeech : PipelineResult()
    data class Error(val message: String) : PipelineResult()
}

class DictationPipeline(
    private val sttClient: SttTranscriber = SttClient(),
    private val cleanupClient: CleanupClient = CleanupClient()
) {
    suspend fun processPcm(
        pcmSamples: ShortArray,
        settings: AppSettings,
        selectedTextForCommand: String? = null,
        appPackage: String? = null,
        secretsFor: (String) -> ProfileSecrets = { settings.activeSecrets }
    ): PipelineResult {
        val vad = SilenceGuard.evaluate(pcmSamples, energyThreshold = settings.audio.energyThreshold)
        if (!vad.hasSpeech || SilenceGuard.shouldDropResult(vad.speechDurationMs)) {
            return PipelineResult.NoSpeech
        }

        val wavBytes = WavEncoder.encodePcm16ToWav(vad.trimmedSamples)
        return processTrimmedWav(
            wavBytes = wavBytes,
            speechDurationMs = vad.speechDurationMs,
            settings = settings,
            selectedTextForCommand = selectedTextForCommand,
            appPackage = appPackage,
            secretsFor = secretsFor
        )
    }

    suspend fun processTrimmedWav(
        wavBytes: ByteArray,
        speechDurationMs: Int,
        settings: AppSettings,
        selectedTextForCommand: String? = null,
        appPackage: String? = null,
        secretsFor: (String) -> ProfileSecrets = { settings.activeSecrets }
    ): PipelineResult {
        if (SilenceGuard.shouldDropResult(speechDurationMs)) {
            return PipelineResult.NoSpeech
        }

        val prompt = DictionarySnippetProcessor.buildSttPrompt(settings.dictionaryTerms)
        return when (val plan = ProfileRouting.plan(settings)) {
            RoutingPlan.None ->
                PipelineResult.Error("No server profile configured. Add one in Dewtype Settings.")
            is RoutingPlan.Locked -> {
                val result = transcribe(plan.profile, secretsFor, wavBytes, prompt, plan.profile.languageHint, verbose = false)
                when (result) {
                    is SttResult.Error -> PipelineResult.Error(result.message)
                    is SttResult.Success -> finish(
                        raw = result.text,
                        profile = plan.profile,
                        secrets = secretsFor(plan.profile.id),
                        settings = settings,
                        selectedTextForCommand = selectedTextForCommand,
                        appPackage = appPackage,
                        latencyMs = result.latencyMs
                    )
                }
            }
            is RoutingPlan.Auto -> routeAuto(
                plan = plan,
                wavBytes = wavBytes,
                prompt = prompt,
                settings = settings,
                selectedTextForCommand = selectedTextForCommand,
                appPackage = appPackage,
                secretsFor = secretsFor
            )
        }
    }

    private suspend fun routeAuto(
        plan: RoutingPlan.Auto,
        wavBytes: ByteArray,
        prompt: String?,
        settings: AppSettings,
        selectedTextForCommand: String?,
        appPackage: String?,
        secretsFor: (String) -> ProfileSecrets
    ): PipelineResult {
        var first = transcribe(plan.endpoint, secretsFor, wavBytes, prompt, language = null, verbose = true)
        if (first is SttResult.Error && (first.httpCode == 400 || first.httpCode == 422)) {
            first = transcribe(plan.endpoint, secretsFor, wavBytes, prompt, language = null, verbose = false)
        }
        if (first is SttResult.Error) return PipelineResult.Error(first.message)
        val success = first as SttResult.Success

        var detected = success.detectedLanguage
        if (Languages.normalizeCode(detected) == null && success.text.isNotBlank()) {
            val guessed = CleanupRules.detectLanguage(success.text, LanguageOption.AUTO)
            if (ProfileRouting.match(guessed, plan.candidates, plan.preferred) != null) {
                detected = guessed
            }
        }

        val matched = ProfileRouting.match(detected, plan.candidates, plan.preferred)
        val langs = matched?.languageCodes?.ifEmpty { settings.effectiveLanguages } ?: settings.effectiveLanguages
        val inspected = TranscriptGuard.inspect(success.text, langs, settings.transcriptGuard)
        if (matched != null && !inspected.isSuspicious) {
            return finish(
                raw = success.text,
                profile = matched,
                secrets = secretsFor(matched.id),
                settings = settings,
                selectedTextForCommand = selectedTextForCommand,
                appPackage = appPackage,
                latencyMs = success.latencyMs,
                inspected = inspected
            )
        }

        return fallbackLocked(
            plan = plan,
            wavBytes = wavBytes,
            prompt = prompt,
            settings = settings,
            selectedTextForCommand = selectedTextForCommand,
            appPackage = appPackage,
            secretsFor = secretsFor,
            first = success
        )
    }

    private suspend fun fallbackLocked(
        plan: RoutingPlan.Auto,
        wavBytes: ByteArray,
        prompt: String?,
        settings: AppSettings,
        selectedTextForCommand: String?,
        appPackage: String?,
        secretsFor: (String) -> ProfileSecrets,
        first: SttResult.Success
    ): PipelineResult {
        data class Attempt(val profile: ServerProfile, val raw: String, val guard: GuardResult, val latencyMs: Long)

        val attempts = mutableListOf<Attempt>()
        fun add(profile: ServerProfile, raw: String, latencyMs: Long) {
            val langs = profile.languageCodes.ifEmpty { settings.effectiveLanguages }
            attempts += Attempt(profile, raw, TranscriptGuard.inspect(raw, langs, settings.transcriptGuard), latencyMs)
        }

        val firstMatch = ProfileRouting.match(first.detectedLanguage, plan.candidates, plan.preferred)
        add(firstMatch ?: plan.preferred, first.text, first.latencyMs)

        val alreadyTried = mutableSetOf<Pair<Pair<String, String>, String?>>()
        alreadyTried += ProfileRouting.endpointKey(plan.endpoint) to null

        for (profile in plan.candidates) {
            val hints: List<String?> = profile.languageCodes.toList().ifEmpty { listOf(null) }
            for (hint in hints) {
                val key = ProfileRouting.endpointKey(profile) to hint
                if (!alreadyTried.add(key)) continue
                when (val result = transcribe(profile, secretsFor, wavBytes, prompt, hint, verbose = false)) {
                    is SttResult.Error -> Unit
                    is SttResult.Success -> add(profile, result.text, result.latencyMs)
                }
            }
        }

        val detectedCode = Languages.normalizeCode(first.detectedLanguage)
        val best = attempts.minWithOrNull(
            compareBy<Attempt> { it.guard.damage }
                .thenBy { attempt ->
                    if (detectedCode != null && detectedCode in attempt.profile.languageCodes) 0 else 1
                }
                .thenByDescending { it.guard.text.length }
        ) ?: return PipelineResult.NoSpeech
        if (best.guard.text.isBlank() && best.raw.isBlank()) return PipelineResult.NoSpeech
        return finish(
            raw = best.raw,
            profile = best.profile,
            secrets = secretsFor(best.profile.id),
            settings = settings,
            selectedTextForCommand = selectedTextForCommand,
            appPackage = appPackage,
            latencyMs = best.latencyMs,
            inspected = best.guard
        )
    }

    private suspend fun transcribe(
        profile: ServerProfile,
        secretsFor: (String) -> ProfileSecrets,
        wavBytes: ByteArray,
        prompt: String?,
        language: String?,
        verbose: Boolean
    ): SttResult {
        val secrets = secretsFor(profile.id)
        val authHeader = try {
            AuthHeaderProvider.buildAuthHeader(profile, secrets)
        } catch (e: IllegalArgumentException) {
            return SttResult.Error(e.message ?: "Invalid authentication configuration.")
        }
        return sttClient.transcribe(
            SttTranscribeRequest(
                baseUrl = profile.baseUrl,
                audioWavBytes = wavBytes,
                model = profile.sttModel,
                language = language,
                prompt = prompt,
                authHeader = authHeader,
                trustUserCa = profile.trustUserCa,
                responseFormat = if (verbose) "verbose_json" else null
            )
        )
    }

    private suspend fun finish(
        raw: String,
        profile: ServerProfile,
        secrets: ProfileSecrets,
        settings: AppSettings,
        selectedTextForCommand: String?,
        appPackage: String?,
        latencyMs: Long,
        inspected: GuardResult? = null
    ): PipelineResult {
        val langs = profile.languageCodes.ifEmpty { settings.effectiveLanguages }
        val guard = inspected ?: TranscriptGuard.inspect(raw, langs, settings.transcriptGuard)
        val rawText = guard.text
        if (rawText.isBlank()) return PipelineResult.NoSpeech

        val isCommand = !selectedTextForCommand.isNullOrBlank()
        val languageOption = Languages.optionFor(profile.languageCodes)
        val language = CleanupRules.detectLanguage(rawText, languageOption)
        val shouldRunCleanup = isCommand ||
            (profile.cleanupEnabled && CleanupRules.shouldClean(settings.cleanup, rawText, languageOption))
        var workingText = rawText
        var fallbackUsed = false

        val style = if (isCommand) WritingStyle.AS_SPOKEN else settings.styles.styleFor(settings.styles.categoryFor(appPackage))
        val styleHint = StyleFormatter.promptHint(style, language)

        if (shouldRunCleanup) {
            val cleanupResult = cleanupClient.cleanup(
                rawText = rawText,
                llmBaseUrl = profile.llmUrl,
                model = profile.llmModel,
                systemPrompt = profile.llmPrompt + CleanupRules.addendum(settings.cleanup, language) +
                    styleHint.let { if (it.isEmpty()) "" else "\n- $it" },
                dictionaryTerms = settings.dictionaryTerms,
                apiKey = secrets.llmApiKey,
                trustUserCa = profile.trustUserCa,
                selectedTextForCommand = selectedTextForCommand
            )
            workingText = cleanupResult.text
            fallbackUsed = cleanupResult.usedFallback
        }

        val styled = StyleFormatter.apply(workingText, style)
        val expanded = DictionarySnippetProcessor.applySnippets(styled, settings.snippets)
        val normalized = PersianTextNormalizer.normalize(
            text = expanded,
            forcePersian = language == "fa" || languageOption == LanguageOption.PERSIAN
        )

        return PipelineResult.Success(
            finalText = normalized,
            rawText = rawText,
            textAfterCleanup = workingText,
            sttLatencyMs = latencyMs,
            cleanupUsedFallback = fallbackUsed
        )
    }
}
