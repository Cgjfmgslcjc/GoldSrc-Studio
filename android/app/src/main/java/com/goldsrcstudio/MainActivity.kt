package com.goldsrcstudio

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.ActivityInfo
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Rect
import android.net.Uri
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.view.Gravity
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.text.InputType
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min

private class Grid2DView(
    context: android.content.Context,
    private val horizontalAxis: Int,
    private val verticalAxis: Int,
    private val horizontalName: String,
    private val verticalName: String,
    private val onPick: (Float, Float) -> Unit
) : View(context) {
    private val backgroundPaint = Paint().apply { color = Color.rgb(48, 51, 56) }
    private val minorGridPaint = Paint( Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(61, 65, 71); strokeWidth = 1f
    }
    private val majorGridPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(75, 80, 87); strokeWidth = 1f
    }
    private val xAxisPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(185, 75, 70); strokeWidth = 1.6f
    }
    private val yAxisPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(80, 145, 205); strokeWidth = 1.6f
    }
    private val geometryPaint = Paint().apply {
        color = Color.rgb(218, 202, 132); strokeWidth = 2f; style = Paint.Style.STROKE
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(190, 196, 204); textSize = 11f
    }
    private val borderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(25, 28, 32); strokeWidth = 1f; style = Paint.Style.STROKE
    }
    private var segments = FloatArray(0)
    private var selectedSegments = FloatArray(0)
    private val geometryPath = Path()
    private val selectedPath = Path()
    private var gridLineBuffer = FloatArray(512)
    private var gridFloatCount = 0
    private val selectedPaint = Paint().apply { color = Color.rgb(255, 190, 65); strokeWidth = 3f; style = Paint.Style.STROKE }
    private var zoom = 0.45f
    private var panX = 0f
    private var panY = 0f
    private var lastX = 0f
    private var lastY = 0f
    private var geometryBounds: FloatArray? = null
    private val scaleDetector = ScaleGestureDetector(context,
        object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
            override fun onScale(detector: ScaleGestureDetector): Boolean {
                val factor = detector.scaleFactor
                val cx = width * 0.5f
                val cy = height * 0.5f
                panX = detector.focusX - cx - (detector.focusX - cx - panX) * factor
                panY = detector.focusY - cy - (detector.focusY - cy - panY) * factor
                zoom = (zoom * factor).coerceIn(0.015f, 8.0f)
                invalidate()
                return true
            }
        })

    fun setWireframe(data: FloatArray) {
        segments = data
        rebuildPath(segments, geometryPath)
        fitGeometry()
        invalidate()
    }

    fun setSelectedWireframe(data: FloatArray) {
        selectedSegments = data
        rebuildPath(selectedSegments, selectedPath)
        invalidate()
    }

    private fun rebuildPath(data: FloatArray, path: Path) {
        path.reset()
        var i = 0
        while (i + 5 < data.size) {
            path.moveTo(data[i + horizontalAxis], -data[i + verticalAxis])
            path.lineTo(data[i + 3 + horizontalAxis], -data[i + 3 + verticalAxis])
            i += 6
        }
    }

    private fun projected(value: FloatArray, point: Int, axis: Int): Float =
        value[point * 3 + axis]

    private fun fitGeometry() {
        if (segments.isEmpty() || width <= 0 || height <= 0) return
        var minH = Float.POSITIVE_INFINITY
        var maxH = Float.NEGATIVE_INFINITY
        var minV = Float.POSITIVE_INFINITY
        var maxV = Float.NEGATIVE_INFINITY
        var i = 0
        while (i + 5 < segments.size) {
            val h1 = segments[i + horizontalAxis]
            val v1 = segments[i + verticalAxis]
            val h2 = segments[i + 3 + horizontalAxis]
            val v2 = segments[i + 3 + verticalAxis]
            minH = min(minH, min(h1, h2)); maxH = max(maxH, max(h1, h2))
            minV = min(minV, min(v1, v2)); maxV = max(maxV, max(v1, v2))
            i += 6
        }
        if (!minH.isFinite() || !minV.isFinite()) return
        val spanH = max(64f, maxH - minH)
        val spanV = max(64f, maxV - minV)
        zoom = min(width / spanH, height / spanV) * 0.78f
        zoom = zoom.coerceIn(0.015f, 8.0f)
        panX = -((minH + maxH) * 0.5f) * zoom
        panY = ((minV + maxV) * 0.5f) * zoom
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        if (segments.isNotEmpty()) fitGeometry()
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        canvas.drawColor(backgroundPaint.color)
        val cx = width * 0.5f + panX
        val cy = height * 0.5f + panY
        var gridStep = 16f
        while (gridStep * zoom < 18f) gridStep *= 2f
        while (gridStep * zoom > 110f) gridStep *= 0.5f

        gridFloatCount = 0
        fun addGridLine(x1: Float, y1: Float, x2: Float, y2: Float) {
            if (gridFloatCount + 4 > gridLineBuffer.size) gridLineBuffer = gridLineBuffer.copyOf(gridLineBuffer.size * 2)
            gridLineBuffer[gridFloatCount++] = x1
            gridLineBuffer[gridFloatCount++] = y1
            gridLineBuffer[gridFloatCount++] = x2
            gridLineBuffer[gridFloatCount++] = y2
        }
        val leftWorld = (0f - cx) / zoom
        val rightWorld = (width - cx) / zoom
        val bottomWorld = (cy - height) / zoom
        val topWorld = cy / zoom
        var gx = floor(leftWorld / gridStep) * gridStep
        var gridCount = 0
        while (gx <= rightWorld && gridCount < 1200) {
            val x = cx + gx * zoom
            addGridLine(x, 0f, x, height.toFloat())
            gx += gridStep
            gridCount++
        }
        var gy = floor(bottomWorld / gridStep) * gridStep
        gridCount = 0
        while (gy <= topWorld && gridCount < 1200) {
            val y = cy - gy * zoom
            addGridLine(0f, y, width.toFloat(), y)
            gy += gridStep
            gridCount++
        }
        if (gridFloatCount > 0) canvas.drawLines(gridLineBuffer, 0, gridFloatCount, minorGridPaint)

        canvas.drawLine(cx, 0f, cx, height.toFloat(), xAxisPaint)
        canvas.drawLine(0f, cy, width.toFloat(), cy, yAxisPaint)

        val save = canvas.save()
        canvas.translate(cx, cy)
        canvas.scale(zoom, zoom)
        canvas.drawPath(geometryPath, geometryPaint)
        if (!selectedPath.isEmpty) canvas.drawPath(selectedPath, selectedPaint)
        canvas.restoreToCount(save)

        canvas.drawText("$horizontalName / $verticalName", 10f, height - 10f, textPaint)
        canvas.drawRect(Rect(0, 0, width, height), borderPaint)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        scaleDetector.onTouchEvent(event)
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                lastX = event.x; lastY = event.y
                return true
            }
            MotionEvent.ACTION_MOVE -> {
                if (!scaleDetector.isInProgress && event.pointerCount == 1) {
                    panX += event.x - lastX
                    panY += event.y - lastY
                    invalidate()
                }
                lastX = event.x; lastY = event.y
                return true
            }
            MotionEvent.ACTION_UP -> {
                if (event.pointerCount == 1 && !scaleDetector.isInProgress) {
                    val cx = width * 0.5f + panX
                    val cy = height * 0.5f + panY
                    onPick((event.x - cx) / zoom, (cy - event.y) / zoom)
                }
                performClick()
            }
        }
        return true
    }

    override fun performClick(): Boolean {
        super.performClick()
        return true
    }
}


