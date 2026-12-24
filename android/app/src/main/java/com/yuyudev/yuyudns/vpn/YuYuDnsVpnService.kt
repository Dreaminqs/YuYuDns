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
import com.yuyudev.yuyudns.dns.DnsWire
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
    private var ovpnStateListener: VpnStatus.StateListener? = null

    override fun onCreate() {
        super.onCreate()
        YuYuDnsRepository.init(this)
        createNotificationChannel()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_DISCONNECT -> {
                stopShield()
                stopSelf()
                return START_NOT_STICKY
            }
            ACTION_CONNECT, null -> {
                startForegroundCompat(buildNotification(connecting = true))
                startShield()
            }
        }
        return START_STICKY
    }

    override fun onRevoke() {
        stopShield()
        stopSelf()
        super.onRevoke()
    }

    override fun onDestroy() {
        stopShield()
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
                    val ciadpiBin = File(applicationInfo.nativeLibraryDir, "libciadpi.so")
                    if (!ciadpiBin.exists() || !ciadpiBin.canExecute()) {
                        failAndStop(if (isEn) "ByeDPI engine not found on this device" else "ByeDPI motoru bu cihazda bulunamadı")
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
                    scope.launch {
                        runCatching {
                            proc.inputStream.bufferedReader().use { r ->
                                while (isActive && r.readLine() != null) { /* drain */ }
                            }
                        }
                    }

                    delay(500)
                    if (gen != sessionGen.get() || !proc.isAlive) {
                        failAndStop(if (isEn) "ByeDPI failed to start" else "ByeDPI başlatılamadı")
                        return@launch
                    }

                    YuYuDnsRepository.dohClient.setLocalProxyPort(LOCAL_PROXY_PORT, useSocks = true)
                    openFullSystemTunInterface(cfgDir, profile.primaryIp, profile.secondaryIp)
                    val trace = YuYuDnsRepository.dohClient.checkCloudflareTrace(viaProxyPort = LOCAL_PROXY_PORT, useSocks = true)
                    if (gen != sessionGen.get()) return@launch
                    onConnectedSuccess(
                        gen = gen,
                        exitIp = trace.ip.ifEmpty { if (isEn) "Direct IP" else "Doğrudan IP" },
                        coloCity = if (isEn) "Direct · DPI" else "Doğrudan · DPI",
                        latencyMs = if (trace.latencyMs > 0) trace.latencyMs else 15
                    )
                    return@launch
                }

                if (mode == ConnectionMode.VPN_GATE) {
                    val srv = st.activeVpnGateServer
                    if (srv == null) {
                        failAndStop(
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
                    val listener = object : VpnStatus.StateListener {
                        override fun updateState(
                            state: String?,
                            logmessage: String?,
                            localizedResId: Int,
                            level: ConnectionStatus?,
                            intent: Intent?
                        ) {
                            if (level == ConnectionStatus.LEVEL_CONNECTED) {
                                ovpnConnectedSignal = true
                            }
                        }
                        override fun setConnectedVPN(uuid: String?) {}
                    }
                    ovpnStateListener = listener
                    VpnStatus.addStateListener(listener)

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
                            if (isEn) "Server timed out — try another country server"
                            else "Sunucu yanıt vermedi — listeden başka sunucu deneyin"
                        )
                        return@launch
                    }

                    delay(600)
                    var trace = com.yuyudev.yuyudns.dns.DohClient.TraceResult(false, "", "", -1, "")
                    repeat(4) {
                        if (gen != sessionGen.get()) return@launch
                        val res = YuYuDnsRepository.dohClient.checkDirectTrace()
                        if (res.warpOn) {
                            trace = res
                            return@repeat
                        }
                        delay(1200)
                    }
                    if (gen != sessionGen.get()) return@launch
                    val exitIp = trace.ip.ifEmpty { srv.ip }
                    val cityLabel = if (trace.loc.isNotEmpty()) {
                        val c = YuYuDnsRepository.mapCountryCodeToLabel(trace.loc, countryLabel, YuYuDnsRepository.state.value.language)
                        if (trace.colo.isNotEmpty()) "$c (${trace.colo})" else "$c (${trace.loc})"
                    } else {
                        "$countryLabel (${srv.countryCode})"
                    }
                    onConnectedSuccess(
                        gen = gen,
                        exitIp = exitIp,
                        coloCity = cityLabel,
                        latencyMs = if (trace.latencyMs > 0) trace.latencyMs else srv.pingMs.coerceAtLeast(1)
                    )
                    return@launch
                }

                if (mode == ConnectionMode.DOH_ONLY) {
                    YuYuDnsRepository.dohClient.setLocalProxyPort(null)
                    openDohOnlyTunInterface()
                    val ms = YuYuDnsRepository.dohClient.measurePing()
                    if (gen != sessionGen.get()) return@launch
                    onConnectedSuccess(
                        gen = gen,
                        exitIp = if (isEn) "Direct IP" else "Doğrudan IP",
                        coloCity = profile.name,
                        latencyMs = if (ms > 0) ms else 12
                    )
                    return@launch
                }

                // Modes HTTPS_TCP_443 and FAST_QUIC use bundled libusque.so (SOCKS5 TCP+UDP) + hev-socks5-tunnel (full-system TUN)
                val usqueBin = File(applicationInfo.nativeLibraryDir, "libusque.so")
                if (!usqueBin.exists() || !usqueBin.canExecute()) {
                    YuYuDnsRepository.dohClient.setLocalProxyPort(null)
                    openDohOnlyTunInterface()
                    val ms = YuYuDnsRepository.dohClient.measurePing()
                    if (gen != sessionGen.get()) return@launch
                    onConnectedSuccess(
                        gen = gen,
                        exitIp = if (isEn) "Direct IP (DoH)" else "Doğrudan IP (DoH)",
                        coloCity = profile.name,
                        latencyMs = if (ms > 0) ms else 12
                    )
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
                        failAndStop(if (isEn) "WARP device registration failed" else "WARP kaydı başarısız oldu")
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
                    failAndStop(if (isEn) "Could not reach Cloudflare MASQUE server" else "Cloudflare MASQUE sunucusuna ulaşılamadı")
                    return@launch
                }

                YuYuDnsRepository.dohClient.setLocalProxyPort(LOCAL_PROXY_PORT, useSocks = true)
                openFullSystemTunInterface(cfgDir, profile.primaryIp, profile.secondaryIp)
                onConnectedSuccess(
                    gen = gen,
                    exitIp = trace.ip,
                    coloCity = YuYuDnsRepository.mapColoToCity(trace.colo, YuYuDnsRepository.state.value.language),
                    latencyMs = trace.latencyMs
                )
            } catch (e: Exception) {
                if (gen == sessionGen.get()) {
                    failAndStop(e.message ?: "Connection error")
                }
            }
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
    ): com.yuyudev.yuyudns.dns.DohClient.TraceResult {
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

        // Drain stdout in background so pipe never blocks
        scope.launch {
            runCatching {
                proc.inputStream.bufferedReader().use { r ->
                    while (isActive && r.readLine() != null) { /* drain */ }
                }
            }
        }

        delay(1200)
        repeat(4) { attempt ->
            if (gen != sessionGen.get() || !proc.isAlive) {
                return com.yuyudev.yuyudns.dns.DohClient.TraceResult(false, "", "", -1)
            }
            val res = YuYuDnsRepository.dohClient.checkCloudflareTrace(viaProxyPort = LOCAL_PROXY_PORT, useSocks = true)
            if (res.warpOn) return res
            if (!useHttp2 && attempt >= 1) return res
            delay(1300)
        }
        return com.yuyudev.yuyudns.dns.DohClient.TraceResult(false, "", "", -1)
    }

    private fun openFullSystemTunInterface(cfgDir: File, primaryDns: String, secondaryDns: String) {
        val dns1 = primaryDns.trim().ifBlank { "1.1.1.1" }
        val dns2 = secondaryDns.trim()

        val builder = Builder()
            .setSession("YuYuDNS")
            .setMtu(1280)
            .addAddress(TUN_CLIENT_IP, 30)
            .addRoute("0.0.0.0", 0)
            .addAddress("fd00:202::1", 128)
            .addRoute("::", 0)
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
              ipv6: 'fd00:202::1'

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

        val started = TProxyService.TProxyStartService(tproxyCfg.absolutePath, fd.fd)
        if (!started) {
            runCatching { fd.close() }
            tunFd = null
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

    private fun onConnectedSuccess(gen: Int, exitIp: String, coloCity: String, latencyMs: Int) {
        val isEn = YuYuDnsRepository.state.value.language == "en"
        YuYuDnsRepository.updateState {
            it.copy(
                connected = true,
                connecting = false,
                exitIp = exitIp,
                coloCity = coloCity,
                latencyMs = latencyMs,
                uptimeSeconds = 0L,
                statusText = if (isEn) "Shield active · Encrypted DNS & Tunnel" else "Kalkan aktif · Şifreli DNS ve Tünel"
            )
        }
        updateNotification(connecting = false)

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
                val ms = YuYuDnsRepository.dohClient.measurePing()
                if (ms > 0) {
                    YuYuDnsRepository.updateState { it.copy(latencyMs = ms) }
                }
                delay(25_000)
            }
        }
    }

    private fun failAndStop(reason: String) {
        teardownInternal()
        YuYuDnsRepository.updateState {
            it.copy(
                connected = false,
                connecting = false,
                statusText = reason
            )
        }
        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf()
    }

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

    private fun teardownInternal() {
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
        runCatching { tunFd?.close() }
        tunFd = null
        killUsque()
    }

    private fun killUsque() {
        usqueProc?.let { p ->
            runCatching { p.destroy() }
            runCatching { if (p.isAlive) p.destroyForcibly() }
        }
        usqueProc = null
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
