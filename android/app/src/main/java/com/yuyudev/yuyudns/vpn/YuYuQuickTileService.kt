package com.yuyudev.yuyudns.vpn

import android.content.Intent
import android.net.VpnService
import android.service.quicksettings.Tile
import android.service.quicksettings.TileService
import com.yuyudev.yuyudns.MainActivity
import com.yuyudev.yuyudns.state.YuYuDnsRepository

class YuYuQuickTileService : TileService() {

    override fun onStartListening() {
        super.onStartListening()
        YuYuDnsRepository.init(this)
        refreshTile()
    }

    override fun onClick() {
        super.onClick()
        val st = YuYuDnsRepository.state.value
        if (st.connected || st.connecting) {
            YuYuDnsVpnService.stop(this)
        } else {
            val prep = VpnService.prepare(this)
            if (prep == null) {
                YuYuDnsVpnService.start(this)
            } else {
                val open = Intent(this, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                startActivityAndCollapse(open)
            }
        }
        refreshTile()
    }

    private fun refreshTile() {
        val tile = qsTile ?: return
        val st = YuYuDnsRepository.state.value
        tile.state = if (st.connected || st.connecting) Tile.STATE_ACTIVE else Tile.STATE_INACTIVE
        tile.label = "YuYuDNS"
        tile.subtitle = if (st.connected) st.activeProfile.name else "Kapalı"
        tile.updateTile()
    }
}
