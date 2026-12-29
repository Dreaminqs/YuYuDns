package com.yuyudev.yuyudns.vpn

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.graphics.BitmapFactory
import android.net.VpnService
import android.os.Build
import android.os.ParcelFileDescriptor
import androidx.core.app.NotificationCompat
import com.yuyudev.yuyudns.MainActivity
import com.yuyudev.yuyudns.R
import com.yuyudev.yuyudns.dns.CustomDns
import com.yuyudev.yuyudns.dns.DnsWire
import com.yuyudev.yuyudns.dns.DohClient.TraceResult
import com.yuyudev.yuyudns.model.ConnectionMode
import com.yuyudev.yuyudns.state.YuYuDnsRepository
import de.blinkt.openvpn.core.ConfigParser
import de.blinkt.openvpn.core.ConnectionStatus
import de.blinkt.openvpn.core.OpenVPNService
import de.blinkt.openvpn.core.ProfileManager
import de.blinkt.openvpn.core.VPNLaunchHelper
import de.blinkt.openvpn.core.VpnStatus
import hev.htproxy.TProxyService
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.StringReader
import java.util.concurrent.atomic.AtomicInteger

class YuYuDnsVpnService : VpnService() {

    companion object {
        const val ACTION_CONNECT = "com.yuyudev.yuyudns.ACTION_CONNECT"
        const val ACTION_DISCONNECT = "com.yuyudev.yuyudns.ACTION_DISCONNECT"
        private const val CHANNEL_ID = "yuyudns_shield_channel"
        private const val NOTIF_ID = 1001
        private const val LOCAL_PROXY_PORT = 40808
        private const val TUN_CLIENT_IP = "10.202.0.1"
        private const val TUN_DNS_IP = "10.202.0.2"

        /** Android itself uses SERVICE_INTERFACE for "Always-on VPN", and null when it restarts the service. */
        fun asksToConnect(action: String?): Boolean =
            action == null || action == ACTION_CONNECT || action == SERVICE_INTERFACE

        fun start(context: Context) {
            val intent = Intent(context, YuYuDnsVpnService::class.java).setAction(ACTION_CONNECT)
            context.startForegroundService(intent)
        }

        fun stop(context: Context) {
            val intent = Intent(context, YuYuDnsVpnService::class.java).setAction(ACTION_DISCONNECT)
            context.startService(intent)
        }
    }

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val sessionGen = AtomicInteger(0)

    private var tunFd: ParcelFileDescriptor? = null
    @Volatile
    private var usqueProc: Process? = null
    private var tunReaderJob: Job? = null
    private var uptimeJob: Job? = null
    private var keepaliveJob: Job? = null
    private var connectJob: Job? = null
    private val tunWriteLock = Any()
    @Volatile
    private var ovpnActive = false
    @Volatile
    private var ovpnConnectedSignal = false
    @Volatile
    private var ovpnLevel: ConnectionStatus? = null
    private var ovpnStateListener: VpnStatus.StateListener? = null
    @Volatile
    private var tunBridgeActive = false
    @Volatile
    private var dnsFilter: TunDnsFilter? = null
    /** Set only while a tunnel is established. */
    @Volatile
    private var health: TunnelHealth? = null

    override fun onCreate() {
        super.onCreate()
        YuYuDnsRepository.init(this)
        createNotificationChannel()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val action = intent?.action
        if (action == ACTION_DISCONNECT) {
            stopShield()
            stopSelf()
            return START_NOT_STICKY
        }
        if (asksToConnect(action)) {
            startForegroundCompat(buildNotification(connecting = true))
            startShield()
        }
        return START_STICKY
    }

    override fun onRevoke() {
        stopShield()
        stopSelf()
        super.onRevoke()
    }

    override fun onDestroy() {
        val st = YuYuDnsRepository.state.value
        // After a failure the reason must stay on screen
        if (st.connected || st.connecting) stopShield() else teardownInternal()
        scope.cancel()
        super.onDestroy()
    }

