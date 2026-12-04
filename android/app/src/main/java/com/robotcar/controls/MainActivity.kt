package com.robotcar.controls

import android.Manifest
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.MotionEvent
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.SeekBar
import android.widget.Spinner
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat

class MainActivity : AppCompatActivity() {
    private val link = BluetoothLink(::onTelemetry, ::onLinkState)
    private val main = Handler(Looper.getMainLooper())
    private val devices = mutableListOf<BluetoothDevice>()

    private var holdSource: String? = null
    private var holdDir: Char? = null
    private var connected = false

    private lateinit var linkText: TextView
    private lateinit var distanceText: TextView
    private lateinit var modeText: TextView
    private lateinit var motionText: TextView
    private lateinit var safetyText: TextView
    private lateinit var lineText: TextView
    private lateinit var connectButton: Button
    private lateinit var speedLabel: TextView

    private val repeat = object : Runnable {
        override fun run() {
            val dir = holdDir ?: return
            if (connected) link.write("C,$dir")
            main.postDelayed(this, 100)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // #region agent log
        DebugTrace.file = java.io.File(filesDir, "debug-11eecd.log")
        DebugTrace.file?.writeText("")
        // #endregion
        setContentView(R.layout.activity_main)

        linkText = findViewById(R.id.linkText)
        distanceText = findViewById(R.id.distanceText)
        modeText = findViewById(R.id.modeText)
        motionText = findViewById(R.id.motionText)
        safetyText = findViewById(R.id.safetyText)
        lineText = findViewById(R.id.lineText)
        connectButton = findViewById(R.id.connectButton)
        speedLabel = findViewById(R.id.speedLabel)

        holdButton(R.id.btnForward, 'F')
        holdButton(R.id.btnBack, 'B')
        holdButton(R.id.btnLeft, 'L')
        holdButton(R.id.btnRight, 'R')

        findViewById<Button>(R.id.btnStop).setOnClickListener { releaseAndStop() }
        findViewById<Button>(R.id.btnRemote).setOnClickListener { send("O,R") }
        findViewById<Button>(R.id.btnDemo).setOnClickListener { send("O,D") }
        findViewById<Button>(R.id.btnLine).setOnClickListener { send("O,L") }
        findViewById<Button>(R.id.btnOverride).setOnClickListener {
            releaseHold()
            send("C,S")
            send("O,R")
        }
        findViewById<Button>(R.id.btnEstop).setOnClickListener {
            releaseHold()
            send("E,1")
        }
        findViewById<Button>(R.id.btnClear).setOnClickListener { send("E,0") }

        val joystick = findViewById<JoystickView>(R.id.joystick)
        joystick.listener = JoystickView.Listener { direction ->
            if (direction == null) {
                endHold("joy")
            } else {
                beginHold("joy", direction)
            }
        }

        val speed = findViewById<SeekBar>(R.id.speedBar)
        speed.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                speedLabel.text = "Speed $progress"
                if (fromUser) send("V,$progress")
            }

            override fun onStartTrackingTouch(seekBar: SeekBar?) {}
            override fun onStopTrackingTouch(seekBar: SeekBar?) {}
        })

        connectButton.setOnClickListener {
            if (connected) {
                releaseHold()
                link.close()
            } else {
                connectSelected()
            }
        }

        if (needsConnectPermission()) {
            ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.BLUETOOTH_CONNECT), 1)
        } else {
            loadPairedDevices()
        }
    }

    override fun onRequestPermissionsResult(
        requestCode: Int,
        permissions: Array<out String>,
        grantResults: IntArray
    ) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (grantResults.isNotEmpty() && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
            loadPairedDevices()
        } else {
            Toast.makeText(this, "Bluetooth permission is required", Toast.LENGTH_LONG).show()
        }
    }

    override fun onDestroy() {
        main.removeCallbacks(repeat)
        link.close()
        super.onDestroy()
    }

    private fun holdButton(id: Int, direction: Char) {
        findViewById<Button>(id).setOnTouchListener { _, event ->
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> beginHold("pad-$direction", direction)
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> endHold("pad-$direction")
            }
            true
        }
    }

    private fun beginHold(source: String, direction: Char) {
        val changed = holdSource != source || holdDir != direction
        holdSource = source
        holdDir = direction
        // #region agent log
        DebugTrace.log("D", "MainActivity.beginHold", "hold", mapOf("dir" to direction.toString(), "connected" to connected))
        // #endregion
        if (changed && connected) {
            link.write("C,$direction")
        }
        main.removeCallbacks(repeat)
        main.postDelayed(repeat, 100)
    }

    private fun endHold(source: String) {
        if (holdSource != source) return
        releaseHold()
        if (connected) link.write("C,S")
    }

    private fun releaseHold() {
        holdSource = null
        holdDir = null
        main.removeCallbacks(repeat)
    }

    private fun releaseAndStop() {
        releaseHold()
        send("C,S")
    }

    private fun send(line: String) {
        // #region agent log
        DebugTrace.log("A", "MainActivity.send", "button_command", mapOf("line" to line, "connected" to connected))
        // #endregion
        if (connected) link.write(line)
    }

    private fun connectSelected() {
        if (needsConnectPermission()) {
            ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.BLUETOOTH_CONNECT), 1)
            return
        }
        val spinner = findViewById<Spinner>(R.id.deviceSpinner)
        val index = spinner.selectedItemPosition
        if (index !in devices.indices) {
            Toast.makeText(this, R.string.no_paired, Toast.LENGTH_SHORT).show()
            return
        }
        val device = devices[index]
        linkText.text = "Connecting…"
        link.connect(device)
    }

    private fun loadPairedDevices() {
        val manager = getSystemService(BluetoothManager::class.java)
        val adapter = manager.adapter
        if (adapter == null) {
            Toast.makeText(this, "This phone has no Bluetooth", Toast.LENGTH_LONG).show()
            return
        }
        if (needsConnectPermission()) return
        val bonded = adapter.bondedDevices?.toList().orEmpty()
            .sortedBy { device ->
                val name = device.name ?: ""
                if (name.contains("HC-05", ignoreCase = true)) 0 else 1
            }
        devices.clear()
        devices.addAll(bonded)
        val labels = if (bonded.isEmpty()) {
            listOf(getString(R.string.no_paired))
        } else {
            bonded.map { it.name ?: it.address }
        }
        val spinner = findViewById<Spinner>(R.id.deviceSpinner)
        val deviceAdapter = ArrayAdapter(this, R.layout.spinner_item, labels)
        deviceAdapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item)
        spinner.adapter = deviceAdapter
        val preferred = bonded.indexOfFirst { (it.name ?: "").contains("HC-05", ignoreCase = true) }
        if (preferred >= 0) spinner.setSelection(preferred)
    }

    private fun needsConnectPermission(): Boolean {
        return Build.VERSION.SDK_INT >= 31 &&
            ContextCompat.checkSelfPermission(this, Manifest.permission.BLUETOOTH_CONNECT) !=
            PackageManager.PERMISSION_GRANTED
    }

    private fun onLinkState(up: Boolean, detail: String) {
        // #region agent log
        DebugTrace.log("E", "MainActivity.onLinkState", "link", mapOf("up" to up, "detail" to detail))
        // #endregion
        connected = up
        connectButton.text = getString(if (up) R.string.disconnect else R.string.connect)
        linkText.text = if (up) "Link up · $detail" else "Link down · $detail"
        linkText.setTextColor(ContextCompat.getColor(this, if (up) R.color.ok else R.color.warn))
        if (!up) releaseHold()
    }

    private fun onTelemetry(line: String) {
        val parts = line.split(',')
        if (parts.size < 11 || parts[0] != "T") return
        distanceText.text = "Distance ${parts[4]} cm"
        modeText.text = "Mode ${modeName(parts[1])}"
        motionText.text = "Motion ${motionName(parts[2])}"
        val safety = parts[10]
        safetyText.text = "Safety $safety"
        val safetyColor = when (safety) {
            "OK" -> R.color.ok
            "ESTOP", "OBSTACLE" -> R.color.danger
            else -> R.color.warn
        }
        safetyText.setTextColor(ContextCompat.getColor(this, safetyColor))
        lineText.text = "L2 ${bit(parts[5])}   L1 ${bit(parts[6])}   M ${bit(parts[7])}   R1 ${bit(parts[8])}   R2 ${bit(parts[9])}"
    }

    private fun bit(value: String): String = if (value == "1") "1" else "0"

    private fun modeName(code: String) = when (code) {
        "R" -> "Remote"
        "D" -> "Demo"
        "L" -> "Line"
        else -> code
    }

    private fun motionName(code: String) = when (code) {
        "F" -> "Forward"
        "B" -> "Back"
        "L" -> "Left"
        "R" -> "Right"
        "S" -> "Stop"
        else -> code
    }
}
