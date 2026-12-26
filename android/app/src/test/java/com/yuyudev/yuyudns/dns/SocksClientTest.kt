package com.yuyudev.yuyudns.dns

import okhttp3.Dns
import okhttp3.OkHttpClient
import okhttp3.Request
import org.junit.Assert.assertEquals
import org.junit.Test
import java.net.InetAddress
import java.net.ServerSocket
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

class SocksClientTest {
    private val ip = 1
    private val name = 3

    /** Lets one request reach a fake SOCKS5 server and returns the kind of address it was asked for. */
    private fun requestedAddressType(resolveLocally: Boolean): Int {
        var type = -1
        ServerSocket(0, 5, InetAddress.getByName("127.0.0.1")).use { server ->
            val worker = thread {
                server.accept().use { s ->
                    val input = s.getInputStream()
                    input.read()
                    repeat(input.read()) { input.read() }
                    s.getOutputStream().write(byteArrayOf(5, 0))
                    repeat(3) { input.read() }
                    type = input.read()
                }
            }
            val base = OkHttpClient.Builder()
                .dns(object : Dns {
                    override fun lookup(hostname: String) =
                        listOf(InetAddress.getByAddress(hostname, byteArrayOf(192.toByte(), 0, 2, 1)))
                })
                .retryOnConnectionFailure(false)
                .callTimeout(3, TimeUnit.SECONDS)
                .build()
            runCatching {
                socksClient(base, server.localPort, resolveLocally)
                    .newCall(Request.Builder().url("http://site.test/").build()).execute().close()
            }
            worker.join(3000)
        }
        return type
    }

    @Test fun normallyLeavesTheNameToTheProxy() = assertEquals(name, requestedAddressType(resolveLocally = false))

    @Test fun givesAnAddressToAProxyThatCannotResolveNames() = assertEquals(ip, requestedAddressType(resolveLocally = true))
}