private class QuadViewportLayout(context: android.content.Context) : ViewGroup(context) {
    private val density = resources.displayMetrics.density
    private var splitX = 0.5f
    private var splitY = 0.5f
    private var dragging = false
    private val handlePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(70, 77, 86) }
    private val borderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(185, 193, 204); style = Paint.Style.STROKE; strokeWidth = 2f * density }
    private val dividerPaint = Paint().apply { color = Color.rgb(24, 27, 31); strokeWidth = 2f * density }
    init { setWillNotDraw(false) }
    override fun generateDefaultLayoutParams(): ViewGroup.LayoutParams =
        ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)
    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val w = MeasureSpec.getSize(widthMeasureSpec)
        val h = MeasureSpec.getSize(heightMeasureSpec)
        setMeasuredDimension(w, h)
        val x = (w * splitX).toInt()
        val y = (h * splitY).toInt()
        val gap = (2f * density).toInt()
        val widths = intArrayOf(x-gap, w-x-gap, x-gap, w-x-gap)
        val heights = intArrayOf(y-gap, y-gap, h-y-gap, h-y-gap)
        for (i in 0 until minOf(childCount, 4)) {
            getChildAt(i).measure(MeasureSpec.makeMeasureSpec(widths[i].coerceAtLeast(0), MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(heights[i].coerceAtLeast(0), MeasureSpec.EXACTLY))
        }
    }
    override fun onLayout(changed: Boolean, l: Int, t: Int, r: Int, b: Int) {
        val w=r-l
        val h=b-t
        val x=(w*splitX).toInt()
        val y=(h*splitY).toInt()
        val gap=(2f*density).toInt()
        if (childCount >= 4) {
            getChildAt(0).layout(0,0,x-gap,y-gap)
            getChildAt(1).layout(x+gap,0,w,y-gap)
            getChildAt(2).layout(0,y+gap,x-gap,h)
            getChildAt(3).layout(x+gap,y+gap,w,h)
        }
    }
    override fun dispatchDraw(canvas: Canvas) {
        super.dispatchDraw(canvas)
        val x=width*splitX
        val y=height*splitY
        val radius=17f*density
        canvas.drawLine(x,0f,x,height.toFloat(),dividerPaint)
        canvas.drawLine(0f,y,width.toFloat(),y,dividerPaint)
        canvas.drawCircle(x,y,radius,handlePaint)
        canvas.drawCircle(x,y,radius,borderPaint)
        val arm=7f*density
        canvas.drawLine(x-arm,y,x+arm,y,borderPaint)
        canvas.drawLine(x,y-arm,x,y+arm,borderPaint)
    }
    override fun onInterceptTouchEvent(event: MotionEvent): Boolean {
        when(event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                val radius=40f*density
                dragging=kotlin.math.abs(event.x-width*splitX)<=radius && kotlin.math.abs(event.y-height*splitY)<=radius
                return dragging
            }
            MotionEvent.ACTION_MOVE -> return dragging
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> { val was=dragging; dragging=false; return was }
        }
        return dragging
    }
    override fun onTouchEvent(event: MotionEvent): Boolean {
        when(event.actionMasked) {
            MotionEvent.ACTION_DOWN -> return true
            MotionEvent.ACTION_MOVE -> {
                if(dragging && width>0 && height>0) {
                    splitX=(event.x/width).coerceIn(0.22f,0.78f)
                    splitY=(event.y/height).coerceIn(0.22f,0.78f)
                    requestLayout()
                    invalidate()
                }
                return true
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> { dragging=false; performClick(); return true }
        }
        return true
    }
    override fun performClick(): Boolean { super.performClick(); return true }
}