    private fun startShield() {
        val gen = sessionGen.incrementAndGet()
        teardownInternal()

        val st = YuYuDnsRepository.state.value
        val mode = st.connectionMode
        val profile = st.activeProfile
        val isEn = st.language == "en"

        YuYuDnsRepository.updateState {
            it.copy(
                connecting = true,
                connected = false,
                statusText = if (isEn) "Establishing encrypted tunnel..." else "Şifreli bağlantı kuruluyor..."
            )
        }

        connectJob = scope.launch {
            try {
                if (mode == ConnectionMode.BYEDPI) {
                    if (!checkDohAddress(gen, isEn)) return@launch
                    val ciadpiBin = File(applicationInfo.nativeLibraryDir, "libciadpi.so")
                    if (!ciadpiBin.exists() || !ciadpiBin.canExecute()) {
                        failAndStop(gen, if (isEn) "ByeDPI engine not found on this device" else "ByeDPI motoru bu cihazda bulunamadı")
                        return@launch
                    }
                    YuYuDnsRepository.updateState {
                        it.copy(
                            statusText = if (isEn) "Starting DPI bypass..."
                            else "DPI aşma başlatılıyor..."
                        )
                    }
                    val cfgDir = File(filesDir, "usque").apply { mkdirs() }
                    val proc = ProcessBuilder(
                        ciadpiBin.absolutePath,
                        "-i", "127.0.0.1",
                        "-p", LOCAL_PROXY_PORT.toString(),
                        "-s", "1",
                        "-r", "1+s",
                        "-Ar",
                        "-o", "1",
                        "-r", "1+s"
                    ).directory(cfgDir).redirectErrorStream(true).start()
                    usqueProc = proc
                    watchEngine(gen, proc)

                    delay(500)
                    if (!proc.isAlive) {
                        failAndStop(gen, if (isEn) "ByeDPI failed to start" else "ByeDPI başlatılamadı")
                        return@launch
                    }

                    YuYuDnsRepository.dohClient.setLocalProxyPort(LOCAL_PROXY_PORT, resolveLocally = true)
                    openFullSystemTunInterface(cfgDir, profile.primaryIp, profile.secondaryIp, dnsOverHttps = true)
                    val trace = firstWorkingTrace(gen, attempts = 3) {
                        YuYuDnsRepository.dohClient.checkCloudflareTrace(viaProxyPort = LOCAL_PROXY_PORT, resolveLocally = true)
                    }
                    if (gen != sessionGen.get()) return@launch
                    if (trace.ip.isEmpty()) {
                        failAndStop(gen, if (isEn) "DPI bypass started but no traffic gets through" else "DPI aşma başladı ama trafik geçmiyor")
                        return@launch
                    }
                    checkDohAnswers(gen, isEn) ?: return@launch
                    onConnectedSuccess(
                        gen = gen,
                        exitIp = trace.ip,
                        coloCity = if (isEn) "Direct · DPI" else "Doğrudan · DPI",
                        latencyMs = trace.latencyMs,
                        probe = ::probeDoh
                    )
                    return@launch
                }

                if (mode == ConnectionMode.VPN_GATE) {
                    val srv = st.activeVpnGateServer
                    if (srv == null) {
                        failAndStop(
                            gen,
                            if (isEn) "Refresh and pick a country server first"
                            else "Önce canlı ülke listesini yenileyip bir ülke seçin"
                        )
                        return@launch
                    }
                    val countryLabel = YuYuDnsRepository.mapCountryCodeToLabel(srv.countryCode, srv.countryName, st.language)
                    YuYuDnsRepository.updateState {
                        it.copy(
                            statusText = if (isEn) "Connecting to $countryLabel (${srv.proto})..."
                            else "$countryLabel sunucusuna bağlanıyor (${srv.proto})..."
                        )
                    }
                    val cp = ConfigParser()
                    cp.parseConfig(StringReader(srv.ovpnConfig))
                    val vp = cp.convertProfile()
                    vp.mName = "YuYuDNS · $countryLabel"
                    vp.mUsername = "vpn"
                    vp.mPassword = "vpn"
                    vp.mOverrideDNS = true
                    vp.mDNS1 = profile.primaryIp.trim().ifBlank { "1.1.1.1" }
                    vp.mDNS2 = profile.secondaryIp.trim().ifBlank { "1.0.0.1" }
                    vp.mDataCiphers = "AES-256-GCM:AES-128-GCM:CHACHA20-POLY1305:AES-128-CBC"

                    ovpnConnectedSignal = false
                    ovpnLevel = null
                    var replaying = true // addStateListener first repeats the last event of the previous connection
                    val listener = object : VpnStatus.StateListener {
                        override fun updateState(
                            state: String?,
                            logmessage: String?,
                            localizedResId: Int,
                            level: ConnectionStatus?,
                            intent: Intent?
                        ) {
                            if (replaying) return
                            ovpnLevel = level
                            if (level == ConnectionStatus.LEVEL_CONNECTED) {
                                ovpnConnectedSignal = true
                            }
                            val h = health ?: return
                            h.onOpenVpnLevel(level)
                            // Not from this callback: stopping removes the listener that is being called
                            scope.launch { syncLink(gen, h) }
                        }
                        override fun setConnectedVPN(uuid: String?) {}
                    }
                    ovpnStateListener = listener
                    VpnStatus.addStateListener(listener)
                    replaying = false

                    YuYuDnsRepository.dohClient.setLocalProxyPort(null)
                    ProfileManager.setTemporaryProfile(applicationContext, vp)
                    ovpnActive = true
                    VPNLaunchHelper.startOpenVpn(vp, applicationContext, "YuYuDNS", true)

                    var waited = 0
                    while (isActive && gen == sessionGen.get() && !ovpnConnectedSignal && waited < 22_000) {
                        delay(500)
                        waited += 500
                    }
                    if (gen != sessionGen.get()) return@launch
                    if (!ovpnConnectedSignal) {
                        failAndStop(
                            gen,
                            if (isEn) "Server timed out — try another country server"
                            else "Sunucu yanıt vermedi — listeden başka sunucu deneyin"
                        )
                        return@launch
                    }

                    delay(600)
                    val trace = firstWorkingTrace(gen, attempts = 4) { YuYuDnsRepository.dohClient.checkDirectTrace() }
                    if (gen != sessionGen.get()) return@launch
                    if (trace.ip.isEmpty()) {
                        failAndStop(
                            gen,
                            if (isEn) "Tunnel opened but no traffic gets through — try another server"
                            else "Tünel açıldı ama trafik geçmiyor — başka sunucu deneyin"
                        )
                        return@launch
                    }
                    val cityLabel = if (trace.loc.isNotEmpty()) {
                        val c = YuYuDnsRepository.mapCountryCodeToLabel(trace.loc, countryLabel, YuYuDnsRepository.state.value.language)
                        if (trace.colo.isNotEmpty()) "$c (${trace.colo})" else "$c (${trace.loc})"
                    } else {
                        "$countryLabel (${srv.countryCode})"
                    }
                    onConnectedSuccess(
                        gen = gen,
                        exitIp = trace.ip,
                        coloCity = cityLabel,
                        latencyMs = trace.latencyMs
                    )
                    return@launch
                }

                if (mode == ConnectionMode.DOH_ONLY) {
                    startDohOnly(gen, if (isEn) "Direct IP" else "Doğrudan IP", isEn)
                    return@launch
                }

                // Modes HTTPS_TCP_443 and FAST_QUIC use bundled libusque.so (SOCKS5 TCP+UDP) + hev-socks5-tunnel (full-system TUN)
                val usqueBin = File(applicationInfo.nativeLibraryDir, "libusque.so")
                if (!usqueBin.exists() || !usqueBin.canExecute()) {
                    startDohOnly(gen, if (isEn) "Direct IP (DoH)" else "Doğrudan IP (DoH)", isEn)
                    return@launch
                }

                val cfgDir = File(filesDir, "usque").apply { mkdirs() }
                val cfgFile = File(cfgDir, "config.json")
                if (cfgFile.exists() && !cfgFile.readText().contains("162.159.198.")) {
                    cfgFile.delete()
                }
                if (!cfgFile.exists()) {
                    YuYuDnsRepository.updateState {
                        it.copy(statusText = if (isEn) "Enrolling free WARP device key..." else "Ücretsiz WARP cihaz anahtarı oluşturuluyor...")
                    }
                    val ok = WarpRegistrar.registerAndWriteConfig(cfgFile)
                    if (!ok || !cfgFile.exists()) {
                        cfgFile.delete()
                        failAndStop(gen, if (isEn) "WARP device registration failed" else "WARP kaydı başarısız oldu")
                        return@launch
                    }
                }

                var useHttp2 = (mode == ConnectionMode.HTTPS_TCP_443)
                var trace = launchUsqueAndVerify(gen, usqueBin, cfgDir, cfgFile, profile.primaryIp, profile.secondaryIp, useHttp2)

                // Automatic QUIC -> TCP 443 HTTP/2 fallback on restricted Wi-Fi (e.g. Eduroam)
                if (!trace.warpOn && !useHttp2 && gen == sessionGen.get()) {
                    YuYuDnsRepository.updateState {
                        it.copy(statusText = if (isEn) "UDP 443 restricted → switching to TCP 443..." else "UDP 443 kısıtlı → TCP 443'e geçiliyor...")
                    }
                    killUsque()
                    useHttp2 = true
                    trace = launchUsqueAndVerify(gen, usqueBin, cfgDir, cfgFile, profile.primaryIp, profile.secondaryIp, true)
                }

                if (gen != sessionGen.get()) return@launch
                if (!trace.warpOn) {
                    failAndStop(gen, if (isEn) "Could not reach Cloudflare MASQUE server" else "Cloudflare MASQUE sunucusuna ulaşılamadı")
                    return@launch
                }

                YuYuDnsRepository.dohClient.setLocalProxyPort(LOCAL_PROXY_PORT)
                openFullSystemTunInterface(cfgDir, profile.primaryIp, profile.secondaryIp)
                onConnectedSuccess(
                    gen = gen,
                    exitIp = trace.ip,
                    coloCity = YuYuDnsRepository.mapColoToCity(trace.colo, YuYuDnsRepository.state.value.language),
                    latencyMs = trace.latencyMs
                )
            } catch (e: Exception) {
                failAndStop(gen, e.message ?: "Connection error")
            }
        }
    }

