package com.yuyudev.yuyudns.dns

import com.yuyudev.yuyudns.model.DefaultDnsProfiles
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/** An address saved by an older version may be unusable; it must fail like an unreachable server, not crash. */
class DohClientInvalidUrlTest {
    private val badUrls = listOf("dns.google/dns-query", "https://", "https://a b/", "ftp://dns.google", "")

    @Test fun wireQueryReturnsNull() {
        for (url in badUrls) assertNull(url, DohClient().resolveWireSync(url, DnsWire.buildQuery("example.com")))
    }

    @Test fun domainQueryReportsFailure() = runBlocking {
        for (url in badUrls) assertEquals(url, emptyList<String>() to -1, DohClient().queryDomain(url, "example.com"))
    }

    @Test fun benchmarkMarksTheProfileAsFailed() = runBlocking {
        val profiles = badUrls.map { DefaultDnsProfiles.list().last().copy(dohUrl = it) }
        assertEquals(badUrls.map { -2 }, DohClient().benchmarkProfiles(profiles).map { it.latencyMs })
    }
}
