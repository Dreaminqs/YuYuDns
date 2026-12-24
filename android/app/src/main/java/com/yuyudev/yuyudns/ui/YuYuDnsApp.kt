package com.yuyudev.yuyudns.ui

import android.content.Intent
import android.net.Uri
import android.provider.OpenableColumns
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.animateFloatAsState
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
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.KeyboardArrowDown
import androidx.compose.material.icons.rounded.Refresh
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
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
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
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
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

private val MPlusRounded = FontFamily(
    Font(R.font.mplus_medium, FontWeight.Medium),
    Font(R.font.mplus_bold, FontWeight.Bold),
    Font(R.font.mplus_extrabold, FontWeight.ExtraBold)
)

private val YomogiFont = FontFamily(
    Font(R.font.yomogi_regular, FontWeight.Normal)
)

private val DmMonoFont = FontFamily(
    Font(R.font.dmmono_regular, FontWeight.Normal),
    Font(R.font.dmmono_medium, FontWeight.Medium)
)

private data class KurumiPalette(
    val isDark: Boolean,
    val bg: Color,
    val cardBg: Color,
    val cardInnerBorder: Color,
    val cardHalo: Color,
    val cardOuterBorder: Color,
    val insetBg: Color,
    val ink: Color,
    val muted: Color,
    val descText: Color,
    val sfx: Color,
    val sakura: Color,
    val blush: Color,
    val cocoa: Color,
    val ringOff: Color,
    val ringOn: Color,
    val dialBgOff: Color,
    val dialBgOn: Color,
    val dialInnerBorder: Color,
    val dialIconOff: Color,
    val dialIconOn: Color,
    val cordTipBg: Color,
    val logoBg: Color,
    val logoInnerBorder: Color,
    val logoOuterBorder: Color,
    val btnOffBg: Color,
    val btnOffFg: Color,
    val btnOffBorder: Color,
    val btnOffShade: Color,
    val btnOnBg: Color,
    val btnOnFg: Color,
    val btnOnBorder: Color,
    val btnOnShade: Color,
    val pillBg: Color,
    val pillFg: Color,
    val modeActiveBg: Color,
    val modeActiveFg: Color,
    val modeIdleBg: Color,
    val modeIdleFg: Color,
    val inputBg: Color
)

private val KurumiDark = KurumiPalette(
    isDark = true,
    bg = Color(0xFF1B1A1F),
    cardBg = Color(0xFF2F2D34),
    cardInnerBorder = Color(0xFF2F2D34),
    cardHalo = Color(0xFF2F2D34),
    cardOuterBorder = Color(0xFFECE7E2),
    insetBg = Color(0xFF1F1E23),
    ink = Color(0xFFECE7E2),
    muted = Color(0xFFB8ACA5),
    descText = Color(0xFFD6CCC5),
    sfx = Color(0xFFE0AE95),
    sakura = Color(0xFFF6C3C3),
    blush = Color(0xFFD9696F),
    cocoa = Color(0xFF6B4A3F),
    ringOff = Color(0xFF8A8089),
    ringOn = Color(0xFFF6C3C3),
    dialBgOff = Color(0xFF47434F),
    dialBgOn = Color(0xFFF6C3C3),
    dialInnerBorder = Color(0xFF2F2D34),
    dialIconOff = Color(0xFFECE7E2),
    dialIconOn = Color(0xFF1B1A1F),
    cordTipBg = Color(0xFF2F2D34),
    logoBg = Color(0xFFECE7E2),
    logoInnerBorder = Color(0xFFECE7E2),
    logoOuterBorder = Color(0xFF2F2D34),
    btnOffBg = Color(0xFFF6C3C3),
    btnOffFg = Color(0xFF1B1A1F),
    btnOffBorder = Color(0xFFF6C3C3),
    btnOffShade = Color(0xFFA8696F),
    btnOnBg = Color(0xFF2F2D34),
    btnOnFg = Color(0xFFECE7E2),
    btnOnBorder = Color(0xFFECE7E2),
    btnOnShade = Color(0xFFECE7E2),
    pillBg = Color(0xFFECE7E2),
    pillFg = Color(0xFF1B1A1F),
    modeActiveBg = Color(0xFFECE7E2),
    modeActiveFg = Color(0xFF1B1A1F),
    modeIdleBg = Color(0xFF2F2D34),
    modeIdleFg = Color(0xFFECE7E2),
    inputBg = Color(0xFF1F1E23)
)