    private suspend fun startDohOnly(gen: Int, exitLabel: String, isEn: Boolean) {
        YuYuDnsRepository.dohClient.setLocalProxyPort(null)
        if (!checkDohAddress(gen, isEn)) return
        val ms = checkDohAnswers(gen, isEn) ?: return
        openDohOnlyTunInterface()
        val name = YuYuDnsRepository.state.value.activeProfile.name
        onConnectedSuccess(gen, exitIp = exitLabel, coloCity = name, latencyMs = ms, probe = ::probeDoh)
    }

    /** An address saved by an older version may be unusable. */
    private fun checkDohAddress(gen: Int, isEn: Boolean): Boolean {
        val url = YuYuDnsRepository.state.value.activeProfile.dohUrl
        if (CustomDns.normalizeUrl(url) == url) return true
        failAndStop(gen, if (isEn) "The custom DoH address is not valid" else "Özel DoH adresi geçerli değil")
        return false
    }

    /** The resolver's latency, or null after stopping because it does not answer. */
    private suspend fun checkDohAnswers(gen: Int, isEn: Boolean): Int? {
        var ms = probeDoh()
        if (ms <= 0) ms = probeDoh()
        if (gen != sessionGen.get()) return null
        if (ms > 0) return ms
        val name = YuYuDnsRepository.state.value.activeProfile.name
        failAndStop(gen, if (isEn) "$name is not answering" else "$name yanıt vermiyor")
        return null
    }

