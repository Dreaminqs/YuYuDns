package com.yuyudev.yuyudns.ui

import android.content.Intent
import android.net.Uri
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.KeyboardArrowDown
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.path
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.yuyudev.yuyudns.R
import com.yuyudev.yuyudns.model.ConnectionMode
import com.yuyudev.yuyudns.state.UiState
import com.yuyudev.yuyudns.state.YuYuDnsRepository
import com.yuyudev.yuyudns.update.ApkUpdater
import com.yuyudev.yuyudns.vpn.YuYuDnsVpnService
import kotlinx.coroutines.launch
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin

private val BgDeep = Color(0xFF0D0F17)
private val GlassSurface = Color(0x16FFFFFF)
private val GlassBorder = Color(0x26FFFFFF)
private val SheetBg = Color(0xFF171A24)
private val AccentCyan = Color(0xFF4CC2FF)
private val AccentDarkText = Color(0xFF00263A)
private val AccentGreen = Color(0xFF4CD98A)
private val AccentGreenText = Color(0xFF7EE0A9)
private val AccentAmber = Color(0xFFF59E0B)
private val TextPrimary = Color(0xFFF3F4F8)
private val TextSecondary = Color(0xFFBFC4D2)
private val TextMuted = Color(0xFF8C91A0)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun YuYuDnsScreen(onToggleShield: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val state by YuYuDnsRepository.state.collectAsState()
    val isEn = state.language == "en"

    var showDnsSheet by remember { mutableStateOf(false) }
    var showChangelogSheet by remember { mutableStateOf(false) }
    var queryDomain by remember { mutableStateOf("") }

    fun triggerUpdate() {
        val upd = state.updateInfo
        if (state.updateDownloading) return
        if (upd.apkDownloadUrl.isBlank()) {
            runCatching {
                context.startActivity(
                    Intent(Intent.ACTION_VIEW, Uri.parse("https://github.com/Dreaminqs/YuYuDns/releases/latest"))
                )
            }
            return
        }
        scope.launch {
            YuYuDnsRepository.updateState {
                it.copy(updateDownloading = true, updateProgress = 0, updateError = "")
            }
            val res = ApkUpdater.downloadAndInstall(context, upd.apkDownloadUrl) { pct ->
                YuYuDnsRepository.updateState { it.copy(updateProgress = pct) }
            }
            YuYuDnsRepository.updateState {
                it.copy(
                    updateDownloading = false,
                    updateError = res.exceptionOrNull()?.localizedMessage.orEmpty()
                )
            }
        }
    }

    // Silent GitHub update check on startup
    LaunchedEffect(Unit) {
        val upd = YuYuDnsRepository.dohClient.checkGitHubUpdate(YuYuDnsRepository.CURRENT_VERSION)
        if (upd.latestVersion.isNotEmpty()) {
            YuYuDnsRepository.updateState { it.copy(updateInfo = upd) }
        }
    }

    MaterialTheme(
        colorScheme = darkColorScheme(
            primary = AccentCyan,
            background = BgDeep,
            surface = SheetBg,
            onPrimary = AccentDarkText,
            onBackground = TextPrimary,
            onSurface = TextPrimary
        )
    ) {
        Box(
            modifier = Modifier
                .fillMaxSize()
                .background(BgDeep)
        ) {
            // Subtle ambient desktop-matching glow blobs behind frosted glass cards
            Canvas(modifier = Modifier.fillMaxSize()) {
                drawCircle(
                    brush = Brush.radialGradient(
                        colors = listOf(Color(0x334A2F9A), Color.Transparent),
                        center = Offset(size.width * 0.12f, size.height * 0.14f),
                        radius = size.width * 0.7f
                    ),
                    radius = size.width * 0.7f,
                    center = Offset(size.width * 0.12f, size.height * 0.14f)
                )
                drawCircle(
                    brush = Brush.radialGradient(
                        colors = listOf(Color(0x330F6F8F), Color.Transparent),
                        center = Offset(size.width * 0.88f, size.height * 0.85f),
                        radius = size.width * 0.65f
                    ),
                    radius = size.width * 0.65f,
                    center = Offset(size.width * 0.88f, size.height * 0.85f)
                )
            }

            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .statusBarsPadding()
                    .navigationBarsPadding()
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 20.dp, vertical = 14.dp),
                verticalArrangement = Arrangement.spacedBy(16.dp)
            ) {
                // 1. Top App Bar
                TopHeaderBar(
                    isEn = isEn,
                    hasUpdate = state.updateInfo.updateAvailable,
                    onOpenChangelog = {
                        showChangelogSheet = true
                        if (state.changelog.isEmpty()) {
                            scope.launch { loadChangelog() }
                        }
                    },
                    onToggleLang = {
                        YuYuDnsRepository.setLanguage(context, if (isEn) "tr" else "en")
                    }
                )

                // 1.5. Auto-Update Banner (shown when a newer GitHub Release is available)
                if (state.updateInfo.updateAvailable) {
                    UpdateBannerCard(
                        state = state,
                        isEn = isEn,
                        onUpdate = { triggerUpdate() }
                    )
                }

                // 2. Hero Shield Card (Dotted Ring + Power Orb + Connect Button + Telemetry)
                ShieldHeroCard(
                    state = state,
                    isEn = isEn,
                    onToggle = onToggleShield
                )

                // 3. Connection Mode Segmented Card
                ConnectionModeCard(
                    mode = state.connectionMode,
                    isEn = isEn,
                    onSelectMode = { newMode ->
                        val wasActive = state.connected || state.connecting
                        YuYuDnsRepository.setConnectionMode(context, newMode)
                        if (wasActive) {
                            YuYuDnsVpnService.start(context)
                        }
                    }
                )

                // 4. DNS Server & Live DoH Query Card
                DnsControlCard(
                    state = state,
                    isEn = isEn,
                    queryDomain = queryDomain,
                    onQueryDomainChange = { queryDomain = it },
                    onOpenDnsSheet = { showDnsSheet = true },
                    onBenchmarkAll = {
                        showDnsSheet = true
                        scope.launch { runBenchmark() }
                    },
                    onRunQuery = {
                        val target = queryDomain.trim().ifBlank { "cloudflare.com" }
                        scope.launch {
                            YuYuDnsRepository.updateState {
                                it.copy(
                                    dohQueryRunning = true,
                                    dohQueryResult = if (isEn) "Querying..." else "Sorgulanıyor..."
                                )
                            }
                            val (ips, ms) = YuYuDnsRepository.dohClient.queryDomain(state.activeProfile.dohUrl, target)
                            YuYuDnsRepository.updateState {
                                it.copy(
                                    dohQueryRunning = false,
                                    dohQuerySuccess = ips.isNotEmpty(),
                                    dohQueryResult = if (ips.isNotEmpty()) {
                                        "${ips.joinToString(", ")} · $ms ms"
                                    } else {
                                        if (isEn) "Query failed" else "DoH sorgusu başarısız"
                                    }
                                )
                            }
                        }
                    }
                )

                Spacer(modifier = Modifier.height(6.dp))
            }
        }

        // Bottom Sheet 1: DNS Picker & Parallel Benchmark & Custom DoH
        if (showDnsSheet) {
            ModalBottomSheet(
                onDismissRequest = { showDnsSheet = false },
                sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true),
                containerColor = SheetBg
            ) {
                DnsPickerSheetContent(
                    state = state,
                    isEn = isEn,
                    onBenchmark = { scope.launch { runBenchmark() } },
                    onSelectProfile = { idx ->
                        val wasActive = state.connected
                        YuYuDnsRepository.selectProfile(context, idx)
                        if (wasActive && state.connectionMode != ConnectionMode.DOH_ONLY) {
                            YuYuDnsVpnService.start(context)
                        }
                        if (idx != state.profiles.lastIndex) showDnsSheet = false
                    },
                    onSaveCustom = { ip1, ip2, doh ->
                        YuYuDnsRepository.saveCustomDns(context, ip1, ip2, doh)
                        showDnsSheet = false
                    }
                )
            }
        }

        // Bottom Sheet 2: Live GitHub Changelog & Update Check
        if (showChangelogSheet) {
            ModalBottomSheet(
                onDismissRequest = { showChangelogSheet = false },
                sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true),
                containerColor = SheetBg
            ) {
                ChangelogSheetContent(
                    state = state,
                    isEn = isEn,
                    onRefresh = { scope.launch { loadChangelog() } },
                    onUpdate = { triggerUpdate() },
                    onOpenUrl = { url ->
                        runCatching {
                            context.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)))
                        }
                    }
                )
            }
        }
    }
}

