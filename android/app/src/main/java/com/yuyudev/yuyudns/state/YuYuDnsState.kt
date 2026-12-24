package com.yuyudev.yuyudns.state

import android.content.Context
import com.yuyudev.yuyudns.dns.DohClient
import com.yuyudev.yuyudns.model.ChangelogCommit
import com.yuyudev.yuyudns.model.ConnectionMode
import com.yuyudev.yuyudns.model.DefaultDnsProfiles
import com.yuyudev.yuyudns.model.DnsProfile
import com.yuyudev.yuyudns.model.ReleaseUpdateInfo
import com.yuyudev.yuyudns.model.WgProfile
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.UUID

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
    val wgProfiles: List<WgProfile> = emptyList(),
    val selectedWgIndex: Int = -1,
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
    val activeWgProfile: WgProfile?
        get() = wgProfiles.getOrNull(selectedWgIndex)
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
        val wgList = loadWgProfilesFromDisk(context)
        val rawWgIdx = prefs.getInt("selectedWgIndex", 0)
        val wgIdx = if (wgList.isEmpty()) -1 else rawWgIdx.coerceIn(0, wgList.lastIndex)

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
                wgProfiles = wgList,
                selectedWgIndex = wgIdx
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

    private fun wgDir(context: Context): File =
        File(context.applicationContext.filesDir, "wireguard/profiles").apply { mkdirs() }

    private fun wgMetaFile(context: Context): File =
        File(context.applicationContext.filesDir, "wireguard/profiles.json").apply { parentFile?.mkdirs() }

    private fun loadWgProfilesFromDisk(context: Context): List<WgProfile> {
        val meta = wgMetaFile(context)
        if (!meta.exists()) return emptyList()
        return runCatching {
            val arr = JSONArray(meta.readText())
            buildList {
                for (i in 0 until arr.length()) {
                    val o = arr.getJSONObject(i)
                    val fp = o.optString("filePath")
                    if (fp.isNotEmpty() && File(fp).exists()) {
                        add(
                            WgProfile(
                                id = o.optString("id"),
                                name = o.optString("name"),
                                countryCode = o.optString("countryCode", "WG"),
                                endpoint = o.optString("endpoint"),
                                filePath = fp
                            )
                        )
                    }
                }
            }
        }.getOrDefault(emptyList())
    }

    private fun saveWgProfilesToDisk(context: Context, list: List<WgProfile>, selectedIdx: Int) {
        val arr = JSONArray()
        list.forEach { p ->
            arr.put(
                JSONObject().apply {
                    put("id", p.id)
                    put("name", p.name)
                    put("countryCode", p.countryCode)
                    put("endpoint", p.endpoint)
                    put("filePath", p.filePath)
                }
            )
        }
        runCatching { wgMetaFile(context).writeText(arr.toString(2)) }
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit().putInt("selectedWgIndex", selectedIdx).apply()
    }

    fun importWgConfig(context: Context, rawFileName: String, content: String): Boolean {
        if (!content.contains("[Interface]", ignoreCase = true)
            || !content.contains("PrivateKey", ignoreCase = true)
            || !content.contains("[Peer]", ignoreCase = true)
            || !content.contains("PublicKey", ignoreCase = true)
        ) {
            return false
        }
        val id = UUID.randomUUID().toString()
        val dest = File(wgDir(context), "$id.conf")
        dest.writeText(content)

        val baseName = rawFileName.substringAfterLast('/').substringBeforeLast('.').ifBlank { "WireGuard" }
        val cc = detectCountryCode(baseName, content)
        val ep = Regex("""(?im)^\s*Endpoint\s*=\s*([^\s#]+)""").find(content)?.groupValues?.getOrNull(1).orEmpty()

        val profile = WgProfile(id = id, name = baseName, countryCode = cc, endpoint = ep, filePath = dest.absolutePath)
        val updated = _state.value.wgProfiles + profile
        val newIdx = updated.lastIndex
        saveWgProfilesToDisk(context, updated, newIdx)
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit().putInt("mode", ConnectionMode.WIREGUARD.id).apply()
        _state.update {
            it.copy(
                wgProfiles = updated,
                selectedWgIndex = newIdx,
                connectionMode = ConnectionMode.WIREGUARD
            )
        }
        return true
    }

    fun selectWgProfile(context: Context, index: Int) {
        val list = _state.value.wgProfiles
        if (index !in list.indices) return
        saveWgProfilesToDisk(context, list, index)
        context.applicationContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
            .edit().putInt("mode", ConnectionMode.WIREGUARD.id).apply()
        _state.update {
            it.copy(
                selectedWgIndex = index,
                connectionMode = ConnectionMode.WIREGUARD
            )
        }
    }

    fun deleteWgProfile(context: Context, index: Int) {
        val current = _state.value.wgProfiles
        if (index !in current.indices) return
        runCatching { File(current[index].filePath).delete() }
        val updated = current.toMutableList().also { it.removeAt(index) }
        val nextIdx = when {
            updated.isEmpty() -> -1
            _state.value.selectedWgIndex >= updated.size -> updated.lastIndex
            else -> _state.value.selectedWgIndex
        }
        saveWgProfilesToDisk(context, updated, nextIdx)
        _state.update { it.copy(wgProfiles = updated, selectedWgIndex = nextIdx) }
    }

    fun detectCountryCode(nameHint: String, confContent: String): String {
        val known = listOf(
            "NL", "RO", "PL", "US", "JP", "DE", "GB", "UK", "FR", "CH",
            "SE", "NO", "CA", "SG", "AT", "BG", "GR", "IT", "ES", "FI",
            "CZ", "HU", "TR", "KR", "AU", "BR", "UA", "DK", "BE", "IE"
        )
        val scan = buildString {
            append(nameHint).append('\n')
            confContent.lineSequence().take(12).filter { it.trimStart().startsWith("#") }.forEach {
                append(it).append('\n')
            }
        }.uppercase()
        for (cc in known) {
            if (Regex("""(^|[^A-Z])$cc([^A-Z]|$)""").containsMatchIn(scan)) {
                return if (cc == "UK") "GB" else cc
            }
        }
        return "WG"
    }

    fun mapCountryCodeToLabel(cc: String, lang: String): String {
        val en = lang == "en"
        val map = mapOf(
            "NL" to ("Hollanda" to "Netherlands"),
            "RO" to ("Romanya" to "Romania"),
            "PL" to ("Polonya" to "Poland"),
            "US" to ("ABD" to "United States"),
            "JP" to ("Japonya" to "Japan"),
            "DE" to ("Almanya" to "Germany"),
            "GB" to ("İngiltere" to "United Kingdom"),
            "FR" to ("Fransa" to "France"),
            "CH" to ("İsviçre" to "Switzerland"),
            "SE" to ("İsveç" to "Sweden"),
            "NO" to ("Norveç" to "Norway"),
            "CA" to ("Kanada" to "Canada"),
            "SG" to ("Singapur" to "Singapore"),
            "AT" to ("Avusturya" to "Austria"),
            "BG" to ("Bulgaristan" to "Bulgaria"),
            "GR" to ("Yunanistan" to "Greece"),
            "IT" to ("İtalya" to "Italy"),
            "ES" to ("İspanya" to "Spain"),
            "FI" to ("Finlandiya" to "Finland"),
            "CZ" to ("Çekya" to "Czechia"),
            "HU" to ("Macaristan" to "Hungary"),
            "TR" to ("Türkiye" to "Turkey"),
            "KR" to ("Güney Kore" to "South Korea"),
            "AU" to ("Avustralya" to "Australia"),
            "BR" to ("Brezilya" to "Brazil"),
            "UA" to ("Ukrayna" to "Ukraine"),
            "DK" to ("Danimarka" to "Denmark"),
            "BE" to ("Belçika" to "Belgium"),
            "IE" to ("İrlanda" to "Ireland")
        )
        val pair = map[cc.trim().uppercase()]
        return when {
            pair != null -> if (en) pair.second else pair.first
            else -> if (en) "WireGuard Server" else "WireGuard Sunucu"
        }
    }
}
