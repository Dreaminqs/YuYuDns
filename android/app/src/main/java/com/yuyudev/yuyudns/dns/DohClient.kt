package com.yuyudev.yuyudns.dns

import android.os.Build
import com.yuyudev.yuyudns.model.ChangelogCommit
import com.yuyudev.yuyudns.model.DnsProfile
import com.yuyudev.yuyudns.model.ReleaseUpdateInfo
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.withContext
import okhttp3.ConnectionPool
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Protocol
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONArray
import org.json.JSONObject
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.Proxy
import java.net.Socket
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.TimeUnit
import javax.net.SocketFactory

/**
 * Client that goes through a local SOCKS5 proxy. With [resolveLocally] the proxy receives IP addresses:
 * ciadpi cannot look up names on Android.
 */
internal fun socksClient(base: OkHttpClient, port: Int, resolveLocally: Boolean): OkHttpClient {
    val proxy = Proxy(Proxy.Type.SOCKS, InetSocketAddress("127.0.0.1", port))
    if (!resolveLocally) return base.newBuilder().proxy(proxy).build()
    // OkHttp hands names to a SOCKS proxy but resolves them itself for "direct" sockets
    val viaProxy = object : SocketFactory() {
        override fun createSocket() = Socket(proxy)
        override fun createSocket(host: String?, port: Int) = throw UnsupportedOperationException()
        override fun createSocket(host: String?, port: Int, localHost: InetAddress?, localPort: Int) = throw UnsupportedOperationException()
        override fun createSocket(host: InetAddress?, port: Int) = throw UnsupportedOperationException()
        override fun createSocket(host: InetAddress?, port: Int, localAddress: InetAddress?, localPort: Int) = throw UnsupportedOperationException()
    }
    return base.newBuilder().proxy(Proxy.NO_PROXY).socketFactory(viaProxy).build()
}

/**
 * Shared HTTP/2 OkHttp engine with:
 * - 0 ms in-memory DNS TTL cache (512 entries)
 * - Parallel DoH benchmarking across all profiles
 * - Cloudflare WARP trace & keep-alive ping
 * - Live GitHub Changelog & Releases update check
 */