    /** Asks the selected resolver itself; its latency in ms, or -1 when it does not answer. */
    private suspend fun probeDoh(): Int =
        YuYuDnsRepository.dohClient.queryDomain(YuYuDnsRepository.state.value.activeProfile.dohUrl, "cloudflare.com").second

    private suspend fun firstWorkingTrace(gen: Int, attempts: Int, request: suspend () -> TraceResult): TraceResult {
        var trace = request()
        var left = attempts - 1
        while (trace.ip.isEmpty() && left-- > 0 && gen == sessionGen.get()) {
            delay(1200)
            trace = request()
        }
        return trace
    }

    /** Keeps the engine's output pipe empty and notices when the engine dies. */
    private fun watchEngine(gen: Int, proc: Process) {
        scope.launch {
            runCatching {
                proc.inputStream.bufferedReader().use { r ->
                    while (isActive && r.readLine() != null) { /* drain */ }
                }
            }
            runCatching { proc.waitFor() }
            val h = health ?: return@launch // still connecting: the connect job checks the process itself
            if (proc !== usqueProc) return@launch
            h.onProcessExit()
            syncLink(gen, h)
        }
    }

    private suspend fun launchUsqueAndVerify(
        gen: Int,
        usqueBin: File,
        cfgDir: File,
        cfgFile: File,
        dns1: String,
        dns2: String,
        useHttp2: Boolean
    ): TraceResult {
        val args = mutableListOf(
            usqueBin.absolutePath,
            "-c", cfgFile.absolutePath,
            "socks",
            "-b", "127.0.0.1",
            "-p", LOCAL_PROXY_PORT.toString()
        )
        if (useHttp2) args += "--http2"
        args += listOf("--always-reconnect", "-S", "-d", dns1)
        if (dns2.isNotBlank() && dns2 != dns1) args += listOf("-d", dns2)
        if (dns1 != "1.1.1.1" && dns2 != "1.1.1.1") args += listOf("-d", "1.1.1.1")

        val proc = ProcessBuilder(args)
            .directory(cfgDir)
            .redirectErrorStream(true)
            .start()
        usqueProc = proc

        watchEngine(gen, proc)

        delay(1200)
        repeat(4) { attempt ->
            if (gen != sessionGen.get() || !proc.isAlive) {
                return TraceResult(false, "", "", -1)
            }
            val res = YuYuDnsRepository.dohClient.checkCloudflareTrace(viaProxyPort = LOCAL_PROXY_PORT)
            if (res.warpOn) return res
            if (!useHttp2 && attempt >= 1) return res
            delay(1300)
        }
        return TraceResult(false, "", "", -1)
    }