private val KurumiLight = KurumiPalette(
    isDark = false,
    bg = Color(0xFFECE7E2),
    cardBg = Color(0xFFFFFFFF),
    cardInnerBorder = Color(0xFF2B2A30),
    cardHalo = Color(0xFFFFFFFF),
    cardOuterBorder = Color(0xFFD9D1CA),
    insetBg = Color(0xFFF5F1ED),
    ink = Color(0xFF2B2A30),
    muted = Color(0xFF6E625C),
    descText = Color(0xFF4A403B),
    sfx = Color(0xFF6B4A3F),
    sakura = Color(0xFFF6C3C3),
    blush = Color(0xFFE58C8C),
    cocoa = Color(0xFF6B4A3F),
    ringOff = Color(0xFFB5ABA4),
    ringOn = Color(0xFFE58C8C),
    dialBgOff = Color(0xFF2B2A30),
    dialBgOn = Color(0xFF2B2A30),
    dialInnerBorder = Color(0xFFFFFFFF),
    dialIconOff = Color(0xFFECE7E2),
    dialIconOn = Color(0xFFF6C3C3),
    cordTipBg = Color(0xFFECE7E2),
    logoBg = Color(0xFFFFFFFF),
    logoInnerBorder = Color(0xFF2B2A30),
    logoOuterBorder = Color(0xFFD9D1CA),
    btnOffBg = Color(0xFFF6C3C3),
    btnOffFg = Color(0xFF2B2A30),
    btnOffBorder = Color(0xFF2B2A30),
    btnOffShade = Color(0xFF2B2A30),
    btnOnBg = Color(0xFFFFFFFF),
    btnOnFg = Color(0xFF2B2A30),
    btnOnBorder = Color(0xFF2B2A30),
    btnOnShade = Color(0xFF2B2A30),
    pillBg = Color(0xFF2B2A30),
    pillFg = Color(0xFFECE7E2),
    modeActiveBg = Color(0xFF2B2A30),
    modeActiveFg = Color(0xFFFFFFFF),
    modeIdleBg = Color(0xFFFFFFFF),
    modeIdleFg = Color(0xFF2B2A30),
    inputBg = Color(0xFFFFFFFF)
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun YuYuDnsScreen(onToggleShield: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val state by YuYuDnsRepository.state.collectAsState()
    val isEn = state.language == "en"
    val p = if (state.darkTheme) KurumiDark else KurumiLight

    var showDnsSheet by remember { mutableStateOf(false) }
    var showChangelogSheet by remember { mutableStateOf(false) }
    var queryDomain by remember { mutableStateOf("") }

    val wgFilePicker = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.OpenMultipleDocuments()
    ) { uris ->
        uris.forEach { uri ->
            runCatching {
                var displayName = "wireguard.conf"
                context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
                    if (c.moveToFirst()) {
                        val idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                        if (idx >= 0) displayName = c.getString(idx) ?: displayName
                    }
                }
                val text = context.contentResolver.openInputStream(uri)?.bufferedReader()?.use { it.readText() }
                    ?: return@runCatching
                YuYuDnsRepository.importWgConfig(context, displayName, text)
            }
        }
    }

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

    LaunchedEffect(Unit) {
        val upd = YuYuDnsRepository.dohClient.checkGitHubUpdate(YuYuDnsRepository.CURRENT_VERSION)
        if (upd.latestVersion.isNotEmpty()) {
            YuYuDnsRepository.updateState { it.copy(updateInfo = upd) }
        }
    }

    val colorScheme = if (p.isDark) {
        darkColorScheme(
            primary = p.sakura,
            background = p.bg,
            surface = p.cardBg,
            onPrimary = p.bg,
            onBackground = p.ink,
            onSurface = p.ink
        )
    } else {
        lightColorScheme(
            primary = p.ink,
            background = p.bg,
            surface = p.cardBg,
            onPrimary = Color.White,
            onBackground = p.ink,
            onSurface = p.ink
        )
    }

    val typography = remember {
        Typography().let { base ->
            base.copy(
                bodyLarge = base.bodyLarge.copy(fontFamily = MPlusRounded),
                bodyMedium = base.bodyMedium.copy(fontFamily = MPlusRounded),
                labelLarge = base.labelLarge.copy(fontFamily = MPlusRounded),
                titleMedium = base.titleMedium.copy(fontFamily = MPlusRounded)
            )
        }
    }

    val bgAnim by animateColorAsState(p.bg, tween(260), label = "bgAnim")

    MaterialTheme(colorScheme = colorScheme, typography = typography) {
        Box(
            modifier = Modifier
                .fillMaxSize()
                .background(bgAnim)
        ) {
            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .statusBarsPadding()
                    .navigationBarsPadding()
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 20.dp, vertical = 18.dp),
                verticalArrangement = Arrangement.spacedBy(26.dp)
            ) {
                KurumiHeaderBar(
                    p = p,
                    isEn = isEn,
                    hasUpdate = state.updateInfo.updateAvailable,
                    onOpenChangelog = {
                        showChangelogSheet = true
                        if (state.changelog.isEmpty()) {
                            scope.launch { loadChangelog() }
                        }
                    },
                    onToggleTheme = {
                        YuYuDnsRepository.setDarkTheme(context, !state.darkTheme)
                    },
                    onToggleLang = {
                        YuYuDnsRepository.setLanguage(context, if (isEn) "tr" else "en")
                    }
                )

                if (state.updateInfo.updateAvailable) {
                    UpdateBannerCard(
                        p = p,
                        state = state,
                        isEn = isEn,
                        onUpdate = { triggerUpdate() }
                    )
                }

                Spacer(modifier = Modifier.height(2.dp))

                KurumiHeroCard(
                    p = p,
                    state = state,
                    isEn = isEn,
                    onToggle = onToggleShield
                )

                KurumiModeCard(
                    p = p,
                    state = state,
                    isEn = isEn,
                    onSelectMode = { newMode ->
                        val wasActive = state.connected || state.connecting
                        YuYuDnsRepository.setConnectionMode(context, newMode)
                        if (wasActive) {
                            YuYuDnsVpnService.start(context)
                        }
                    },
                    onImportWg = { wgFilePicker.launch(arrayOf("*/*")) },
                    onSelectWg = { idx ->
                        val wasActive = state.connected || state.connecting
                        YuYuDnsRepository.selectWgProfile(context, idx)
                        if (wasActive) {
                            YuYuDnsVpnService.start(context)
                        }
                    },
                    onDeleteWg = { idx ->
                        val deletingActive = (state.connected || state.connecting)
                            && state.connectionMode == ConnectionMode.WIREGUARD
                            && state.selectedWgIndex == idx
                        if (deletingActive) {
                            YuYuDnsVpnService.stop(context)
                        }
                        YuYuDnsRepository.deleteWgProfile(context, idx)
                    },
                    onOpenProton = {
                        runCatching {
                            context.startActivity(
                                Intent(Intent.ACTION_VIEW, Uri.parse("https://account.protonvpn.com/downloads"))
                            )
                        }
                    }
                )

                KurumiDnsCard(
                    p = p,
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

                Text(
                    text = "もぐもぐ · DoH · WARP",
                    color = p.sfx,
                    fontFamily = YomogiFont,
                    fontSize = 14.sp,
                    textAlign = TextAlign.Center,
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(bottom = 8.dp)
                )
            }
        }

        if (showDnsSheet) {
            ModalBottomSheet(
                onDismissRequest = { showDnsSheet = false },
                sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true),
                containerColor = p.cardBg,
                contentColor = p.ink
            ) {
                DnsPickerSheetContent(
                    p = p,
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

        if (showChangelogSheet) {
            ModalBottomSheet(
                onDismissRequest = { showChangelogSheet = false },
                sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true),
                containerColor = p.cardBg,
                contentColor = p.ink
            ) {
                ChangelogSheetContent(
                    p = p,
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

@Composable
private fun StickerCard(
    p: KurumiPalette,
    cornerRadius: Dp = 26.dp,
    tiltDeg: Float = 0f,
    modifier: Modifier = Modifier,
    content: @Composable BoxScope.() -> Unit
) {
    val outerShape = RoundedCornerShape(cornerRadius + 4.dp)
    val innerShape = RoundedCornerShape(cornerRadius)
    val haloPad = if (p.isDark) 4.dp else 5.dp

    Box(
        modifier = modifier
            .fillMaxWidth()
            .graphicsLayer { rotationZ = tiltDeg }
            .then(
                if (!p.isDark) Modifier.shadow(10.dp, outerShape, clip = false, spotColor = Color(0x302B2A30))
                else Modifier
            )
            .background(p.cardHalo, outerShape)
            .border(2.dp, p.cardOuterBorder, outerShape)
            .padding(haloPad)
            .background(p.cardBg, innerShape)
            .border(2.dp, p.cardInnerBorder, innerShape),
        content = content
    )
}

@Composable
private fun StickerLogoBadge(
    p: KurumiPalette,
    size: Dp,
    cornerRadius: Dp,
    tiltDeg: Float = 0f,
    modifier: Modifier = Modifier
) {
    val outerShape = RoundedCornerShape(cornerRadius + 3.dp)
    val innerShape = RoundedCornerShape(cornerRadius)
    Box(
        modifier = modifier
            .size(size)
            .graphicsLayer { rotationZ = tiltDeg }
            .then(
                if (!p.isDark) Modifier.shadow(8.dp, outerShape, clip = false, spotColor = Color(0x302B2A30))
                else Modifier
            )
            .background(p.logoBg, outerShape)
            .border(2.dp, p.logoOuterBorder, outerShape)
            .padding(3.dp)
            .background(p.logoBg, innerShape)
            .border(2.dp, p.logoInnerBorder, innerShape)
            .clip(innerShape),
        contentAlignment = Alignment.Center
    ) {
        Image(
            painter = painterResource(R.drawable.yuyu_logo),
            contentDescription = "YuYuDNS Logo",
            contentScale = ContentScale.Fit,
            modifier = Modifier
                .fillMaxSize()
                .padding(3.dp)
        )
    }
}

@Composable
private fun WavyLinkText(
    text: String,
    color: Color,
    fontSizeSp: Float = 13f,
    onClick: () -> Unit,
    modifier: Modifier = Modifier
) {
    Column(
        modifier = modifier
            .clickable { onClick() }
            .padding(horizontal = 4.dp, vertical = 6.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        Text(
            text = text,
            color = color,
            fontFamily = MPlusRounded,
            fontSize = fontSizeSp.sp,
            fontWeight = FontWeight.Bold
        )
        Canvas(
            modifier = Modifier
                .padding(top = 1.dp)
                .width((text.length * 7.2f).dp.coerceAtLeast(48.dp))
                .height(4.dp)
        ) {
            val path = Path()
            val step = 6.dp.toPx()
            var x = 0f
            val mid = size.height / 2f
            val amp = 1.4.dp.toPx()
            path.moveTo(0f, mid)
            var up = true
            while (x < size.width) {
                val nextX = (x + step).coerceAtMost(size.width)
                val cx = (x + nextX) / 2f
                path.quadraticTo(cx, if (up) mid - amp else mid + amp, nextX, mid)
                x = nextX
                up = !up
            }
            drawPath(path, color = color, style = Stroke(width = 1.5.dp.toPx(), cap = StrokeCap.Round))
        }
    }
}

@Composable
private fun KurumiHeaderBar(
    p: KurumiPalette,
    isEn: Boolean,
    hasUpdate: Boolean,
    onOpenChangelog: () -> Unit,
    onToggleTheme: () -> Unit,
    onToggleLang: () -> Unit
) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        StickerLogoBadge(p = p, size = 50.dp, cornerRadius = 16.dp)

        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = "YuYuDNS",
                color = p.ink,
                fontFamily = MPlusRounded,
                fontSize = 21.sp,
                fontWeight = FontWeight.ExtraBold,
                lineHeight = 23.sp
            )
            Text(
                text = "v${YuYuDnsRepository.CURRENT_VERSION}",
                color = p.muted,
                fontFamily = DmMonoFont,
                fontSize = 12.sp
            )
        }

        Box {
            WavyLinkText(
                text = if (isEn) "Changelog" else "Yenilikler",
                color = p.ink,
                onClick = onOpenChangelog
            )
            if (hasUpdate) {
                Box(
                    modifier = Modifier
                        .align(Alignment.TopEnd)
                        .offset(x = 2.dp, y = 2.dp)
                        .size(8.dp)
                        .clip(CircleShape)
                        .background(p.blush)
                )
            }
        }

        Box(
            modifier = Modifier
                .size(40.dp)
                .clip(CircleShape)
                .background(p.cardBg)
                .border(2.dp, p.ink, CircleShape)
                .clickable { onToggleTheme() },
            contentAlignment = Alignment.Center
        ) {
            Canvas(modifier = Modifier.size(18.dp)) {
                val stroke = Stroke(width = 2.dp.toPx(), cap = StrokeCap.Round, join = StrokeJoin.Round)
                if (p.isDark) {
                    val r = size.minDimension * 0.24f
                    drawCircle(color = p.sakura, radius = r, style = stroke)
                    val inner = size.minDimension * 0.36f
                    val outer = size.minDimension * 0.48f
                    for (i in 0 until 8) {
                        val a = i * (PI / 4.0)
                        drawLine(
                            color = p.sakura,
                            start = Offset(center.x + (cos(a) * inner).toFloat(), center.y + (sin(a) * inner).toFloat()),
                            end = Offset(center.x + (cos(a) * outer).toFloat(), center.y + (sin(a) * outer).toFloat()),
                            strokeWidth = 1.9.dp.toPx(),
                            cap = StrokeCap.Round
                        )
                    }
                } else {
                    val moon = Path().apply {
                        val w = size.width
                        val h = size.height
                        moveTo(w * 0.72f, h * 0.68f)
                        cubicTo(w * 0.42f, h * 0.72f, w * 0.24f, h * 0.44f, w * 0.42f, h * 0.18f)
                        cubicTo(w * 0.14f, h * 0.28f, w * 0.12f, h * 0.72f, w * 0.42f, h * 0.85f)
                        cubicTo(w * 0.60f, h * 0.92f, w * 0.78f, h * 0.82f, w * 0.84f, h * 0.68f)
                        close()
                    }
                    drawPath(moon, color = p.ink, style = stroke)
                }
            }
        }

        Box(
            modifier = Modifier
                .size(40.dp)
                .clip(CircleShape)
                .background(p.pillBg)
                .clickable { onToggleLang() },
            contentAlignment = Alignment.Center
        ) {
            Text(
                text = if (isEn) "EN" else "TR",
                color = p.pillFg,
                fontFamily = MPlusRounded,
                fontSize = 13.sp,
                fontWeight = FontWeight.ExtraBold
            )
        }
    }
}

@Composable
private fun KurumiHeroCard(
    p: KurumiPalette,
    state: UiState,
    isEn: Boolean,
    onToggle: () -> Unit
) {
    val on = state.connected
    val ringColor by animateColorAsState(
        targetValue = if (on) p.ringOn else p.ringOff,
        animationSpec = tween(250),
        label = "ringCol"
    )
    val dialBg by animateColorAsState(
        targetValue = if (on) p.dialBgOn else p.dialBgOff,
        animationSpec = tween(250),
        label = "dialBg"
    )
    val iconColor by animateColorAsState(
        targetValue = if (on) p.dialIconOn else p.dialIconOff,
        animationSpec = tween(250),
        label = "iconCol"
    )
    val blushAlpha by animateFloatAsState(
        targetValue = if (on) 1f else 0f,
        animationSpec = tween(300),
        label = "blush"
    )

    val inf = rememberInfiniteTransition(label = "ringSpin")
    val spinDeg by inf.animateFloat(
        initialValue = 0f,
        targetValue = 360f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 7000, easing = LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "spin"
    )

    Box(modifier = Modifier.fillMaxWidth()) {
        StickerCard(p = p, cornerRadius = 28.dp) {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 20.dp, vertical = 22.dp)
            ) {
                Canvas(
                    modifier = Modifier
                        .align(Alignment.TopStart)
                        .offset(x = 2.dp, y = (-4).dp)
                        .size(width = 34.dp, height = 48.dp)
                ) {
                    val sx = size.width / 40f
                    val sy = size.height / 56f
                    val qPath = Path().apply {
                        moveTo(8f * sx, 16f * sy)
                        cubicTo(8f * sx, 7f * sy, 15f * sx, 3f * sy, 21f * sx, 3f * sy)
                        cubicTo(28f * sx, 3f * sy, 33f * sx, 7f * sy, 33f * sx, 14f * sy)
                        cubicTo(33f * sx, 22f * sy, 23f * sx, 23f * sy, 22f * sx, 32f * sy)
                    }
                    drawPath(qPath, color = p.ink, style = Stroke(width = 4.2.dp.toPx(), cap = StrokeCap.Round))
                    drawCircle(color = p.ink, radius = 3.2.dp.toPx(), center = Offset(22f * sx, 46f * sy))
                }

                Text(
                    text = when {
                        on -> "ふふん♪"
                        state.connecting -> "…"
                        else -> "もぐ…？"
                    },
                    color = p.sfx,
                    fontFamily = YomogiFont,
                    fontSize = 17.sp,
                    modifier = Modifier
                        .align(Alignment.TopStart)
                        .offset(x = 42.dp, y = 4.dp)
                        .rotate(-10f)
                )

                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(top = 26.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(14.dp)
                ) {
                    Box(
                        modifier = Modifier.size(width = 216.dp, height = 244.dp),
                        contentAlignment = Alignment.TopCenter
                    ) {
                        Canvas(
                            modifier = Modifier
                                .size(210.dp)
                                .rotate(if (state.connecting) spinDeg else 0f)
                        ) {
                            val r = size.minDimension * 0.47f
                            val dotCount = 52
                            for (i in 0 until dotCount) {
                                val a = (i.toDouble() / dotCount) * 2.0 * PI
                                drawCircle(
                                    color = ringColor,
                                    radius = 1.8.dp.toPx(),
                                    center = Offset(
                                        center.x + (cos(a) * r).toFloat(),
                                        center.y + (sin(a) * r).toFloat()
                                    )
                                )
                            }
                        }

                        Canvas(modifier = Modifier.size(width = 210.dp, height = 244.dp)) {
                            val sx = size.width / 210f
                            val sy = size.height / 250f
                            val cordStroke = Stroke(width = 2.8.dp.toPx(), cap = StrokeCap.Round)
                            val leftCord = Path().apply {
                                moveTo(84f * sx, 176f * sy)
                                cubicTo(82f * sx, 194f * sy, 88f * sx, 206f * sy, 82f * sx, 222f * sy)
                            }
                            val rightCord = Path().apply {
                                moveTo(126f * sx, 176f * sy)
                                cubicTo(128f * sx, 194f * sy, 122f * sx, 206f * sy, 128f * sx, 222f * sy)
                            }
                            drawPath(leftCord, color = p.ink, style = cordStroke)
                            drawPath(rightCord, color = p.ink, style = cordStroke)

                            val tipStroke = Stroke(width = 2.3.dp.toPx())
                            drawRoundRect(
                                color = p.cordTipBg,
                                topLeft = Offset(76f * sx, 222f * sy),
                                size = Size(12f * sx, 18f * sy),
                                cornerRadius = CornerRadius(4.dp.toPx())
                            )
                            drawRoundRect(
                                color = p.ink,
                                topLeft = Offset(76f * sx, 222f * sy),
                                size = Size(12f * sx, 18f * sy),
                                cornerRadius = CornerRadius(4.dp.toPx()),
                                style = tipStroke
                            )
                            drawRoundRect(
                                color = p.cordTipBg,
                                topLeft = Offset(122f * sx, 222f * sy),
                                size = Size(12f * sx, 18f * sy),
                                cornerRadius = CornerRadius(4.dp.toPx())
                            )
                            drawRoundRect(
                                color = p.ink,
                                topLeft = Offset(122f * sx, 222f * sy),
                                size = Size(12f * sx, 18f * sy),
                                cornerRadius = CornerRadius(4.dp.toPx()),
                                style = tipStroke
                            )
                        }

                        Box(
                            modifier = Modifier
                                .padding(top = 25.dp)
                                .size(160.dp)
                                .clip(CircleShape)
                                .background(p.ink)
                                .padding(2.dp)
                                .clip(CircleShape)
                                .background(p.dialInnerBorder)
                                .padding(5.dp)
                                .clip(CircleShape)
                                .background(dialBg)
                                .clickable { onToggle() },
                            contentAlignment = Alignment.Center
                        ) {
                            Canvas(modifier = Modifier.size(60.dp)) {
                                val sw = 5.2.dp.toPx()
                                drawLine(
                                    color = iconColor,
                                    start = Offset(center.x, size.height * 0.12f),
                                    end = Offset(center.x, size.height * 0.46f),
                                    strokeWidth = sw,
                                    cap = StrokeCap.Round
                                )
                                val inset = size.minDimension * 0.17f
                                drawArc(
                                    color = iconColor,
                                    startAngle = -52f,
                                    sweepAngle = 284f,
                                    useCenter = false,
                                    topLeft = Offset(inset, inset),
                                    size = Size(size.width - inset * 2f, size.height - inset * 2f),
                                    style = Stroke(width = sw, cap = StrokeCap.Round)
                                )
                            }
                        }

                        if (blushAlpha > 0.01f) {
                            Canvas(
                                modifier = Modifier
                                    .align(Alignment.TopStart)
                                    .offset(x = 2.dp, y = 116.dp)
                                    .size(width = 44.dp, height = 16.dp)
                            ) {
                                val c = p.blush.copy(alpha = blushAlpha)
                                val sw = 2.8.dp.toPx()
                                listOf(4f, 16f, 28f).forEach { x ->
                                    drawLine(
                                        color = c,
                                        start = Offset(x.dp.toPx(), 13.dp.toPx()),
                                        end = Offset((x + 6f).dp.toPx(), 3.dp.toPx()),
                                        strokeWidth = sw,
                                        cap = StrokeCap.Round
                                    )
                                }
                            }
                            Canvas(
                                modifier = Modifier
                                    .align(Alignment.TopEnd)
                                    .offset(x = (-2).dp, y = 116.dp)
                                    .size(width = 44.dp, height = 16.dp)
                            ) {
                                val c = p.blush.copy(alpha = blushAlpha)
                                val sw = 2.8.dp.toPx()
                                listOf(4f, 16f, 28f).forEach { x ->
                                    drawLine(
                                        color = c,
                                        start = Offset(x.dp.toPx(), 13.dp.toPx()),
                                        end = Offset((x + 6f).dp.toPx(), 3.dp.toPx()),
                                        strokeWidth = sw,
                                        cap = StrokeCap.Round
                                    )
                                }
                            }
                        }
                    }

                    Column(horizontalAlignment = Alignment.CenterHorizontally) {
                        Text(
                            text = when {
                                on -> if (isEn) "Shield active" else "Kalkan açık"
                                state.connecting -> if (isEn) "Connecting..." else "Bağlanıyor..."
                                else -> if (isEn) "Shield off" else "Kalkan kapalı"
                            },
                            color = p.ink,
                            fontFamily = MPlusRounded,
                            fontSize = 30.sp,
                            fontWeight = FontWeight.ExtraBold
                        )
                        Text(
                            text = when {
                                on -> "${YuYuDnsRepository.formatUptime(state.uptimeSeconds)} · ${state.coloCity.ifBlank { if (isEn) "Encrypted tunnel" else "Trafiğin şifreli tünelde" }}"
                                state.connecting -> state.statusText.ifBlank { if (isEn) "Opening tunnel..." else "Tünel açılıyor..." }
                                state.statusText.isNotBlank() -> state.statusText
                                else -> if (isEn) "Ready for encrypted tunnel" else "Şifreli tünele hazır"
                            },
                            color = p.muted,
                            fontFamily = MPlusRounded,
                            fontSize = 14.sp,
                            textAlign = TextAlign.Center
                        )
                    }

                    val btnBg = if (on) p.btnOnBg else p.btnOffBg
                    val btnFg = if (on) p.btnOnFg else p.btnOffFg
                    val btnBorder = if (on) p.btnOnBorder else p.btnOffBorder
                    val btnShade = if (on) p.btnOnShade else p.btnOffShade

                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(58.dp)
                    ) {
                        Box(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(54.dp)
                                .align(Alignment.BottomCenter)
                                .clip(RoundedCornerShape(999.dp))
                                .background(btnShade)
                        )
                        Box(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(54.dp)
                                .align(Alignment.TopCenter)
                                .clip(RoundedCornerShape(999.dp))
                                .background(btnBg)
                                .border(2.dp, btnBorder, RoundedCornerShape(999.dp))
                                .clickable { onToggle() },
                            contentAlignment = Alignment.Center
                        ) {
                            Text(
                                text = when {
                                    on -> if (isEn) "Disconnect" else "Bağlantıyı kes"
                                    state.connecting -> if (isEn) "Cancel" else "İptal"
                                    else -> if (isEn) "Connect" else "Bağlan"
                                },
                                color = btnFg,
                                fontFamily = MPlusRounded,
                                fontSize = 17.sp,
                                fontWeight = FontWeight.ExtraBold
                            )
                        }
                    }

                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        TelemetryBox(
                            p = p,
                            label = if (isEn) "Exit IP" else "Çıkış IP",
                            value = if (on && state.exitIp.isNotEmpty()) state.exitIp else "—",
                            modifier = Modifier.weight(1f)
                        )
                        TelemetryBox(
                            p = p,
                            label = if (isEn) "Latency" else "Gecikme",
                            value = if (on && state.latencyMs >= 0) "${state.latencyMs} ms" else "— ms",
                            modifier = Modifier.weight(1f)
                        )
                    }
                }
            }
        }

        StickerLogoBadge(
            p = p,
            size = 86.dp,
            cornerRadius = 22.dp,
            tiltDeg = 7f,
            modifier = Modifier
                .align(Alignment.TopEnd)
                .offset(x = 4.dp, y = (-20).dp)
        )
    }
}

