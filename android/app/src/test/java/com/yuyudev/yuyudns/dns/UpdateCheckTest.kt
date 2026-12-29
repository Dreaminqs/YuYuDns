package com.yuyudev.yuyudns.dns

import com.yuyudev.yuyudns.model.ReleaseUpdateInfo
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Test
import java.net.InetAddress
import java.net.ServerSocket
import kotlin.concurrent.thread

/** GitHub limits its API per address, and users of a tunnel share theirs with many others. */
class UpdateCheckTest {
    /** Checks for an update at a fake GitHub that answers [web] paths, while its API refuses. */
    private fun check(current: String, web: (base: String) -> Map<String, String>): Pair<String, ReleaseUpdateInfo> =
        ServerSocket(0, 5, InetAddress.getByName("127.0.0.1")).use { server ->
            val base = "http://127.0.0.1:${server.localPort}"
            val responses = web(base)
            thread(isDaemon = true) {
                runCatching {
                    while (true) server.accept().use { s ->
                        val input = s.getInputStream().bufferedReader()
                        val path = input.readLine().split(' ')[1]
                        while (input.readLine().isNotEmpty()) Unit
                        val answer = if (path.startsWith("/api")) "HTTP/1.1 403 rate limit exceeded\r\n\r\n{}"
                        else responses[path] ?: "HTTP/1.1 404 Not Found\r\n\r\n"
                        s.getOutputStream().write(answer.replaceFirst("\r\n", "\r\nConnection: close\r\n").toByteArray())
                    }
                }
            }
            base to runBlocking { DohClient("$base/api", "$base/web").checkGitHubUpdate(current) }
        }

    private fun latest(base: String, tag: String) =
        "/web/releases/latest" to "HTTP/1.1 302 Found\r\nLocation: $base/web/releases/tag/$tag\r\nContent-Length: 0\r\n\r\n"

    private fun files(tag: String, vararg names: String) = "/web/releases/expanded_assets/$tag" to
        "HTTP/1.1 200 OK\r\n\r\n" + names.joinToString("\n") { "<a href=\"/web/releases/download/$tag/$it\">$it</a>" }

    @Test fun findsTheUpdateWhenTheApiLimitIsReached() {
        val (base, info) = check("1.1.8") {
            mapOf(latest(it, "v99.0.0"),
                files("v99.0.0", "YuYuDNS_Setup.exe", "YuYuDNS-Android-x86_64.apk", "YuYuDNS-Android.apk"))
        }
        val apk = "$base/web/releases/download/v99.0.0/YuYuDNS-Android.apk"
        assertEquals(ReleaseUpdateInfo("v99.0.0", "", apk, true), info)
    }

    /** Without a file address the app opens the release page instead. */
    @Test fun stillReportsTheUpdateWithoutTheListOfFiles() {
        val (_, info) = check("1.1.8") { mapOf(latest(it, "v99.0.0")) }
        assertEquals(ReleaseUpdateInfo("v99.0.0", "", "", true), info)
    }

    @Test fun theInstalledVersionIsNoUpdate() {
        val (_, info) = check("1.1.8") { mapOf(latest(it, "v1.1.8")) }
        assertEquals(ReleaseUpdateInfo("v1.1.8"), info)
    }

    @Test fun reportsNothingWhenNothingAnswers() {
        assertEquals(ReleaseUpdateInfo(), check("1.1.8") { emptyMap() }.second)
    }
}