class DohClient(
    private val githubApi: String = "https://api.github.com/repos/Dreaminqs/YuYuDns",
    private val githubWeb: String = "https://github.com/Dreaminqs/YuYuDns"
) {

    private data class CacheEntry(val response: ByteArray, val expiresAtMs: Long)

    private val dnsCache = ConcurrentHashMap<String, CacheEntry>()
    private val dnsMediaType = "application/dns-message".toMediaType()

    private val directClient: OkHttpClient = OkHttpClient.Builder()
        .protocols(listOf(Protocol.HTTP_2, Protocol.HTTP_1_1))
        .connectionPool(ConnectionPool(8, 5, TimeUnit.MINUTES))
        .connectTimeout(5, TimeUnit.SECONDS)
        .readTimeout(6, TimeUnit.SECONDS)
        .writeTimeout(5, TimeUnit.SECONDS)
        .build()

    @Volatile
    private var proxyClient: OkHttpClient? = null

    fun setLocalProxyPort(port: Int?, resolveLocally: Boolean = false) {
        proxyClient = if (port != null && port > 0) socksClient(directClient, port, resolveLocally) else null
        clearCache()
    }

    private fun activeClient(): OkHttpClient = proxyClient ?: directClient

    fun clearCache() {
        dnsCache.clear()
    }

    /** Null when the address is unusable; Request.Builder.url() would throw instead. */
    private fun dnsRequest(dohUrl: String, wire: ByteArray): Request? {
        val url = dohUrl.toHttpUrlOrNull() ?: return null
        return Request.Builder()
            .url(url)
            .header("Accept", "application/dns-message")
            .header("User-Agent", "YuYuDNS-Android/1.1.8")
            .post(wire.toRequestBody(dnsMediaType))
            .build()
    }

    fun resolveWireSync(dohUrl: String, queryPayload: ByteArray): ByteArray? {
        if (queryPayload.size < 12) return null
        val isStdQuery = (queryPayload[2].toInt() and 0xF8) == 0
        val cacheKey = if (isStdQuery) {
            queryPayload.copyOfRange(2, queryPayload.size).joinToString("") { "%02x".format(it) }
        } else {
            null
        }

        if (cacheKey != null) {
            val now = System.currentTimeMillis()
            val entry = dnsCache[cacheKey]
            if (entry != null) {
                if (now < entry.expiresAtMs && entry.response.size >= 12) {
                    val copy = entry.response.copyOf()
                    copy[0] = queryPayload[0]
                    copy[1] = queryPayload[1]
                    return copy
                } else {
                    dnsCache.remove(cacheKey)
                }
            }
        }

        val req = dnsRequest(dohUrl, queryPayload) ?: return null

        return try {
            activeClient().newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) return null
                val bytes = resp.body?.bytes() ?: return null
                if (bytes.size < 12) return null

                val rcode = bytes[3].toInt() and 0x0F
                val hasAnswers = (bytes[6].toInt() != 0 || bytes[7].toInt() != 0)
                if (cacheKey != null && rcode == 0 && hasAnswers) {
                    val now = System.currentTimeMillis()
                    if (dnsCache.size >= 512) {
                        dnsCache.entries.removeIf { now >= it.value.expiresAtMs }
                        if (dnsCache.size >= 512) dnsCache.clear()
                    }
                    val ttlSec = DnsWire.extractClampedTtlSeconds(bytes)
                    dnsCache[cacheKey] = CacheEntry(bytes, now + ttlSec * 1000L)
                }
                bytes
            }
        } catch (_: Exception) {
            null
        }
    }

    suspend fun queryDomain(dohUrl: String, domain: String): Pair<List<String>, Int> = withContext(Dispatchers.IO) {
        val wire = DnsWire.buildQuery(domain)
        val t0 = System.nanoTime()
        val req = dnsRequest(dohUrl, wire) ?: return@withContext emptyList<String>() to -1
        try {
            activeClient().newCall(req).execute().use { resp ->
                val ms = ((System.nanoTime() - t0) / 1_000_000L).toInt().coerceAtLeast(1)
                if (!resp.isSuccessful) return@withContext emptyList<String>() to -1
                val body = resp.body?.bytes() ?: return@withContext emptyList<String>() to -1
                DnsWire.parseARecords(body) to ms
            }
        } catch (_: Exception) {
            emptyList<String>() to -1
        }
    }

    suspend fun benchmarkProfiles(profiles: List<DnsProfile>): List<DnsProfile> = coroutineScope {
        val wire = DnsWire.buildQuery("cloudflare.com", 0x2468)
        profiles.map { profile ->
            async(Dispatchers.IO) {
                val t0 = System.nanoTime()
                val req = dnsRequest(profile.dohUrl, wire) ?: return@async profile.copy(latencyMs = -2)
                val latency = try {
                    activeClient().newCall(req).execute().use { resp ->
                        val ms = ((System.nanoTime() - t0) / 1_000_000L).toInt().coerceAtLeast(1)
                        if (resp.isSuccessful && (resp.body?.bytes()?.size ?: 0) >= 12) ms else -2
                    }
                } catch (_: Exception) {
                    -2
                }
                profile.copy(latencyMs = latency)
            }
        }.awaitAll()
    }

    data class TraceResult(val warpOn: Boolean, val ip: String, val colo: String, val latencyMs: Int, val loc: String = "")

    suspend fun checkDirectTrace(): TraceResult = withContext(Dispatchers.IO) {
        val req = Request.Builder()
            .url("https://www.cloudflare.com/cdn-cgi/trace")
            .header("User-Agent", "YuYuDNS-Android/1.1.8")
            .get()
            .build()
        val t0 = System.nanoTime()
        try {
            directClient.newCall(req).execute().use { resp ->
                val ms = ((System.nanoTime() - t0) / 1_000_000L).toInt().coerceAtLeast(1)
                val body = resp.body?.string().orEmpty()
                val lines = body.lines().associate { line ->
                    line.substringBefore('=', "") to line.substringAfter('=', "")
                }
                val ip = lines["ip"].orEmpty()
                TraceResult(
                    warpOn = resp.isSuccessful && ip.isNotEmpty(),
                    ip = ip,
                    colo = lines["colo"].orEmpty().uppercase(),
                    latencyMs = ms,
                    loc = lines["loc"].orEmpty().uppercase()
                )
            }
        } catch (_: Exception) {
            TraceResult(false, "", "", -1, "")
        }
    }

    suspend fun fetchVpnGateCsv(): Result<String> = withContext(Dispatchers.IO) {
        val client = directClient.newBuilder()
            .connectTimeout(12, TimeUnit.SECONDS)
            .readTimeout(15, TimeUnit.SECONDS)
            .build()
        val req = Request.Builder()
            .url("http://www.vpngate.net/api/iphone/")
            .header("User-Agent", "YuYuDNS-Android/1.1.8")
            .get()
            .build()
        val sb = StringBuilder()
        var validRows = 0
        try {
            client.newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) return@withContext Result.failure(Exception("HTTP ${resp.code}"))
                val reader = resp.body?.charStream()?.buffered()
                    ?: return@withContext Result.failure(Exception("Empty server list"))
                while (true) {
                    val line = try {
                        reader.readLine()
                    } catch (_: Exception) {
                        break
                    } ?: break
                    sb.append(line).append('\n')
                    if (line.isNotEmpty() && !line.startsWith("*") && !line.startsWith("#")) {
                        validRows++
                        if (validRows >= 35) break
                    }
                }
            }
            if (validRows > 0) Result.success(sb.toString())
            else Result.failure(Exception("Empty server list"))
        } catch (e: Exception) {
            if (validRows > 0) Result.success(sb.toString()) else Result.failure(e)
        }
    }

    suspend fun checkCloudflareTrace(viaProxyPort: Int? = null, resolveLocally: Boolean = false): TraceResult = withContext(Dispatchers.IO) {
        val client = if (viaProxyPort != null) {
            socksClient(directClient, viaProxyPort, resolveLocally).newBuilder()
                .connectTimeout(7, TimeUnit.SECONDS)
                .readTimeout(8, TimeUnit.SECONDS)
                .build()
        } else {
            activeClient()
        }
        val req = Request.Builder()
            .url("https://www.cloudflare.com/cdn-cgi/trace")
            .header("User-Agent", "YuYuDNS-Android/1.1.8")
            .get()
            .build()
        val t0 = System.nanoTime()
        try {
            client.newCall(req).execute().use { resp ->
                val ms = ((System.nanoTime() - t0) / 1_000_000L).toInt().coerceAtLeast(1)
                val body = resp.body?.string().orEmpty()
                val lines = body.lines().associate { line ->
                    val k = line.substringBefore('=', "")
                    val v = line.substringAfter('=', "")
                    k to v
                }
                val warp = lines["warp"].orEmpty()
                TraceResult(
                    warpOn = resp.isSuccessful && (warp == "on" || warp == "plus"),
                    ip = lines["ip"].orEmpty(),
                    colo = lines["colo"].orEmpty().uppercase(),
                    latencyMs = ms
                )
            }
        } catch (_: Exception) {
            TraceResult(false, "", "", -1)
        }
    }

    suspend fun measurePing(): Int = withContext(Dispatchers.IO) {
        val req = Request.Builder()
            .url("https://cp.cloudflare.com/generate_204")
            .header("User-Agent", "YuYuDNS-Android/1.1.8")
            .get()
            .build()
        val t0 = System.nanoTime()
        try {
            activeClient().newCall(req).execute().use { resp ->
                val ms = ((System.nanoTime() - t0) / 1_000_000L).toInt().coerceAtLeast(1)
                if (resp.code == 204 || resp.code == 200) ms else -1
            }
        } catch (_: Exception) {
            -1
        }
    }

    suspend fun fetchGitHubChangelog(): Result<List<ChangelogCommit>> = withContext(Dispatchers.IO) {
        val req = Request.Builder()
            .url("https://api.github.com/repos/Dreaminqs/YuYuDns/commits?per_page=25")
            .header("Accept", "application/vnd.github+json")
            .header("User-Agent", "YuYuDNS-Android/1.1.8")
            .get()
            .build()
        try {
            activeClient().newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) return@withContext Result.failure(Exception("HTTP ${resp.code}"))
                val arr = JSONArray(resp.body?.string().orEmpty())
                val fmt = DateTimeFormatter.ofPattern("dd.MM.yyyy · HH:mm").withZone(ZoneId.systemDefault())
                val list = buildList {
                    for (i in 0 until arr.length()) {
                        val obj = arr.getJSONObject(i)
                        val commit = obj.optJSONObject("commit") ?: continue
                        val authorObj = commit.optJSONObject("author")
                        val iso = authorObj?.optString("date").orEmpty()
                        val dateText = runCatching { fmt.format(Instant.parse(iso)) }.getOrDefault(iso)
                        add(
                            ChangelogCommit(
                                sha = obj.optString("sha").take(7),
                                title = commit.optString("message").lineSequence().firstOrNull()?.trim().orEmpty(),
                                author = authorObj?.optString("name").orEmpty(),
                                date = dateText,
                                url = obj.optString("html_url")
                            )
                        )
                    }
                }
                Result.success(list)
            }
        } catch (e: Exception) {
            Result.failure(e)
        }
    }

    suspend fun checkGitHubUpdate(currentVersion: String): ReleaseUpdateInfo = withContext(Dispatchers.IO) {
        val req = Request.Builder()
            .url("$githubApi/releases/latest")
            .header("Accept", "application/vnd.github+json")
            .header("User-Agent", "YuYuDNS-Android/1.1.8")
            .get()
            .build()
        try {
            activeClient().newCall(req).execute().use { resp ->
                // The API is limited per address, and users of a tunnel share theirs with many others. The pages are not.
                if (!resp.isSuccessful) return@withContext checkReleasePage(currentVersion)
                val obj = JSONObject(resp.body?.string().orEmpty())
                val tag = obj.optString("tag_name").trim()
                val notes = obj.optString("body").trim()
                val assets = obj.optJSONArray("assets") ?: JSONArray()
                val files = List(assets.length()) { i ->
                    assets.getJSONObject(i).let { it.optString("name") to it.optString("browser_download_url") }
                }
                ReleaseUpdateInfo(
                    latestVersion = tag,
                    releaseNotes = notes,
                    apkDownloadUrl = apkFor(files),
                    updateAvailable = isNewerVersion(tag, currentVersion)
                )
            }
        } catch (_: Exception) {
            ReleaseUpdateInfo()
        }
    }

    /** The address of the APK for this device among (name, address) pairs, or an empty string. */
    private fun apkFor(files: List<Pair<String, String>>): String {
        val isX86 = Build.SUPPORTED_ABIS.orEmpty().any { it.contains("x86", ignoreCase = true) }
        val apks = files.filter { (name, _) -> name.endsWith(".apk", ignoreCase = true) }
        val best = apks.firstOrNull { (name, _) -> name.contains("x86", ignoreCase = true) == isX86 }
        return (best ?: apks.firstOrNull())?.second.orEmpty()
    }

    /** GitHub's release page tells the latest version by where it redirects to. */
    private fun checkReleasePage(currentVersion: String): ReleaseUpdateInfo {
        fun page(path: String) = Request.Builder().url("$githubWeb/releases/$path")
            .header("User-Agent", "YuYuDNS-Android/1.1.8").build()

        val client = activeClient().newBuilder().followRedirects(false).build()
        val target = client.newCall(page("latest")).execute().use { it.header("Location").orEmpty() }
        val tag = Regex("/releases/tag/(v?[0-9]+(?:\\.[0-9]+)*)$").find(target)?.groupValues?.get(1)
            ?: return ReleaseUpdateInfo()
        if (!isNewerVersion(tag, currentVersion)) return ReleaseUpdateInfo(latestVersion = tag)

        // Without the list of files the app opens the release page instead of downloading
        val files = runCatching {
            client.newCall(page("expanded_assets/$tag")).execute().use { if (it.isSuccessful) it.body?.string() else null }
        }.getOrNull().orEmpty()
        val apks = Regex("/releases/download/${Regex.escape(tag)}/([\\w.-]+\\.apk)\"").findAll(files)
            .map { it.groupValues[1] to "$githubWeb/releases/download/$tag/${it.groupValues[1]}" }.toList()
        return ReleaseUpdateInfo(latestVersion = tag, apkDownloadUrl = apkFor(apks), updateAvailable = true)
    }

    private fun isNewerVersion(latest: String, current: String): Boolean {
        fun parse(v: String): List<Int> {
            val nums = v.trim().removePrefix("v").removePrefix("V")
                .split(Regex("[^0-9]+")).filter { it.isNotEmpty() }.mapNotNull { it.toIntOrNull() }
            return List(3) { idx -> nums.getOrElse(idx) { 0 } }
        }
        val l = parse(latest)
        val c = parse(current)
        for (i in 0..2) {
            if (l[i] > c[i]) return true
            if (l[i] < c[i]) return false
        }
        return false
    }
}