@Composable
private fun TelemetryBox(
    p: KurumiPalette,
    label: String,
    value: String,
    modifier: Modifier = Modifier
) {
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(18.dp))
            .background(p.insetBg)
            .padding(horizontal = 14.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp)
    ) {
        Text(
            text = label,
            color = p.muted,
            fontFamily = MPlusRounded,
            fontSize = 12.sp,
            fontWeight = FontWeight.Bold
        )
        Text(
            text = value,
            color = p.ink,
            fontFamily = DmMonoFont,
            fontSize = 14.sp,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis
        )
    }
}

@Composable
private fun KurumiModeCard(
    p: KurumiPalette,
    state: UiState,
    isEn: Boolean,
    onSelectMode: (ConnectionMode) -> Unit,
    onImportWg: () -> Unit,
    onSelectWg: (Int) -> Unit,
    onDeleteWg: (Int) -> Unit,
    onOpenProton: () -> Unit
) {
    val mode = state.connectionMode
    StickerCard(p = p, cornerRadius = 24.dp, tiltDeg = -0.6f) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp)
        ) {
            Row(
                verticalAlignment = Alignment.Bottom,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text(
                    text = if (isEn) "Connection mode" else "Bağlantı modu",
                    color = p.ink,
                    fontFamily = MPlusRounded,
                    fontSize = 17.sp,
                    fontWeight = FontWeight.ExtraBold
                )
                Text(
                    text = "どれにする？",
                    color = p.sfx,
                    fontFamily = YomogiFont,
                    fontSize = 14.sp
                )
            }

            val items = listOf(
                Triple(ConnectionMode.HTTPS_TCP_443, "HTTPS", "TCP 443"),
                Triple(ConnectionMode.WIREGUARD, "WireGuard", if (isEn) "Country" else "Ülke"),
                Triple(ConnectionMode.FAST_QUIC, if (isEn) "Fast" else "Hızlı", "QUIC"),
                Triple(ConnectionMode.DOH_ONLY, if (isEn) "Only" else "Sadece", "DoH")
            )

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                items.forEach { (m, title, tag) ->
                    val active = mode == m
                    Column(
                        modifier = Modifier
                            .weight(1f)
                            .height(56.dp)
                            .clip(RoundedCornerShape(16.dp))
                            .background(if (active) p.modeActiveBg else p.modeIdleBg)
                            .border(2.dp, p.ink, RoundedCornerShape(16.dp))
                            .clickable { onSelectMode(m) },
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.Center
                    ) {
                        Text(
                            text = title,
                            color = if (active) p.modeActiveFg else p.modeIdleFg,
                            fontFamily = MPlusRounded,
                            fontSize = 12.sp,
                            fontWeight = FontWeight.ExtraBold,
                            maxLines = 1
                        )
                        Text(
                            text = tag,
                            color = if (active) p.modeActiveFg else p.muted,
                            fontFamily = DmMonoFont,
                            fontSize = 10.sp,
                            maxLines = 1
                        )
                    }
                }
            }

            val desc = when (mode) {
                ConnectionMode.HTTPS_TCP_443 -> if (isEn)
                    "Routes all apps (TCP/UDP) through WARP over TCP 443. Works smoothly even on restricted Wi-Fi."
                else
                    "Tüm uygulama trafiğini (TCP/UDP) TCP 443 üzerinden WARP ile şifreler. Kısıtlı Wi-Fi ağlarıyla tam uyumludur."
                ConnectionMode.WIREGUARD -> if (isEn)
                    "Connects via your chosen WireGuard (.conf) country profile for foreign exit IP, Roblox & Discord."
                else
                    "Seçtiğin ülke profili (.conf) ile yurt dışı WireGuard tüneli kurar. Roblox ve Discord için İstanbul'u atlar."
                ConnectionMode.FAST_QUIC -> if (isEn)
                    "UDP-based QUIC for lower latency. Great for gaming & streaming; auto-falls back to TCP 443 if blocked."
                else
                    "UDP tabanlı QUIC ile daha düşük gecikme. Oyun ve yayın için ideal; engellenirse otomatik TCP 443'e geçer."
                ConnectionMode.DOH_ONLY -> if (isEn)
                    "Encrypts DNS queries only while keeping all other traffic direct. Lightest option with zero VPN overhead."
                else
                    "Yalnızca DNS sorgularını şifreler, diğer trafik olduğu gibi kalır. En hafif seçenek."
            }

            Text(
                text = desc,
                color = p.descText,
                fontFamily = MPlusRounded,
                fontSize = 13.5.sp,
                lineHeight = 20.sp
            )

            if (mode == ConnectionMode.WIREGUARD) {
                Column(
                    modifier = Modifier.fillMaxWidth(),
                    verticalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween
                    ) {
                        Text(
                            text = if (isEn) "COUNTRY PROFILES (.CONF)" else "ÜLKE PROFİLLERİ (.CONF)",
                            color = p.muted,
                            fontFamily = MPlusRounded,
                            fontSize = 11.sp,
                            fontWeight = FontWeight.Bold
                        )
                        Box(
                            modifier = Modifier
                                .clip(RoundedCornerShape(14.dp))
                                .background(p.sakura)
                                .border(2.dp, p.ink, RoundedCornerShape(14.dp))
                                .clickable { onImportWg() }
                                .padding(horizontal = 12.dp, vertical = 6.dp)
                        ) {
                            Text(
                                text = if (isEn) "+ Add .conf" else "+ .conf Ekle",
                                color = Color(0xFF1B1A1F),
                                fontFamily = MPlusRounded,
                                fontSize = 12.sp,
                                fontWeight = FontWeight.ExtraBold
                            )
                        }
                    }

                    if (state.wgProfiles.isEmpty()) {
                        Column(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(16.dp))
                                .background(p.insetBg)
                                .padding(12.dp),
                            verticalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            Text(
                                text = if (isEn)
                                    "No WireGuard profiles yet. Download free NL, RO, PL, US or JP .conf files from ProtonVPN Free and add them here:"
                                else
                                    "Henüz WireGuard profili yok. ProtonVPN Free'den ücretsiz Hollanda, Romanya, Polonya, ABD veya Japonya .conf dosyasını indirip buraya ekle:",
                                color = p.descText,
                                fontFamily = MPlusRounded,
                                fontSize = 12.sp,
                                lineHeight = 18.sp
                            )
                            WavyLinkText(
                                text = if (isEn) "Get ProtonVPN Free (.conf)" else "ProtonVPN Free (.conf) İndir",
                                color = p.sakura,
                                fontSizeSp = 12.5f,
                                onClick = onOpenProton
                            )
                        }
                    } else {
                        state.wgProfiles.forEachIndexed { idx, prof ->
                            val selected = idx == state.selectedWgIndex
                            val country = YuYuDnsRepository.mapCountryCodeToLabel(prof.countryCode, state.language)
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(14.dp))
                                    .background(if (selected) p.modeActiveBg else p.insetBg)
                                    .border(if (selected) 2.dp else 1.dp, if (selected) p.ink else p.muted.copy(alpha = 0.35f), RoundedCornerShape(14.dp))
                                    .clickable { onSelectWg(idx) }
                                    .padding(horizontal = 10.dp, vertical = 9.dp),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                Box(
                                    modifier = Modifier
                                        .clip(RoundedCornerShape(6.dp))
                                        .background(if (selected) p.ink else p.cardBg)
                                        .padding(horizontal = 7.dp, vertical = 3.dp)
                                ) {
                                    Text(
                                        text = prof.countryCode,
                                        color = if (selected) p.cardBg else p.ink,
                                        fontFamily = DmMonoFont,
                                        fontSize = 11.sp,
                                        fontWeight = FontWeight.Bold
                                    )
                                }
                                Text(
                                    text = "$country · ${prof.name}",
                                    color = if (selected) p.modeActiveFg else p.ink,
                                    fontFamily = MPlusRounded,
                                    fontSize = 12.5.sp,
                                    fontWeight = FontWeight.Bold,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                    modifier = Modifier.weight(1f)
                                )
                                Box(
                                    modifier = Modifier
                                        .size(26.dp)
                                        .clip(RoundedCornerShape(8.dp))
                                        .clickable { onDeleteWg(idx) },
                                    contentAlignment = Alignment.Center
                                ) {
                                    Text(
                                        text = "×",
                                        color = if (selected) p.modeActiveFg else p.muted,
                                        fontSize = 16.sp,
                                        fontWeight = FontWeight.Bold
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun KurumiDnsCard(
    p: KurumiPalette,
    state: UiState,
    isEn: Boolean,
    queryDomain: String,
    onQueryDomainChange: (String) -> Unit,
    onOpenDnsSheet: () -> Unit,
    onBenchmarkAll: () -> Unit,
    onRunQuery: () -> Unit
) {
    val active = state.activeProfile
    val initial = when (active.id) {
        "cloudflare" -> "C"
        "google" -> "G"
        "adguard" -> "A"
        "opendns" -> "O"
        "controld" -> "D"
        else -> "★"
    }

    StickerCard(p = p, cornerRadius = 24.dp, tiltDeg = 0.5f) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp)
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text(
                    text = if (isEn) "DNS server" else "DNS sunucusu",
                    color = p.ink,
                    fontFamily = MPlusRounded,
                    fontSize = 17.sp,
                    fontWeight = FontWeight.ExtraBold
                )
                WavyLinkText(
                    text = if (state.benchmarking) {
                        if (isEn) "Testing..." else "Ölçülüyor..."
                    } else if (isEn) {
                        "Test all"
                    } else {
                        "Hepsini test et"
                    },
                    color = p.sfx,
                    onClick = onBenchmarkAll
                )
            }

            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(20.dp))
                    .background(p.insetBg)
                    .border(2.dp, p.ink, RoundedCornerShape(20.dp))
                    .clickable { onOpenDnsSheet() }
                    .padding(14.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                Box(
                    modifier = Modifier
                        .size(40.dp)
                        .clip(CircleShape)
                        .background(p.cocoa),
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        text = initial,
                        color = Color.White,
                        fontFamily = MPlusRounded,
                        fontSize = 15.sp,
                        fontWeight = FontWeight.ExtraBold
                    )
                }

                Column(
                    modifier = Modifier.weight(1f),
                    verticalArrangement = Arrangement.spacedBy(2.dp)
                ) {
                    Text(
                        text = active.name,
                        color = p.ink,
                        fontFamily = MPlusRounded,
                        fontSize = 16.sp,
                        fontWeight = FontWeight.ExtraBold,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                    Text(
                        text = "${active.primaryIp} · ${active.secondaryIp} · DoH",
                        color = p.muted,
                        fontFamily = DmMonoFont,
                        fontSize = 11.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }

                Icon(
                    imageVector = Icons.Rounded.KeyboardArrowDown,
                    contentDescription = if (isEn) "Change" else "Değiştir",
                    tint = p.ink,
                    modifier = Modifier.size(22.dp)
                )
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .height(48.dp)
                        .clip(RoundedCornerShape(999.dp))
                        .background(p.inputBg)
                        .border(2.dp, p.ink, RoundedCornerShape(999.dp))
                        .padding(horizontal = 16.dp),
                    contentAlignment = Alignment.CenterStart
                ) {
                    if (queryDomain.isEmpty()) {
                        Text(
                            text = if (isEn) "e.g. cloudflare.com" else "örn. cloudflare.com",
                            color = p.muted,
                            fontFamily = DmMonoFont,
                            fontSize = 13.5.sp,
                            maxLines = 1
                        )
                    }
                    BasicTextField(
                        value = queryDomain,
                        onValueChange = onQueryDomainChange,
                        singleLine = true,
                        textStyle = TextStyle(
                            color = p.ink,
                            fontFamily = DmMonoFont,
                            fontSize = 13.5.sp
                        ),
                        cursorBrush = SolidColor(p.sakura),
                        modifier = Modifier.fillMaxWidth()
                    )
                }

                Box(
                    modifier = Modifier
                        .height(48.dp)
                        .clip(RoundedCornerShape(999.dp))
                        .background(p.pillBg)
                        .clickable(enabled = !state.dohQueryRunning) { onRunQuery() }
                        .padding(horizontal = 20.dp),
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        text = if (isEn) "Query" else "Sorgula",
                        color = p.pillFg,
                        fontFamily = MPlusRounded,
                        fontSize = 14.5.sp,
                        fontWeight = FontWeight.ExtraBold
                    )
                }
            }

            if (state.dohQueryResult.isNotEmpty()) {
                Text(
                    text = state.dohQueryResult,
                    color = if (state.dohQuerySuccess) p.sfx else p.blush,
                    fontFamily = DmMonoFont,
                    fontSize = 12.sp,
                    modifier = Modifier.padding(horizontal = 6.dp)
                )
            }
        }
    }
}

