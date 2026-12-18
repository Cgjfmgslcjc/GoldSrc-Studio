package com.goldsrcstudio

import android.app.Activity
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.view.MotionEvent
import android.widget.FrameLayout
import android.widget.TextView
import android.graphics.Color
import android.view.Gravity
import android.view.View
import android.widget.Toast
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class MainActivity : Activity() {
    private lateinit var surface: GLSurfaceView
    private var previousX = 0f
    private var previousY = 0f

    external fun nativeInitialize(): String?
    external fun nativeResize(width: Int, height: Int)
    external fun nativeDraw()
    external fun nativeRotate(dx: Float, dy: Float)
    external fun nativeRelease()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        System.loadLibrary("goldsrc_studio")
        val root = FrameLayout(this)
        surface = object : GLSurfaceView(this) {
            override fun onTouchEvent(event: MotionEvent): Boolean {
                when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN -> {
                        previousX = event.x
                        previousY = event.y
                        return true
                    }
                    MotionEvent.ACTION_MOVE -> {
                        val dx = event.x - previousX
                        val dy = event.y - previousY
                        previousX = event.x
                        previousY = event.y
                        queueEvent { nativeRotate(dx, dy) }
                        return true
                    }
                }
                return true
            }
        }
        surface.setEGLContextClientVersion(3)
        surface.preserveEGLContextOnPause = false
        surface.setRenderer(object : Renderer {
            override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                val error = nativeInitialize()
                if (error != null) runOnUiThread {
                    Toast.makeText(this@MainActivity, error, Toast.LENGTH_LONG).show()
                }
            }
            override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                nativeResize(width, height)
            }
            override fun onDrawFrame(gl: GL10?) {
                nativeDraw()
            }
        })
        surface.renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        root.addView(surface, FrameLayout.LayoutParams(-1, -1))

        val title = TextView(this).apply {
            text = "GOLDSRC STUDIO  ·  VIEWPORT PREVIEW"
            setTextColor(Color.WHITE)
            textSize = 12f
            letterSpacing = 0.08f
            setPadding(18, 16, 18, 16)
            setBackgroundColor(0x990D1118.toInt())
        }
        root.addView(title, FrameLayout.LayoutParams(-2, -2, Gravity.TOP or Gravity.START))
        val hint = TextView(this).apply {
            text = "Drag to orbit camera"
            setTextColor(0xFFE2E8F0.toInt())
            textSize = 12f
            setPadding(14, 9, 14, 9)
            setBackgroundColor(0x990D1118.toInt())
        }
        root.addView(hint, FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL).apply {
            bottomMargin = 28
        })
        setContentView(root)
    }

    override fun onPause() {
        surface.onPause()
        super.onPause()
    }

    override fun onResume() {
        super.onResume()
        surface.onResume()
    }

    override fun onDestroy() {
        if (::surface.isInitialized) surface.queueEvent { nativeRelease() }
        super.onDestroy()
    }

    companion object {
        init { System.loadLibrary("goldsrc_studio") }
    }
}
