package com.robotcar.controls

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.min

class JoystickView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : View(context, attrs) {

    fun interface Listener {
        fun onDirection(direction: Char?)
    }

    var listener: Listener? = null

    private val basePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFF1C2030.toInt() }
    private val ringPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFF3A4258.toInt()
        style = Paint.Style.STROKE
        strokeWidth = 6f
    }
    private val knobPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFF2EE6A6.toInt() }

    private var knobX = 0f
    private var knobY = 0f
    private var active: Char? = null

    override fun onDraw(canvas: Canvas) {
        val cx = width / 2f
        val cy = height / 2f
        val radius = min(cx, cy) - 8f
        canvas.drawCircle(cx, cy, radius, basePaint)
        canvas.drawCircle(cx, cy, radius, ringPaint)
        canvas.drawCircle(cx + knobX, cy + knobY, radius * 0.28f, knobPaint)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val cx = width / 2f
        val cy = height / 2f
        val radius = min(cx, cy) - 8f
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE -> {
                parent?.requestDisallowInterceptTouchEvent(true)
                var dx = event.x - cx
                var dy = event.y - cy
                val reach = hypot(dx, dy)
                if (reach > radius && reach > 0f) {
                    dx *= radius / reach
                    dy *= radius / reach
                }
                knobX = dx
                knobY = dy
                val next = direction(dx / radius, dy / radius)
                if (next != active) {
                    active = next
                    listener?.onDirection(next)
                }
                invalidate()
                return true
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                knobX = 0f
                knobY = 0f
                if (active != null) {
                    active = null
                    listener?.onDirection(null)
                }
                invalidate()
                return true
            }
        }
        return super.onTouchEvent(event)
    }

    private fun direction(nx: Float, ny: Float): Char? {
        if (hypot(nx, ny) < 0.35f) return null
        return if (abs(nx) > abs(ny)) {
            if (nx > 0f) 'R' else 'L'
        } else {
            if (ny > 0f) 'B' else 'F'
        }
    }
}