@Composable
private fun UpdateBannerCard(
    p: KurumiPalette,
    state: UiState,
    isEn: Boolean,
    onUpdate: () -> Unit
) {
    StickerCard(p = p, cornerRadius = 20.dp) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 14.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = (if (isEn) "Update available: " else "Yeni sürüm: ") + state.updateInfo.latestVersion,
                    color = p.ink,
                    fontFamily = MPlusRounded,
                    fontSize = 13.5.sp,
                    fontWeight = FontWeight.ExtraBold
                )
                if (state.updateDownloading) {
                    Text(
                        text = if (isEn) "Downloading... ${state.updateProgress}%" else "İndiriliyor... %${state.updateProgress}",
                        color = p.sfx,
                        fontFamily = DmMonoFont,
                        fontSize = 11.sp
                    )
                } else if (state.updateError.isNotEmpty()) {
                    Text(
                        text = state.updateError,
                        color = p.blush,
                        fontSize = 11.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }
            }

            Box(
                modifier = Modifier
                    .clip(RoundedCornerShape(999.dp))
                    .background(p.sakura)
                    .border(2.dp, p.ink, RoundedCornerShape(999.dp))
                    .clickable(enabled = !state.updateDownloading) { onUpdate() }
                    .padding(horizontal = 16.dp, vertical = 8.dp)
            ) {
                Text(
                    text = if (state.updateDownloading) "${state.updateProgress}%"
                    else if (isEn) "Update" else "Güncelle",
                    color = Color(0xFF1B1A1F),
                    fontFamily = MPlusRounded,
                    fontSize = 12.5.sp,
                    fontWeight = FontWeight.ExtraBold
                )
            }
        }
    }
}

