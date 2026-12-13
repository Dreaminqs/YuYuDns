package com.yuyudev.yuyudns.dns

import java.io.ByteArrayOutputStream
import kotlin.random.Random

/**
 * RFC 1035 DNS wire-format builder/parser + IPv4/UDP TUN packet codec for zero-root Android VpnService.
 */
object DnsWire {

    data class UdpDnsPacket(
        val srcIp: ByteArray,
        val dstIp: ByteArray,
        val srcPort: Int,
        val dstPort: Int,
        val dnsPayload: ByteArray
    )

    fun buildQuery(rawDomain: String, txId: Int = Random.nextInt(1, 65535)): ByteArray {
        val clean = rawDomain.trim().lowercase()
            .removePrefix("https://")
            .removePrefix("http://")
            .substringBefore('/')
            .substringBefore('?')
            .substringBefore('#')
            .substringBefore(':')
            .trimEnd('.')
            .ifBlank { "cloudflare.com" }

        val out = ByteArrayOutputStream(64)
        out.write((txId shr 8) and 0xFF)
        out.write(txId and 0xFF)
        out.write(0x01) // RD = 1
        out.write(0x00)
        out.write(0x00); out.write(0x01) // QDCOUNT = 1
        repeat(6) { out.write(0x00) }    // ANCOUNT, NSCOUNT, ARCOUNT = 0

        for (label in clean.split('.').filter { it.isNotEmpty() }) {
            val bytes = label.toByteArray(Charsets.UTF_8).take(63).toByteArray()
            out.write(bytes.size)
            out.write(bytes)
        }
        out.write(0x00)
        out.write(0x00); out.write(0x01) // QTYPE = A
        out.write(0x00); out.write(0x01) // QCLASS = IN
        return out.toByteArray()
    }

    private fun skipName(pkt: ByteArray, start: Int): Int {
        var pos = start
        var jumps = 0
        while (pos < pkt.size && jumps < 32) {
            val len = pkt[pos].toInt() and 0xFF
            if (len == 0) return pos + 1
            if ((len and 0xC0) == 0xC0) return if (pos + 2 <= pkt.size) pos + 2 else -1
            pos += 1 + len
            jumps++
        }
        return -1
    }

    fun parseARecords(pkt: ByteArray): List<String> {
        if (pkt.size < 12) return emptyList()
        val qdCount = ((pkt[4].toInt() and 0xFF) shl 8) or (pkt[5].toInt() and 0xFF)
        val anCount = ((pkt[6].toInt() and 0xFF) shl 8) or (pkt[7].toInt() and 0xFF)
        var pos = 12
        repeat(qdCount) {
            pos = skipName(pkt, pos)
            if (pos < 0 || pos + 4 > pkt.size) return emptyList()
            pos += 4
        }
        val ips = mutableListOf<String>()
        repeat(anCount) {
            pos = skipName(pkt, pos)
            if (pos < 0 || pos + 10 > pkt.size) return ips
            val rrType = ((pkt[pos].toInt() and 0xFF) shl 8) or (pkt[pos + 1].toInt() and 0xFF)
            val rdLen = ((pkt[pos + 8].toInt() and 0xFF) shl 8) or (pkt[pos + 9].toInt() and 0xFF)
            pos += 10
            if (pos + rdLen > pkt.size) return ips
            if (rrType == 1 && rdLen == 4) {
                val ip = "${pkt[pos].toInt() and 0xFF}.${pkt[pos + 1].toInt() and 0xFF}.${pkt[pos + 2].toInt() and 0xFF}.${pkt[pos + 3].toInt() and 0xFF}"
                if (ip !in ips) ips.add(ip)
            }
            pos += rdLen
        }
        return ips
    }

    fun extractClampedTtlSeconds(pkt: ByteArray): Long {
        if (pkt.size < 12) return 90L
        val qdCount = ((pkt[4].toInt() and 0xFF) shl 8) or (pkt[5].toInt() and 0xFF)
        val anCount = ((pkt[6].toInt() and 0xFF) shl 8) or (pkt[7].toInt() and 0xFF)
        if (anCount == 0) return 30L
        var pos = 12
        repeat(qdCount) {
            pos = skipName(pkt, pos)
            if (pos < 0 || pos + 4 > pkt.size) return 90L
            pos += 4
        }
        var minTtl = 300L
        var found = false
        repeat(anCount) {
            pos = skipName(pkt, pos)
            if (pos < 0 || pos + 10 > pkt.size) return@repeat
            val ttl = ((pkt[pos + 4].toLong() and 0xFF) shl 24) or
                ((pkt[pos + 5].toLong() and 0xFF) shl 16) or
                ((pkt[pos + 6].toLong() and 0xFF) shl 8) or
                (pkt[pos + 7].toLong() and 0xFF)
            val rdLen = ((pkt[pos + 8].toInt() and 0xFF) shl 8) or (pkt[pos + 9].toInt() and 0xFF)
            pos += 10 + rdLen
            if (pos > pkt.size) return@repeat
            if (!found || ttl < minTtl) {
                minTtl = ttl
                found = true
            }
        }
        return if (!found) 90L else minTtl.coerceIn(30L, 300L)
    }

