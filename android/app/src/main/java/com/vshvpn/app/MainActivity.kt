package com.vshvpn.app

import android.Manifest
import android.content.BroadcastReceiver
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.net.VpnService
import android.os.Build
import android.os.Bundle
import android.widget.Button
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat

class MainActivity : AppCompatActivity() {
    private lateinit var statusText: TextView
    private lateinit var serverText: TextView
    private lateinit var detailText: TextView
    private lateinit var logText: TextView
    private lateinit var connectButton: Button
    private lateinit var importButton: Button

    private var config: String = Config.DEFAULT_CONFIG
    private var configName: String = Config.DEFAULT_NAME
    private var configDetail: String = Config.DEFAULT_SERVER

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
            render(status, detail, running)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        statusText = findViewById(R.id.statusText)
        serverText = findViewById(R.id.serverText)
        detailText = findViewById(R.id.detailText)
        logText = findViewById(R.id.logText)
        connectButton = findViewById(R.id.connectButton)
        importButton = findViewById(R.id.importButton)

        loadSavedConfig()
        render(if (VshVpnService.running) "Подключено" else "Не подключено", "", VshVpnService.running)

        connectButton.setOnClickListener {
            if (VshVpnService.running) {
                stopVpn()
            } else {
                prepareAndStart()
            }
        }
        importButton.setOnClickListener { importFromClipboard() }
    }

    override fun onStart() {
        super.onStart()
        val filter = IntentFilter(VshVpnService.ACTION_STATUS)
        ContextCompat.registerReceiver(this, receiver, filter, ContextCompat.RECEIVER_NOT_EXPORTED)
    }

    override fun onStop() {
        super.onStop()
        try {
            unregisterReceiver(receiver)
        } catch (_: Throwable) {
        }
    }

    private fun prepareAndStart() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                notifPermission.launch(Manifest.permission.POST_NOTIFICATIONS)
            }
        }
        val prepare = VpnService.prepare(this)
        if (prepare != null) {
            vpnPrepare.launch(prepare)
        } else {
            startVpn()
        }
    }

    private fun startVpn() {
        val intent = Intent(this, VshVpnService::class.java).setAction(VshVpnService.ACTION_START)
        intent.putExtra("config", config)
        ContextCompat.startForegroundService(this, intent)
        render("Подключение...", configDetail, false)
    }

    private fun stopVpn() {
        val intent = Intent(this, VshVpnService::class.java).setAction(VshVpnService.ACTION_STOP)
        startService(intent)
        render("Отключение...", "", false)
    }

    private fun render(status: String, detail: String, running: Boolean) {
        statusText.text = status
        serverText.text = configName
        detailText.text = if (detail.isNotBlank()) detail else configDetail
        connectButton.text = if (running) "Отключить" else "Подключить"
        if (detail.isNotBlank() || status.isNotBlank()) {
            logText.text = status + (if (detail.isNotBlank()) "\n" + detail else "")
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
}
