package com.yuyudev.yuyudns.state

import android.content.Context
import com.yuyudev.yuyudns.dns.CustomDns
import com.yuyudev.yuyudns.dns.DohClient
import com.yuyudev.yuyudns.model.ChangelogCommit
import com.yuyudev.yuyudns.model.ConnectionMode
import com.yuyudev.yuyudns.model.DefaultDnsProfiles
import com.yuyudev.yuyudns.model.DnsProfile
import com.yuyudev.yuyudns.model.ReleaseUpdateInfo
import com.yuyudev.yuyudns.model.VpnGateServer
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import java.io.File
import java.net.InetSocketAddress
import java.net.Socket
import java.util.Base64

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
    val vpnGateServers: List<VpnGateServer> = emptyList(),
    val selectedVpnGateIndex: Int = -1,
    val vpnGateLoading: Boolean = false,
    val vpnGateError: String = "",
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
    val activeVpnGateServer: VpnGateServer?
        get() = vpnGateServers.getOrNull(selectedVpnGateIndex)
}

object YuYuDnsRepository {
    const val CURRENT_VERSION = "1.1.6"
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
        val cachedVg = runCatching {
            val f = File(context.applicationContext.filesDir, "vpngate/servers.csv")
            if (f.exists()) parseVpnGateCsv(f.readText()) else emptyList()
        }.getOrDefault(emptyList())
        val vgIdx = if (cachedVg.isEmpty()) -1 else 0

