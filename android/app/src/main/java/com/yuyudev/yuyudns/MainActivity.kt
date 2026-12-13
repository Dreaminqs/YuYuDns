package com.yuyudev.yuyudns

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.net.VpnService
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.ContextCompat
import com.yuyudev.yuyudns.state.YuYuDnsRepository
import com.yuyudev.yuyudns.ui.YuYuDnsScreen
import com.yuyudev.yuyudns.vpn.YuYuDnsVpnService

class MainActivity : ComponentActivity() {

    private val vpnPermissionLauncher = registerForActivityResult(
        ActivityResultContracts.StartActivityForResult()
    ) { result ->
        if (result.resultCode == RESULT_OK) {
            YuYuDnsVpnService.start(this)
        }
    }

    private val notifPermissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { /* optional */ }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        YuYuDnsRepository.init(this)

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS)
                != PackageManager.PERMISSION_GRANTED
            ) {
                notifPermissionLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
            }
        }

        setContent {
            YuYuDnsScreen(
                onToggleShield = { handleToggleShield() }
            )
        }
    }

    private fun handleToggleShield() {
        val st = YuYuDnsRepository.state.value
        if (st.connected || st.connecting) {
            YuYuDnsVpnService.stop(this)
        } else {
            val prepIntent: Intent? = VpnService.prepare(this)
            if (prepIntent != null) {
                vpnPermissionLauncher.launch(prepIntent)
            } else {
                YuYuDnsVpnService.start(this)
            }
        }
    }
}