class MainActivity : Activity() {
    private lateinit var surface: GLSurfaceView
    private lateinit var status: TextView
    private lateinit var topView: Grid2DView
    private lateinit var frontView: Grid2DView
    private lateinit var sideView: Grid2DView
    private lateinit var toolPanel: LinearLayout
    private lateinit var toolButtons: LinearLayout
    private var toolStripExpanded = true
    private var previousX = 0f
    private var previousY = 0f
    private val wadFiles = ArrayList<ByteArray>()
    private var loadedMapBytes: ByteArray? = null
    private var loadedBspBytes: ByteArray? = null
    private var loadedWadSnapshot: Array<ByteArray> = emptyArray()
    private val requestMap = 1001
    private val requestWad = 1002
    private val requestBsp = 1003
    private val requestSave = 1004
    private var pendingSaveText: String? = null
    private lateinit var cameraScaleDetector: ScaleGestureDetector
    private var showTransparentEntities = true

    external fun nativeInitialize(): String?
    external fun nativeResize(width: Int, height: Int)
    external fun nativeDraw()
    external fun nativeRotate(dx: Float, dy: Float)
    external fun nativeLoadMap(mapBytes: ByteArray, wadBytes: Array<ByteArray>): String?
    external fun nativeLoadBsp(bspBytes: ByteArray): String?
    external fun nativeCreateBrush(x: Float, y: Float, z: Float, size: Float): String?
    external fun nativeCreateEntity(classname: String, x: Float, y: Float, z: Float): String?
    external fun nativeSetSelectedEntityProperty(key: String, value: String): String?
    external fun nativeGetEntityList(): String?
    external fun nativeSelectEntity(index: Int): String?
    external fun nativeDeleteSelection(): String?
    external fun nativeUndo(): String?
    external fun nativeRedo(): String?
    external fun nativeSerializeMap(): String?
    external fun nativeZoom(factor: Float)
    external fun nativeSetShowTransparentEntities(show: Boolean)
    external fun nativeGetWireframe(): FloatArray
    external fun nativePickOrthographic(view: Int, worldH: Float, worldV: Float): Long
    external fun nativeGetSelectedWireframe(): FloatArray
    external fun nativeRelease()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE
        window.statusBarColor = Color.rgb(35, 38, 43)
        window.navigationBarColor = Color.rgb(28, 30, 34)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.rgb(38, 41, 46))
        }
        root.addView(buildToolbar(), LinearLayout.LayoutParams(-1, dp(48)))

        val workspace = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(dp(3), dp(3), dp(3), dp(3))
        }
        toolPanel = buildToolStrip()
        workspace.addView(toolPanel, LinearLayout.LayoutParams(dp(46), -1))
        val viewportGrid = QuadViewportLayout(this)

        topView = Grid2DView(this, 0, 1, "X", "Y") { h, v -> pickBrush(0, h, v) }
        frontView = Grid2DView(this, 0, 2, "X", "Z") { h, v -> pickBrush(1, h, v) }
        sideView = Grid2DView(this, 1, 2, "Y", "Z") { h, v -> pickBrush(2, h, v) }
        cameraScaleDetector = ScaleGestureDetector(this,
            object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
                override fun onScale(detector: ScaleGestureDetector): Boolean {
                    val factor = detector.scaleFactor
                    surface.queueEvent { nativeZoom(factor); surface.requestRender() }
                    return true
                }
            })
        surface = object : GLSurfaceView(this) {
            override fun onTouchEvent(event: MotionEvent): Boolean {
                cameraScaleDetector.onTouchEvent(event)
                when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN -> {
                        previousX = event.x; previousY = event.y
                        return true
                    }
                    MotionEvent.ACTION_MOVE -> {
                        if (!cameraScaleDetector.isInProgress && event.pointerCount == 1) {
                            val dx = event.x - previousX
                            val dy = event.y - previousY
                            queueEvent { nativeRotate(dx, dy); requestRender() }
                        }
                        previousX = event.x; previousY = event.y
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
                    val savedBsp = loadedBspBytes
                    val savedMap = loadedMapBytes
                    val restoreError = when {
                        savedBsp != null -> nativeLoadBsp(savedBsp)
                        savedMap != null -> nativeLoadMap(savedMap, loadedWadSnapshot)
                        else -> null
                    }
                    if (restoreError == null && (savedBsp != null || savedMap != null)) {
                        surface.requestRender()
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe) }
                    } else if (restoreError != null) runOnUiThread { status.text = "Restore failed: $restoreError" }
                }
            }
            override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                nativeResize(width, height)
            }
            override fun onDrawFrame(gl: GL10?) {
                nativeDraw()
            }
        })
        surface.renderMode = GLSurfaceView.RENDERMODE_WHEN_DIRTY
        surface.requestRender()

        viewportGrid.addView(createPane("Top (X/Y)", topView))
        viewportGrid.addView(createPane("3D Camera", surface))
        viewportGrid.addView(createPane("Front (X/Z)", frontView))
        viewportGrid.addView(createPane("Side (Y/Z)", sideView))
        workspace.addView(viewportGrid, LinearLayout.LayoutParams(0, -1, 1f))
        root.addView(workspace, LinearLayout.LayoutParams(-1, 0, 1f))

        status = TextView(this).apply {
            text = "Ready  |  GoldSrc MAP editor  |  Drag: pan  ·  Pinch: zoom"
            setTextColor(Color.rgb(210, 214, 220))
            textSize = 11f
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(10), 0, dp(10), 0)
            setBackgroundColor(Color.rgb(48, 52, 58))
        }
        root.addView(status, LinearLayout.LayoutParams(-1, dp(25)))
        setContentView(root)
    }

    private fun buildToolbar(): View {
        val scroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
            setBackgroundColor(Color.rgb(54, 58, 64))
        }
        val bar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(8), dp(3), dp(8), dp(3))
            setBackgroundColor(Color.rgb(54, 58, 64))
        }
        val title = TextView(this).apply {
            text = "GOLDSRC STUDIO"
            setTextColor(Color.WHITE)
            textSize = 13f
            letterSpacing = 0.06f
            setPadding(dp(5), 0, dp(12), 0)
        }
        bar.addView(title, LinearLayout.LayoutParams(-2, -1))
        addToolbarButton(bar, "Open MAP") { chooseMap() }
        addToolbarButton(bar, "Open BSP") { chooseBsp() }
        addToolbarButton(bar, "Add WAD") { chooseWads() }
        addToolbarButton(bar, "Fit 2D") {
            topView.setWireframe(nativeWireframeCache)
            frontView.setWireframe(nativeWireframeCache)
            sideView.setWireframe(nativeWireframeCache)
        }
        addToolbarButton(bar, "Add Brush") { createBrush() }
        addToolbarButton(bar, "Add Entity") { createEntityDialog() }
        addToolbarButton(bar, "Entities") { showEntityList() }
        addToolbarButton(bar, "Properties") { editSelectedProperty() }
        addToolbarButton(bar, "Delete") { deleteSelection() }
        addToolbarButton(bar, "Undo") { runHistoryCommand(true) }
        addToolbarButton(bar, "Redo") { runHistoryCommand(false) }
        addToolbarButton(bar, "Save MAP") { saveMap() }
        addToolbarButton(bar, "Transparent: ON") {
            showTransparentEntities = !showTransparentEntities
            surface.queueEvent { nativeSetShowTransparentEntities(showTransparentEntities); surface.requestRender() }
            status.text = if (showTransparentEntities) "Transparent entities visible." else "Transparent entities hidden."
        }
        val hint = TextView(this).apply {
            text = "MAP / WAD Workspace"
            setTextColor(Color.rgb(190, 196, 205))
            textSize = 11f
        }
        bar.addView(hint)
        scroll.addView(bar, HorizontalScrollView.LayoutParams(-2, -1))
        return scroll
    }

    private var nativeWireframeCache = FloatArray(0)

    private fun addToolbarButton(parent: LinearLayout, label: String, action: () -> Unit) {
        val button = Button(this).apply {
            text = label
            textSize = 11f
            isAllCaps = false
            minHeight = dp(38)
            minimumHeight = dp(38)
            setPadding(dp(8), 0, dp(8), 0)
            setOnClickListener { action() }
        }
        parent.addView(button, LinearLayout.LayoutParams(-2, -1).apply {
            setMargins(dp(3), 0, dp(3), 0)
        })
    }

    private fun buildToolStrip(): LinearLayout {
        val strip = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, dp(2), dp(3), dp(2))
            setBackgroundColor(Color.rgb(43, 46, 51))
        }
        val toggle = TextView(this).apply {
            text = "‹"
            gravity = Gravity.CENTER
            textSize = 24f
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.rgb(65, 70, 78))
            setOnClickListener {
                toolStripExpanded = !toolStripExpanded
                toolButtons.visibility = if (toolStripExpanded) View.VISIBLE else View.GONE
                text = if (toolStripExpanded) "‹" else "›"
                toolPanel.layoutParams = toolPanel.layoutParams.apply {
                    width = dp(if (toolStripExpanded) 46 else 34)
                }
                toolPanel.requestLayout()
            }
        }
        strip.addView(toggle, LinearLayout.LayoutParams(-1, dp(42)).apply { bottomMargin = dp(4) })
        toolButtons = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val tools = listOf("SEL", "CAM", "ENT", "BRH", "TEX")
        tools.forEachIndexed { index, label ->
            val button = TextView(this).apply {
                text = label
                gravity = Gravity.CENTER
                textSize = 10f
                setTextColor(if (index == 0) Color.WHITE else Color.rgb(190, 196, 204))
                setBackgroundColor(if (index == 0) Color.rgb(83, 91, 101) else Color.rgb(58, 62, 69))
                isClickable = false
            }
            toolButtons.addView(button, LinearLayout.LayoutParams(-1, dp(42)).apply { bottomMargin = dp(3) })
        }
        strip.addView(toolButtons, LinearLayout.LayoutParams(-1, -2))
        return strip
    }

    private fun createPane(label: String, content: View): View {
        val frame = FrameLayout(this).apply {
            setBackgroundColor(Color.rgb(23, 26, 30))
            setPadding(dp(1), dp(1), dp(1), dp(1))
        }
        frame.addView(content, FrameLayout.LayoutParams(-1, -1))
        val caption = TextView(this).apply {
            text = label
            textSize = 10f
            setTextColor(Color.WHITE)
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(7), 0, dp(7), 0)
            setBackgroundColor(0xCC24282E.toInt())
        }
        frame.addView(caption, FrameLayout.LayoutParams(-2, dp(22), Gravity.TOP or Gravity.START))
        return frame
    }


    private fun createBrush() {
        val input = EditText(this).apply {
            setText("128 0 0 0")
            hint = "size centerX centerY centerZ"
            inputType = InputType.TYPE_CLASS_TEXT
        }
        AlertDialog.Builder(this).setTitle("Create solid brush")
            .setMessage("Enter edge length and center coordinates: size X Y Z")
            .setView(input).setNegativeButton("Cancel", null)
            .setPositiveButton("Create") { _, _ ->
                val values = input.text.toString().trim().split(Regex("\\s+")).mapNotNull { it.toFloatOrNull() }
                if (values.size != 4 || values[0] < 8f || values[0] > 8192f) {
                    showMessage("Enter four numbers; size must be between 8 and 8192.")
                    return@setPositiveButton
                }
                surface.queueEvent {
                    val error = nativeCreateBrush(values[1], values[2], values[3], values[0])
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe); status.text = "Created ${values[0]}-unit solid brush." }
                    } else runOnUiThread { showMessage(error) }
                }
            }.show()
    }

    private fun createEntityDialog() {
        val classnameInput = EditText(this).apply { setText("info_player_start"); inputType = InputType.TYPE_CLASS_TEXT }
        val originInput = EditText(this).apply { setText("0 0 0"); hint = "origin X Y Z" }
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(8), dp(20), 0)
            addView(classnameInput)
            addView(originInput)
        }
        AlertDialog.Builder(this).setTitle("Create point entity")
            .setMessage("GoldSrc classname and world origin")
            .setView(panel).setNegativeButton("Cancel", null)
            .setPositiveButton("Create") { _, _ ->
                val classname = classnameInput.text.toString().trim()
                val origin = originInput.text.toString().trim().split(Regex("\\s+")).mapNotNull { it.toFloatOrNull() }
                if (classname.isEmpty() || origin.size != 3) {
                    showMessage("Enter a classname and three numeric origin coordinates.")
                    return@setPositiveButton
                }
                surface.queueEvent {
                    val error = nativeCreateEntity(classname, origin[0], origin[1], origin[2])
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe); status.text = "Created entity: $classname" }
                    } else runOnUiThread { showMessage(error) }
                }
            }.show()
    }


    private fun showEntityList() {
        surface.queueEvent {
            val raw = nativeGetEntityList().orEmpty()
            val rows = raw.lines().filter { it.isNotBlank() }
            runOnUiThread {
                if (rows.isEmpty()) { showMessage("No MAP entities are available. Open a MAP file first."); return@runOnUiThread }
                AlertDialog.Builder(this)
                    .setTitle("Entities")
                    .setItems(rows.toTypedArray()) { _, which ->
                        surface.queueEvent {
                            val error = nativeSelectEntity(which)
                            val outline = if (error == null) nativeGetSelectedWireframe() else FloatArray(0)
                            runOnUiThread {
                                topView.setSelectedWireframe(outline)
                                frontView.setSelectedWireframe(outline)
                                sideView.setSelectedWireframe(outline)
                                if (error == null) status.text = "Selected entity $which"
                                else showMessage(error)
                            }
                        }
                    }.setNegativeButton("Close", null).show()
            }
        }
    }


    private fun runHistoryCommand(undo: Boolean) {
        surface.queueEvent {
            val error = if (undo) nativeUndo() else nativeRedo()
            if (error == null) surface.requestRender()
            if (error == null) {
                val wireframe = nativeGetWireframe()
                runOnUiThread {
                    setMapWireframe(wireframe)
                    status.text = if (undo) "Undo completed." else "Redo completed."
                }
            } else runOnUiThread { showMessage(error) }
        }
    }

    private fun deleteSelection() {
        AlertDialog.Builder(this)
            .setTitle("Delete selected object?")
            .setMessage("The selected brush or entity will be removed from the MAP.")
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Delete") { _, _ ->
                surface.queueEvent {
                    val error = nativeDeleteSelection()
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe); status.text = "Selected object deleted." }
                    } else runOnUiThread { showMessage(error) }
                }
            }.show()
    }

    private fun editSelectedProperty() {
        val keyInput = EditText(this).apply { hint = "Property key, e.g. targetname" }
        val valueInput = EditText(this).apply { hint = "Property value" }
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(8), dp(20), 0)
            addView(keyInput)
            addView(valueInput)
        }
        AlertDialog.Builder(this).setTitle("Edit selected entity property").setView(panel)
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Apply") { _, _ ->
                val key = keyInput.text.toString().trim()
                val value = valueInput.text.toString()
                if (key.isEmpty()) { showMessage("Property key cannot be empty."); return@setPositiveButton }
                surface.queueEvent {
                    val error = nativeSetSelectedEntityProperty(key, value)
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe); status.text = "Updated entity property: $key" }
                    } else runOnUiThread { showMessage(error) }
                }
            }.show()
    }

    private fun saveMap() {
        surface.queueEvent {
            val text = nativeSerializeMap()
            runOnUiThread {
                if (text == null || text.startsWith("ERROR:")) {
                    showMessage(text?.removePrefix("ERROR:") ?: "Unable to serialize MAP.")
                } else {
                    pendingSaveText = text
                    val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                        addCategory(Intent.CATEGORY_OPENABLE)
                        type = "application/octet-stream"
                        putExtra(Intent.EXTRA_TITLE, "untitled.map")
                    }
                    startActivityForResult(intent, requestSave)
                }
            }
        }
    }

    private fun setMapWireframe(data: FloatArray) {
        nativeWireframeCache = data
        topView.setWireframe(data)
        frontView.setWireframe(data)
        sideView.setWireframe(data)
        clearSelectionOverlay()
    }

    private fun clearSelectionOverlay() {
        topView.setSelectedWireframe(FloatArray(0))
        frontView.setSelectedWireframe(FloatArray(0))
        sideView.setSelectedWireframe(FloatArray(0))
    }

    private fun pickBrush(view: Int, worldH: Float, worldV: Float) {
        if (loadedMapBytes == null && loadedBspBytes == null) return
        surface.queueEvent {
            val selected = nativePickOrthographic(view, worldH, worldV)
            val outline = if (selected >= 0L) nativeGetSelectedWireframe() else FloatArray(0)
            runOnUiThread {
                topView.setSelectedWireframe(outline)
                frontView.setSelectedWireframe(outline)
                sideView.setSelectedWireframe(outline)
                if (selected < 0L) {
                    status.text = "No brush at cursor"
                } else {
                    val entity = (selected ushr 32).toUInt()
                    val brush = selected.toUInt()
                    status.text = "Selected brush  |  Entity $entity  |  Brush $brush  |  Tap another 2D view to change selection"
                }
            }
        }
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density + 0.5f).toInt()

    private fun chooseMap() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        startActivityForResult(intent, requestMap)
    }

    private fun chooseBsp() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        startActivityForResult(intent, requestBsp)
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
            if (requestCode == requestSave) {
                val uri = data.data ?: return
                val text = pendingSaveText ?: throw IllegalStateException("No serialized MAP data")
                contentResolver.openOutputStream(uri, "w")?.use { stream -> stream.write(text.toByteArray(Charsets.UTF_8)) }
                    ?: throw IllegalStateException("Cannot write selected MAP destination")
                pendingSaveText = null
                status.text = "MAP saved successfully."
            } else if (requestCode == requestWad) {
                val selected = ArrayList<Uri>()
                data.clipData?.let { clip ->
                    for (i in 0 until clip.itemCount) selected.add(clip.getItemAt(i).uri)
                } ?: data.data?.let { selected.add(it) }
                for (uri in selected) {
                    contentResolver.openInputStream(uri)?.use { stream ->
                        wadFiles.add(stream.readBytes())
                    } ?: throw IllegalStateException("Cannot read selected WAD")
                }
                status.text = "Loaded ${wadFiles.size} WAD archive(s)."
            } else if (requestCode == requestBsp) {
                val uri = data.data ?: return
                val bytes = contentResolver.openInputStream(uri)?.use { it.readBytes() }
                    ?: throw IllegalStateException("Cannot read selected BSP")
                status.text = "Decompiling BSP30 surfaces and embedded textures..."
                loadedBspBytes = bytes
                loadedMapBytes = null
                surface.queueEvent {
                    val error = nativeLoadBsp(bytes)
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread {
                            setMapWireframe(wireframe)
                            status.text = "BSP decompiled  |  Embedded textures  |  Polygon geometry in 4 views"
                        }
                    } else runOnUiThread { status.text = "BSP decompile failed: $error" }
                }
            } else if (requestCode == requestMap) {
                val uri = data.data ?: return
                val bytes = contentResolver.openInputStream(uri)?.use { it.readBytes() }
                    ?: throw IllegalStateException("Cannot read selected MAP")
                status.text = "Loading MAP and rebuilding all four views..."
                val wadArray = wadFiles.toTypedArray()
                loadedMapBytes = bytes
                loadedBspBytes = null
                loadedWadSnapshot = wadArray
                surface.queueEvent {
                    val error = nativeLoadMap(bytes, wadArray)
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread {
                            setMapWireframe(wireframe)
                            status.text = "MAP loaded  |  ${wadArray.size} WAD archive(s)  |  3 orthographic views + 3D"
                        }
                    } else runOnUiThread { status.text = "Load failed: $error" }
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
