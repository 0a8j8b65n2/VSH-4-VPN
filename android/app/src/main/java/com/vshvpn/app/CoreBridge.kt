package com.vshvpn.app

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.io.BufferedReader
import java.io.BufferedWriter
import java.io.File
import java.io.InputStreamReader
import java.io.OutputStreamWriter
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger

class CoreBridge(private val context: Context) {
    private var process: Process? = null
    private var writer: BufferedWriter? = null
    private var reader: BufferedReader? = null
    private val nextId = AtomicInteger(1)

    @Synchronized
    fun start(): Boolean {
        if (process?.isAlive == true) return true
        stop()
        val bin = File(context.applicationInfo.nativeLibraryDir, "libvshvpn_core.so")
        if (!bin.exists()) throw IllegalStateException("Ядро не найдено: ${bin.absolutePath}")
        if (!bin.canExecute()) bin.setExecutable(true)
        val pb = ProcessBuilder(bin.absolutePath)
        pb.redirectErrorStream(false)
        val p = pb.start()
        process = p
        writer = BufferedWriter(OutputStreamWriter(p.outputStream))
        reader = BufferedReader(InputStreamReader(p.inputStream))
        drainErrors(p)
        Thread.sleep(200)
        if (!p.isAlive) {
            val code = try { p.exitValue() } catch (_: Throwable) { -1 }
            throw IllegalStateException("Ядро завершилось сразу (код $code)")
        }
        return true
    }

    @Synchronized
    fun stop() {
        try {
            request("disconnect", JSONObject(), 2000)
        } catch (_: Throwable) {
        }
        try {
            request("shutdown", JSONObject(), 1000)
        } catch (_: Throwable) {
        }
        try {
            writer?.close()
        } catch (_: Throwable) {
        }
        try {
            reader?.close()
        } catch (_: Throwable) {
        }
        try {
            process?.destroy()
        } catch (_: Throwable) {
        }
        process = null
        writer = null
        reader = null
    }

    @Synchronized
    fun connect(config: String, tunFdSocket: String, bypass: List<String>): JSONObject {
        val params = JSONObject()
        val trimmed = config.trim()
        if (trimmed.startsWith("{")) {
            params.put("config", JSONObject(trimmed))
        } else {
            params.put("config", trimmed)
        }
        params.put("tun_fd_socket", tunFdSocket)
        params.put("auto_bridge", false)
        params.put("system", false)
        if (bypass.isNotEmpty()) {
            val arr = JSONArray()
            for (d in bypass) {
                val v = d.trim()
                if (v.isNotEmpty()) arr.put(v)
            }
            if (arr.length() > 0) params.put("bypass_domains", arr)
        }
        return request("connect", params, 60000)
    }

    @Synchronized
    fun status(): JSONObject {
        return request("status", JSONObject(), 3000)
    }

    @Synchronized
    fun traffic(): JSONObject {
        return request("traffic", JSONObject(), 3000)
    }

    private fun request(method: String, params: JSONObject, timeoutMs: Long): JSONObject {
        val p = process ?: throw IllegalStateException("Ядро не запущено")
        if (!p.isAlive) throw IllegalStateException("Ядро не работает")
        val id = nextId.getAndIncrement()
        val req = JSONObject()
        req.put("id", id)
        req.put("method", method)
        req.put("params", params)
        val w = writer ?: throw IllegalStateException("Нет канала к ядру")
        val r = reader ?: throw IllegalStateException("Нет канала от ядра")
        w.write(req.toString())
        w.write("\n")
        w.flush()
        val deadline = System.currentTimeMillis() + timeoutMs
        while (System.currentTimeMillis() < deadline) {
            if (!p.isAlive) throw IllegalStateException("Ядро завершилось во время запроса")
            val remaining = deadline - System.currentTimeMillis()
            if (remaining <= 0) break
            val line = readLineWithTimeout(r, minOf(remaining, 2000)) ?: continue
            if (line.isBlank()) continue
            val resp = try { JSONObject(line) } catch (_: Throwable) { continue }
            if (resp.optInt("id") != id) continue
            if (resp.has("error") && !resp.isNull("error")) {
                val err = resp.optString("error")
                if (err.isNotEmpty()) throw RuntimeException(err)
            }
            return resp.optJSONObject("result") ?: JSONObject()
        }
        throw RuntimeException("Таймаут ожидания ответа ядра")
    }

    private fun readLineWithTimeout(reader: BufferedReader, timeoutMs: Long): String? {
        val queue = LinkedBlockingQueue<String>(1)
        val t = Thread {
            try {
                val line = reader.readLine()
                if (line != null) queue.offer(line)
            } catch (_: Throwable) {
            }
        }
        t.isDaemon = true
        t.start()
        return queue.poll(timeoutMs.coerceAtLeast(1), TimeUnit.MILLISECONDS)
    }

    private fun drainErrors(process: Process) {
        val t = Thread {
            try {
                BufferedReader(InputStreamReader(process.errorStream)).use { err ->
                    while (true) {
                        val line = err.readLine() ?: break
                        android.util.Log.i("vshvpn-core", line)
                    }
                }
            } catch (_: Throwable) {
            }
        }
        t.isDaemon = true
        t.start()
    }
}