private suspend fun runBenchmark() {
    val cur = YuYuDnsRepository.state.value
    if (cur.benchmarking) return
    YuYuDnsRepository.updateState { it.copy(benchmarking = true) }
    val tested = YuYuDnsRepository.dohClient.benchmarkProfiles(cur.profiles)
    var bestIdx = -1
    var bestMs = Int.MAX_VALUE
    tested.forEachIndexed { i, p ->
        if (p.latencyMs > 0 && p.latencyMs < bestMs) {
            bestMs = p.latencyMs
            bestIdx = i
        }
    }
    YuYuDnsRepository.updateState {
        it.copy(
            profiles = tested,
            benchmarking = false,
            fastestProfileIndex = bestIdx
        )
    }
}

private suspend fun loadChangelog() {
    YuYuDnsRepository.updateState { it.copy(changelogLoading = true, changelogError = "") }
    val res = YuYuDnsRepository.dohClient.fetchGitHubChangelog()
    YuYuDnsRepository.updateState { st ->
        res.fold(
            onSuccess = { list -> st.copy(changelog = list, changelogLoading = false, changelogError = "") },
            onFailure = { err -> st.copy(changelogLoading = false, changelogError = err.message ?: "Error") }
        )
    }
}

@Composable
private fun TopHeaderBar(
    isEn: Boolean,
    hasUpdate: Boolean,
    onOpenChangelog: () -> Unit,
    onToggleLang: () -> Unit
) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(40.dp)
                .clip(RoundedCornerShape(12.dp))
                .background(Color(0x22FFFFFF))
                .border(1.dp, Color(0x554CC2FF), RoundedCornerShape(12.dp)),
            contentAlignment = Alignment.Center
        ) {
            Image(
                painter = painterResource(R.drawable.yuyu_logo),
                contentDescription = "YuYuDNS Logo",
                modifier = Modifier.size(34.dp)
            )
        }
        Spacer(modifier = Modifier.width(12.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = "YuYuDNS",
                color = TextPrimary,
                fontSize = 18.sp,
                fontWeight = FontWeight.Bold
            )
            Text(
                text = "v${YuYuDnsRepository.CURRENT_VERSION}",
                color = TextMuted,
                fontSize = 11.sp,
                fontFamily = FontFamily.Monospace
            )
        }

        Box {
            TextButton(onClick = onOpenChangelog) {
                Text("Changelog", color = TextSecondary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
            }
            if (hasUpdate) {
                Box(
                    modifier = Modifier
                        .align(Alignment.TopEnd)
                        .padding(top = 8.dp, end = 6.dp)
                        .size(7.dp)
                        .clip(CircleShape)
                        .background(AccentCyan)
                )
            }
        }

        Surface(
            shape = RoundedCornerShape(8.dp),
            color = GlassSurface,
            border = BorderStroke(1.dp, GlassBorder),
            modifier = Modifier.clickable { onToggleLang() }
        ) {
            Text(
                text = if (isEn) "EN" else "TR",
                color = TextPrimary,
                fontSize = 12.sp,
                fontWeight = FontWeight.SemiBold,
                modifier = Modifier.padding(horizontal = 12.dp, vertical = 7.dp)
            )
        }
    }
}