@Composable
private fun DnsPickerSheetContent(
    p: KurumiPalette,
    state: UiState,
    isEn: Boolean,
    onBenchmark: () -> Unit,
    onSelectProfile: (Int) -> Unit,
    onSaveCustom: (String, String, String) -> Unit
) {
    var ip1 by remember(state.customIp1) { mutableStateOf(state.customIp1) }
    var ip2 by remember(state.customIp2) { mutableStateOf(state.customIp2) }
    var doh by remember(state.customDohUrl) { mutableStateOf(state.customDohUrl) }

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
                text = if (isEn) "Select Encrypted DNS" else "Şifreli DNS Seç",
                color = p.ink,
                fontFamily = MPlusRounded,
                fontSize = 18.sp,
                fontWeight = FontWeight.ExtraBold
            )
            WavyLinkText(
                text = if (state.benchmarking) {
                    if (isEn) "Testing..." else "Ölçülüyor..."
                } else if (isEn) "Test all" else "Hepsini test et",
                color = p.sfx,
                onClick = onBenchmark
            )
        }

        state.profiles.forEachIndexed { idx, prof ->
            val selected = idx == state.selectedProfileIndex
            Surface(
                modifier = Modifier
                    .fillMaxWidth()
                    .clickable { onSelectProfile(idx) },
                shape = RoundedCornerShape(16.dp),
                color = if (selected) p.modeActiveBg else p.insetBg,
                border = BorderStroke(2.dp, p.ink)
            ) {
                Row(
                    modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            Text(
                                text = prof.name,
                                color = if (selected) p.modeActiveFg else p.ink,
                                fontFamily = MPlusRounded,
                                fontSize = 14.5.sp,
                                fontWeight = FontWeight.ExtraBold
                            )
                            Text(
                                text = if (isEn) prof.badgeEn else prof.badgeTr,
                                color = if (selected) p.modeActiveFg.copy(alpha = 0.78f) else p.sfx,
                                fontSize = 11.sp,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                        }
                        Text(
                            text = "${prof.primaryIp} · ${prof.secondaryIp} · ${prof.dohUrl}",
                            color = if (selected) p.modeActiveFg.copy(alpha = 0.72f) else p.muted,
                            fontFamily = DmMonoFont,
                            fontSize = 11.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }

                    if (prof.latencyMs > 0) {
                        val fastest = idx == state.fastestProfileIndex
                        Text(
                            text = if (fastest) "★ ${prof.latencyMs}ms" else "${prof.latencyMs}ms",
                            color = if (selected) p.modeActiveFg else if (fastest) p.sfx else p.muted,
                            fontFamily = DmMonoFont,
                            fontSize = 12.sp,
                            fontWeight = FontWeight.Bold
                        )
                    }
                }
            }
        }

        HorizontalDivider(color = p.ink.copy(alpha = 0.16f))

        Text(
            text = if (isEn) "Custom DoH Settings" else "Özel DoH Ayarları",
            color = p.muted,
            fontFamily = MPlusRounded,
            fontSize = 12.sp,
            fontWeight = FontWeight.Bold
        )

        val fieldColors = OutlinedTextFieldDefaults.colors(
            focusedBorderColor = p.ink,
            unfocusedBorderColor = p.muted,
            focusedTextColor = p.ink,
            unfocusedTextColor = p.ink
        )

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedTextField(
                value = ip1,
                onValueChange = { ip1 = it },
                singleLine = true,
                label = { Text("IP 1", fontSize = 11.sp) },
                textStyle = TextStyle(fontFamily = DmMonoFont, fontSize = 12.sp),
                colors = fieldColors,
                shape = RoundedCornerShape(14.dp),
                modifier = Modifier.weight(1f)
            )
            OutlinedTextField(
                value = ip2,
                onValueChange = { ip2 = it },
                singleLine = true,
                label = { Text("IP 2", fontSize = 11.sp) },
                textStyle = TextStyle(fontFamily = DmMonoFont, fontSize = 12.sp),
                colors = fieldColors,
                shape = RoundedCornerShape(14.dp),
                modifier = Modifier.weight(1f)
            )
        }

        OutlinedTextField(
            value = doh,
            onValueChange = { doh = it },
            singleLine = true,
            label = { Text("DoH URL", fontSize = 11.sp) },
            textStyle = TextStyle(fontFamily = DmMonoFont, fontSize = 12.sp),
            colors = fieldColors,
            shape = RoundedCornerShape(14.dp),
            modifier = Modifier.fillMaxWidth()
        )

        Button(
            onClick = { onSaveCustom(ip1, ip2, doh) },
            modifier = Modifier
                .fillMaxWidth()
                .height(48.dp),
            shape = RoundedCornerShape(999.dp),
            colors = ButtonDefaults.buttonColors(containerColor = p.sakura, contentColor = Color(0xFF1B1A1F)),
            border = BorderStroke(2.dp, p.ink)
        ) {
            Text(
                text = if (isEn) "Save custom DNS" else "Özel DNS kaydet",
                fontFamily = MPlusRounded,
                fontWeight = FontWeight.ExtraBold
            )
        }
        Spacer(modifier = Modifier.height(10.dp))
    }
}

