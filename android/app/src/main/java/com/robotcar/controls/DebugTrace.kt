package com.robotcar.controls

import android.util.Log
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL

// #region agent log
internal object DebugTrace {
    @Volatile var file: java.io.File? = null

    fun log(hypothesisId: String, location: String, message: String, data: Map<String, Any?>) {
        val payload = JSONObject()
        payload.put("sessionId", "11eecd")
        payload.put("runId", "buttons")
        payload.put("hypothesisId", hypothesisId)
        payload.put("location", location)
        payload.put("message", message)
        payload.put("timestamp", System.currentTimeMillis())
        payload.put("data", JSONObject(data))
        Log.i("RobotCarDbg", payload.toString())
        try {
            file?.appendText(payload.toString() + "\n")
        } catch (_: Exception) {
        }
        Thread {
            try {
                val connection = URL("http://127.0.0.1:7364/ingest/e3b318ca-761c-4435-bae5-98647a8c6fc7")
                    .openConnection() as HttpURLConnection
                connection.requestMethod = "POST"
                connection.setRequestProperty("Content-Type", "application/json")
                connection.setRequestProperty("X-Debug-Session-Id", "11eecd")
                connection.doOutput = true
                connection.connectTimeout = 800
                connection.readTimeout = 800
                connection.outputStream.use { it.write(payload.toString().toByteArray()) }
                connection.inputStream.close()
                connection.disconnect()
            } catch (_: Exception) {
            }
        }.start()
    }
}
// #endregion
