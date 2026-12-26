package com.yuyudev.yuyudns.vpn

import com.yuyudev.yuyudns.vpn.TunnelHealth.Link.LOST
import com.yuyudev.yuyudns.vpn.TunnelHealth.Link.RECONNECTING
import com.yuyudev.yuyudns.vpn.TunnelHealth.Link.UP
import de.blinkt.openvpn.core.ConnectionStatus.*
import org.junit.Assert.assertEquals
import org.junit.Test

class TunnelHealthTest {
    private val health = TunnelHealth()

    @Test fun oneFailedProbeIsTolerated() {
        assertEquals(UP, health.onProbe(false))
        assertEquals(UP, health.onProbe(true))
        assertEquals(UP, health.onProbe(false))
    }

    @Test fun repeatedFailuresMeanReconnectingUntilAProbeSucceeds() {
        health.onProbe(false)
        assertEquals(RECONNECTING, health.onProbe(false))
        assertEquals(RECONNECTING, health.onProbe(false))
        assertEquals(UP, health.onProbe(true))
    }

    @Test fun aDeadEngineProcessIsFinal() {
        assertEquals(LOST, health.onProcessExit())
        assertEquals(LOST, health.onProbe(true))
        assertEquals(LOST, health.onOpenVpnLevel(LEVEL_CONNECTED))
    }

    @Test fun openVpnReconnectIsShownAndRecovers() {
        assertEquals(RECONNECTING, health.onOpenVpnLevel(LEVEL_CONNECTING_NO_SERVER_REPLY_YET))
        assertEquals("a probe may have bypassed the paused tunnel", RECONNECTING, health.onProbe(true))
        assertEquals(RECONNECTING, health.onOpenVpnLevel(LEVEL_NONETWORK))
        assertEquals(UP, health.onOpenVpnLevel(LEVEL_CONNECTED))
    }

    @Test fun openVpnStoppingIsFinal() {
        assertEquals(LOST, TunnelHealth().onOpenVpnLevel(LEVEL_NOTCONNECTED))
        assertEquals(LOST, TunnelHealth().onOpenVpnLevel(LEVEL_AUTH_FAILED))
    }

    @Test fun irrelevantOpenVpnEventsChangeNothing() {
        for (level in listOf(null, UNKNOWN_LEVEL, LEVEL_START, LEVEL_WAITING_FOR_USER_INPUT)) {
            assertEquals(UP, health.onOpenVpnLevel(level))
        }
    }
}
