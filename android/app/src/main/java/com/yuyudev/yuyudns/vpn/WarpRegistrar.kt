package com.yuyudev.yuyudns.vpn

import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.File
import java.math.BigInteger
import java.security.KeyPairGenerator
import java.security.SecureRandom
import java.security.interfaces.ECPrivateKey
import java.security.interfaces.ECPublicKey
import java.security.spec.ECGenParameterSpec
import java.text.SimpleDateFormat
import java.util.Base64
import java.util.Date
import java.util.Locale
import java.util.TimeZone
import java.util.concurrent.TimeUnit

/**
 * Pure Kotlin/Android Cloudflare WARP MASQUE device registration.
 * Uses OkHttp (Android native Bionic DNS) instead of pure-Go /etc/resolv.conf,
 * then writes config.json in usque's exact schema.
 */
object WarpRegistrar {

    private const val API_BASE = "https://api.cloudflareclient.com/v0a4471"
    private val JSON_MEDIA = "application/json; charset=utf-8".toMediaType()

    private val client = OkHttpClient.Builder()
        .connectTimeout(12, TimeUnit.SECONDS)
        .readTimeout(15, TimeUnit.SECONDS)
        .writeTimeout(12, TimeUnit.SECONDS)
        .build()

    fun registerAndWriteConfig(cfgFile: File): Boolean {
        val kpg = KeyPairGenerator.getInstance("EC")
        kpg.initialize(ECGenParameterSpec("secp256r1"))
        val kp = kpg.generateKeyPair()

        val privKey = kp.private as ECPrivateKey
        val pubKey = kp.public as ECPublicKey

        val spkiB64 = Base64.getEncoder().encodeToString(pubKey.encoded)
        val sec1PrivB64 = Base64.getEncoder().encodeToString(encodeSec1P256PrivateKey(privKey, pubKey))
        val wgKeyBytes = ByteArray(32).also { SecureRandom().nextBytes(it) }
        val wgKeyB64 = Base64.getEncoder().encodeToString(wgKeyBytes)

        val df = SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss.SSS'Z'", Locale.US).apply {
            timeZone = TimeZone.getTimeZone("UTC")
        }
        val tos = df.format(Date())

        val regPayload = JSONObject().apply {
            put("key", wgKeyB64)
            put("install_id", "")
            put("fcm_token", "")
            put("tos", tos)
            put("model", "Android")
            put("type", "Android")
            put("locale", "en_US")
        }

        val regReq = Request.Builder()
            .url("$API_BASE/reg")
            .header("User-Agent", "okhttp/4.12.0")
            .header("CF-Client-Version", "a-7.21-0721")
            .post(regPayload.toString().toRequestBody(JSON_MEDIA))
            .build()

        val regJson = client.newCall(regReq).execute().use { resp ->
            if (!resp.isSuccessful) return false
            JSONObject(resp.body?.string() ?: return false)
        }

        val id = regJson.optString("id")
        val token = regJson.optString("token")
        if (id.isEmpty() || token.isEmpty()) return false

        // Enable MASQUE protocol & enroll ECDSA P-256 public key on Cloudflare
        val enrollPayload = JSONObject().apply {
            put("key", spkiB64)
            put("key_type", "secp256r1")
            put("tunnel_protocol", "masque")
        }

        val enrollReq = Request.Builder()
            .url("$API_BASE/reg/$id")
            .header("User-Agent", "okhttp/4.12.0")
            .header("CF-Client-Version", "a-7.21-0721")
            .header("Authorization", "Bearer $token")
            .patch(enrollPayload.toString().toRequestBody(JSON_MEDIA))
            .build()

        val finalJson = client.newCall(enrollReq).execute().use { resp ->
            if (!resp.isSuccessful) return false
            JSONObject(resp.body?.string() ?: regJson.toString())
        }

        val configObj = finalJson.optJSONObject("config") ?: regJson.optJSONObject("config") ?: return false
        val iface = configObj.optJSONObject("interface")
        val addrs = iface?.optJSONObject("addresses")
        val ipv4 = addrs?.optString("v4")?.ifBlank { "172.16.0.2" } ?: "172.16.0.2"
        val ipv6 = addrs?.optString("v6") ?: ""

        // Cloudflare's global MASQUE endpoint & ECDSA P-256 public key (identical to usque register)
        val masqueEndpointV4 = "162.159.198.2"
        val masqueEndpointV6 = "2606:4700:103::2"
        val masqueEndpointPubKey = "-----BEGIN PUBLIC KEY-----\n" +
            "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEIaU7MToJm9NKp8YfGxR6r+/h4mcG\n" +
            "7SxI8tsW8OR1A5tv/zCzVbCRRh2t87/kxnP6lAy0lkr7qYwu+ox+k3dr6w==\n" +
            "-----END PUBLIC KEY-----\n"

        val out = JSONObject().apply {
            put("private_key", sec1PrivB64)
            put("endpoint_v4", masqueEndpointV4)
            put("endpoint_v6", masqueEndpointV6)
            put("endpoint_h2_v4", masqueEndpointV4)
            put("endpoint_h2_v6", "")
            put("endpoint_pub_key", masqueEndpointPubKey)
            put("id", id)
            put("access_token", token)
            put("ipv4", ipv4)
            put("ipv6", ipv6)
        }

        cfgFile.parentFile?.mkdirs()
        cfgFile.writeText(out.toString(2))
        return true
    }

    // Standard RFC 5915 SEC1 ECPrivateKey DER for P-256 (matching Go's x509.MarshalECPrivateKey)
    private fun encodeSec1P256PrivateKey(priv: ECPrivateKey, pub: ECPublicKey): ByteArray {
        val d = toFixed32(priv.s)
        val x = toFixed32(pub.w.affineX)
        val y = toFixed32(pub.w.affineY)
        val pubPoint = ByteArray(65).apply {
            this[0] = 0x04
            System.arraycopy(x, 0, this, 1, 32)
            System.arraycopy(y, 0, this, 33, 32)
        }

        val body = ByteArrayOutputStream().apply {
            // version = 1
            write(byteArrayOf(0x02, 0x01, 0x01))
            // privateKey OCTET STRING (32 bytes)
            write(byteArrayOf(0x04, 0x20))
            write(d)
            // [0] parameters: OID 1.2.840.10045.3.1.7 (prime256v1)
            write(byteArrayOf(0xA0.toByte(), 0x0A, 0x06, 0x08, 0x2A, 0x86.toByte(), 0x48, 0xCE.toByte(), 0x3D, 0x03, 0x01, 0x07))
            // [1] publicKey BIT STRING (0 unused bits + 65 bytes = 66 = 0x42)
            write(byteArrayOf(0xA1.toByte(), 0x44, 0x03, 0x42, 0x00))
            write(pubPoint)
        }.toByteArray()

        val seq = ByteArrayOutputStream().apply {
            write(0x30)
            write(body.size) // 119 bytes (< 128, single-byte DER length)
            write(body)
        }
        return seq.toByteArray()
    }

    private fun toFixed32(v: BigInteger): ByteArray {
        val raw = v.toByteArray()
        val out = ByteArray(32)
        if (raw.size >= 32) {
            System.arraycopy(raw, raw.size - 32, out, 0, 32)
        } else {
            System.arraycopy(raw, 0, out, 32 - raw.size, raw.size)
        }
        return out
    }
}