        _state.update {
            it.copy(
                language = lang,
                darkTheme = dark,
                connectionMode = mode,
                customIp1 = customIp1,
                customIp2 = customIp2,
                customDohUrl = customDoh,
                profiles = profiles,
                selectedProfileIndex = selIdx,
                vpnGateServers = cachedVg,
                selectedVpnGateIndex = vgIdx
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

    /** Saves nothing and returns false when one of the values cannot work. */
    fun saveCustomDns(context: Context, ip1: String, ip2: String, dohUrl: String): Boolean {
        val c1 = ip1.trim().ifBlank { "1.1.1.1" }
        val c2 = ip2.trim().ifBlank { "1.0.0.1" }
        val cd = CustomDns.normalizeUrl(dohUrl.ifBlank { "https://cloudflare-dns.com/dns-query" }) ?: return false
        if (!CustomDns.isIpv4(c1) || !CustomDns.isIpv4(c2)) return false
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
        return true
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

    fun selectVpnGateServer(context: Context, index: Int) {
        val list = _state.value.vpnGateServers
        if (index !in list.indices) return
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit().putInt("mode", ConnectionMode.VPN_GATE.id).apply()
        _state.update {
            it.copy(
                selectedVpnGateIndex = index,
                connectionMode = ConnectionMode.VPN_GATE
            )
        }
    }

    suspend fun refreshVpnGateServers(context: Context) {
        if (_state.value.vpnGateLoading) return
        _state.update { it.copy(vpnGateLoading = true, vpnGateError = "") }
        val res = dohClient.fetchVpnGateCsv()
        res.fold(
            onSuccess = { csv ->
                runCatching {
                    val f = File(context.applicationContext.filesDir, "vpngate/servers.csv")
                    f.parentFile?.mkdirs()
                    f.writeText(csv)
                }
                val parsed = parseVpnGateCsv(csv)
                _state.update { st ->
                    val nextIdx = when {
                        parsed.isEmpty() -> -1
                        st.selectedVpnGateIndex in parsed.indices -> st.selectedVpnGateIndex
                        else -> 0
                    }
                    st.copy(
                        vpnGateServers = parsed,
                        selectedVpnGateIndex = nextIdx,
                        vpnGateLoading = false,
                        vpnGateError = if (parsed.isEmpty()) {
                            if (st.language == "en") "No servers parsed." else "Sunucu listesi çözümlenemedi."
                        } else ""
                    )
                }
                if (parsed.isNotEmpty()) {
                    probeVpnGatePings(parsed)
                }
            },
            onFailure = { e ->
                _state.update { st ->
                    st.copy(
                        vpnGateLoading = false,
                        vpnGateError = (if (st.language == "en") "Failed to fetch list: " else "Liste alınamadı: ") +
                            (e.message ?: "")
                    )
                }
            }
        )
    }

    fun parseVpnGateCsv(raw: String): List<VpnGateServer> {
        val parsed = mutableListOf<VpnGateServer>()
        for (rawLine in raw.lineSequence()) {
            val line = rawLine.trim()
            if (line.isEmpty() || line.startsWith("*") || line.startsWith("#")) continue
            val cols = line.split(',')
            if (cols.size < 15) continue
            val b64 = cols[14].trim()
            if (b64.isEmpty()) continue
            val ovpn = runCatching { String(Base64.getDecoder().decode(b64), Charsets.UTF_8) }.getOrNull() ?: continue
            if (!ovpn.contains("remote ", ignoreCase = true)) continue

            val proto = if (Regex("""(?im)^\s*proto\s+tcp""").containsMatchIn(ovpn)) "TCP" else "UDP"
            parsed.add(
                VpnGateServer(
                    hostName = cols[0].trim(),
                    ip = cols[1].trim(),
                    score = cols[2].trim().toLongOrNull() ?: 0L,
                    pingMs = -1,
                    speedMbps = (cols[4].trim().toDoubleOrNull() ?: 0.0) / 1_000_000.0,
                    countryName = cols[5].trim(),
                    countryCode = cols[6].trim().uppercase().ifEmpty { "VP" },
                    proto = proto,
                    ovpnConfig = ovpn
                )
            )
        }
        parsed.sortWith(
            compareByDescending<VpnGateServer> { it.proto == "TCP" }
                .thenByDescending { it.score }
                .thenByDescending { it.speedMbps }
        )
        val perCountry = mutableMapOf<String, Int>()
        val balanced = mutableListOf<VpnGateServer>()
        for (s in parsed) {
            val cnt = perCountry.getOrDefault(s.countryCode, 0)
            if (cnt >= 4) continue
            perCountry[s.countryCode] = cnt + 1
            balanced.add(s)
            if (balanced.size >= 40) break
        }
        return balanced
    }

    private suspend fun probeVpnGatePings(servers: List<VpnGateServer>) = coroutineScope {
        val portRe = Regex("""(?im)^\s*remote\s+\S+\s+(\d+)""")
        val measured = servers.map { srv ->
            async(Dispatchers.IO) {
                if (srv.proto != "TCP") return@async srv
                val port = portRe.find(srv.ovpnConfig)?.groupValues?.getOrNull(1)?.toIntOrNull() ?: 443
                val t0 = System.nanoTime()
                val ms = runCatching {
                    Socket().use { s ->
                        s.connect(InetSocketAddress(srv.ip, port), 1800)
                    }
                    ((System.nanoTime() - t0) / 1_000_000L).toInt().coerceAtLeast(1)
                }.getOrDefault(-1)
                srv.copy(pingMs = ms)
            }
        }.awaitAll()
        _state.update { it.copy(vpnGateServers = measured) }
    }

    fun mapCountryCodeToLabel(cc: String, fallback: String, lang: String): String {
        val en = lang == "en"
        val map = mapOf(
            "JP" to ("Japonya" to "Japan"),
            "KR" to ("Güney Kore" to "South Korea"),
            "US" to ("ABD" to "United States"),
            "TH" to ("Tayland" to "Thailand"),
            "VN" to ("Vietnam" to "Vietnam"),
            "RO" to ("Romanya" to "Romania"),
            "DE" to ("Almanya" to "Germany"),
            "NL" to ("Hollanda" to "Netherlands"),
            "GB" to ("İngiltere" to "United Kingdom"),
            "FR" to ("Fransa" to "France"),
            "PL" to ("Polonya" to "Poland"),
            "RU" to ("Rusya" to "Russia"),
            "CA" to ("Kanada" to "Canada"),
            "SG" to ("Singapur" to "Singapore"),
            "TW" to ("Tayvan" to "Taiwan"),
            "ID" to ("Endonezya" to "Indonesia"),
            "IN" to ("Hindistan" to "India"),
            "UA" to ("Ukrayna" to "Ukraine"),
            "BR" to ("Brezilya" to "Brazil"),
            "CH" to ("İsviçre" to "Switzerland"),
            "SE" to ("İsveç" to "Sweden"),
            "IT" to ("İtalya" to "Italy"),
            "ES" to ("İspanya" to "Spain"),
            "AT" to ("Avusturya" to "Austria"),
            "TR" to ("Türkiye" to "Turkey")
        )
        val pair = map[cc.trim().uppercase()]
        return when {
            pair != null -> if (en) pair.second else pair.first
            fallback.isNotBlank() -> fallback
            else -> cc
        }
    }
}