@Composable
private fun ShieldHeroCard(
    state: UiState,
    isEn: Boolean,
    onToggle: () -> Unit
) {
    val borderCol by animateColorAsState(
        targetValue = if (state.connected) Color(0x664CD98A) else GlassBorder,
        label = "heroBorder"
    )
    val orbAccent by animateColorAsState(
        targetValue = when {
            state.connected -> AccentGreen
            state.connecting -> AccentAmber
            else -> AccentCyan
        },
        label = "orbAccent"
    )
    val inf = rememberInfiniteTransition(label = "ringSpin")
    val spinDeg by inf.animateFloat(
        initialValue = 0f,
        targetValue = 360f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 8000, easing = LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "deg"
    )

    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(18.dp),
        color = GlassSurface,
        border = BorderStroke(1.dp, borderCol)
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(vertical = 22.dp, horizontal = 20.dp),
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            // 184dp Dotted Ring + 112dp Power Orb
            Box(
                modifier = Modifier.size(184.dp),
                contentAlignment = Alignment.Center
            ) {
                Canvas(
                    modifier = Modifier
                        .fillMaxSize()
                        .rotate(if (state.connecting) spinDeg else 0f)
                ) {
                    val cx = size.width / 2f
                    val cy = size.height / 2f
                    val dotRadius = size.minDimension * 0.46f
                    val dotCount = 60
                    val dotColor = when {
                        state.connected -> Color(0x994CD98A)
                        state.connecting -> Color(0x994CC2FF)
                        else -> Color(0x38FFFFFF)
                    }
                    for (i in 0 until dotCount) {
                        val ang = (i.toDouble() / dotCount) * 2.0 * PI
                        val x = cx + (cos(ang) * dotRadius).toFloat()
                        val y = cy + (sin(ang) * dotRadius).toFloat()
                        drawCircle(color = dotColor, radius = 2.2.dp.toPx(), center = Offset(x, y))
                    }
                    drawCircle(
                        color = if (state.connected) Color(0x144CD98A) else Color(0x0DFFFFFF),
                        radius = size.minDimension * 0.37f
                    )
                }

                Box(
                    modifier = Modifier
                        .size(112.dp)
                        .clip(CircleShape)
                        .background(Color(0x1CFFFFFF))
                        .border(1.5.dp, orbAccent.copy(alpha = 0.55f), CircleShape)
                        .clickable { onToggle() },
                    contentAlignment = Alignment.Center
                ) {
                    Icon(
                        imageVector = PowerIconVector,
                        contentDescription = "Power",
                        tint = orbAccent,
                        modifier = Modifier.size(46.dp)
                    )
                }
            }

            Spacer(modifier = Modifier.height(10.dp))

            Text(
                text = when {
                    state.connected -> if (isEn) "Shield active" else "Kalkan açık"
                    state.connecting -> if (isEn) "Connecting..." else "Bağlanıyor..."
                    else -> if (isEn) "Shield off" else "Kalkan kapalı"
                },
                color = if (state.connected) AccentGreenText else TextPrimary,
                fontSize = 24.sp,
                fontWeight = FontWeight.Bold
            )

            Spacer(modifier = Modifier.height(4.dp))

            Text(
                text = when {
                    state.connected -> "${YuYuDnsRepository.formatUptime(state.uptimeSeconds)} · ${state.coloCity}"
                    state.connecting && state.statusText.isNotEmpty() -> state.statusText
                    else -> if (isEn) "Ready for encrypted tunnel" else "Şifreli tünel için hazır"
                },
                color = TextSecondary,
                fontSize = 13.sp,
                textAlign = TextAlign.Center,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )

            Spacer(modifier = Modifier.height(16.dp))

            Button(
                onClick = onToggle,
                modifier = Modifier
                    .fillMaxWidth(0.74f)
                    .height(46.dp),
                shape = RoundedCornerShape(10.dp),
                colors = ButtonDefaults.buttonColors(
                    containerColor = if (state.connected || state.connecting) Color(0x22FFFFFF) else AccentCyan,
                    contentColor = if (state.connected || state.connecting) TextPrimary else AccentDarkText
                )
            ) {
                Text(
                    text = if (state.connected || state.connecting) {
                        if (isEn) "Disconnect" else "Bağlantıyı kes"
                    } else {
                        if (isEn) "Connect" else "Bağlan"
                    },
                    fontSize = 15.sp,
                    fontWeight = FontWeight.SemiBold
                )
            }

            Spacer(modifier = Modifier.height(16.dp))

            Row(
                modifier = Modifier.fillMaxWidth(0.74f),
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Column {
                    Text(if (isEn) "Exit IP" else "Çıkış IP", color = TextMuted, fontSize = 12.sp)
                    Text(
                        text = if (state.connected && state.exitIp.isNotEmpty()) state.exitIp else "—",
                        color = TextSecondary,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.Medium
                    )
                }
                Column(horizontalAlignment = Alignment.End) {
                    Text(if (isEn) "Latency" else "Gecikme", color = TextMuted, fontSize = 12.sp)
                    Text(
                        text = if (state.connected && state.latencyMs > 0) "${state.latencyMs} ms" else "— ms",
                        color = if (state.connected && state.latencyMs > 0) AccentGreenText else TextSecondary,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.Medium
                    )
                }
            }
        }
    }
}

