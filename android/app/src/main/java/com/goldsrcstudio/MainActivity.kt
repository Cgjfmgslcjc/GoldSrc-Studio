package com.goldsrcstudio

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.view.MotionEvent
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import android.graphics.Color
import android.view.Gravity
import android.view.ViewGroup
import android.widget.Toast
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class MainActivity : Activity() {
    private lateinit var surface: GLSurfaceView
    private lateinit var status: TextView
    private var previousX = 0f
    private var previousY = 0f
    private val wadFiles = ArrayList<ByteArray>()
    private var loadedMapBytes: ByteArray? = null
    private var loadedWadSnapshot: Array<ByteArray> = emptyArray()
    private val requestMap = 1001
    private val requestWad = 1002

    external fun nativeInitialize(): String?
    external fun nativeResize(width: Int, height: Int)
    external fun nativeDraw()
    external fun nativeRotate(dx: Float, dy: Float)
    external fun nativeLoadMap(mapBytes: ByteArray, wadBytes: Array<ByteArray>): String?
    external fun nativeRelease()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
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
        surface.setRenderer(object : GLSurfaceView.Renderer {
            override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                val error = nativeInitialize()
                if (error != null) {
                    runOnUiThread { showMessage(error) }
                } else {
                    // A recreated EGL context loses GPU resources; restore the active document.
                    val savedMap = loadedMapBytes
                    if (savedMap != null) {
                        val restoreError = nativeLoadMap(savedMap, loadedWadSnapshot)
                        if (restoreError != null) runOnUiThread {
                            status.text = "Restore failed: $restoreError"
                        }
                    }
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

        val topPanel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(12, 10, 12, 10)
            setBackgroundColor(0xCC0D1118.toInt())
        }
        val title = TextView(this).apply {
            text = "GOLDSRC STUDIO"
            setTextColor(Color.WHITE)
            textSize = 13f
            letterSpacing = 0.08f
        }
        topPanel.addView(title)
        val actions = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        val openMap = Button(this).apply {
            text = "Open MAP"
            setOnClickListener { chooseMap() }
        }
        val addWad = Button(this).apply {
            text = "Add WAD"
            setOnClickListener { chooseWads() }
        }
        actions.addView(openMap, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        actions.addView(addWad, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        topPanel.addView(actions)
        status = TextView(this).apply {
            text = "Select a GoldSrc .map file and its .wad texture archives"
            setTextColor(0xFFE2E8F0.toInt())
            textSize = 11f
        }
        topPanel.addView(status)
        root.addView(topPanel, FrameLayout.LayoutParams(-1, -2, Gravity.TOP))
        setContentView(root)
    }

    private fun chooseMap() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        startActivityForResult(intent, requestMap)
    }

    private fun chooseWads() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true)
        }
        startActivityForResult(intent, requestWad)
    }

    @Deprecated("Use of legacy activity result callback for broad Android compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (resultCode != RESULT_OK || data == null) return
        try {
            if (requestCode == requestWad) {
                val selected = ArrayList<Uri>()
                data.clipData?.let { clip ->
                    for (i in 0 until clip.itemCount) selected.add(clip.getItemAt(i).uri)
                } ?: data.data?.let { selected.add(it) }
                for (uri in selected) {
                    contentResolver.openInputStream(uri)?.use { stream ->
                        wadFiles.add(stream.readBytes())
                    } ?: throw IllegalStateException("Cannot read selected WAD")
                }
                status.text = "Loaded ${wadFiles.size} WAD archive(s). Now open a MAP file."
            } else if (requestCode == requestMap) {
                val uri = data.data ?: return
                val bytes = contentResolver.openInputStream(uri)?.use { it.readBytes() }
                    ?: throw IllegalStateException("Cannot read selected MAP")
                status.text = "Loading MAP..."
                val wadArray = wadFiles.toTypedArray()
                loadedMapBytes = bytes
                loadedWadSnapshot = wadArray
                surface.queueEvent {
                    val error = nativeLoadMap(bytes, wadArray)
                    runOnUiThread {
                        if (error == null) status.text = "MAP loaded · ${wadArray.size} WAD archive(s)"
                        else status.text = "Load failed: $error"
                    }
                }
            }
        } catch (error: Exception) {
            showMessage(error.message ?: "File access failed")
        }
    }

    private fun showMessage(message: String) {
        Toast.makeText(this, message, Toast.LENGTH_LONG).show()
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
