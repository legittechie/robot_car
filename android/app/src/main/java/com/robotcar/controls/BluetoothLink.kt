package com.robotcar.controls

import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothSocket
import android.os.Handler
import android.os.Looper
import java.io.BufferedReader
import java.io.IOException
import java.io.InputStreamReader
import java.io.OutputStream
import java.util.UUID

class BluetoothLink(
    private val onLine: (String) -> Unit,
    private val onState: (Boolean, String) -> Unit
) {
    private val main = Handler(Looper.getMainLooper())
    private val spp = UUID.fromString("00001101-0000-1000-8000-00805F9B34FB")

    @Volatile private var running = false
    private var socket: BluetoothSocket? = null
    private var output: OutputStream? = null

    val isConnected: Boolean
        get() = running && socket?.isConnected == true

    fun connect(device: BluetoothDevice) {
        Thread {
            closeQuietly()
            var reported = false
            try {
                val opened = openSocket(device)
                socket = opened
                output = opened.outputStream
                running = true
                postState(true, device.name ?: "HC-05")
                val reader = BufferedReader(InputStreamReader(opened.inputStream))
                val rxCount = java.util.concurrent.atomic.AtomicInteger(0)
                var lastLogged = ""
                // #region agent log
                DebugTrace.log("F", "BluetoothLink.connect", "reader_started", emptyMap())
                DebugTrace.log("H", "BluetoothLink.connect", "target", mapOf("addr" to device.address.takeLast(8)))
                Thread {
                    Thread.sleep(2000)
                    if (running && rxCount.get() == 0) {
                        DebugTrace.log("F", "BluetoothLink.connect", "no_rx_2s", mapOf("running" to running))
                    }
                }.start()
                Thread {
                    Thread.sleep(700)
                    if (!running) return@Thread
                    DebugTrace.log("G", "BluetoothLink.probe", "probe_u16", mapOf("expectCount" to 17, "expectLast" to 10))
                    write("UUUUUUUUUUUUUUUU")
                }.start()
                // #endregion
                while (running) {
                    val line = reader.readLine() ?: break
                    val text = line.trim()
                    val n = rxCount.incrementAndGet()
                    // #region agent log
                    if (text != lastLogged) {
                        lastLogged = text
                        DebugTrace.log("F", "BluetoothLink.read", "rx", mapOf("n" to n, "line" to text.take(80)))
                    }
                    // #endregion
                    if (text.isNotEmpty()) {
                        main.post { onLine(text) }
                    }
                }
                // #region agent log
                DebugTrace.log("F", "BluetoothLink.read", "reader_exit", mapOf("rxCount" to rxCount.get(), "running" to running))
                // #endregion
            } catch (error: Exception) {
                reported = true
                postState(false, error.message ?: error.javaClass.simpleName)
            } finally {
                val wasRunning = running
                running = false
                closeQuietly()
                if (wasRunning && !reported) {
                    postState(false, "Closed")
                }
            }
        }.start()
    }

    fun write(line: String) {
        val out = output
        if (out == null || !running) {
            // #region agent log
            DebugTrace.log("C", "BluetoothLink.write", "write_skipped", mapOf("line" to line, "running" to running))
            // #endregion
            return
        }
        try {
            synchronized(out) {
                out.write((line + "\n").toByteArray(Charsets.US_ASCII))
                out.flush()
            }
            // #region agent log
            DebugTrace.log("B", "BluetoothLink.write", "write_ok", mapOf("line" to line))
            // #endregion
        } catch (error: IOException) {
            running = false
            // #region agent log
            DebugTrace.log("C", "BluetoothLink.write", "write_failed", mapOf("line" to line, "error" to (error.message ?: "")))
            // #endregion
        }
    }

    fun close() {
        running = false
        closeQuietly()
        postState(false, "Down")
    }

    private fun openSocket(device: BluetoothDevice): BluetoothSocket {
        val attempts = listOf(
            "secure" to { device.createRfcommSocketToServiceRecord(spp) },
            "insecure" to { device.createInsecureRfcommSocketToServiceRecord(spp) }
        )
        var last: Exception? = null
        for ((_, factory) in attempts) {
            val candidate = factory()
            try {
                candidate.connect()
                return candidate
            } catch (error: IOException) {
                last = error
                try {
                    candidate.close()
                } catch (_: IOException) {
                }
            }
        }
        try {
            val method = device.javaClass.getMethod("createRfcommSocket", Int::class.javaPrimitiveType)
            val fallback = method.invoke(device, 1) as BluetoothSocket
            fallback.connect()
            return fallback
        } catch (error: Exception) {
            throw last ?: error
        }
    }

    private fun closeQuietly() {
        try {
            output?.close()
        } catch (_: IOException) {
        }
        try {
            socket?.close()
        } catch (_: IOException) {
        }
        output = null
        socket = null
    }

    private fun postState(up: Boolean, detail: String) {
        main.post { onState(up, detail) }
    }
}