@Composable
private fun ConnectionModeCard(
    mode: ConnectionMode,
    isEn: Boolean,
    onSelectMode: (ConnectionMode) -> Unit
) {
    val options = listOf(
        ConnectionMode.HTTPS_TCP_443 to "HTTPS · 443",
        ConnectionMode.FAST_QUIC to (if (isEn) "Fast · QUIC" else "Hızlı · QUIC"),
        ConnectionMode.DOH_ONLY to (if (isEn) "DoH Only" else "Yalnızca DoH")
    )
    val desc = when (mode) {
        ConnectionMode.HTTPS_TCP_443 -> if (isEn)
            "Encrypts DNS & HTTP/HTTPS traffic over TCP 443. Works reliably on restricted Wi-Fi networks."
        else
            "DNS ve tarayıcı/uygulama trafiğini standart HTTPS (TCP 443) üzerinden şifreler. Kısıtlı ağlarla tam uyumludur."
        ConnectionMode.FAST_QUIC -> if (isEn)
            "Low-latency HTTP/3 QUIC transport. Automatically switches to TCP 443 if UDP is restricted."
        else
            "Düşük gecikmeli HTTP/3 QUIC protokolü. UDP kısıtlaması algılanırsa otomatik olarak TCP 443'e geçer."
        ConnectionMode.DOH_ONLY -> if (isEn)
            "Encrypts only DNS queries via RFC 8484 DoH. Keeps your real IP with zero tunnel overhead."
        else
            "Yalnızca DNS sorgularını şifreler. Gerçek IP adresini korur, oyunlarda ek gecikme oluşturmaz."
    }

    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(16.dp),
        color = GlassSurface,
        border = BorderStroke(1.dp, GlassBorder)
    ) {
        Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(
                text = if (isEn) "CONNECTION MODE" else "BAĞLANTI MODU",
                color = TextSecondary,
                fontSize = 11.sp,
                fontWeight = FontWeight.SemiBold,
                letterSpacing = 0.8.sp
            )

            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(10.dp))
                    .background(Color(0x4D000000))
                    .border(1.dp, Color(0x1AFFFFFF), RoundedCornerShape(10.dp))
                    .padding(4.dp),
                horizontalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                options.forEach { (m, label) ->
                    val selected = (m == mode)
                    Box(
                        modifier = Modifier
                            .weight(1f)
                            .clip(RoundedCornerShape(7.dp))
                            .background(if (selected) Color(0x2BFFFFFF) else Color.Transparent)
                            .border(
                                width = if (selected) 1.dp else 0.dp,
                                color = if (selected) Color(0x38FFFFFF) else Color.Transparent,
                                shape = RoundedCornerShape(7.dp)
                            )
                            .clickable { onSelectMode(m) }
                            .padding(vertical = 10.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = label,
                            color = if (selected) Color.White else TextSecondary,
                            fontSize = 12.sp,
                            fontWeight = FontWeight.SemiBold,
                            maxLines = 1
                        )
                    }
                }
            }

            Text(text = desc, color = TextSecondary, fontSize = 12.sp, lineHeight = 17.sp)
        }
    }
}