    fun parseIpv4UdpDns(packet: ByteArray, length: Int): UdpDnsPacket? {
        if (length < 28) return null
        val version = (packet[0].toInt() ushr 4) and 0x0F
        if (version != 4) return null
        val ihl = (packet[0].toInt() and 0x0F) * 4
        if (ihl < 20 || length < ihl + 8) return null
        val proto = packet[9].toInt() and 0xFF
        if (proto != 17) return null // UDP only

        val srcIp = packet.copyOfRange(12, 16)
        val dstIp = packet.copyOfRange(16, 20)
        val srcPort = ((packet[ihl].toInt() and 0xFF) shl 8) or (packet[ihl + 1].toInt() and 0xFF)
        val dstPort = ((packet[ihl + 2].toInt() and 0xFF) shl 8) or (packet[ihl + 3].toInt() and 0xFF)
        if (dstPort != 53) return null

        val udpLen = ((packet[ihl + 4].toInt() and 0xFF) shl 8) or (packet[ihl + 5].toInt() and 0xFF)
        val payloadLen = (udpLen - 8).coerceAtMost(length - ihl - 8)
        if (payloadLen < 12) return null

        val dnsPayload = packet.copyOfRange(ihl + 8, ihl + 8 + payloadLen)
        return UdpDnsPacket(srcIp, dstIp, srcPort, dstPort, dnsPayload)
    }

    fun buildIpv4UdpReply(req: UdpDnsPacket, dnsResponse: ByteArray): ByteArray {
        val ipHeaderLen = 20
        val udpLen = 8 + dnsResponse.size
        val totalLen = ipHeaderLen + udpLen
        val pkt = ByteArray(totalLen)

        // IPv4 Header (swap src & dst)
        pkt[0] = 0x45.toByte()
        pkt[1] = 0x00
        pkt[2] = ((totalLen ushr 8) and 0xFF).toByte()
        pkt[3] = (totalLen and 0xFF).toByte()
        val id = Random.nextInt(1, 65535)
        pkt[4] = ((id ushr 8) and 0xFF).toByte()
        pkt[5] = (id and 0xFF).toByte()
        pkt[6] = 0x40.toByte() // DF
        pkt[7] = 0x00
        pkt[8] = 64.toByte()   // TTL
        pkt[9] = 17.toByte()   // UDP
        System.arraycopy(req.dstIp, 0, pkt, 12, 4)
        System.arraycopy(req.srcIp, 0, pkt, 16, 4)

        // IPv4 Header Checksum
        val ipSum = ipChecksum(pkt, 0, ipHeaderLen)
        pkt[10] = ((ipSum ushr 8) and 0xFF).toByte()
        pkt[11] = (ipSum and 0xFF).toByte()

        // UDP Header (swap srcPort & dstPort)
        pkt[20] = ((req.dstPort ushr 8) and 0xFF).toByte()
        pkt[21] = (req.dstPort and 0xFF).toByte()
        pkt[22] = ((req.srcPort ushr 8) and 0xFF).toByte()
        pkt[23] = (req.srcPort and 0xFF).toByte()
        pkt[24] = ((udpLen ushr 8) and 0xFF).toByte()
        pkt[25] = (udpLen and 0xFF).toByte()
        System.arraycopy(dnsResponse, 0, pkt, 28, dnsResponse.size)

        // UDP Checksum (RFC 768 pseudo-header)
        val udpSum = udpChecksum(pkt, ipHeaderLen, udpLen)
        pkt[26] = ((udpSum ushr 8) and 0xFF).toByte()
        pkt[27] = (udpSum and 0xFF).toByte()
        return pkt
    }

    private fun ipChecksum(buf: ByteArray, offset: Int, len: Int): Int {
        var sum = 0L
        var i = offset
        while (i < offset + len) {
            val word = ((buf[i].toInt() and 0xFF) shl 8) or (buf[i + 1].toInt() and 0xFF)
            sum += word
            i += 2
        }
        while ((sum ushr 16) != 0L) {
            sum = (sum and 0xFFFF) + (sum ushr 16)
        }
        return (sum.inv() and 0xFFFF).toInt()
    }

    private fun udpChecksum(pkt: ByteArray, udpOffset: Int, udpLen: Int): Int {
        var sum = 0L
        // Pseudo-header: srcIp + dstIp + protocol(17) + udpLen
        for (i in 12 until 20 step 2) {
            sum += ((pkt[i].toInt() and 0xFF) shl 8) or (pkt[i + 1].toInt() and 0xFF)
        }
        sum += 17L
        sum += udpLen.toLong()

        var i = udpOffset
        val end = udpOffset + udpLen
        while (i + 1 < end) {
            sum += ((pkt[i].toInt() and 0xFF) shl 8) or (pkt[i + 1].toInt() and 0xFF)
            i += 2
        }
        if (i < end) {
            sum += (pkt[i].toInt() and 0xFF) shl 8
        }
        while ((sum ushr 16) != 0L) {
            sum = (sum and 0xFFFF) + (sum ushr 16)
        }
        val res = (sum.inv() and 0xFFFF).toInt()
        return if (res == 0) 0xFFFF else res
    }
}