    private fun openFullSystemTunInterface(cfgDir: File, primaryDns: String, secondaryDns: String, dnsOverHttps: Boolean = false) {
        val dns1 = primaryDns.trim().ifBlank { "1.1.1.1" }
        val dns2 = secondaryDns.trim()

        val builder = Builder()
            .setSession("YuYuDNS")
            .setMtu(1280)
            .addAddress(TUN_CLIENT_IP, 30)
            .addRoute("0.0.0.0", 0)
            // No IPv6 here: the engines cannot carry it, so apps that tried it first got "connection reset".
            // Android blocks a family the VPN does not configure, so nothing leaks around the tunnel.
            .addDnsServer(dns1)

        if (dns2.isNotBlank() && dns2 != dns1) {
            builder.addDnsServer(dns2)
        }

        // Exclude YuYuDNS (and libusque.so child process) so MASQUE traffic never loops into TUN
        runCatching { builder.addDisallowedApplication(packageName) }

        val fd = builder.establish() ?: throw IllegalStateException("VPN permission not granted")
        tunFd = fd

        val tproxyCfg = File(cfgDir, "tproxy.yml")
        tproxyCfg.writeText(
            """
            tunnel:
              mtu: 1280
              ipv4: $TUN_CLIENT_IP

            socks5:
              port: $LOCAL_PROXY_PORT
              address: 127.0.0.1
              udp: 'udp'

            misc:
              task-stack-size: 81920
              tcp-buffer-size: 65536
              connect-timeout: 10000
              tcp-read-write-timeout: 300000
              udp-read-write-timeout: 60000
              log-level: warn
            """.trimIndent() + "\n"
        )

        val bridgeFd = if (dnsOverHttps) {
            val filter = TunDnsFilter(fd, scope) { query ->
                YuYuDnsRepository.dohClient.resolveWireSync(YuYuDnsRepository.state.value.activeProfile.dohUrl, query)
            }
            dnsFilter = filter
            filter.bridgeEnd.fd
        } else {
            fd.fd
        }
        val started = TProxyService.TProxyStartService(tproxyCfg.absolutePath, bridgeFd)
        tunBridgeActive = started
        if (!started) {
            closeTun()
            throw IllegalStateException("Failed to start full-system TUN bridge")
        }
    }