@Composable
private fun DnsControlCard(
    state: UiState,
    isEn: Boolean,
    queryDomain: String,
    onQueryDomainChange: (String) -> Unit,
    onOpenDnsSheet: () -> Unit,
    onBenchmarkAll: () -> Unit,
    onRunQuery: () -> Unit
) {
    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(16.dp),
        color = GlassSurface,
        border = BorderStroke(1.dp, GlassBorder)
    ) {
        Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text(
                    text = if (isEn) "DNS SERVER" else "DNS SUNUCUSU",
                    color = TextSecondary,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.SemiBold,
                    letterSpacing = 0.8.sp
                )
                Text(
                    text = if (state.benchmarking) {
                        if (isEn) "Benchmarking..." else "Test ediliyor..."
                    } else {
                        if (isEn) "Benchmark all" else "Tümünü hız testi yap"
                    },
                    color = AccentCyan,
                    fontSize = 12.sp,
                    fontWeight = FontWeight.SemiBold,
                    modifier = Modifier.clickable { onBenchmarkAll() }
                )
            }

            // Active DNS selector box
            Surface(
                modifier = Modifier
                    .fillMaxWidth()
                    .clickable { onOpenDnsSheet() },
                shape = RoundedCornerShape(10.dp),
                color = Color(0x17FFFFFF),
                border = BorderStroke(1.dp, Color(0x26FFFFFF))
            ) {
                Row(
                    modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Text(
                                text = state.activeProfile.name,
                                color = TextPrimary,
                                fontSize = 15.sp,
                                fontWeight = FontWeight.SemiBold
                            )
                            if (state.activeProfile.latencyMs > 0) {
                                Text(
                                    text = "${state.activeProfile.latencyMs} ms",
                                    color = AccentGreenText,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 11.sp
                                )
                            }
                        }
                        Text(
                            text = "${state.activeProfile.primaryIp} · ${state.activeProfile.secondaryIp} · DoH",
                            color = TextSecondary,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 12.sp
                        )
                    }
                    Text(
                        text = if (isEn) "Change" else "Değiştir",
                        color = TextSecondary,
                        fontSize = 13.sp
                    )
                    Icon(
                        imageVector = Icons.Rounded.KeyboardArrowDown,
                        contentDescription = null,
                        tint = TextSecondary,
                        modifier = Modifier.size(20.dp)
                    )
                }
            }

            // Live DoH domain query row
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                OutlinedTextField(
                    value = queryDomain,
                    onValueChange = onQueryDomainChange,
                    modifier = Modifier.weight(1f),
                    singleLine = true,
                    placeholder = {
                        Text(
                            text = if (isEn) "e.g. https://cloudflare.com" else "Örn: https://cloudflare.com",
                            color = TextMuted,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 12.sp
                        )
                    },
                    textStyle = MaterialTheme.typography.bodyMedium.copy(
                        color = TextPrimary,
                        fontFamily = FontFamily.Monospace,
                        fontSize = 13.sp
                    ),
                    shape = RoundedCornerShape(10.dp),
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = AccentCyan,
                        unfocusedBorderColor = Color(0x28FFFFFF),
                        focusedContainerColor = Color(0x4D000000),
                        unfocusedContainerColor = Color(0x4D000000)
                    )
                )

                Button(
                    onClick = onRunQuery,
                    enabled = !state.dohQueryRunning,
                    shape = RoundedCornerShape(10.dp),
                    contentPadding = PaddingValues(horizontal = 16.dp, vertical = 14.dp),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = Color(0x22FFFFFF),
                        contentColor = TextPrimary
                    )
                ) {
                    Text(
                        text = if (isEn) "Query" else "Sorgula",
                        fontSize = 13.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }
            }

            if (state.dohQueryResult.isNotEmpty()) {
                Text(
                    text = state.dohQueryResult,
                    color = if (state.dohQuerySuccess) AccentGreenText else TextSecondary,
                    fontFamily = FontFamily.Monospace,
                    fontSize = 12.sp
                )
            }
        }
    }
}

