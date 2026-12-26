package com.yuyudev.yuyudns.vpn

import de.blinkt.openvpn.core.ConnectionStatus

/** Decides, from what the running tunnel reports, whether it may still be shown as connected. */
class TunnelHealth {

    enum class Link { UP, RECONNECTING, LOST }

    private var failedProbes = 0
    private var openVpnDown = false
    private var stopped = false

    @get:Synchronized
    val link: Link
        get() = when {
            stopped -> Link.LOST
            openVpnDown || failedProbes >= 2 -> Link.RECONNECTING
            else -> Link.UP
        }

    /** True while the last probe failed, so the next one should not wait for the normal interval. */
    @get:Synchronized
    val suspicious: Boolean
        get() = failedProbes > 0 || openVpnDown

    @Synchronized
    fun onProbe(ok: Boolean): Link {
        failedProbes = if (ok) 0 else failedProbes + 1
        return link
    }

    @Synchronized
    fun onProcessExit(): Link {
        stopped = true
        return link
    }

    @Synchronized
    fun onOpenVpnLevel(level: ConnectionStatus?): Link {
        when (level) {
            ConnectionStatus.LEVEL_CONNECTED -> {
                openVpnDown = false
                failedProbes = 0
            }
            ConnectionStatus.LEVEL_NOTCONNECTED, ConnectionStatus.LEVEL_AUTH_FAILED -> stopped = true
            ConnectionStatus.LEVEL_VPNPAUSED,
            ConnectionStatus.LEVEL_NONETWORK,
            ConnectionStatus.LEVEL_CONNECTING_SERVER_REPLIED,
            ConnectionStatus.LEVEL_CONNECTING_NO_SERVER_REPLY_YET -> openVpnDown = true
            else -> Unit
        }
        return link
    }
}
