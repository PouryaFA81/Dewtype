package app.dewtype.data

import kotlinx.serialization.Serializable
import java.util.UUID

@Serializable
enum class ProfilePreset(val label: String, val urlPlaceholder: String) {
    TAILSCALE_HTTP("Tailscale / private (HTTP)", "http://100.x.y.z:8010"),
    LOCAL_NETWORK_HTTP("Local network (HTTP)", "http://192.168.x.x:8010"),
    PUBLIC_HTTPS("Public domain (HTTPS)", "https://stt.example.com")
}

@Serializable
enum class AuthType(val label: String) {
    NONE("None"),
    BEARER("Bearer API key"),
    BASIC("HTTP Basic"),
    CUSTOM_HEADER("Custom header")
}

/**
 * Non-secret server profile metadata stored in DataStore and safe to export.
 * Secrets (API keys, Basic password, custom header value) are stored only in
 * EncryptedSharedPreferences keyed by [id].
 */
@Serializable
data class ServerProfile(
    val id: String = UUID.randomUUID().toString(),
    val name: String,
    val preset: ProfilePreset = ProfilePreset.TAILSCALE_HTTP,
    val baseUrl: String = "",
    val authType: AuthType = AuthType.BEARER,
    val customHeaderName: String = "",
    val sttModel: String = AppSettings.DEFAULT_STT_MODEL,
    val cleanupEnabled: Boolean = false,
    val llmUrl: String = "",
    val llmModel: String = "",
    val llmPrompt: String = AppSettings.DEFAULT_CLEANUP_PROMPT,
    val trustUserCa: Boolean = false,
    /** ISO 639-1 codes this profile is used for. Empty means auto-detect for this profile. */
    val languages: List<String> = emptyList(),
    /** Disabled profiles are skipped by auto-detect and by the profile switcher. */
    val enabled: Boolean = true,
) {
    val languageCodes: Set<String> get() = Languages.sanitize(languages)
    /** Language sent to the speech server, or null to auto-detect. */
    val languageHint: String? get() = Languages.sttCode(languageCodes)

    companion object {
        fun fromPreset(preset: ProfilePreset, name: String? = null): ServerProfile {
            return when (preset) {
                ProfilePreset.TAILSCALE_HTTP -> ServerProfile(
                    name = name ?: "Tailscale",
                    preset = preset,
                    baseUrl = "",
                    authType = AuthType.BEARER
                )
                ProfilePreset.LOCAL_NETWORK_HTTP -> ServerProfile(
                    name = name ?: "Local Network",
                    preset = preset,
                    baseUrl = "",
                    authType = AuthType.BEARER
                )
                ProfilePreset.PUBLIC_HTTPS -> ServerProfile(
                    name = name ?: "Public HTTPS",
                    preset = preset,
                    baseUrl = "",
                    authType = AuthType.BEARER
                )
            }
        }
    }
}

/**
 * Sensitive credentials for a [ServerProfile], stored strictly in EncryptedSharedPreferences.
 */
data class ProfileSecrets(
    val bearerToken: String = "",
    val basicUsername: String = "",
    val basicPassword: String = "",
    val customHeaderValue: String = "",
    val llmApiKey: String = ""
)

data class ResolvedProfile(
    val profile: ServerProfile,
    val secrets: ProfileSecrets
)