@Composable
private fun DnsPickerSheetContent(
    state: UiState,
    isEn: Boolean,
    onBenchmark: () -> Unit,
    onSelectProfile: (Int) -> Unit,
    onSaveCustom: (String, String, String) -> Unit
) {
    var cIp1 by remember(state.customIp1) { mutableStateOf(state.customIp1) }
    var cIp2 by remember(state.customIp2) { mutableStateOf(state.customIp2) }
    var cDoh by remember(state.customDohUrl) { mutableStateOf(state.customDohUrl) }

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .navigationBarsPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 18.dp, vertical = 8.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text(
                text = if (isEn) "Select Encrypted DNS" else "Şifreli DNS Sunucusu Seç",
                color = TextPrimary,
                fontSize = 17.sp,
                fontWeight = FontWeight.Bold
            )
            TextButton(onClick = onBenchmark) {
                Text(
                    text = if (state.benchmarking) "..." else (if (isEn) "Benchmark" else "Hız testi"),
                    color = AccentCyan,
                    fontWeight = FontWeight.SemiBold
                )
            }
        }

        state.profiles.forEachIndexed { idx, prof ->
            val sel = (idx == state.selectedProfileIndex)
            Surface(
                modifier = Modifier
                    .fillMaxWidth()
                    .clickable { onSelectProfile(idx) },
                shape = RoundedCornerShape(10.dp),
                color = if (sel) Color(0x284CC2FF) else Color(0x12FFFFFF),
                border = BorderStroke(1.dp, if (sel) AccentCyan else Color(0x22FFFFFF))
            ) {
                Row(
                    modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(prof.name, color = TextPrimary, fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
                        Text(
                            text = if (isEn) prof.badgeEn else prof.badgeTr,
                            color = AccentCyan,
                            fontSize = 11.sp
                        )
                        Text(
                            text = "${prof.primaryIp} · ${prof.dohUrl}",
                            color = TextMuted,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 11.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                    if (prof.latencyMs != -1) {
                        Text(
                            text = if (prof.latencyMs > 0) "${prof.latencyMs} ms" else "—",
                            color = if (prof.latencyMs > 0) AccentGreenText else TextMuted,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 12.sp,
                            fontWeight = FontWeight.Bold
                        )
                    }
                }
            }
        }

        HorizontalDivider(color = Color(0x1AFFFFFF))

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedTextField(
                value = cIp1,
                onValueChange = { cIp1 = it },
                modifier = Modifier.weight(1f),
                singleLine = true,
                label = { Text("IP 1", fontSize = 11.sp) }
            )
            OutlinedTextField(
                value = cIp2,
                onValueChange = { cIp2 = it },
                modifier = Modifier.weight(1f),
                singleLine = true,
                label = { Text("IP 2", fontSize = 11.sp) }
            )
        }
        OutlinedTextField(
            value = cDoh,
            onValueChange = { cDoh = it },
            modifier = Modifier.fillMaxWidth(),
            singleLine = true,
            label = { Text("DoH URL", fontSize = 11.sp) }
        )
        Button(
            onClick = { onSaveCustom(cIp1, cIp2, cDoh) },
            modifier = Modifier.fillMaxWidth(),
            shape = RoundedCornerShape(10.dp),
            colors = ButtonDefaults.buttonColors(containerColor = AccentCyan, contentColor = AccentDarkText)
        ) {
            Text(
                text = if (isEn) "Save custom DNS" else "Özel DNS kaydet",
                fontWeight = FontWeight.SemiBold
            )
        }
        Spacer(modifier = Modifier.height(12.dp))
    }
}

