package com.vshvpn.app

import android.Manifest
import android.content.BroadcastReceiver
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.net.VpnService
import android.os.Build
import android.os.Bundle
import android.widget.ImageView
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat

class MainActivity : AppCompatActivity() {
    private lateinit var statusText: TextView
    private lateinit var statusHint: TextView
    private lateinit var statusDot: android.view.View
    private lateinit var serverFlag: TextView
    private lateinit var serverName: TextView
    private lateinit var serverMeta: TextView
    private lateinit var serverStatus: TextView
    private lateinit var downloadValue: TextView
    private lateinit var uploadValue: TextView
    private lateinit var connectButton: ImageView
    private lateinit var importButton: TextView

    private var config: String = Config.DEFAULT_CONFIG
    private var configName: String = Config.DEFAULT_NAME
    private var configDetail: String = Config.DEFAULT_SERVER
    private var runningState: Boolean = false

    private val vpnPrepare = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
        if (result.resultCode == RESULT_OK) {
            startVpn()
        } else {
            Toast.makeText(this, "Разрешение VPN не выдано", Toast.LENGTH_SHORT).show()
        }
    }

    private val notifPermission = registerForActivityResult(ActivityResultContracts.RequestPermission()) { }

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context?, intent: Intent?) {
            if (intent?.action != VshVpnService.ACTION_STATUS) return
            val status = intent.getStringExtra(VshVpnService.EXTRA_STATUS) ?: return
            val detail = intent.getStringExtra(VshVpnService.EXTRA_DETAIL) ?: ""
            val running = intent.getBooleanExtra(VshVpnService.EXTRA_RUNNING, false)
            val up = intent.getLongExtra("up", -1L)
            val down = intent.getLongExtra("down", -1L)
            render(status, detail, running)
            if (up >= 0) uploadValue.text = formatBytes(up)
            if (down >= 0) downloadValue.text = formatBytes(down)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        statusText = findViewById(R.id.statusText)
        statusHint = findViewById(R.id.statusHint)
        statusDot = findViewById(R.id.statusDot)
        serverFlag = findViewById(R.id.serverFlag)
        serverName = findViewById(R.id.serverName)
        serverMeta = findViewById(R.id.serverMeta)
        serverStatus = findViewById(R.id.serverStatus)
        downloadValue = findViewById(R.id.downloadValue)
        uploadValue = findViewById(R.id.uploadValue)
        connectButton = findViewById(R.id.connectButton)
        importButton = findViewById(R.id.importButton)

        loadSavedConfig()
        render(if (VshVpnService.running) "Подключено" else "Не подключено", "", VshVpnService.running)

        connectButton.setOnClickListener {
            if (VshVpnService.running) stopVpn() else prepareAndStart()
        }
        importButton.setOnClickListener { importFromClipboard() }
        findViewById<TextView>(R.id.menuButton).setOnClickListener { showMenu() }
    }

    override fun onStart() {
        super.onStart()
        val filter = IntentFilter(VshVpnService.ACTION_STATUS)
        ContextCompat.registerReceiver(this, receiver, filter, ContextCompat.RECEIVER_NOT_EXPORTED)
    }

    override fun onStop() {
        super.onStop()
        try { unregisterReceiver(receiver) } catch (_: Throwable) {}
    }

    private fun prepareAndStart() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                notifPermission.launch(Manifest.permission.POST_NOTIFICATIONS)
            }
        }
        val prepare = VpnService.prepare(this)
        if (prepare != null) vpnPrepare.launch(prepare) else startVpn()
    }

    private fun startVpn() {
        val intent = Intent(this, VshVpnService::class.java).setAction(VshVpnService.ACTION_START)
        intent.putExtra("config", config)
        ContextCompat.startForegroundService(this, intent)
        render("Подключение...", "Запуск туннеля…", false)
    }

    private fun stopVpn() {
        val intent = Intent(this, VshVpnService::class.java).setAction(VshVpnService.ACTION_STOP)
        startService(intent)
        render("Отключение...", "", false)
    }

    private fun render(status: String, detail: String, running: Boolean) {
        runningState = running
        statusText.text = status
        statusHint.text = when {
            detail.isNotBlank() -> detail
            running -> "Трафик идёт через защищённый туннель"
            status == "Подключение..." -> "Запуск туннеля…"
            else -> "Нажмите кнопку для подключения"
        }
        connectButton.setImageResource(if (running) R.drawable.connect_on else R.drawable.connect_off)
        statusDot.setBackgroundResource(
            when {
                running -> R.drawable.dot_green
                status.contains("Подключение") || status.contains("Отключение") -> R.drawable.dot_orange
                else -> R.drawable.dot_gray
            }
        )
        serverStatus.text = if (running) "ПОДКЛЮЧЕНО" else "ГОТОВ"
        serverStatus.setTextColor(ContextCompat.getColor(this, if (running) R.color.green else R.color.muted))

        val flag = extractFlag(configName)
        serverFlag.text = flag
        serverName.text = displayName(configName)
        serverMeta.text = configDetail
        if (!running && status == "Не подключено") {
            downloadValue.text = "0 B"
            uploadValue.text = "0 B"
        }
    }

    private fun importFromClipboard() {
        val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        val clip = cm.primaryClip ?: return
        val text = (0 until clip.itemCount)
            .mapNotNull { clip.getItemAt(it).coerceToText(this)?.toString() }
            .joinToString("\n")
        val link = Regex("vless://[^\\s]+", RegexOption.IGNORE_CASE).find(text)?.value
        if (link == null) {
            Toast.makeText(this, "В буфере нет vless:// ссылки", Toast.LENGTH_SHORT).show()
            return
        }
        config = link.trim()
        configName = UriParser.name(link)
        configDetail = UriParser.server(link)
        saveConfig()
        render(if (VshVpnService.running) "Подключено" else "Не подключено", "Импортировано", VshVpnService.running)
        Toast.makeText(this, "Ключ импортирован", Toast.LENGTH_SHORT).show()
    }

    private fun saveConfig() {
        getSharedPreferences("vshvpn", MODE_PRIVATE).edit()
            .putString("config", config)
            .putString("name", configName)
            .putString("detail", configDetail)
            .apply()
    }

    private fun loadSavedConfig() {
        val prefs = getSharedPreferences("vshvpn", MODE_PRIVATE)
        config = prefs.getString("config", Config.DEFAULT_CONFIG) ?: Config.DEFAULT_CONFIG
        configName = prefs.getString("name", Config.DEFAULT_NAME) ?: Config.DEFAULT_NAME
        configDetail = prefs.getString("detail", Config.DEFAULT_SERVER) ?: Config.DEFAULT_SERVER
    }

    private fun extractFlag(name: String): String {
        val first = name.takeWhile { !it.isWhitespace() }
        return if (first.isNotEmpty() && first.any { it.code > 127 }) first else "🌐"
    }

    private fun displayName(name: String): String {
        val noFlag = name.replace(Regex("^[^A-Za-zА-Яа-я0-9]+"), "").trim()
        return when {
            noFlag.contains("Финлянд", ignoreCase = true) -> "Finland"
            noFlag.contains("Germany", ignoreCase = true) || noFlag.contains("Герман", ignoreCase = true) -> "Germany"
            noFlag.isNotEmpty() -> noFlag.substringBefore("|").trim()
            else -> "Server"
        }
    }

    private fun formatBytes(bytes: Long): String {
        if (bytes < 1024) return "$bytes B"
        val units = arrayOf("KB", "MB", "GB", "TB")
        var value = bytes.toDouble()
        var i = -1
        while (value >= 1024 && i < units.lastIndex) {
            value /= 1024
            i++
        }
        return String.format("%.1f %s", value, units[i])
    }

    private fun showMenu() {
        val items = arrayOf("Импорт vless:// из буфера", "Сайты без VPN", "Сбросить на Финляндию", "О приложении")
        androidx.appcompat.app.AlertDialog.Builder(this)
            .setTitle("VSH VPN")
            .setItems(items) { _, which ->
                when (which) {
                    0 -> importFromClipboard()
                    1 -> showBypassEditor()
                    2 -> {
                        config = Config.DEFAULT_CONFIG
                        configName = Config.DEFAULT_NAME
                        configDetail = Config.DEFAULT_SERVER
                        saveConfig()
                        render(if (VshVpnService.running) "Подключено" else "Не подключено", "Сброшено на Финляндию", VshVpnService.running)
                    }
                    3 -> {
                        androidx.appcompat.app.AlertDialog.Builder(this)
                            .setTitle("О приложении")
                            .setMessage("VSH VPN\nAndroid порт (VpnService + Xray core)\nСервер по умолчанию: Finland\nИмпорт: vless:// из буфера")
                            .setPositiveButton("OK", null)
                            .show()
                    }
                }
            }
            .show()
    }

    private fun showBypassEditor() {
        val prefs = getSharedPreferences("vshvpn", MODE_PRIVATE)
        val current = prefs.getString("bypass", "") ?: ""
        val input = android.widget.EditText(this)
        input.setText(current)
        input.hint = "youtube.com\nexample.ru\n1.2.3.4"
        input.minLines = 6
        input.gravity = android.view.Gravity.TOP or android.view.Gravity.START
        input.setTextColor(ContextCompat.getColor(this, R.color.text))
        input.setHintTextColor(ContextCompat.getColor(this, R.color.muted))
        input.setBackgroundColor(ContextCompat.getColor(this, R.color.card))
        val pad = (16 * resources.displayMetrics.density).toInt()
        input.setPadding(pad, pad, pad, pad)
        androidx.appcompat.app.AlertDialog.Builder(this)
            .setTitle("Сайты без VPN")
            .setMessage("Домены или IP, которые должны открываться напрямую. По одному на строку.")
            .setView(input)
            .setPositiveButton("Сохранить") { _, _ ->
                val value = input.text.toString()
                    .split("\n")
                    .map { it.trim() }
                    .filter { it.isNotEmpty() }
                    .distinct()
                    .joinToString("\n")
                prefs.edit().putString("bypass", value).apply()
                Toast.makeText(this, "Список сохранён. Переподключите VPN для применения.", Toast.LENGTH_LONG).show()
            }
            .setNegativeButton("Отмена", null)
            .show()
    }
}
