package com.yuyudev.yuyudns.dns

import okhttp3.HttpUrl.Companion.toHttpUrlOrNull

/** Checks what the user typed into the custom DNS form. */
object CustomDns {
    private val ipv4 = Regex("""((25[0-5]|2[0-4]\d|1?\d?\d)(\.(?!$)|$)){4}""")

    /** Returns a usable https:// address, or null when the text cannot be one. */
    fun normalizeUrl(raw: String): String? {
        val text = raw.trim()
        val withScheme = if ("://" in text) text else "https://$text"
        return withScheme.takeIf { it.toHttpUrlOrNull()?.isHttps == true }
    }

    fun isIpv4(value: String): Boolean = ipv4.matches(value)
}