@Composable
private fun UpdateBannerCard(
    state: UiState,
    isEn: Boolean,
    onUpdate: () -> Unit
) {
    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(14.dp),
        color = Color(0x264CC2FF),
        border = BorderStroke(1.dp, AccentCyan)
    ) {
        Column(modifier = Modifier.padding(horizontal = 14.dp, vertical = 10.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = (if (isEn) "Update available: " else "Yeni sürüm: ") + state.updateInfo.latestVersion,
                        color = TextPrimary,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                    if (state.updateDownloading) {
                        Text(
                            text = if (isEn) "Downloading... ${state.updateProgress}%" else "İndiriliyor... %${state.updateProgress}",
                            color = AccentCyan,
                            fontSize = 11.sp
                        )
                    } else if (state.updateError.isNotEmpty()) {
                        Text(
                            text = state.updateError,
                            color = AccentAmber,
                            fontSize = 11.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                }
                Button(
                    onClick = onUpdate,
                    enabled = !state.updateDownloading,
                    shape = RoundedCornerShape(10.dp),
                    contentPadding = PaddingValues(horizontal = 14.dp, vertical = 6.dp),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = AccentCyan,
                        contentColor = AccentDarkText
                    )
                ) {
                    Text(
                        text = if (state.updateDownloading) {
                            "${state.updateProgress}%"
                        } else if (isEn) {
                            "Update"
                        } else {
                            "Güncelle"
                        },
                        fontSize = 12.sp,
                        fontWeight = FontWeight.Bold
                    )
                }
            }
        }
    }
}

