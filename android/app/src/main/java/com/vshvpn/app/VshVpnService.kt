package com.vshvpn.app

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Intent
import android.net.LocalSocket
import android.net.LocalSocketAddress
import android.net.VpnService
import android.os.Build
import android.os.ParcelFileDescriptor
import androidx.core.app.NotificationCompat
import java.io.File
import java.util.concurrent.Executors

class VshVpnService : VpnService() {
    companion object {
        const val ACTION_START = "com.vshvpn.app.START"
        const val ACTION_STOP = "com.vshvpn.app.STOP"
        const val ACTION_STATUS = "com.vshvpn.app.STATUS"
        const val EXTRA_STATUS = "status"
        const val EXTRA_DETAIL = "detail"
        const val EXTRA_RUNNING = "running"
        private const val CHANNEL_ID = "vshvpn"
        private const val NOTIF_ID = 1

        @Volatile
        var running: Boolean = false
    }

    private val executor = Executors.newSingleThreadExecutor()
    private var pfd: ParcelFileDescriptor? = null
    private var core: CoreBridge? = null
    private var trafficThread: Thread? = null
    @Volatile private var trafficStop = false

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP -> {
                executor.execute { stopVpn("Отключено") }
                return START_NOT_STICKY
            }
            ACTION_START -> {
                startForeground(NOTIF_ID, notification("Подключение..."))
                executor.execute {
                    val cfg = intent.getStringExtra("config") ?: Config.DEFAULT_CONFIG
                    val t = Thread { startVpn(cfg) }
                    t.start()
                    try { t.join(75000) } catch (_: Throwable) {}
                    if (t.isAlive) {
                        try { core?.stop() } catch (_: Throwable) {}
                        stopVpn("Таймаут подключения (75с)")
                    }
                }
                return START_STICKY
            }
        }
        return START_NOT_STICKY
    }

    override fun onDestroy() {
        executor.execute { stopVpn(null) }
        super.onDestroy()
    }

    override fun onRevoke() {
        executor.execute { stopVpn("VPN отключён системой") }
        super.onRevoke()
    }

    private fun startVpn(config: String) {
        stopVpnInternal(null)
        try {
            broadcast("Подключение...", "Создание VPN-интерфейса", false)
            updateNotification("Подключение...")

            val builder = Builder()
                .setSession("VSH VPN")
                .setMtu(1500)
                .addAddress("10.0.0.2", 32)
                .addRoute("0.0.0.0", 0)
                .addDnsServer("1.1.1.1")
                .addDnsServer("8.8.8.8")
                .setBlocking(true)
            try {
                builder.addDisallowedApplication(packageName)
            } catch (_: Throwable) {
            }

            val tun = builder.establish() ?: throw RuntimeException("Не удалось создать VPN-интерфейс")
            pfd = tun

            broadcast("Подключение...", "Запуск ядра", false)
            val bridge = CoreBridge(this)
            if (!bridge.start()) throw RuntimeException("Не найден vshvpn-core")
            core = bridge

            val sockPath = File(filesDir, "tun.sock").absolutePath
            try { File(sockPath).delete() } catch (_: Throwable) {}
            startFdSender(sockPath, tun)
            val bypass = getSharedPreferences("vshvpn", MODE_PRIVATE)
                .getString("bypass", "") ?: ""
            val bypassList = bypass.split("\n").map { it.trim() }.filter { it.isNotEmpty() }
            val result = bridge.connect(config, sockPath, bypassList)
            val server = result.optString("server", "")
            val exitIp = result.optString("exit_ip", "")
            val detail = buildString {
                if (server.isNotEmpty()) append(server)
                if (exitIp.isNotEmpty()) {
                    if (isNotEmpty()) append(" · ")
                    append("IP ").append(exitIp)
                }
            }.ifEmpty { "Туннель активен" }

            running = true
            lastDetail = detail
            updateNotification("Подключено")
            broadcast("Подключено", detail, true)
            startTrafficLoop(bridge)
        } catch (t: Throwable) {
            val msg = t.message ?: "Ошибка подключения"
            stopVpnInternal(msg)
        }
    }

    private fun stopVpn(message: String?) {
        stopVpnInternal(message)
        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf()
    }

    private fun stopVpnInternal(message: String?) {
        running = false
        trafficStop = true
        try { trafficThread?.interrupt() } catch (_: Throwable) {}
        trafficThread = null
        try {
            core?.stop()
        } catch (_: Throwable) {
        }
        core = null
        try {
            pfd?.close()
        } catch (_: Throwable) {
        }
        pfd = null
        if (message != null) {
            broadcast(message, "", false)
        }
    }

    private fun updateNotification(status: String) {
        val nm = getSystemService(NotificationManager::class.java)
        nm.notify(NOTIF_ID, notification(status))
    }

    private fun notification(status: String): Notification {
        val nm = getSystemService(NotificationManager::class.java)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val ch = NotificationChannel(CHANNEL_ID, "VSH VPN", NotificationManager.IMPORTANCE_LOW)
            ch.description = "Состояние VPN"
            nm.createNotificationChannel(ch)
        }
        val openIntent = PendingIntent.getActivity(
            this, 0, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        val stopIntent = PendingIntent.getService(
            this, 1, Intent(this, VshVpnService::class.java).setAction(ACTION_STOP),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setContentTitle("VSH VPN")
            .setContentText(status)
            .setSmallIcon(android.R.drawable.ic_lock_lock)
            .setContentIntent(openIntent)
            .addAction(android.R.drawable.ic_menu_close_clear_cancel, "Отключить", stopIntent)
            .setOngoing(true)
            .build()
    }

    private fun broadcast(status: String, detail: String, running: Boolean) {
        val intent = Intent(ACTION_STATUS)
        intent.setPackage(packageName)
        intent.putExtra(EXTRA_STATUS, status)
        intent.putExtra(EXTRA_DETAIL, detail)
        intent.putExtra(EXTRA_RUNNING, running)
        sendBroadcast(intent)
    }

    private fun startTrafficLoop(bridge: CoreBridge) {
        trafficStop = false
        val t = Thread {
            while (!trafficStop && running) {
                try {
                    val tr = bridge.traffic()
                    val up = tr.optLong("uplink", 0L)
                    val down = tr.optLong("downlink", 0L)
                    val intent = Intent(ACTION_STATUS)
                    intent.setPackage(packageName)
                    intent.putExtra(EXTRA_STATUS, "Подключено")
                    intent.putExtra(EXTRA_DETAIL, lastDetail)
                    intent.putExtra(EXTRA_RUNNING, true)
                    intent.putExtra("up", up)
                    intent.putExtra("down", down)
                    sendBroadcast(intent)
                } catch (_: Throwable) {
                }
                try { Thread.sleep(1000) } catch (_: Throwable) { break }
            }
        }
        t.isDaemon = true
        trafficThread = t
        t.start()
    }

    @Volatile private var lastDetail: String = ""

    private fun startFdSender(sockPath: String, pfd: ParcelFileDescriptor) {
        val t = Thread {
            val deadline = System.currentTimeMillis() + 8000
            while (System.currentTimeMillis() < deadline) {
                try {
                    val sock = LocalSocket()
                    sock.connect(LocalSocketAddress(sockPath, LocalSocketAddress.Namespace.FILESYSTEM))
                    sock.setFileDescriptorsForSend(arrayOf(pfd.fileDescriptor))
                    sock.outputStream.write(1)
                    sock.outputStream.flush()
                    Thread.sleep(200)
                    sock.close()
                    return@Thread
                } catch (_: Throwable) {
                    try { Thread.sleep(100) } catch (_: Throwable) { return@Thread }
                }
            }
        }
        t.isDaemon = true
        t.start()
    }
}