    private fun openDohOnlyTunInterface() {
        val builder = Builder()
            .setSession("YuYuDNS")
            .setMtu(1500)
            .addAddress(TUN_CLIENT_IP, 30)
            .addDnsServer(TUN_DNS_IP)
            .addRoute(TUN_DNS_IP, 32)
            .setBlocking(true)

        runCatching { builder.addDisallowedApplication(packageName) }

        val fd = builder.establish() ?: throw IllegalStateException("VPN permission not granted")
        tunFd = fd

        val input = FileInputStream(fd.fileDescriptor)
        val output = FileOutputStream(fd.fileDescriptor)

        tunReaderJob = scope.launch {
            val buf = ByteArray(32767)
            while (isActive) {
                val len = try {
                    input.read(buf)
                } catch (_: Exception) {
                    break
                }
                if (len <= 0) continue

                val req = DnsWire.parseIpv4UdpDns(buf, len) ?: continue
                launch {
                    val dohUrl = YuYuDnsRepository.state.value.activeProfile.dohUrl
                    val respBytes = YuYuDnsRepository.dohClient.resolveWireSync(dohUrl, req.dnsPayload)
                        ?: return@launch
                    val replyPkt = DnsWire.buildIpv4UdpReply(req, respBytes)
                    synchronized(tunWriteLock) {
                        runCatching { output.write(replyPkt) }
                    }
                }
            }
        }
    }

    @Synchronized
    private fun onConnectedSuccess(
        gen: Int,
        exitIp: String,
        coloCity: String,
        latencyMs: Int,
        probe: suspend () -> Int = { YuYuDnsRepository.dohClient.measurePing() }
    ) {
        if (gen != sessionGen.get()) return // stopped meanwhile
        val isEn = YuYuDnsRepository.state.value.language == "en"
        val h = TunnelHealth()
        YuYuDnsRepository.updateState {
            it.copy(
                connected = true,
                connecting = false,
                exitIp = exitIp,
                coloCity = coloCity,
                latencyMs = latencyMs,
                uptimeSeconds = 0L,
                statusText = activeStatus(isEn)
            )
        }
        updateNotification(connecting = false)
        health = h
        // The tunnel may have gone down after the last check and before health was set
        if (usqueProc?.isAlive == false) h.onProcessExit()
        h.onOpenVpnLevel(ovpnLevel)

        uptimeJob = scope.launch {
            var secs = 0L
            while (isActive && gen == sessionGen.get()) {
                delay(1000)
                secs++
                YuYuDnsRepository.updateState { it.copy(uptimeSeconds = secs) }
            }
        }

        keepaliveJob = scope.launch {
            delay(1500)
            while (isActive && gen == sessionGen.get()) {
                if (tunBridgeActive && !TProxyService.TProxyIsRunning() || dnsFilter?.isRunning == false) h.onProcessExit()
                val ms = probe()
                if (gen != sessionGen.get()) return@launch
                h.onProbe(ms > 0)
                if (ms > 0) YuYuDnsRepository.updateState { it.copy(latencyMs = ms) }
                syncLink(gen, h)
                delay(if (h.suspicious) 5_000 else 25_000)
            }
        }
        syncLink(gen, h)
    }

    private fun activeStatus(isEn: Boolean) =
        if (isEn) "Shield active · Encrypted DNS & Tunnel" else "Kalkan aktif · Şifreli DNS ve Tünel"

    /** Makes the screen, notification and quick tile say what the tunnel is really doing. */
    @Synchronized
    private fun syncLink(gen: Int, h: TunnelHealth) {
        if (gen != sessionGen.get()) return
        val st = YuYuDnsRepository.state.value
        val isEn = st.language == "en"
        when (h.link) {
            TunnelHealth.Link.LOST -> failAndStop(
                gen,
                if (isEn) "Connection lost · Your traffic is no longer protected"
                else "Bağlantı koptu · Trafiğiniz artık korunmuyor"
            )
            TunnelHealth.Link.RECONNECTING -> if (st.connected) {
                YuYuDnsRepository.updateState {
                    it.copy(
                        connected = false,
                        connecting = true,
                        statusText = if (isEn) "No traffic gets through · Reconnecting..." else "Trafik geçmiyor · Yeniden bağlanıyor..."
                    )
                }
                updateNotification(connecting = true)
            }
            TunnelHealth.Link.UP -> if (!st.connected) {
                YuYuDnsRepository.updateState {
                    it.copy(connected = true, connecting = false, statusText = activeStatus(isEn))
                }
                updateNotification(connecting = false)
            }
        }
    }

