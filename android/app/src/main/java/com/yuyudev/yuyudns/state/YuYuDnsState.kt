package com.yuyudev.yuyudns.state

import android.content.Context
import com.yuyudev.yuyudns.dns.DohClient
import com.yuyudev.yuyudns.model.ChangelogCommit
import com.yuyudev.yuyudns.model.ConnectionMode
import com.yuyudev.yuyudns.model.DefaultDnsProfiles
import com.yuyudev.yuyudns.model.DnsProfile
import com.yuyudev.yuyudns.model.ReleaseUpdateInfo
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update

data class UiState(
    val connected: Boolean = false,
    val connecting: Boolean = false,
    val statusText: String = "",
    val uptimeSeconds: Long = 0L,
    val exitIp: String = "",
    val coloCity: String = "",
    val latencyMs: Int = -1,
    val connectionMode: ConnectionMode = ConnectionMode.HTTPS_TCP_443,
    val profiles: List<DnsProfile> = DefaultDnsProfiles.list(),
    val selectedProfileIndex: Int = 0,
    val benchmarking: Boolean = false,
    val fastestProfileIndex: Int = -1,
    val customIp1: String = "1.1.1.1",
    val customIp2: String = "1.0.0.1",
    val customDohUrl: String = "https://cloudflare-dns.com/dns-query",
    val dohQueryResult: String = "",
    val dohQuerySuccess: Boolean = false,
    val dohQueryRunning: Boolean = false,
    val language: String = "tr",
    val darkTheme: Boolean = true,
    val changelog: List<ChangelogCommit> = emptyList(),
    val changelogLoading: Boolean = false,
    val changelogError: String = "",
    val updateInfo: ReleaseUpdateInfo = ReleaseUpdateInfo(),
    val updateDownloading: Boolean = false,
    val updateProgress: Int = 0,
    val updateError: String = ""
) {
    val activeProfile: DnsProfile
        get() = profiles.getOrElse(selectedProfileIndex) { profiles.first() }
}

object YuYuDnsRepository {
    const val CURRENT_VERSION = "1.1.3"
    private const val PREFS_NAME = "yuyudns_prefs"

    val dohClient = DohClient()

    private val _state = MutableStateFlow(UiState())
    val state: StateFlow<UiState> = _state.asStateFlow()

    @Volatile
    private var initialized = false

    fun init(context: Context) {
        if (initialized) return
        initialized = true
        val prefs = context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
        val lang = prefs.getString("language", "tr") ?: "tr"
        val dark = prefs.getBoolean("darkTheme", true)
        val mode = ConnectionMode.fromId(prefs.getInt("mode", ConnectionMode.HTTPS_TCP_443.id))
        val customIp1 = prefs.getString("customIp1", "1.1.1.1") ?: "1.1.1.1"
        val customIp2 = prefs.getString("customIp2", "1.0.0.1") ?: "1.0.0.1"
        val customDoh = prefs.getString("customDoh", "https://cloudflare-dns.com/dns-query")
            ?: "https://cloudflare-dns.com/dns-query"
        val profiles = DefaultDnsProfiles.list(customIp1, customIp2, customDoh)
        val selIdx = prefs.getInt("selectedProfile", 0).coerceIn(0, profiles.lastIndex)

        _state.update {
            it.copy(
                language = lang,
                darkTheme = dark,
                connectionMode = mode,
                customIp1 = customIp1,
                customIp2 = customIp2,
                customDohUrl = customDoh,
                profiles = profiles,
                selectedProfileIndex = selIdx
            )
        }
    }

    fun setLanguage(context: Context, lang: String) {
        val clean = if (lang == "en") "en" else "tr"
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit().putString("language", clean).apply()
        _state.update { it.copy(language = clean) }
    }

    fun setDarkTheme(context: Context, dark: Boolean) {
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit().putBoolean("darkTheme", dark).apply()
        _state.update { it.copy(darkTheme = dark) }
    }

    fun setConnectionMode(context: Context, mode: ConnectionMode) {
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit().putInt("mode", mode.id).apply()
        _state.update { it.copy(connectionMode = mode) }
    }

    fun selectProfile(context: Context, index: Int) {
        val bounded = index.coerceIn(0, _state.value.profiles.lastIndex)
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit().putInt("selectedProfile", bounded).apply()
        dohClient.clearCache()
        _state.update { it.copy(selectedProfileIndex = bounded) }
    }

    fun saveCustomDns(context: Context, ip1: String, ip2: String, dohUrl: String) {
        val c1 = ip1.trim().ifBlank { "1.1.1.1" }
        val c2 = ip2.trim().ifBlank { "1.0.0.1" }
        val cd = dohUrl.trim().ifBlank { "https://cloudflare-dns.com/dns-query" }
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit()
            .putString("customIp1", c1)
            .putString("customIp2", c2)
            .putString("customDoh", cd)
            .putInt("selectedProfile", _state.value.profiles.lastIndex)
            .apply()

        dohClient.clearCache()
        _state.update { st ->
            val updated = st.profiles.toMutableList()
            val last = updated.lastIndex
            updated[last] = updated[last].copy(primaryIp = c1, secondaryIp = c2, dohUrl = cd)
            st.copy(
                customIp1 = c1,
                customIp2 = c2,
                customDohUrl = cd,
                profiles = updated,
                selectedProfileIndex = last
            )
        }
    }

    fun updateState(transform: (UiState) -> UiState) {
        _state.update(transform)
    }

    fun formatUptime(secs: Long): String {
        val h = secs / 3600
        val m = (secs % 3600) / 60
        val s = secs % 60
        return "%02d:%02d:%02d".format(h, m, s)
    }

    fun mapColoToCity(colo: String, lang: String): String {
        val en = lang == "en"
        val map = mapOf(
            "IST" to ("İstanbul, TR" to "Istanbul, TR"),
            "ADB" to ("İzmir, TR" to "Izmir, TR"),
            "ESB" to ("Ankara, TR" to "Ankara, TR"),
            "SOF" to ("Sofya, BG" to "Sofia, BG"),
            "ATH" to ("Atina, GR" to "Athens, GR"),
            "FRA" to ("Frankfurt, DE" to "Frankfurt, DE"),
            "AMS" to ("Amsterdam, NL" to "Amsterdam, NL"),
            "VIE" to ("Viyana, AT" to "Vienna, AT"),
            "LHR" to ("Londra, UK" to "London, UK"),
            "CDG" to ("Paris, FR" to "Paris, FR")
        )
        val pair = map[colo]
        return when {
            pair != null -> "${if (en) pair.second else pair.first} ($colo)"
            colo.isNotEmpty() -> "Cloudflare ($colo)"
            else -> if (en) "Encrypted DNS" else "Şifreli DNS"
        }
    }
}
