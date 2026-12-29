package com.yuyudev.yuyudns.vpn

import android.net.VpnService
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class ConnectActionTest {

    @Test
    fun `connects when Android starts it as the always-on VPN`() {
        assertTrue(YuYuDnsVpnService.asksToConnect(VpnService.SERVICE_INTERFACE))
    }

    @Test
    fun `connects from the app and after Android restarted the service`() {
        assertTrue(YuYuDnsVpnService.asksToConnect(YuYuDnsVpnService.ACTION_CONNECT))
        assertTrue(YuYuDnsVpnService.asksToConnect(null))
    }

    @Test
    fun `does not connect when asked to stop`() {
        assertFalse(YuYuDnsVpnService.asksToConnect(YuYuDnsVpnService.ACTION_DISCONNECT))
    }
}