@Composable
private fun ChangelogSheetContent(
    state: UiState,
    isEn: Boolean,
    onRefresh: () -> Unit,
    onUpdate: () -> Unit,
    onOpenUrl: (String) -> Unit
) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .navigationBarsPadding()
            .padding(horizontal = 18.dp, vertical = 8.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text(
                text = if (isEn) "Changelog" else "Değişiklik Günlüğü",
                color = TextPrimary,
                fontSize = 17.sp,
                fontWeight = FontWeight.Bold
            )
            IconButton(onClick = onRefresh) {
                Icon(Icons.Rounded.Refresh, contentDescription = "Refresh", tint = AccentCyan)
            }
        }

        if (state.updateInfo.updateAvailable) {
            UpdateBannerCard(
                state = state,
                isEn = isEn,
                onUpdate = onUpdate
            )
        }

        if (state.changelogError.isNotEmpty()) {
            Text(state.changelogError, color = AccentAmber, fontSize = 12.sp)
        }

        LazyColumn(
            modifier = Modifier
                .fillMaxWidth()
                .height(340.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            items(state.changelog) { item ->
                Surface(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clickable { if (item.url.isNotEmpty()) onOpenUrl(item.url) },
                    shape = RoundedCornerShape(10.dp),
                    color = Color(0x10FFFFFF),
                    border = BorderStroke(1.dp, Color(0x1AFFFFFF))
                ) {
                    Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween
                        ) {
                            Text(
                                text = item.sha,
                                color = AccentCyan,
                                fontFamily = FontFamily.Monospace,
                                fontSize = 11.sp
                            )
                            Text(
                                text = item.date,
                                color = TextMuted,
                                fontFamily = FontFamily.Monospace,
                                fontSize = 11.sp
                            )
                        }
                        Text(
                            text = item.title,
                            color = TextPrimary,
                            fontSize = 13.sp,
                            fontWeight = FontWeight.Medium
                        )
                    }
                }
            }
        }
        Spacer(modifier = Modifier.height(10.dp))
    }
}

private val PowerIconVector: ImageVector by lazy {
    ImageVector.Builder(
        name = "PowerSettingsNew",
        defaultWidth = 24.dp,
        defaultHeight = 24.dp,
        viewportWidth = 24f,
        viewportHeight = 24f
    ).apply {
        path(fill = SolidColor(Color.White)) {
            moveTo(12f, 3f)
            curveTo(11.45f, 3f, 11f, 3.45f, 11f, 4f)
            verticalLineTo(12f)
            curveTo(11f, 12.55f, 11.45f, 13f, 12f, 13f)
            curveTo(12.55f, 13f, 13f, 12.55f, 13f, 12f)
            verticalLineTo(4f)
            curveTo(13f, 3.45f, 12.55f, 3f, 12f, 3f)
            close()
            moveTo(17.14f, 5.86f)
            curveTo(16.75f, 5.47f, 16.12f, 5.47f, 15.73f, 5.86f)
            curveTo(15.34f, 6.25f, 15.34f, 6.88f, 15.73f, 7.27f)
            curveTo(17.14f, 8.68f, 17.99f, 10.67f, 17.91f, 12.87f)
            curveTo(17.78f, 16.19f, 15.05f, 18.88f, 11.73f, 18.99f)
            curveTo(8.16f, 19.12f, 5.2f, 16.25f, 5.2f, 12.7f)
            curveTo(5.2f, 10.64f, 6.08f, 8.77f, 7.49f, 7.45f)
            curveTo(7.89f, 7.07f, 7.91f, 6.44f, 7.53f, 6.04f)
            curveTo(7.15f, 5.64f, 6.52f, 5.62f, 6.12f, 6.0f)
            curveTo(4.32f, 7.69f, 3.2f, 10.07f, 3.2f, 12.7f)
            curveTo(3.2f, 17.36f, 7.09f, 21.13f, 11.8f, 20.99f)
            curveTo(16.19f, 20.86f, 19.78f, 17.32f, 19.91f, 12.93f)
            curveTo(20.0f, 10.22f, 18.93f, 7.65f, 17.14f, 5.86f)
            close()
        }
    }.build()
}