    @Synchronized
    private fun failAndStop(gen: Int, reason: String) {
        if (!sessionGen.compareAndSet(gen, gen + 1)) return // stopped or restarted meanwhile
        teardownInternal()
        YuYuDnsRepository.dohClient.setLocalProxyPort(null)
        YuYuDnsRepository.updateState {
            it.copy(
                connected = false,
                connecting = false,
                uptimeSeconds = 0L,
                exitIp = "",
                coloCity = "",
                latencyMs = -1,
                statusText = reason
            )
        }
        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf()
    }

    @Synchronized
    private fun stopShield() {
        sessionGen.incrementAndGet()
        teardownInternal()
        YuYuDnsRepository.dohClient.setLocalProxyPort(null)
        val isEn = YuYuDnsRepository.state.value.language == "en"
        YuYuDnsRepository.updateState {
            it.copy(
                connected = false,
                connecting = false,
                uptimeSeconds = 0L,
                exitIp = "",
                coloCity = "",
                latencyMs = -1,
                statusText = if (isEn) "Ready for encrypted tunnel" else "Şifreli tünel için hazır"
            )
        }
        stopForeground(STOP_FOREGROUND_REMOVE)
    }

    @Synchronized
    private fun teardownInternal() {
        health = null
        ovpnLevel = null
        tunBridgeActive = false
        connectJob?.cancel(); connectJob = null
        uptimeJob?.cancel(); uptimeJob = null
        keepaliveJob?.cancel(); keepaliveJob = null
        tunReaderJob?.cancel(); tunReaderJob = null
        ovpnStateListener?.let { l ->
            runCatching { VpnStatus.removeStateListener(l) }
        }
        ovpnStateListener = null
        if (ovpnActive) {
            ovpnActive = false
            ovpnConnectedSignal = false
            runCatching {
                val stopIntent = Intent(applicationContext, OpenVPNService::class.java).apply {
                    action = OpenVPNService.DISCONNECT_VPN
                }
                startService(stopIntent)
            }
        }
        runCatching {
            if (TProxyService.TProxyIsRunning()) {
                TProxyService.TProxyStopService()
            }
        }
        closeTun()
        killUsque()
    }

    private fun closeTun() {
        val filter = dnsFilter
        if (filter != null) filter.close() else runCatching { tunFd?.close() }
        dnsFilter = null
        tunFd = null
    }

    private fun killUsque() {
        val p = usqueProc ?: return
        usqueProc = null // first, so watchEngine() does not take this for a crash
        runCatching { p.destroy() }
        runCatching { if (p.isAlive) p.destroyForcibly() }
    }

    private fun createNotificationChannel() {
        val nm = getSystemService(NotificationManager::class.java)
        val ch = NotificationChannel(CHANNEL_ID, "YuYuDNS Shield", NotificationManager.IMPORTANCE_LOW).apply {
            description = "Active encrypted DNS and tunnel status"
            setShowBadge(false)
        }
        nm.createNotificationChannel(ch)
    }

    private fun startForegroundCompat(notification: Notification) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            startForeground(NOTIF_ID, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE)
        } else {
            startForeground(NOTIF_ID, notification)
        }
    }

    private fun updateNotification(connecting: Boolean) {
        val nm = getSystemService(NotificationManager::class.java)
        nm.notify(NOTIF_ID, buildNotification(connecting))
    }

    private fun buildNotification(connecting: Boolean): Notification {
        val st = YuYuDnsRepository.state.value
        val openIntent = PendingIntent.getActivity(
            this, 0, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )
        val stopIntent = PendingIntent.getService(
            this, 1, Intent(this, YuYuDnsVpnService::class.java).setAction(ACTION_DISCONNECT),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )
        val title = if (connecting) "YuYuDNS · Bağlanıyor..." else "YuYuDNS · Kalkan Aktif"
        val body = "${st.activeProfile.name} · ${if (st.coloCity.isNotEmpty()) st.coloCity else "DoH"}"

        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_shield_notif)
            .setLargeIcon(BitmapFactory.decodeResource(resources, R.drawable.yuyu_logo))
            .setContentTitle(title)
            .setContentText(body)
            .setOngoing(true)
            .setContentIntent(openIntent)
            .addAction(0, if (st.language == "en") "Disconnect" else "Bağlantıyı kes", stopIntent)
            .build()
    }
}
