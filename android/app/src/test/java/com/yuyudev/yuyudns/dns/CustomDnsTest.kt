package com.yuyudev.yuyudns.dns

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.assertFalse
import org.junit.Test

class CustomDnsTest {
    @Test fun acceptsHttpsUrls() {
        assertEquals("https://dns.google/dns-query", CustomDns.normalizeUrl(" https://dns.google/dns-query "))
        assertEquals("https://1.1.1.1/dns-query", CustomDns.normalizeUrl("https://1.1.1.1/dns-query"))
    }

    @Test fun addsAMissingScheme() {
        assertEquals("https://dns.google/dns-query", CustomDns.normalizeUrl("dns.google/dns-query"))
    }

    @Test fun rejectsUnusableUrls() {
        for (bad in listOf("https://", "http://dns.google/dns-query", "ftp://dns.google", "https://a b/dns-query", "://", "https://host:99999/")) {
            assertNull(bad, CustomDns.normalizeUrl(bad))
        }
    }

    @Test fun checksIpv4Addresses() {
        for (ok in listOf("1.1.1.1", "94.140.14.14", "255.255.255.255")) assertTrue(ok, CustomDns.isIpv4(ok))
        for (bad in listOf("", "1.1.1", "1.1.1.256", "1.1.1.1.1", "dns.google", "1.1.1.1 ", "::1")) assertFalse(bad, CustomDns.isIpv4(bad))
    }
}