@Composable
private fun ChangelogSheetContent(
    p: KurumiPalette,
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
                text = if (isEn) "Changelog" else "Yenilikler",
                color = p.ink,
                fontFamily = MPlusRounded,
                fontSize = 18.sp,
                fontWeight = FontWeight.ExtraBold
            )
            IconButton(onClick = onRefresh) {
                Icon(Icons.Rounded.Refresh, contentDescription = "Refresh", tint = p.ink)
            }
        }

        if (state.updateInfo.updateAvailable) {
            UpdateBannerCard(p = p, state = state, isEn = isEn, onUpdate = onUpdate)
        }

        if (state.changelogError.isNotEmpty()) {
            Text(state.changelogError, color = p.blush, fontSize = 12.sp)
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
                    shape = RoundedCornerShape(14.dp),
                    color = p.insetBg,
                    border = BorderStroke(1.5.dp, p.ink.copy(alpha = 0.25f))
                ) {
                    Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween
                        ) {
                            Text(
                                text = item.sha,
                                color = p.sfx,
                                fontFamily = DmMonoFont,
                                fontSize = 11.sp,
                                fontWeight = FontWeight.Bold
                            )
                            Text(
                                text = item.date,
                                color = p.muted,
                                fontFamily = DmMonoFont,
                                fontSize = 11.sp
                            )
                        }
                        Text(
                            text = item.title,
                            color = p.ink,
                            fontFamily = MPlusRounded,
                            fontSize = 13.sp,
                            fontWeight = FontWeight.Bold
                        )
                    }
                }
            }
        }
        Spacer(modifier = Modifier.height(10.dp))
    }
}

private suspend fun runBenchmark() {
    val cur = YuYuDnsRepository.state.value
    if (cur.benchmarking) return
    YuYuDnsRepository.updateState { it.copy(benchmarking = true) }
    val updated = YuYuDnsRepository.dohClient.benchmarkProfiles(cur.profiles)
    var fastestIdx = -1
    var bestMs = Int.MAX_VALUE
    updated.forEachIndexed { idx, prof ->
        if (prof.latencyMs in 1 until bestMs) {
            bestMs = prof.latencyMs
            fastestIdx = idx
        }
    }
    YuYuDnsRepository.updateState {
        it.copy(
            benchmarking = false,
            profiles = updated,
            fastestProfileIndex = fastestIdx
        )
    }
}

private suspend fun loadChangelog() {
    YuYuDnsRepository.updateState { it.copy(changelogLoading = true, changelogError = "") }
    val res = YuYuDnsRepository.dohClient.fetchGitHubChangelog()
    res.onSuccess { commits ->
        YuYuDnsRepository.updateState { it.copy(changelogLoading = false, changelog = commits) }
    }.onFailure { err ->
        YuYuDnsRepository.updateState {
            it.copy(changelogLoading = false, changelogError = err.message ?: "Error")
        }
    }
}
