package com.vshvpn.app

import android.net.Uri

object UriParser {
    fun name(link: String): String {
        return try {
            val uri = Uri.parse(link)
            val frag = uri.fragment?.trim().orEmpty()
            if (frag.isNotEmpty()) frag else server(link)
        } catch (_: Throwable) {
            "Импортированный ключ"
        }
    }

    fun server(link: String): String {
        return try {
            val uri = Uri.parse(link)
            val host = uri.host ?: return "VLESS"
            val port = if (uri.port > 0) uri.port else 443
            val security = uri.getQueryParameter("security") ?: "none"
            "$host:$port · VLESS · ${security.uppercase()}"
        } catch (_: Throwable) {
            "VLESS"
        }
    }
}
