package com.yuyudev.yuyudns.vpn

import android.os.ParcelFileDescriptor
import android.system.ErrnoException
import android.system.Os
import android.system.OsConstants
import android.system.StructPollfd
import com.yuyudev.yuyudns.dns.DnsWire
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.launch
import java.io.FileDescriptor
import kotlin.concurrent.thread

/**
 * Sits between the TUN interface and the SOCKS bridge: DNS queries are answered by [resolve] (DoH), every other
 * packet is passed on unchanged. ciadpi would send DNS out as plain UDP, which networks such as Eduroam block.
 */
class TunDnsFilter(
    private val tun: ParcelFileDescriptor,
    private val scope: CoroutineScope,
    private val resolve: (ByteArray) -> ByteArray?
) {
    private val link = FileDescriptor()

    /** The bridge uses this in place of the TUN descriptor. */
    val bridgeEnd: ParcelFileDescriptor

    private val writeLock = Any()
    private var tunOpen = true
    private val worker: Thread

    val isRunning: Boolean get() = worker.isAlive

    init {
        val other = FileDescriptor()
        // SOCK_SEQPACKET keeps packet boundaries, as a TUN descriptor does
        Os.socketpair(OsConstants.AF_UNIX, OsConstants.SOCK_SEQPACKET or OsConstants.O_NONBLOCK, 0, link, other)
        for (end in listOf(link, other)) {
            Os.setsockoptInt(end, OsConstants.SOL_SOCKET, OsConstants.SO_SNDBUF, 1 shl 20)
        }
        bridgeEnd = ParcelFileDescriptor.dup(other)
        Os.close(other)
        worker = thread(name = "tun-dns-filter") {
            try {
                run()
            } catch (_: ErrnoException) {
                // The TUN interface was revoked
            } finally {
                synchronized(writeLock) {
                    tunOpen = false
                    runCatching { tun.close() }
                }
                runCatching { Os.close(link) }
            }
        }
    }

    /** Call after the bridge has stopped. The worker sees the hang-up and closes the TUN interface. */
    fun close() {
        runCatching { bridgeEnd.close() }
    }

    private fun run() {
        val tunPoll = pollFor(tun.fileDescriptor)
        val linkPoll = pollFor(link)
        val polls = arrayOf(tunPoll, linkPoll)
        val buf = ByteArray(32767)
        val closed = OsConstants.POLLHUP or OsConstants.POLLERR or OsConstants.POLLNVAL
        while (true) {
            try {
                Os.poll(polls, -1)
            } catch (e: ErrnoException) {
                if (e.errno == OsConstants.EINTR) continue
                throw e
            }
            if ((tunPoll.revents.toInt() or linkPoll.revents.toInt()) and closed != 0) return
            if (tunPoll.revents.toInt() != 0) {
                forward(tun.fileDescriptor, buf) { len ->
                    val query = DnsWire.parseIpv4UdpDns(buf, len)
                    if (query != null) answer(query) else send(link, buf, len)
                }
            }
            if (linkPoll.revents.toInt() != 0) {
                forward(link, buf) { len -> send(tun.fileDescriptor, buf, len) }
            }
        }
    }

    private fun pollFor(target: FileDescriptor) = StructPollfd().apply {
        fd = target
        events = OsConstants.POLLIN.toShort()
    }

    /** Handles the packets that are waiting, but not so many that the other direction has to wait long. */
    private inline fun forward(from: FileDescriptor, buf: ByteArray, handle: (Int) -> Unit) {
        repeat(64) {
            val len = try {
                Os.read(from, buf, 0, buf.size)
            } catch (e: ErrnoException) {
                if (e.errno == OsConstants.EAGAIN) return
                throw e
            }
            if (len <= 0) return
            handle(len)
        }
    }

    /** A full queue drops the packet, as a network interface would; TCP then slows down. */
    private fun send(to: FileDescriptor, buf: ByteArray, len: Int) {
        try {
            Os.write(to, buf, 0, len)
        } catch (e: ErrnoException) {
            if (e.errno != OsConstants.EAGAIN && e.errno != OsConstants.ENOBUFS && e.errno != OsConstants.EINVAL) throw e
        }
    }

    private fun answer(query: DnsWire.UdpDnsPacket) {
        scope.launch {
            val reply = resolve(query.dnsPayload) ?: return@launch
            val packet = DnsWire.buildIpv4UdpReply(query, reply)
            synchronized(writeLock) {
                if (tunOpen) runCatching { Os.write(tun.fileDescriptor, packet, 0, packet.size) }
            }
        }
    }
}
