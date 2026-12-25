package com.goldsrcstudio

import android.app.Activity
import android.app.AlertDialog
import android.app.Dialog
import android.content.DialogInterface
import android.content.Intent
import android.content.pm.ActivityInfo
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Rect
import android.net.Uri
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.widget.ImageView
import android.widget.ListView
import android.widget.PopupWindow
import android.widget.GridView
import android.widget.BaseAdapter
import android.widget.ScrollView
import android.text.InputType
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import java.io.File
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min

private class StudioDialogBuilder(private val context: Activity) {
    private var title: CharSequence? = null
    private var message: CharSequence? = null
    private var customView: View? = null
    private var items: Array<out CharSequence>? = null
    private var itemListener: ((DialogInterface, Int) -> Unit)? = null
    private var positive: Pair<CharSequence, ((DialogInterface, Int) -> Unit)?>? = null
    private var negative: Pair<CharSequence, ((DialogInterface, Int) -> Unit)?>? = null
    private var neutral: Pair<CharSequence, ((DialogInterface, Int) -> Unit)?>? = null

    fun setTitle(value: CharSequence) = apply { title = value }
    fun setMessage(value: CharSequence) = apply { message = value }
    fun setView(value: View) = apply { customView = value }
    fun setItems(values: Array<out CharSequence>, listener: (DialogInterface, Int) -> Unit) =
        apply { items = values; itemListener = listener }
    fun setPositiveButton(value: CharSequence, listener: ((DialogInterface, Int) -> Unit)?) =
        apply { positive = value to listener }
    fun setNegativeButton(value: CharSequence, listener: ((DialogInterface, Int) -> Unit)?) =
        apply { negative = value to listener }
    fun setNeutralButton(value: CharSequence, listener: ((DialogInterface, Int) -> Unit)?) =
        apply { neutral = value to listener }

    fun show(): Dialog {
        val dialog = Dialog(context)
        val root = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(context.dp(14), context.dp(12), context.dp(14), context.dp(10))
            setBackgroundColor(Color.rgb(43, 47, 53))
        }
        title?.let {
            root.addView(TextView(context).apply {
                text = it
                textSize = 17f
                setTextColor(Color.WHITE)
                setPadding(context.dp(2), context.dp(2), context.dp(2), context.dp(10))
            })
        }
        message?.let {
            root.addView(TextView(context).apply {
                text = it
                textSize = 13f
                setTextColor(Color.rgb(205, 211, 220))
                setPadding(context.dp(2), 0, context.dp(2), context.dp(10))
            })
        }
        customView?.let {
            val parent = it.parent
            if (parent is ViewGroup) parent.removeView(it)
            root.addView(it, LinearLayout.LayoutParams(-1, -2))
        }
        items?.let { labels ->
            val list = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
            labels.forEachIndexed { index, label ->
                val row = TextView(context).apply {
                    text = label
                    textSize = 14f
                    setTextColor(Color.rgb(232, 235, 240))
                    gravity = Gravity.CENTER_VERTICAL
                    setPadding(context.dp(12), 0, context.dp(8), 0)
                    minHeight = context.dp(42)
                    isClickable = true
                    setOnClickListener {
                        itemListener?.invoke(dialog, index)
                        dialog.dismiss()
                    }
                }
                list.addView(row, LinearLayout.LayoutParams(-1, -2))
                if (index != labels.lastIndex) {
                    list.addView(View(context).apply {
                        setBackgroundColor(Color.rgb(68, 73, 81))
                    }, LinearLayout.LayoutParams(-1, context.dp(1)))
                }
            }
            val scroll = ScrollView(context).apply { addView(list) }
            root.addView(scroll, LinearLayout.LayoutParams(-1, context.dp(230)))
        }
        val actions = listOfNotNull(
            neutral?.let { Triple(it.first, it.second, 0) },
            negative?.let { Triple(it.first, it.second, 1) },
            positive?.let { Triple(it.first, it.second, 2) }
        )
        if (actions.isNotEmpty()) {
            val bar = LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.END or Gravity.CENTER_VERTICAL
                setPadding(0, context.dp(10), 0, 0)
            }
            actions.forEach { (label, callback, _) ->
                val button = TextView(context).apply {
                    text = label
                    textSize = 13f
                    gravity = Gravity.CENTER
                    setTextColor(Color.WHITE)
                    setPadding(context.dp(12), 0, context.dp(12), 0)
                    minHeight = context.dp(38)
                    setBackgroundColor(Color.rgb(62, 75, 90))
                    setOnClickListener {
                        callback?.invoke(dialog, 0)
                        dialog.dismiss()
                    }
                }
                bar.addView(button, LinearLayout.LayoutParams(-2, context.dp(38)).apply {
                    leftMargin = context.dp(5)
                })
            }
            root.addView(bar)
        }
        dialog.setContentView(root)
        dialog.setOnShowListener {
            dialog.window?.setBackgroundDrawableResource(android.R.color.transparent)
            dialog.window?.setLayout(
                (context.resources.displayMetrics.widthPixels * 0.86f).toInt(),
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        }
        dialog.show()
        dialog.window?.setLayout(
            (context.resources.displayMetrics.widthPixels * 0.86f).toInt(),
            ViewGroup.LayoutParams.WRAP_CONTENT
        )
        return dialog
    }
}

private fun android.content.Context.dp(value: Int): Int =
    (value * resources.displayMetrics.density).toInt()

private class Grid2DView(
    context: android.content.Context,
    private val horizontalAxis: Int,
    private val verticalAxis: Int,
    private val horizontalName: String,
    private val verticalName: String,
    private val viewIndex: Int,
    private val isBrushTool: () -> Boolean,
    private val isPanTool: () -> Boolean,
    private val isEntityTool: () -> Boolean,
    private val onPick: (Float, Float, Boolean) -> Unit,
    private val onSelectBox: (Int, Float, Float, Float, Float, Boolean) -> Unit,
    private val onPlaceEntity: (Int, Float, Float) -> Unit,
    private val onMoveSelected: (Int, Float, Float, Boolean) -> Unit,
    private val onMoveSelectedVertex: (Int, Float, Float, Float, Float, Float, Boolean) -> Unit,
    private val onCreateBrush: (Int, Float, Float, Float, Float) -> Unit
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
    private val vertexPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(255, 220, 115); style = Paint.Style.FILL }
    private val vertexBorderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(35, 38, 43); style = Paint.Style.STROKE; strokeWidth = 1.5f }
    private val brushPreviewPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(92, 170, 235)
        strokeWidth = 2f
        style = Paint.Style.STROKE
    }
    private var drawingBrush = false
    private var marqueeSelecting = false
    private var marqueeAdditive = false
    private val marqueeFill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color=Color.argb(42,90,165,235); style=Paint.Style.FILL }
    private val marqueeStroke = Paint(Paint.ANTI_ALIAS_FLAG).apply { color=Color.rgb(105,180,245); style=Paint.Style.STROKE; strokeWidth=1.5f }
    private var movingSelection = false
    private var selectionMoved = false
    private var panning = false
    private var movingVertex = false
    private var vertexMoved = false
    private var activeVertex = -1
    private var vertexWorldX = 0f
    private var vertexWorldY = 0f
    private var vertexWorldZ = 0f
    private var selectedVertices = FloatArray(0)
    private var selectedBrushBounds = FloatArray(0)
    private var lastWorldH = 0f
    private var lastWorldV = 0f
    private var downX = 0f
    private var downY = 0f
    private var brushStartH = 0f
    private var brushStartV = 0f
    private var brushCurrentH = 0f
    private var brushCurrentV = 0f
    private var zoom = 0.45f
    private var panX = 0f
    private var panY = 0f
    private var lastX = 0f
    private var lastY = 0f
    private var multiTouchGesture = false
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

    fun restoreCameraState(savedZoom: Float, savedPanX: Float, savedPanY: Float) {
        zoom = savedZoom.coerceIn(0.015f, 8.0f)
        panX = savedPanX
        panY = savedPanY
        invalidate()
    }

    fun cameraState(): FloatArray = floatArrayOf(zoom, panX, panY)

    fun setWireframe(data: FloatArray, fit: Boolean = true) {
        segments = data
        rebuildPath(segments, geometryPath)
        if (fit) fitGeometry()
        invalidate()
    }

    fun setSelectedWireframe(data: FloatArray) {
        selectedSegments = data
        rebuildPath(selectedSegments, selectedPath)
        if (data.isEmpty()) { selectedVertices = FloatArray(0); selectedBrushBounds = FloatArray(0) }
        invalidate()
    }

    fun setSelectedVertices(data: FloatArray) {
        selectedVertices = if (data.size >= 9 && data.size % 3 == 0) data else FloatArray(0)
        invalidate()
    }

    fun setSelectedBrushBounds(data: FloatArray) { selectedBrushBounds=data; invalidate() }


    private fun vertexScreen(index: Int): Pair<Float, Float> {
        val cx = width * 0.5f + panX
        val cy = height * 0.5f + panY
        val h = selectedVertices[index * 3 + horizontalAxis]
        val v = selectedVertices[index * 3 + verticalAxis]
        return Pair(cx + h * zoom, cy - v * zoom)
    }

    private fun hitVertex(x: Float, y: Float): Int {
        var best = -1
        var bestDistance = 18f * resources.displayMetrics.density
        for (i in 0 until selectedVertices.size / 3) {
            val p = vertexScreen(i)
            val dx = p.first - x
            val dy = p.second - y
            val distance = kotlin.math.sqrt(dx * dx + dy * dy)
            if (distance <= bestDistance) { best = i; bestDistance = distance }
        }
        return best
    }

    private fun insideSelectedBrush(x: Float, y: Float): Boolean {
        if (selectedBrushBounds.size >= 4 && selectedBrushBounds.size % 4 == 0) {
            val cx=width*0.5f+panX; val cy=height*0.5f+panY
            for (i in selectedBrushBounds.indices step 4) {
                val left=cx+selectedBrushBounds[i]*zoom; val right=cx+selectedBrushBounds[i+1]*zoom
                val top=cy-selectedBrushBounds[i+3]*zoom; val bottom=cy-selectedBrushBounds[i+2]*zoom
                if (x>=min(left,right)-8f && x<=max(left,right)+8f && y>=min(top,bottom)-8f && y<=max(top,bottom)+8f) return true
            }
        }
        if (selectedVertices.size < 9 || selectedVertices.size % 3 != 0) return false
        var inside = false
        val points = (0 until selectedVertices.size / 3).map { vertexScreen(it) }
        var j = points.lastIndex
        for (i in points.indices) {
            val a = points[i]
            val b = points[j]
            if (((a.second > y) != (b.second > y)) &&
                (x < (b.first - a.first) * (y - a.second) / (b.second - a.second + 1e-6f) + a.first))
                inside = !inside
            j = i
        }
        return inside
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
        if (selectedVertices.size >= 9 && selectedVertices.size % 3 == 0) {
            for (i in 0 until selectedVertices.size / 3) {
                val h = selectedVertices[i * 3 + horizontalAxis]
                val v = selectedVertices[i * 3 + verticalAxis]
                val radius = 6f / zoom.coerceAtLeast(0.08f)
                canvas.drawCircle(h, -v, radius, vertexPaint)
                canvas.drawCircle(h, -v, radius, vertexBorderPaint)
            }
        }
        if (drawingBrush) {
            val left = min(brushStartH, brushCurrentH)
            val right = max(brushStartH, brushCurrentH)
            val top = -max(brushStartV, brushCurrentV)
            val bottom = -min(brushStartV, brushCurrentV)
            canvas.drawRect(left, top, right, bottom, brushPreviewPaint)
        }
        canvas.restoreToCount(save)

        if (marqueeSelecting) {
            canvas.drawRect(min(downX,lastX),min(downY,lastY),max(downX,lastX),max(downY,lastY),marqueeFill)
            canvas.drawRect(min(downX,lastX),min(downY,lastY),max(downX,lastX),max(downY,lastY),marqueeStroke)
        }
        canvas.drawText("$horizontalName / $verticalName", 10f, height - 10f, textPaint)
        canvas.drawRect(Rect(0, 0, width, height), borderPaint)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        scaleDetector.onTouchEvent(event)
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                multiTouchGesture = false
                lastX = event.x
                lastY = event.y
                downX = event.x
                downY = event.y
                selectionMoved = false
                marqueeSelecting = false
                marqueeAdditive = (event.metaState and android.view.KeyEvent.META_SHIFT_ON) != 0 || (event.metaState and android.view.KeyEvent.META_CTRL_ON) != 0
                vertexMoved = false
                activeVertex = -1
                movingVertex = false
                val selectionMode = !isBrushTool() && !isPanTool() && !isEntityTool()
                if (selectionMode) {
                    activeVertex = hitVertex(event.x, event.y)
                    if (activeVertex >= 0) {
                        movingVertex = true
                        vertexWorldX = selectedVertices[activeVertex * 3]
                        vertexWorldY = selectedVertices[activeVertex * 3 + 1]
                        vertexWorldZ = selectedVertices[activeVertex * 3 + 2]
                    } else {
                        movingSelection = insideSelectedBrush(event.x, event.y)
                        panning = false
                        val cx = width * 0.5f + panX
                        val cy = height * 0.5f + panY
                        lastWorldH = snapWorld((event.x - cx) / zoom)
                        lastWorldV = snapWorld((cy - event.y) / zoom)
                    }
                } else {
                    movingSelection = false
                    panning = isPanTool()
                    if (isEntityTool()) panning = false
                }
                if (isBrushTool()) {
                    val cx = width * 0.5f + panX
                    val cy = height * 0.5f + panY
                    brushStartH = snapWorld((event.x - cx) / zoom)
                    brushStartV = snapWorld((cy - event.y) / zoom)
                    brushCurrentH = brushStartH
                    brushCurrentV = brushStartV
                    drawingBrush = true
                    invalidate()
                }
                return true
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                multiTouchGesture = true
                drawingBrush = false
                invalidate()
                return true
            }
            MotionEvent.ACTION_MOVE -> {
                if (event.pointerCount == 1 && !scaleDetector.isInProgress) {
                    if (drawingBrush && isBrushTool()) {
                        val cx = width * 0.5f + panX
                        val cy = height * 0.5f + panY
                        brushCurrentH = snapWorld((event.x - cx) / zoom)
                        brushCurrentV = snapWorld((cy - event.y) / zoom)
                        invalidate()
                    } else if (movingVertex) {
                        val distance = kotlin.math.sqrt((event.x - downX) * (event.x - downX) + (event.y - downY) * (event.y - downY))
                        if (distance >= 3f) {
                            val cx = width * 0.5f + panX
                            val cy = height * 0.5f + panY
                            val h = snapWorld((event.x - cx) / zoom)
                            val v = snapWorld((cy - event.y) / zoom)
                            val oldH = if (viewIndex == 2) vertexWorldY else vertexWorldX
                            val oldV = if (viewIndex == 0) vertexWorldY else vertexWorldZ
                            val dh = h - oldH
                            val dv = v - oldV
                            if (dh != 0f || dv != 0f) {
                                onMoveSelectedVertex(viewIndex, vertexWorldX, vertexWorldY, vertexWorldZ, dh, dv, !vertexMoved)
                                vertexMoved = true
                                if (viewIndex == 0) { vertexWorldX += dh; vertexWorldY += dv }
                                else if (viewIndex == 1) { vertexWorldX += dh; vertexWorldZ += dv }
                                else { vertexWorldY += dh; vertexWorldZ += dv }
                            }
                        }
                    } else if (!isBrushTool() && !isPanTool() && !isEntityTool() && !movingSelection) {
                        if (kotlin.math.abs(event.x-downX)+kotlin.math.abs(event.y-downY)>=8f) { marqueeSelecting=true; invalidate() }
                    } else if (panning || isPanTool()) {
                        panX += event.x - lastX
                        panY += event.y - lastY
                        invalidate()
                    } else if (isEntityTool()) {
                        // Entity placement is a tap action; dragging does not pan or place.
                    } else if (movingSelection) {
                        val distance = kotlin.math.sqrt((event.x - downX) * (event.x - downX) + (event.y - downY) * (event.y - downY))
                        if (distance >= 8f) {
                            val cx = width * 0.5f + panX
                            val cy = height * 0.5f + panY
                            val worldH = snapWorld((event.x - cx) / zoom)
                            val worldV = snapWorld((cy - event.y) / zoom)
                            val deltaH = worldH - lastWorldH
                            val deltaV = worldV - lastWorldV
                            if (deltaH != 0f || deltaV != 0f) {
                                val beginMove = !selectionMoved
                                selectionMoved = true
                                onMoveSelected(viewIndex, deltaH, deltaV, beginMove)
                            }
                            lastWorldH = worldH
                            lastWorldV = worldV
                        }
                    }
                    lastX = event.x
                    lastY = event.y
                }
                return true
            }
            MotionEvent.ACTION_POINTER_UP -> {
                val remainingIndex = if (event.actionIndex == 0) 1 else 0
                if (remainingIndex < event.pointerCount) {
                    lastX = event.getX(remainingIndex)
                    lastY = event.getY(remainingIndex)
                }
                return true
            }
            MotionEvent.ACTION_UP -> {
                if (!multiTouchGesture && !scaleDetector.isInProgress) {
                    if (drawingBrush && isBrushTool()) {
                        val cx = width * 0.5f + panX
                        val cy = height * 0.5f + panY
                        brushCurrentH = snapWorld((event.x - cx) / zoom)
                        brushCurrentV = snapWorld((cy - event.y) / zoom)
                        val h0 = brushStartH
                        val v0 = brushStartV
                        val h1 = brushCurrentH
                        val v1 = brushCurrentV
                        drawingBrush = false
                        invalidate()
                        if (kotlin.math.abs(h1 - h0) >= 8f && kotlin.math.abs(v1 - v0) >= 8f)
                            onCreateBrush(viewIndex, h0, v0, h1, v1)
                    } else if (!isBrushTool() && !isPanTool() && !isEntityTool() && !movingVertex && !selectionMoved && (!movingSelection || marqueeAdditive)) {
                        val cx=width*0.5f+panX; val cy=height*0.5f+panY
                        val endH=snapWorld((event.x-cx)/zoom); val endV=snapWorld((cy-event.y)/zoom)
                        if (marqueeSelecting) onSelectBox(viewIndex,lastWorldH,lastWorldV,endH,endV,marqueeAdditive)
                        else onPick(lastWorldH,lastWorldV,marqueeAdditive)
                    } else if (isEntityTool() && !movingSelection) {
                        val distance = kotlin.math.sqrt((event.x - downX) * (event.x - downX) + (event.y - downY) * (event.y - downY))
                        if (distance < 8f) {
                            val cx = width * 0.5f + panX
                            val cy = height * 0.5f + panY
                            onPlaceEntity(viewIndex, snapWorld((event.x - cx) / zoom), snapWorld((cy - event.y) / zoom))
                        }
                    }
                }
                drawingBrush = false
                marqueeSelecting = false
                movingSelection = false
                panning = false
                movingVertex = false
                activeVertex = -1
                multiTouchGesture = false
                invalidate()
                performClick()
                return true
            }
            MotionEvent.ACTION_CANCEL -> {
                drawingBrush = false
                marqueeSelecting = false
                movingSelection = false
                panning = false
                movingVertex = false
                activeVertex = -1
                multiTouchGesture = false
                invalidate()
                return true
            }
        }
        return true
    }

    private fun snapWorld(value: Float): Float = kotlin.math.round(value / 16f) * 16f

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
    private val handlePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(70, 77, 86); style = Paint.Style.FILL }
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
        val radius=9f*density
        canvas.drawLine(x,0f,x,height.toFloat(),dividerPaint)
        canvas.drawLine(0f,y,width.toFloat(),y,dividerPaint)
        canvas.drawRect(x-radius,y-radius,x+radius,y+radius,handlePaint)
        canvas.drawRect(x-radius,y-radius,x+radius,y+radius,borderPaint)
        val arm=4f*density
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
    private var activeTool = 0
    private var previousX = 0f
    private var previousY = 0f
    private var cameraMultiTouchGesture = false
    private var cameraDragMoved = false
    private var cameraDownX = 0f
    private var cameraDownY = 0f
    private val wadFiles = ArrayList<ByteArray>()
    private val wadFileNames = ArrayList<String>()
    private var loadedMapBytes: ByteArray? = null
    private var loadedBspBytes: ByteArray? = null
    private var loadedWadSnapshot: Array<ByteArray> = emptyArray()
    private val requestMap = 1001
    private val requestWad = 1002
    private val requestBsp = 1003
    private var currentMapFileName: String? = null
    private lateinit var cameraScaleDetector: ScaleGestureDetector
    private var showTransparentEntities = true
    private val recoveryFile by lazy { File(filesDir, "autosave/recovery.map") }
    private val recoveryMeta by lazy { getSharedPreferences("workspace_recovery", MODE_PRIVATE) }
    private val autosaveHandler = Handler(Looper.getMainLooper())
    private var autosaveInFlight = false
    private val autosaveTask = object : Runnable {
        override fun run() {
            if (currentMapFileName != null && loadedBspBytes == null) saveRecoverySnapshot()
            autosaveHandler.postDelayed(this, 15_000L)
        }
    }

    external fun nativeInitialize(): String?
    external fun nativeResize(width: Int, height: Int)
    external fun nativeDraw()
    external fun nativeRotate(dx: Float, dy: Float)
    external fun nativeNewMap(): String?
    external fun nativeLoadMap(mapBytes: ByteArray, wadBytes: Array<ByteArray>): String?
    external fun nativeLoadBsp(bspBytes: ByteArray, wadBytes: Array<ByteArray>): String?
    external fun nativeMountWads(wadBytes: Array<ByteArray>): String?
    external fun nativeGetTextureNames(): String?
    external fun nativeGetTextureSources(): String?
    external fun nativeGetTexturePreviewFromArchive(name: String, archiveIndex: Int): IntArray?
    external fun nativeGetTexturePreview(name: String): IntArray?
    external fun nativeApplyTextureToSelectedFace(name: String): String?
    external fun nativeSetSelectedFaceSpecial(texture: String): String?
    external fun nativeCreateSkybox(size: Float, skyName: String): String?
    external fun nativeCreateBrush(x: Float, y: Float, z: Float, size: Float): String?
    external fun nativeCreateBrushFromDrag(view: Int, h0: Float, v0: Float, h1: Float, v1: Float): String?
    external fun nativeMoveSelectedBrush(view: Int, deltaH: Float, deltaV: Float, begin: Boolean): String?
    external fun nativeGetSelectedBrushVertices(view: Int): FloatArray
    external fun nativeMoveSelectedBrushVertex(view: Int, vertexX: Float, vertexY: Float, vertexZ: Float, deltaH: Float, deltaV: Float, begin: Boolean): String?
    external fun nativeScaleSelectedBrush(scaleX: Float, scaleY: Float, scaleZ: Float): String?
    external fun nativeRotateSelectedBrush(degrees: Float): String?
    external fun nativeCreateEntity(classname: String, x: Float, y: Float, z: Float): String?
    external fun nativeSetSelectedEntityProperty(key: String, value: String): String?
    external fun nativeGetEntityList(): String?
    external fun nativeSelectEntity(index: Int): String?
    external fun nativeDeleteSelection(): String?
    external fun nativeCopySelection(): Int
    external fun nativePasteSelection(): Int
    external fun nativeDuplicateSelection(): Int
    external fun nativeUndo(): String?
    external fun nativeRedo(): String?
    external fun nativeSerializeMap(): String?
    external fun nativeValidateMap(): String?
    external fun nativeZoom(factor: Float)
    external fun nativeSetShowTransparentEntities(show: Boolean)
    external fun nativeGetWireframe(): FloatArray
    external fun nativePickOrthographic(view: Int, worldH: Float, worldV: Float, additive: Boolean): Long
    external fun nativeSelectOrthographicBox(view: Int, h0: Float, v0: Float, h1: Float, v1: Float, additive: Boolean): Int
    external fun nativePick3D(x: Float, y: Float, additive: Boolean): Long
    external fun nativeGetSelectedWireframe(): FloatArray
    external fun nativeGetSelectedBrushBounds(view: Int): FloatArray
    external fun nativeRelease()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE
        restoreRecoverySnapshot()
        window.statusBarColor = Color.rgb(35, 38, 43)
        window.navigationBarColor = Color.rgb(28, 30, 34)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.rgb(38, 41, 46))
        }
        root.addView(buildToolbar(), LinearLayout.LayoutParams(-1, dp(66)))

        val workspace = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(dp(3), dp(3), dp(3), dp(3))
        }
        toolPanel = buildToolStrip()
        workspace.addView(toolPanel, LinearLayout.LayoutParams(dp(46), -1))
        val viewportGrid = QuadViewportLayout(this)

        topView = Grid2DView(this, 0, 1, "X", "Y", 0, { activeTool == 3 }, { activeTool == 1 }, { activeTool == 2 },
            { h, v, add -> pickBrush(0, h, v, add) }, { view, h0, v0, h1, v1, add -> selectBrushesInBox(view,h0,v0,h1,v1,add) }, { view, h, v -> createEntityAt(view, h, v) },
            { view, dh, dv, begin -> moveSelectedBrush(view, dh, dv, begin) },
            { view, x, y, z, dh, dv, begin -> moveSelectedBrushVertex(view, x, y, z, dh, dv, begin) },
            { view, h0, v0, h1, v1 -> createBrushFromDrag(view, h0, v0, h1, v1) })
        frontView = Grid2DView(this, 0, 2, "X", "Z", 1, { activeTool == 3 }, { activeTool == 1 }, { activeTool == 2 },
            { h, v, add -> pickBrush(1, h, v, add) }, { view, h0, v0, h1, v1, add -> selectBrushesInBox(view,h0,v0,h1,v1,add) }, { view, h, v -> createEntityAt(view, h, v) },
            { view, dh, dv, begin -> moveSelectedBrush(view, dh, dv, begin) },
            { view, x, y, z, dh, dv, begin -> moveSelectedBrushVertex(view, x, y, z, dh, dv, begin) },
            { view, h0, v0, h1, v1 -> createBrushFromDrag(view, h0, v0, h1, v1) })
        sideView = Grid2DView(this, 1, 2, "Y", "Z", 2, { activeTool == 3 }, { activeTool == 1 }, { activeTool == 2 },
            { h, v, add -> pickBrush(2, h, v, add) }, { view, h0, v0, h1, v1, add -> selectBrushesInBox(view,h0,v0,h1,v1,add) }, { view, h, v -> createEntityAt(view, h, v) },
            { view, dh, dv, begin -> moveSelectedBrush(view, dh, dv, begin) },
            { view, x, y, z, dh, dv, begin -> moveSelectedBrushVertex(view, x, y, z, dh, dv, begin) },
            { view, h0, v0, h1, v1 -> createBrushFromDrag(view, h0, v0, h1, v1) })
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
                        cameraMultiTouchGesture = false
                        cameraDragMoved = false
                        cameraDownX = event.x; cameraDownY = event.y
                        previousX = event.x
                        previousY = event.y
                        return true
                    }
                    MotionEvent.ACTION_POINTER_DOWN -> {
                        cameraMultiTouchGesture = true
                        return true
                    }
                    MotionEvent.ACTION_MOVE -> {
                        if (!cameraMultiTouchGesture && !cameraScaleDetector.isInProgress &&
                            event.pointerCount == 1) {
                            val dx = event.x - previousX
                            val dy = event.y - previousY
                            if (kotlin.math.abs(event.x-cameraDownX)+kotlin.math.abs(event.y-cameraDownY)>8f) cameraDragMoved=true
                            if (cameraDragMoved) queueEvent { nativeRotate(dx, dy); requestRender() }
                            previousX = event.x
                            previousY = event.y
                        }
                        return true
                    }
                    MotionEvent.ACTION_POINTER_UP -> {
                        val remainingIndex = if (event.actionIndex == 0) 1 else 0
                        if (remainingIndex < event.pointerCount) {
                            previousX = event.getX(remainingIndex)
                            previousY = event.getY(remainingIndex)
                        }
                        return true
                    }
                    MotionEvent.ACTION_UP -> {
                        if (activeTool == 0 && !cameraMultiTouchGesture && !cameraDragMoved) {
                            val additive=(event.metaState and android.view.KeyEvent.META_SHIFT_ON) != 0 || (event.metaState and android.view.KeyEvent.META_CTRL_ON) != 0
                            val pickX=event.x
                            val pickY=event.y
                            queueEvent {
                                val selected=nativePick3D(pickX,pickY,additive)
                                surface.requestRender()
                                val outline=nativeGetSelectedWireframe()
                                val tv=nativeGetSelectedBrushVertices(0)
                                val fv=nativeGetSelectedBrushVertices(1)
                                val sv=nativeGetSelectedBrushVertices(2)
                                val tb=nativeGetSelectedBrushBounds(0); val fb=nativeGetSelectedBrushBounds(1); val sb=nativeGetSelectedBrushBounds(2)
                                runOnUiThread {
                                    topView.setSelectedWireframe(outline); frontView.setSelectedWireframe(outline); sideView.setSelectedWireframe(outline)
                                    topView.setSelectedVertices(tv); frontView.setSelectedVertices(fv); sideView.setSelectedVertices(sv)
                                    topView.setSelectedBrushBounds(tb); frontView.setSelectedBrushBounds(fb); sideView.setSelectedBrushBounds(sb)
                                    status.text=if(selected<0L) "未选中实体块" else "已从 3D 视图选择实体块"
                                }
                            }
                        }
                        cameraMultiTouchGesture=false
                        return true
                    }
                    MotionEvent.ACTION_CANCEL -> { cameraMultiTouchGesture=false; return true }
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
                        savedBsp != null -> nativeLoadBsp(savedBsp, loadedWadSnapshot)
                        savedMap != null -> nativeLoadMap(savedMap, loadedWadSnapshot)
                        else -> null
                    }
                    if (restoreError == null && (savedBsp != null || savedMap != null)) {
                        surface.requestRender()
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe) }
                    } else if (restoreError != null) runOnUiThread { status.text = "恢复失败：${localizeMessage(restoreError)}" }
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

        viewportGrid.addView(createPane("顶视图（X/Y）", topView))
        viewportGrid.addView(createPane("三维视图", surface))
        viewportGrid.addView(createPane("前视图（X/Z）", frontView))
        viewportGrid.addView(createPane("侧视图（Y/Z）", sideView))
        workspace.addView(viewportGrid, LinearLayout.LayoutParams(0, -1, 1f))
        root.addView(workspace, LinearLayout.LayoutParams(-1, 0, 1f))

        status = TextView(this).apply {
            text = "就绪  |  GoldSrc 地图编辑器  |  三维视图：拖动转向 · 双指捏合：前进/后退"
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
        val container = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.rgb(48, 52, 58))
        }
        val menuBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(5), 0, dp(5), 0)
            setBackgroundColor(Color.rgb(38, 41, 46))
        }
        addToolbarMenu(menuBar, "文件", listOf(
            "新建 MAP" to { createNewMap() },
            "打开已保存的 MAP" to { showMapLibrary() },
            "从设备导入 MAP" to { chooseMap() },
            "打开 BSP" to { chooseBsp() },
            "添加 WAD 贴图包" to { chooseWads() },
            "保存 MAP" to { saveMap() },
            "另存为 MAP" to { saveMapAs() }
        ))
        addToolbarMenu(menuBar, "编辑", listOf(
            "撤销" to { runHistoryCommand(true) },
            "重做" to { runHistoryCommand(false) },
            "复制所选实体块" to { copySelection() },
            "粘贴实体块" to { pasteSelection() },
            "重复所选实体块" to { duplicateSelection() },
            "删除所选对象" to { deleteSelection() }
        ))
        addToolbarMenu(menuBar, "视图", listOf(
            "适配二维视图" to {
                topView.setWireframe(nativeWireframeCache)
                frontView.setWireframe(nativeWireframeCache)
                sideView.setWireframe(nativeWireframeCache)
            },
            "切换透明实体显示" to {
                showTransparentEntities = !showTransparentEntities
                surface.queueEvent {
                    nativeSetShowTransparentEntities(showTransparentEntities)
                    surface.requestRender()
                }
                status.text = if (showTransparentEntities) "透明实体已显示。" else "透明实体已隐藏。"
            }
        ))
        addToolbarMenu(menuBar, "工具", listOf(
            "创建实体块" to { createBrush() },
            "创建点实体" to { createEntityDialog() },
            "实体列表" to { showEntityList() },
            "编辑属性" to { editSelectedProperty() },
            "检查地图" to { showMapValidation() },
            "纹理浏览器 / 应用到选中面" to { showTextureBrowser() },
            "剔除选中面（NULL）" to { applySpecialFaceTexture("NULL", "已将选中面设为 NULL 剔除面。") },
            "将选中面设为天空" to { applySpecialFaceTexture("sky", "已将选中面设为天空面。") },
            "快速添加天空盒" to { showCreateSkyboxDialog() }
        ))
        container.addView(menuBar, LinearLayout.LayoutParams(-1, dp(28)))

        val scroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
            setBackgroundColor(Color.rgb(54, 58, 64))
        }
        val bar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(4), dp(2), dp(4), dp(2))
            setBackgroundColor(Color.rgb(54, 58, 64))
        }
        addToolbarButton(bar, "新建") { createNewMap() }
        addToolbarButton(bar, "WAD") { chooseWads() }
        addToolbarButton(bar, "适配") {
            topView.setWireframe(nativeWireframeCache)
            frontView.setWireframe(nativeWireframeCache)
            sideView.setWireframe(nativeWireframeCache)
        }
        addToolbarSeparator(bar)
        addToolbarButton(bar, "实体块") { createBrush() }
        addToolbarButton(bar, "实体") { createEntityDialog() }
        addToolbarButton(bar, "列表") { showEntityList() }
        addToolbarButton(bar, "属性") { editSelectedProperty() }
        addToolbarButton(bar, "缩放") { scaleSelectedBrushDialog() }
        addToolbarButton(bar, "旋转") { rotateSelectedBrushDialog() }
        addToolbarSeparator(bar)
        addToolbarButton(bar, "复制") { copySelection() }
        addToolbarButton(bar, "粘贴") { pasteSelection() }
        addToolbarButton(bar, "重复") { duplicateSelection() }
        addToolbarButton(bar, "删除") { deleteSelection() }
        addToolbarButton(bar, "撤销") { runHistoryCommand(true) }
        addToolbarButton(bar, "重做") { runHistoryCommand(false) }
        addToolbarSeparator(bar)
        addToolbarButton(bar, "保存") { saveMap() }
        addToolbarButton(bar, if (showTransparentEntities) "透显：开" else "透显：关") {
            showTransparentEntities = !showTransparentEntities
            surface.queueEvent {
                nativeSetShowTransparentEntities(showTransparentEntities)
                surface.requestRender()
            }
            status.text = if (showTransparentEntities) "透明实体已显示。" else "透明实体已隐藏。"
        }
        scroll.addView(bar, ViewGroup.LayoutParams(-2, -1))
        container.addView(scroll, LinearLayout.LayoutParams(-1, dp(38)))
        return container
    }

    private var activeToolbarPopup: PopupWindow? = null

    private fun addToolbarMenu(
        parent: LinearLayout,
        label: String,
        items: List<Pair<String, () -> Unit>>
    ) {
        val item = TextView(this).apply {
            text = label
            gravity = Gravity.CENTER
            textSize = 12f
            setTextColor(Color.rgb(230, 233, 238))
            setPadding(dp(12), 0, dp(12), 0)
            isClickable = true
            isFocusable = true
            setOnClickListener { anchor ->
                if (activeToolbarPopup?.isShowing == true) {
                    val sameMenu = (anchor.tag as? String) == label
                    activeToolbarPopup?.dismiss()
                    if (sameMenu) return@setOnClickListener
                }
                anchor.tag = label
                val menu = LinearLayout(this@MainActivity).apply {
                    orientation = LinearLayout.VERTICAL
                    setPadding(dp(5), dp(5), dp(5), dp(5))
                    background = android.graphics.drawable.GradientDrawable().apply {
                        setColor(Color.rgb(43, 47, 53))
                        cornerRadius = dp(5).toFloat()
                        setStroke(dp(1), Color.rgb(83, 89, 98))
                    }
                    elevation = dp(10).toFloat()
                }
                items.forEachIndexed { index, entry ->
                    val row = TextView(this@MainActivity).apply {
                        text = entry.first
                        gravity = Gravity.CENTER_VERTICAL
                        textSize = 12f
                        setTextColor(Color.rgb(232, 235, 240))
                        setPadding(dp(12), 0, dp(18), 0)
                        minWidth = dp(190)
                        minHeight = 0
                        minimumHeight = 0
                        isClickable = true
                        isFocusable = true
                        setBackgroundColor(Color.TRANSPARENT)
                        setOnClickListener {
                            activeToolbarPopup?.dismiss()
                            activeToolbarPopup = null
                            anchor.tag = null
                            entry.second()
                        }
                        setOnTouchListener { view, event ->
                            if (event.action == MotionEvent.ACTION_DOWN) {
                                view.setBackgroundColor(Color.rgb(68, 76, 87))
                            } else if (event.action == MotionEvent.ACTION_UP || event.action == MotionEvent.ACTION_CANCEL) {
                                view.setBackgroundColor(Color.TRANSPARENT)
                            }
                            false
                        }
                    }
                    menu.addView(row, LinearLayout.LayoutParams(-1, dp(26)))
                    if (index != items.lastIndex) {
                        menu.addView(View(this@MainActivity).apply {
                            setBackgroundColor(Color.rgb(65, 70, 78))
                        }, LinearLayout.LayoutParams(-1, dp(1)).apply {
                            leftMargin = dp(8)
                            rightMargin = dp(8)
                        })
                    }
                }
                val popup = PopupWindow(
                    menu,
                    dp(220),
                    ViewGroup.LayoutParams.WRAP_CONTENT,
                    true
                ).apply {
                    setBackgroundDrawable(android.graphics.drawable.ColorDrawable(Color.TRANSPARENT))
                    isOutsideTouchable = true
                    elevation = dp(12).toFloat()
                    setOnDismissListener {
                        if (activeToolbarPopup === this) activeToolbarPopup = null
                        anchor.tag = null
                    }
                }
                activeToolbarPopup = popup
                popup.showAsDropDown(anchor, 0, 0, Gravity.START)
            }
        }
        parent.addView(item, LinearLayout.LayoutParams(-2, -1))
    }

    private fun addToolbarSeparator(parent: LinearLayout) {
        val separator = View(this).apply { setBackgroundColor(Color.rgb(95, 100, 108)) }
        parent.addView(separator, LinearLayout.LayoutParams(dp(1), dp(22)).apply {
            setMargins(dp(3), 0, dp(3), 0)
        })
    }

    private var nativeWireframeCache = FloatArray(0)

    private fun addToolbarButton(parent: LinearLayout, label: String, action: () -> Unit) {
        val button = TextView(this).apply {
            text = label
            gravity = Gravity.CENTER
            textSize = 10f
            setTextColor(Color.rgb(226, 230, 236))
            setPadding(dp(8), 0, dp(8), 0)
            minWidth = dp(38)
            isClickable = true
            setBackgroundColor(Color.rgb(66, 71, 79))
            setOnClickListener { action() }
        }
        parent.addView(button, LinearLayout.LayoutParams(-2, dp(30)).apply {
            setMargins(dp(2), 0, dp(2), 0)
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
        val toolScroll = ScrollView(this).apply {
            isFillViewport = false
            isVerticalScrollBarEnabled = true
            overScrollMode = View.OVER_SCROLL_IF_CONTENT_SCROLLS
            clipToPadding = false
            setPadding(0, 0, dp(2), dp(2))
        }
        toolButtons = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val tools = listOf("选择", "相机", "实体", "实体块", "贴图")
        tools.forEachIndexed { index, label ->
            val button = TextView(this).apply {
                text = label
                gravity = Gravity.CENTER
                textSize = 10f
                setTextColor(if (index == activeTool) Color.WHITE else Color.rgb(190, 196, 204))
                setBackgroundColor(if (index == activeTool) Color.rgb(83, 91, 101) else Color.rgb(58, 62, 69))
                isClickable = true
                setOnClickListener {
                    activeTool = index
                    for (i in 0 until toolButtons.childCount) {
                        val selected = i == activeTool
                        toolButtons.getChildAt(i).setBackgroundColor(
                            if (selected) Color.rgb(83, 91, 101) else Color.rgb(58, 62, 69))
                        (toolButtons.getChildAt(i) as TextView).setTextColor(
                            if (selected) Color.WHITE else Color.rgb(190, 196, 204))
                    }
                    if (activeTool == 4) {
                        status.text = "贴图工具：选择纹理后应用到当前选中的 MAP 表面。"
                        showTextureBrowser()
                    } else {
                        status.text = when (activeTool) {
                            3 -> "实体块工具：在任意二维视图中拖动矩形创建实体块（16 单位网格吸附）。"
                            2 -> "实体工具：点击二维视图放置实体，默认 classname 为 info_player_start。"
                            1 -> "视图移动工具：拖动二维视图以平移工作区。"
                            else -> "选择工具：点击实体块选中，拖动选中实体块即可移动。"
                        }
                    }
                }
            }
            toolButtons.addView(button, LinearLayout.LayoutParams(-1, dp(42)).apply { bottomMargin = dp(3) })
        }
        toolScroll.addView(toolButtons, ViewGroup.LayoutParams(-1, -2))
        strip.addView(toolScroll, LinearLayout.LayoutParams(-1, 0, 1f))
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


    private fun createBrushFromDrag(view: Int, h0: Float, v0: Float, h1: Float, v1: Float) {
        if (loadedBspBytes != null) {
            showMessage("BSP 导入为只读内容，请新建或打开 MAP 后再创建实体块。")
            return
        }
        surface.queueEvent {
            val error = nativeCreateBrushFromDrag(view, h0, v0, h1, v1)
            if (error == null) surface.requestRender()
            if (error == null) {
                val wireframe = nativeGetWireframe()
                runOnUiThread {
                    setMapWireframe(wireframe)
                    status.text = "已通过二维拖动创建实体块（16 单位网格吸附，厚度 128）。"
                }
            } else runOnUiThread { showMessage(error) }
        }
    }

    private fun createBrush() {
        val input = EditText(this).apply {
            setText("128 0 0 0")
            hint = "边长 中心X 中心Y 中心Z"
            inputType = InputType.TYPE_CLASS_TEXT
        }
        StudioDialogBuilder(this).setTitle("创建实体块")
            .setMessage("输入边长和中心坐标：边长 X Y Z")
            .setView(input).setNegativeButton("取消", null)
            .setPositiveButton("创建") { _, _ ->
                val values = input.text.toString().trim().split(Regex("\\s+")).mapNotNull { it.toFloatOrNull() }
                if (values.size != 4 || values[0] < 8f || values[0] > 8192f) {
                    showMessage("请输入四个数字；边长必须在 8 到 8192 之间。")
                    return@setPositiveButton
                }
                surface.queueEvent {
                    val error = nativeCreateBrush(values[1], values[2], values[3], values[0])
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe); status.text = "已创建边长为 ${values[0]} 的实体块。" }
                    } else runOnUiThread { showMessage(error) }
                }
            }.show()
    }

    private fun createEntityDialog() {
        val classnameInput = EditText(this).apply { setText("info_player_start"); inputType = InputType.TYPE_CLASS_TEXT }
        val originInput = EditText(this).apply { setText("0 0 0"); hint = "原点 X Y Z" }
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(8), dp(20), 0)
            addView(classnameInput)
            addView(originInput)
        }
        AlertDialog.Builder(this).setTitle("创建点实体")
            .setMessage("GoldSrc 实体类名和世界坐标")
            .setView(panel).setNegativeButton("取消", null)
            .setPositiveButton("创建") { _, _ ->
                val classname = classnameInput.text.toString().trim()
                val origin = originInput.text.toString().trim().split(Regex("\\s+")).mapNotNull { it.toFloatOrNull() }
                if (classname.isEmpty() || origin.size != 3) {
                    showMessage("请输入实体类名和三个数字形式的原点坐标。")
                    return@setPositiveButton
                }
                surface.queueEvent {
                    val error = nativeCreateEntity(classname, origin[0], origin[1], origin[2])
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe); status.text = "已创建实体：$classname" }
                    } else runOnUiThread { showMessage(error) }
                }
            }.show()
    }


    private fun showEntityList() {
        surface.queueEvent {
            val raw = nativeGetEntityList().orEmpty()
            val rows = raw.lines().filter { it.isNotBlank() }
            runOnUiThread {
                if (rows.isEmpty()) { showMessage("当前没有可用的 MAP 实体，请先打开 MAP 文件。"); return@runOnUiThread }
                AlertDialog.Builder(this)
                    .setTitle("实体列表")
                    .setItems(rows.toTypedArray()) { _, which ->
                        surface.queueEvent {
                            val error = nativeSelectEntity(which)
                            val outline = if (error == null) nativeGetSelectedWireframe() else FloatArray(0)
                            val topVertices = if (error == null) nativeGetSelectedBrushVertices(0) else FloatArray(0)
                            val frontVertices = if (error == null) nativeGetSelectedBrushVertices(1) else FloatArray(0)
                            val sideVertices = if (error == null) nativeGetSelectedBrushVertices(2) else FloatArray(0)
                            runOnUiThread {
                                topView.setSelectedWireframe(outline)
                                frontView.setSelectedWireframe(outline)
                                sideView.setSelectedWireframe(outline)
                                topView.setSelectedVertices(topVertices)
                                frontView.setSelectedVertices(frontVertices)
                                sideView.setSelectedVertices(sideVertices)
                                if (error == null) status.text = "已选择实体 $which"
                                else showMessage(error)
                            }
                        }
                    }.setNegativeButton("关闭", null).show()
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
                    status.text = if (undo) "已撤销。" else "已重做。"
                }
            } else runOnUiThread { showMessage(error) }
        }
    }


    private fun refreshSelectionFromNative(message: String) {
        surface.queueEvent {
            val outline=nativeGetSelectedWireframe()
            val tv=nativeGetSelectedBrushVertices(0)
            val fv=nativeGetSelectedBrushVertices(1)
            val sv=nativeGetSelectedBrushVertices(2)
            val wire=nativeGetWireframe()
            runOnUiThread {
                nativeWireframeCache=wire
                setMapWireframe(wire)
                topView.setSelectedWireframe(outline); frontView.setSelectedWireframe(outline); sideView.setSelectedWireframe(outline)
                topView.setSelectedVertices(tv); frontView.setSelectedVertices(fv); sideView.setSelectedVertices(sv)
                status.text=message
            }
        }
    }

    private fun copySelection() {
        surface.queueEvent {
            val count=nativeCopySelection()
            runOnUiThread { status.text=if(count>0) "已复制 $count 个实体块。" else "没有可复制的实体块。" }
        }
    }

    private fun pasteSelection() {
        if (loadedBspBytes != null) { showMessage("BSP 导入内容为只读。"); return }
        surface.queueEvent {
            val count=nativePasteSelection()
            if (count>0) surface.requestRender()
            if (count>0) {
                val wire=nativeGetWireframe(); val outline=nativeGetSelectedWireframe()
                val tv=nativeGetSelectedBrushVertices(0); val fv=nativeGetSelectedBrushVertices(1); val sv=nativeGetSelectedBrushVertices(2)
                val tb=nativeGetSelectedBrushBounds(0); val fb=nativeGetSelectedBrushBounds(1); val sb=nativeGetSelectedBrushBounds(2)
                runOnUiThread {
                    nativeWireframeCache=wire; setMapWireframe(wire)
                    topView.setSelectedWireframe(outline); frontView.setSelectedWireframe(outline); sideView.setSelectedWireframe(outline)
                    topView.setSelectedVertices(tv); frontView.setSelectedVertices(fv); sideView.setSelectedVertices(sv)
                    topView.setSelectedBrushBounds(tb); frontView.setSelectedBrushBounds(fb); sideView.setSelectedBrushBounds(sb)
                    status.text="已粘贴 $count 个实体块。"
                }
            } else runOnUiThread { status.text="剪贴板为空，或粘贴失败。" }
        }
    }

    private fun duplicateSelection() {
        if (loadedBspBytes != null) { showMessage("BSP 导入内容为只读。"); return }
        surface.queueEvent {
            val count=nativeDuplicateSelection()
            if (count>0) surface.requestRender()
            if (count>0) {
                val wire=nativeGetWireframe(); val outline=nativeGetSelectedWireframe()
                val tv=nativeGetSelectedBrushVertices(0); val fv=nativeGetSelectedBrushVertices(1); val sv=nativeGetSelectedBrushVertices(2)
                val tb=nativeGetSelectedBrushBounds(0); val fb=nativeGetSelectedBrushBounds(1); val sb=nativeGetSelectedBrushBounds(2)
                runOnUiThread {
                    nativeWireframeCache=wire; setMapWireframe(wire)
                    topView.setSelectedWireframe(outline); frontView.setSelectedWireframe(outline); sideView.setSelectedWireframe(outline)
                    topView.setSelectedVertices(tv); frontView.setSelectedVertices(fv); sideView.setSelectedVertices(sv)
                    topView.setSelectedBrushBounds(tb); frontView.setSelectedBrushBounds(fb); sideView.setSelectedBrushBounds(sb)
                    status.text="已重复 $count 个实体块，副本偏移 16 单位。"
                }
            } else runOnUiThread { status.text="请先选择可重复的实体块。" }
        }
    }

    private fun deleteSelection() {
        AlertDialog.Builder(this)
            .setTitle("删除所选对象？")
            .setMessage("所选实体块或实体将从 MAP 中移除。")
            .setNegativeButton("取消", null)
            .setPositiveButton("删除") { _, _ ->
                surface.queueEvent {
                    val error = nativeDeleteSelection()
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        val outline = nativeGetSelectedWireframe()
                        runOnUiThread {
                            nativeWireframeCache=wireframe; setMapWireframe(wireframe)
                            topView.setSelectedWireframe(outline); frontView.setSelectedWireframe(outline); sideView.setSelectedWireframe(outline)
                            topView.setSelectedVertices(FloatArray(0)); frontView.setSelectedVertices(FloatArray(0)); sideView.setSelectedVertices(FloatArray(0))
                            topView.setSelectedBrushBounds(FloatArray(0)); frontView.setSelectedBrushBounds(FloatArray(0)); sideView.setSelectedBrushBounds(FloatArray(0))
                            status.text = "已删除所选对象。"
                        }
                    } else runOnUiThread { showMessage(error) }
                }
            }.show()
    }

    private fun editSelectedProperty() {
        val keyInput = EditText(this).apply { hint = "属性名称，例如 targetname" }
        val valueInput = EditText(this).apply { hint = "属性值" }
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(8), dp(20), 0)
            addView(keyInput)
            addView(valueInput)
        }
        AlertDialog.Builder(this).setTitle("编辑所选实体属性").setView(panel)
            .setNegativeButton("取消", null)
            .setPositiveButton("应用") { _, _ ->
                val key = keyInput.text.toString().trim()
                val value = valueInput.text.toString()
                if (key.isEmpty()) { showMessage("属性名称不能为空。"); return@setPositiveButton }
                surface.queueEvent {
                    val error = nativeSetSelectedEntityProperty(key, value)
                    if (error == null) surface.requestRender()
                    if (error == null) {
                        val wireframe = nativeGetWireframe()
                        runOnUiThread { setMapWireframe(wireframe); status.text = "已更新实体属性：$key" }
                    } else runOnUiThread { showMessage(error) }
                }
            }.show()
    }

    private fun mapStorageDirectory(): File = File(filesDir, "maps").apply { if (!exists()) mkdirs() }

    private fun persistWadArchives() {
        try {
            val directory = File(filesDir, "autosave/wads")
            if (!directory.exists()) directory.mkdirs()
            wadFiles.forEachIndexed { index, bytes ->
                File(directory, "wad_$index.wad").writeBytes(bytes)
            }
            recoveryMeta.edit().putInt("wad_count", wadFiles.size).apply()
            wadFileNames.forEachIndexed { index, name ->
                recoveryMeta.edit().putString("wad_name_$index", name).apply()
            }
        } catch (_: Exception) {
        }
    }

    private fun restoreWadArchives() {
        try {
            val count = recoveryMeta.getInt("wad_count", 0).coerceIn(0, 128)
            val directory = File(filesDir, "autosave/wads")
            wadFiles.clear()
            wadFileNames.clear()
            for (index in 0 until count) {
                val file = File(directory, "wad_$index.wad")
                if (!file.isFile) continue
                wadFiles.add(file.readBytes())
                wadFileNames.add(recoveryMeta.getString("wad_name_$index", file.name) ?: file.name)
            }
            loadedWadSnapshot = wadFiles.toTypedArray()
        } catch (_: Exception) {
            wadFiles.clear()
            wadFileNames.clear()
            loadedWadSnapshot = emptyArray()
        }
    }

    private fun restoreRecoverySnapshot() {
        restoreWadArchives()
        try {
            if (!recoveryFile.isFile || recoveryFile.length() <= 0L) return
            val bytes = recoveryFile.readBytes()
            if (bytes.isEmpty()) return
            loadedMapBytes = bytes
            loadedBspBytes = null
            currentMapFileName = recoveryMeta.getString("map_name", "自动恢复.map")
        } catch (_: Exception) {
            loadedMapBytes = null
        }
    }

    private fun saveRecoverySnapshot() {
        if (autosaveInFlight || loadedBspBytes != null || currentMapFileName.isNullOrBlank() || !::surface.isInitialized) return
        autosaveInFlight = true
        surface.queueEvent {
            val serialized = nativeSerializeMap()
            runOnUiThread {
                try {
                    if (serialized != null && !serialized.startsWith("ERROR:")) {
                        val parent = recoveryFile.parentFile
                        if (parent != null && !parent.exists()) parent.mkdirs()
                        val temp = File(recoveryFile.parentFile, "recovery.map.tmp")
                        temp.writeText(serialized, Charsets.UTF_8)
                        if (recoveryFile.exists()) recoveryFile.delete()
                        if (!temp.renameTo(recoveryFile)) recoveryFile.writeText(serialized, Charsets.UTF_8)
                        val top = if (::topView.isInitialized) topView.cameraState() else FloatArray(3)
                        val front = if (::frontView.isInitialized) frontView.cameraState() else FloatArray(3)
                        val side = if (::sideView.isInitialized) sideView.cameraState() else FloatArray(3)
                        recoveryMeta.edit().putString("map_name", currentMapFileName ?: "自动恢复.map")
                            .putFloat("top_zoom", top[0]).putFloat("top_pan_x", top[1]).putFloat("top_pan_y", top[2])
                            .putFloat("front_zoom", front[0]).putFloat("front_pan_x", front[1]).putFloat("front_pan_y", front[2])
                            .putFloat("side_zoom", side[0]).putFloat("side_pan_x", side[1]).putFloat("side_pan_y", side[2])
                            .putLong("saved_at", System.currentTimeMillis()).apply()
                    }
                } catch (_: Exception) {
                } finally {
                    autosaveInFlight = false
                }
            }
        }
    }

    private fun normalizedMapFileName(raw: String): String? {
        var name = raw.trim().substringAfterLast('/').substringAfterLast('\\')
        if (name.isEmpty() || name == "." || name == "..") return null
        if (name.any { it.code < 32 || it in "<>:\"|?*" }) return null
        if (!name.endsWith(".map", ignoreCase = true)) name += ".map"
        return name
    }

    private fun writeMapFile(text: String, requestedName: String) {
        val name = normalizedMapFileName(requestedName)
        if (name == null) {
            showMessage("工程名无效。请勿使用空名称或 /:*?\"<>| 等字符。")
            return
        }
        val directory = mapStorageDirectory()
        val target = File(directory, name)
        if (target.parentFile?.canonicalFile != directory.canonicalFile) {
            showMessage("无效的 MAP 文件路径。")
            return
        }
        val write = {
            try {
                target.writeText(text, Charsets.UTF_8)
                currentMapFileName = target.name
                loadedMapBytes = text.toByteArray(Charsets.UTF_8)
                loadedBspBytes = null
                status.text = "已保存工程：${target.name}"
            } catch (error: Exception) {
                showMessage("保存失败：${error.message ?: "无法写入文件"}")
            }
        }
        if (target.exists() && (target.name != currentMapFileName || loadedMapBytes == null)) {
            AlertDialog.Builder(this)
                .setTitle("覆盖现有工程？")
                .setMessage("${target.name} 已存在，是否覆盖？")
                .setNegativeButton("取消", null)
                .setPositiveButton("覆盖") { _, _ -> write() }
                .show()
        } else if (target.exists() && target.name == currentMapFileName) {
            write()
        } else {
            write()
        }
    }

    private fun serializeMapForSave(onReady: (String) -> Unit) {
        if (loadedBspBytes != null) {
            showMessage("BSP 导入内容为只读，不能保存为 MAP。")
            return
        }
        surface.queueEvent {
            val text = nativeSerializeMap()
            runOnUiThread {
                if (text == null || text.startsWith("ERROR:")) {
                    showMessage(text?.removePrefix("ERROR:") ?: "无法序列化 MAP 文件。")
                } else onReady(text)
            }
        }
    }

    private fun saveMap() {
        serializeMapForSave { text ->
            val name = currentMapFileName
            if (name.isNullOrBlank()) {
                saveMapAsWithText(text)
            } else {
                writeMapFile(text, name)
            }
        }
    }

    private fun saveMapAs() {
        serializeMapForSave { text -> saveMapAsWithText(text) }
    }

    private fun saveMapAsWithText(text: String) {
        val input = EditText(this).apply {
            setSingleLine(true)
            hint = "工程名称"
            setText(currentMapFileName ?: "untitled.map")
            setSelection(this.text.length)
        }
        AlertDialog.Builder(this)
            .setTitle("另存为 MAP 工程")
            .setMessage("工程保存在 GoldSrc Studio/maps 目录。")
            .setView(input)
            .setNegativeButton("取消", null)
            .setPositiveButton("保存") { _, _ -> writeMapFile(text, input.text.toString()) }
            .show()
    }

    private fun showMapLibrary() {
        val files = mapStorageDirectory().listFiles { file ->
            file.isFile && file.extension.equals("map", true)
        }?.sortedBy { it.name.lowercase() }.orEmpty()
        val dialog = android.app.Dialog(this)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(12), dp(10), dp(12), dp(10))
            setBackgroundColor(Color.rgb(43, 47, 53))
        }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val title = TextView(this).apply {
            text = "MAP 工程库"
            textSize = 18f
            setTextColor(Color.WHITE)
        }
        header.addView(title, LinearLayout.LayoutParams(0, dp(44), 1f))
        val import = TextView(this).apply {
            text = "导入"
            gravity = Gravity.CENTER
            textSize = 13f
            setTextColor(Color.WHITE)
            setPadding(dp(14), 0, dp(14), 0)
            setBackgroundColor(Color.rgb(62, 91, 112))
            setOnClickListener { dialog.dismiss(); chooseMap() }
        }
        header.addView(import, LinearLayout.LayoutParams(-2, dp(38)))
        root.addView(header)
        root.addView(TextView(this).apply {
            text = "GoldSrc Studio/maps  ·  共 ${files.size} 个 MAP"
            textSize = 11f
            setTextColor(Color.LTGRAY)
            setPadding(dp(2), 0, 0, dp(8))
        })
        val list = ListView(this).apply {
            divider = android.graphics.drawable.ColorDrawable(Color.rgb(67, 72, 80))
            dividerHeight = dp(1)
            adapter = object : BaseAdapter() {
                override fun getCount() = files.size
                override fun getItem(position: Int) = files[position]
                override fun getItemId(position: Int) = position.toLong()
                override fun getView(position: Int, convertView: View?, parent: ViewGroup): View {
                    val row = (convertView as? LinearLayout) ?: LinearLayout(this@MainActivity).apply {
                        orientation = LinearLayout.VERTICAL
                        setPadding(dp(12), dp(9), dp(12), dp(9))
                        addView(TextView(this@MainActivity).apply {
                            textSize = 14f
                            setTextColor(Color.WHITE)
                        })
                        addView(TextView(this@MainActivity).apply {
                            textSize = 10f
                            setTextColor(Color.LTGRAY)
                        })
                    }
                    val file = files[position]
                    (row.getChildAt(0) as TextView).text = file.name
                    val date = java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.getDefault())
                        .format(java.util.Date(file.lastModified()))
                    (row.getChildAt(1) as TextView).text = "${file.length()} 字节  ·  $date"
                    row.setOnClickListener { dialog.dismiss(); openMapFile(file) }
                    return row
                }
            }
        }
        val empty = TextView(this).apply {
            text = "这里还没有 MAP 文件。\n保存工程后会自动出现在此列表。"
            gravity = Gravity.CENTER
            textSize = 13f
            setTextColor(Color.LTGRAY)
        }
        root.addView(FrameLayout(this).apply {
            addView(list, FrameLayout.LayoutParams(-1, -1))
            addView(empty, FrameLayout.LayoutParams(-1, -1))
            if (files.isNotEmpty()) empty.visibility = View.GONE
        }, LinearLayout.LayoutParams(-1, 0, 1f))
        root.addView(TextView(this).apply {
            text = "关闭"
            gravity = Gravity.CENTER
            textSize = 13f
            setTextColor(Color.WHITE)
            setPadding(0, dp(10), 0, dp(4))
            setOnClickListener { dialog.dismiss() }
        }, LinearLayout.LayoutParams(-1, dp(42)))
        dialog.setContentView(root)
        dialog.window?.setBackgroundDrawableResource(android.R.color.transparent)
        dialog.show()
        dialog.window?.setLayout((resources.displayMetrics.widthPixels * 0.82f).toInt(),
            (resources.displayMetrics.heightPixels * 0.82f).toInt())
    }
    private fun openMapFile(file: File) {
        try {
            val bytes = file.readBytes()
            if (bytes.isEmpty()) {
                showMessage("MAP 文件为空。")
                return
            }
            loadMapDocument(bytes, file.name)
        } catch (error: Exception) {
            showMessage("读取 MAP 失败：${error.message ?: "无法读取文件"}")
        }
    }

    private fun loadMapDocument(bytes: ByteArray, displayName: String?) {
        status.text = "正在加载 MAP 并更新四个视图……"
        val wadArray = wadFiles.toTypedArray()
        surface.queueEvent {
            val error = nativeLoadMap(bytes, wadArray)
            if (error == null) surface.requestRender()
            if (error == null) {
                val wireframe = nativeGetWireframe()
                runOnUiThread {
                    loadedMapBytes = bytes
                    loadedBspBytes = null
                    loadedWadSnapshot = wadArray
                    currentMapFileName = displayName
                    setMapWireframe(wireframe)
                    status.text = "MAP 已加载：${displayName ?: "外部文件"}  |  WAD：${wadArray.size} 个  |  四视图已更新"
                }
            } else runOnUiThread { status.text = "加载失败：${localizeMessage(error)}" }
        }
    }

    private fun setMapWireframe(data: FloatArray) {
        nativeWireframeCache = data
        topView.setWireframe(data)
        frontView.setWireframe(data)
        sideView.setWireframe(data)
        if (recoveryMeta.contains("top_zoom")) {
            val top = recoveryMeta.getFloat("top_zoom", 0.45f)
            topView.restoreCameraState(top, recoveryMeta.getFloat("top_pan_x", 0f), recoveryMeta.getFloat("top_pan_y", 0f))
            val front = recoveryMeta.getFloat("front_zoom", 0.45f)
            frontView.restoreCameraState(front, recoveryMeta.getFloat("front_pan_x", 0f), recoveryMeta.getFloat("front_pan_y", 0f))
            val side = recoveryMeta.getFloat("side_zoom", 0.45f)
            sideView.restoreCameraState(side, recoveryMeta.getFloat("side_pan_x", 0f), recoveryMeta.getFloat("side_pan_y", 0f))
        }
        clearSelectionOverlay()
    }

    private fun clearSelectionOverlay() {
        topView.setSelectedWireframe(FloatArray(0))
        frontView.setSelectedWireframe(FloatArray(0))
        sideView.setSelectedWireframe(FloatArray(0))
    }

    private fun createEntityAt(view: Int, worldH: Float, worldV: Float) {
        if (loadedBspBytes != null) {
            showMessage("BSP 导入内容为只读，请新建或打开 MAP 后再放置实体。")
            return
        }
        val input = EditText(this).apply {
            setText("info_player_start")
            hint = "实体 classname"
            inputType = InputType.TYPE_CLASS_TEXT
        }
        AlertDialog.Builder(this).setTitle("放置实体")
            .setMessage("实体坐标将吸附到 16 单位网格。输入要创建的 classname。")
            .setView(input).setNegativeButton("取消", null)
            .setPositiveButton("放置") { _, _ ->
                val classname = input.text.toString().trim()
                if (classname.isEmpty()) {
                    showMessage("classname 不能为空。")
                    return@setPositiveButton
                }
                val x = if (view == 2) 0f else worldH
                val y = if (view == 0) worldV else if (view == 2) worldH else 0f
                val z = if (view == 1) worldV else if (view == 2) worldV else 0f
                surface.queueEvent {
                    val error = nativeCreateEntity(classname, x, y, z)
                    if (error == null) surface.requestRender()
                    val wireframe = if (error == null) nativeGetWireframe() else null
                    runOnUiThread {
                        if (error == null) {
                            setMapWireframe(wireframe!!)
                            topView.setSelectedWireframe(FloatArray(0))
                            frontView.setSelectedWireframe(FloatArray(0))
                            sideView.setSelectedWireframe(FloatArray(0))
                            status.text = "已放置并选中实体：$classname @ $x $y $z"
                        } else showMessage(error)
                    }
                }
            }.show()
    }

    private fun pickBrush(view: Int, worldH: Float, worldV: Float, additive: Boolean = false) {
        surface.queueEvent {
            val selected = nativePickOrthographic(view, worldH, worldV, additive)
            surface.requestRender()
            val outline = nativeGetSelectedWireframe()
            val topVertices = nativeGetSelectedBrushVertices(0)
            val frontVertices = nativeGetSelectedBrushVertices(1)
            val sideVertices = nativeGetSelectedBrushVertices(2)
            val tb=nativeGetSelectedBrushBounds(0); val fb=nativeGetSelectedBrushBounds(1); val sb=nativeGetSelectedBrushBounds(2)
            runOnUiThread {
                topView.setSelectedWireframe(outline)
                frontView.setSelectedWireframe(outline)
                sideView.setSelectedWireframe(outline)
                topView.setSelectedVertices(topVertices)
                frontView.setSelectedVertices(frontVertices)
                sideView.setSelectedVertices(sideVertices)
                topView.setSelectedBrushBounds(tb); frontView.setSelectedBrushBounds(fb); sideView.setSelectedBrushBounds(sb)
                if (selected < 0L) {
                    status.text = "光标位置没有实体块"
                } else {
                    val entity = (selected ushr 32).toUInt()
                    val brush = selected.toUInt()
                    status.text = "已选择实体块  |  实体 $entity  |  实体块 $brush  |  点击其他二维视图可切换选择"
                }
            }
        }
    }

    private fun selectBrushesInBox(view: Int, h0: Float, v0: Float, h1: Float, v1: Float, additive: Boolean) {
        surface.queueEvent {
            val count=nativeSelectOrthographicBox(view,h0,v0,h1,v1,additive)
            val outline=nativeGetSelectedWireframe()
            val tv=nativeGetSelectedBrushVertices(0); val fv=nativeGetSelectedBrushVertices(1); val sv=nativeGetSelectedBrushVertices(2)
            val tb=nativeGetSelectedBrushBounds(0); val fb=nativeGetSelectedBrushBounds(1); val sb=nativeGetSelectedBrushBounds(2)
            runOnUiThread {
                topView.setSelectedWireframe(outline); frontView.setSelectedWireframe(outline); sideView.setSelectedWireframe(outline)
                topView.setSelectedVertices(tv); frontView.setSelectedVertices(fv); sideView.setSelectedVertices(sv)
                topView.setSelectedBrushBounds(tb); frontView.setSelectedBrushBounds(fb); sideView.setSelectedBrushBounds(sb)
                status.text=if(count==0) "框选范围内没有实体块" else "已选择 $count 个实体块（Shift/Ctrl 可添加选择）"
            }
        }
    }

    private fun moveSelectedBrushVertex(view: Int, x: Float, y: Float, z: Float,
                                        deltaH: Float, deltaV: Float, begin: Boolean) {
        if (loadedBspBytes != null) return
        surface.queueEvent {
            val error = nativeMoveSelectedBrushVertex(view, x, y, z, deltaH, deltaV, begin)
            if (error == null) surface.requestRender()
            val wireframe = if (error == null) nativeGetWireframe() else null
            val outline = if (error == null) nativeGetSelectedWireframe() else null
            val topVertices = if (error == null) nativeGetSelectedBrushVertices(0) else null
            val frontVertices = if (error == null) nativeGetSelectedBrushVertices(1) else null
            val sideVertices = if (error == null) nativeGetSelectedBrushVertices(2) else null
            val topBounds = if (error == null) nativeGetSelectedBrushBounds(0) else null
            val frontBounds = if (error == null) nativeGetSelectedBrushBounds(1) else null
            val sideBounds = if (error == null) nativeGetSelectedBrushBounds(2) else null
            runOnUiThread {
                if (error == null) {
                    nativeWireframeCache = wireframe!!
                    topView.setWireframe(wireframe, false)
                    frontView.setWireframe(wireframe, false)
                    sideView.setWireframe(wireframe, false)
                    topView.setSelectedWireframe(outline!!)
                    frontView.setSelectedWireframe(outline)
                    sideView.setSelectedWireframe(outline)
                    topView.setSelectedVertices(topVertices!!)
                    frontView.setSelectedVertices(frontVertices!!)
                    sideView.setSelectedVertices(sideVertices!!)
                    status.text = "正在调整实体块顶点。"
                } else if (error != "Nothing is selected.") status.text = error
            }
        }
    }

    private fun scaleSelectedBrushDialog() {
        val input = EditText(this).apply {
            setText("1.0 1.0 1.0")
            hint = "X Y Z 缩放比例"
            inputType = InputType.TYPE_CLASS_TEXT
        }
        AlertDialog.Builder(this).setTitle("缩放选中实体块")
            .setMessage("输入 X、Y、Z 缩放比例，例如 1.5 1.0 0.5。以实体块中心为基准。")
            .setView(input).setNegativeButton("取消", null)
            .setPositiveButton("应用") { _, _ ->
                val v = input.text.toString().trim().split(Regex("\\s+")).mapNotNull { it.toFloatOrNull() }
                if (v.size != 3 || v.any { !it.isFinite() || it < 0.05f || it > 20f }) {
                    showMessage("请输入三个 0.05 到 20 之间的有效缩放比例。")
                    return@setPositiveButton
                }
                if (loadedBspBytes != null) { showMessage("BSP 导入内容为只读。"); return@setPositiveButton }
                surface.queueEvent {
                    val error = nativeScaleSelectedBrush(v[0], v[1], v[2])
                    if (error == null) surface.requestRender()
                    val wireframe = if (error == null) nativeGetWireframe() else null
                    val selected = if (error == null) nativeGetSelectedWireframe() else null
                    val topVertices = if (error == null) nativeGetSelectedBrushVertices(0) else null
                    val frontVertices = if (error == null) nativeGetSelectedBrushVertices(1) else null
                    val sideVertices = if (error == null) nativeGetSelectedBrushVertices(2) else null
                    runOnUiThread {
                        if (error == null) {
                            setMapWireframe(wireframe!!)
                            topView.setSelectedWireframe(selected!!)
                            frontView.setSelectedWireframe(selected)
                            sideView.setSelectedWireframe(selected)
                            topView.setSelectedVertices(topVertices!!)
                            frontView.setSelectedVertices(frontVertices!!)
                            sideView.setSelectedVertices(sideVertices!!)
                            status.text = "实体块已缩放：\${v[0]} × \${v[1]} × \${v[2]}"
                        } else showMessage(error)
                    }
                }
            }.show()
    }

    private fun rotateSelectedBrushDialog() {
        val input = EditText(this).apply {
            setText("90")
            hint = "绕 Z 轴旋转角度"
            inputType = InputType.TYPE_CLASS_NUMBER or InputType.TYPE_NUMBER_FLAG_SIGNED or InputType.TYPE_NUMBER_FLAG_DECIMAL
        }
        AlertDialog.Builder(this).setTitle("旋转选中实体块")
            .setMessage("输入绕 Z 轴旋转的角度，正数逆时针，负数顺时针。")
            .setView(input).setNegativeButton("取消", null)
            .setPositiveButton("应用") { _, _ ->
                val degrees = input.text.toString().trim().toFloatOrNull()
                if (degrees == null || !degrees.isFinite() || kotlin.math.abs(degrees) > 3600f) {
                    showMessage("请输入 -3600 到 3600 之间的有效角度。")
                    return@setPositiveButton
                }
                if (loadedBspBytes != null) { showMessage("BSP 导入内容为只读。"); return@setPositiveButton }
                surface.queueEvent {
                    val error = nativeRotateSelectedBrush(degrees)
                    if (error == null) surface.requestRender()
                    val wireframe = if (error == null) nativeGetWireframe() else null
                    val selected = if (error == null) nativeGetSelectedWireframe() else null
                    val topVertices = if (error == null) nativeGetSelectedBrushVertices(0) else null
                    val frontVertices = if (error == null) nativeGetSelectedBrushVertices(1) else null
                    val sideVertices = if (error == null) nativeGetSelectedBrushVertices(2) else null
                    runOnUiThread {
                        if (error == null) {
                            setMapWireframe(wireframe!!)
                            topView.setSelectedWireframe(selected!!)
                            frontView.setSelectedWireframe(selected)
                            sideView.setSelectedWireframe(selected)
                            topView.setSelectedVertices(topVertices!!)
                            frontView.setSelectedVertices(frontVertices!!)
                            sideView.setSelectedVertices(sideVertices!!)
                            status.text = "实体块已绕 Z 轴旋转 \${degrees}°。"
                        } else showMessage(error)
                    }
                }
            }.show()
    }

    private fun moveSelectedBrush(view: Int, deltaH: Float, deltaV: Float, begin: Boolean) {
        if (loadedBspBytes != null) return
        surface.queueEvent {
            val error = nativeMoveSelectedBrush(view, deltaH, deltaV, begin)
            if (error == null) surface.requestRender()
            val wireframe = if (error == null) nativeGetWireframe() else null
            val selected = if (error == null) nativeGetSelectedWireframe() else null
            val topVertices = if (error == null) nativeGetSelectedBrushVertices(0) else null
            val frontVertices = if (error == null) nativeGetSelectedBrushVertices(1) else null
            val sideVertices = if (error == null) nativeGetSelectedBrushVertices(2) else null
            val topBounds = if (error == null) nativeGetSelectedBrushBounds(0) else null
            val frontBounds = if (error == null) nativeGetSelectedBrushBounds(1) else null
            val sideBounds = if (error == null) nativeGetSelectedBrushBounds(2) else null
            runOnUiThread {
                if (error == null) {
                    nativeWireframeCache = wireframe!!
                    topView.setWireframe(wireframe, false)
                    frontView.setWireframe(wireframe, false)
                    sideView.setWireframe(wireframe, false)
                    topView.setSelectedWireframe(selected!!)
                    frontView.setSelectedWireframe(selected)
                    sideView.setSelectedWireframe(selected)
                    topView.setSelectedVertices(topVertices!!)
                    frontView.setSelectedVertices(frontVertices!!)
                    sideView.setSelectedVertices(sideVertices!!)
                    topView.setSelectedBrushBounds(topBounds!!); frontView.setSelectedBrushBounds(frontBounds!!); sideView.setSelectedBrushBounds(sideBounds!!)
                    status.text = "正在移动选中实体块。"
                } else if (error != "Nothing is selected.") {
                    status.text = error
                }
            }
        }
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density + 0.5f).toInt()

    private fun createNewMap() {
        val input = EditText(this).apply {
            setSingleLine(true)
            hint = "工程名称"
        }
        AlertDialog.Builder(this)
            .setTitle("新建 MAP 工程")
            .setMessage("请输入工程名称。新工程会自动保存到 GoldSrc Studio/maps，之后可直接使用「保存 MAP」。")
            .setView(input)
            .setNegativeButton("取消", null)
            .setPositiveButton("创建") { _, _ ->
                val name = normalizedMapFileName(input.text.toString())
                if (name == null) {
                    showMessage("工程名无效。请勿使用空名称或 \\/:*?\"<>| 等字符。")
                    return@setPositiveButton
                }
                if (loadedMapBytes != null || loadedBspBytes != null) {
                    AlertDialog.Builder(this)
                        .setTitle("创建新工程？")
                        .setMessage("当前地图的未保存修改不会保留。")
                        .setNegativeButton("取消", null)
                        .setPositiveButton("继续") { _, _ -> initializeNewMapProject(name) }
                        .show()
                } else initializeNewMapProject(name)
            }
            .show()
    }

    private fun initializeNewMapProject(fileName: String) {
        surface.queueEvent {
            val error = nativeNewMap()
            if (error == null) surface.requestRender()
            val wireframe = if (error == null) nativeGetWireframe() else null
            runOnUiThread {
                if (error != null) {
                    showMessage(localizeMessage(error))
                } else {
                    loadedMapBytes = null
                    loadedBspBytes = null
                    currentMapFileName = fileName
                    setMapWireframe(wireframe ?: FloatArray(0))
                    status.text = "已创建工程：${fileName.removeSuffix(".map")}，正在保存初始 MAP……"
                    saveMap()
                }
            }
        }
    }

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



    private fun showMapValidation() {
        surface.queueEvent {
            val report = nativeValidateMap()
            runOnUiThread {
                if (report == null) {
                    showMessage("无法获取地图检查结果。")
                } else if (report.startsWith("ERROR:")) {
                    showMessage(localizeMessage(report.removePrefix("ERROR:")))
                } else {
                    val localized = localizeMessage(report)
                    val text = TextView(this).apply {
                        this.text = localized
                        textSize = 14f
                        setTextColor(Color.rgb(225, 229, 235))
                        setPadding(dp(16), dp(12), dp(16), dp(12))
                    }
                    val scroll = ScrollView(this).apply {
                        addView(text)
                        setPadding(dp(8), 0, dp(8), 0)
                    }
                    AlertDialog.Builder(this)
                        .setTitle("地图检查报告")
                        .setView(scroll)
                        .setPositiveButton("关闭", null)
                        .show()
                }
            }
        }
    }


    private fun applySpecialFaceTexture(texture: String, message: String, dialog: android.app.Dialog? = null) {
        if (loadedBspBytes != null) { showMessage("BSP 导入内容为只读。"); return }
        surface.queueEvent {
            val error = nativeSetSelectedFaceSpecial(texture)
            if (error == null) surface.requestRender()
            val wire = if (error == null) nativeGetWireframe() else null
            val outline = if (error == null) nativeGetSelectedWireframe() else null
            val tv = if (error == null) nativeGetSelectedBrushVertices(0) else null
            val fv = if (error == null) nativeGetSelectedBrushVertices(1) else null
            val sv = if (error == null) nativeGetSelectedBrushVertices(2) else null
            runOnUiThread {
                if (error != null) showMessage(error) else {
                    nativeWireframeCache = wire!!
                    topView.setWireframe(wire, false); frontView.setWireframe(wire, false); sideView.setWireframe(wire, false)
                    topView.setSelectedWireframe(outline!!); frontView.setSelectedWireframe(outline); sideView.setSelectedWireframe(outline)
                    topView.setSelectedVertices(tv!!); frontView.setSelectedVertices(fv!!); sideView.setSelectedVertices(sv!!)
                    status.text = message
                    dialog?.dismiss()
                }
            }
        }
    }

    private fun showCreateSkyboxDialog() {
        if (loadedBspBytes != null) { showMessage("BSP 导入内容为只读，请先打开 MAP 工程。"); return }
        val panel = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(20), dp(8), dp(20), 0) }
        val skyName = EditText(this).apply { setSingleLine(true); setText("desert"); hint = "天空名称（对应游戏 sky 资源）" }
        val size = EditText(this).apply { setSingleLine(true); setText("4096"); hint = "天空盒边长（单位）"; inputType = InputType.TYPE_CLASS_NUMBER }
        panel.addView(TextView(this).apply { text = "天空名称"; setTextColor(Color.LTGRAY) })
        panel.addView(skyName)
        panel.addView(TextView(this).apply { text = "天空盒尺寸"; setTextColor(Color.LTGRAY) })
        panel.addView(size)
        AlertDialog.Builder(this).setTitle("快速添加天空盒")
            .setMessage("设置 worldspawn 的 skyname，并在原点创建六面 sky 纹理包围盒。请根据地图范围调整尺寸。")
            .setView(panel).setNegativeButton("取消", null)
            .setPositiveButton("创建") { _, _ ->
                val extent = size.text.toString().toFloatOrNull()
                val name = skyName.text.toString().trim()
                if (extent == null || !extent.isFinite() || extent < 512f || extent > 32768f || name.isEmpty()) {
                    showMessage("天空名称不能为空，尺寸必须在 512 到 32768 之间。")
                    return@setPositiveButton
                }
                surface.queueEvent {
                    val error = nativeCreateSkybox(extent, name)
                    if (error == null) surface.requestRender()
                    val wire = if (error == null) nativeGetWireframe() else null
                    runOnUiThread {
                        if (error != null) showMessage(error) else {
                            nativeWireframeCache = wire!!
                            setMapWireframe(wire)
                            status.text = "已创建 ${extent.toInt()} 单位天空盒，skyname=$name。"
                        }
                    }
                }
            }.show()
    }

    private fun showTextureBrowser() {
        surface.queueEvent {
            val namesText = nativeGetTextureNames().orEmpty()
            val sourceText = nativeGetTextureSources().orEmpty()
            runOnUiThread {
                val names = namesText.lineSequence().map { it.trim() }.filter { it.isNotEmpty() }.distinct().sorted().toList()
                val textureSources = HashMap<String, Int>()
                val archiveTextureNames = HashMap<Int, MutableSet<String>>()
                sourceText.lineSequence().forEach { line ->
                    val fields = line.split('\t')
                    if (fields.size >= 2) {
                        val archive = fields[1].toIntOrNull()
                        if (archive != null) {
                            archiveTextureNames.getOrPut(archive) { linkedSetOf() }.add(fields[0])
                            textureSources[fields[0]] = archive
                        }
                    }
                }
                if (names.isEmpty()) {
                    AlertDialog.Builder(this).setTitle("贴图库为空")
                        .setMessage("当前没有已挂载的 WAD3 纹理。先添加 WAD 文件，再打开纹理浏览器。")
                        .setNegativeButton("取消", null)
                        .setPositiveButton("添加 WAD") { _, _ -> chooseWads() }.show()
                    return@runOnUiThread
                }

                val preferences = getSharedPreferences("wad_texture_browser", MODE_PRIVATE)
                val savedQuery = preferences.getString("query", "").orEmpty()
                val savedSelection = preferences.getString("selected_texture", null)
                val savedFirstPosition = preferences.getInt("first_visible_position", 0)
                val savedTopOffset = preferences.getInt("top_offset", 0)

                val dialog = android.app.Dialog(this)
                val root = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setBackgroundColor(Color.rgb(31, 34, 39)) }
                val left = LinearLayout(this).apply {
                    orientation = LinearLayout.VERTICAL
                    setBackgroundColor(Color.rgb(38, 41, 47))
                    setPadding(dp(10), dp(8), dp(8), dp(8))
                }
                val right = LinearLayout(this).apply {
                    orientation = LinearLayout.VERTICAL
                    setBackgroundColor(Color.rgb(47, 50, 56))
                    setPadding(dp(14), dp(12), dp(14), dp(12))
                }
                val leftHeader = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
                val close = TextView(this).apply {
                    text = "×"; textSize = 30f; gravity = Gravity.CENTER
                    setTextColor(Color.WHITE); setBackgroundColor(Color.rgb(62, 66, 73))
                    layoutParams = LinearLayout.LayoutParams(dp(44), dp(42))
                    setOnClickListener { dialog.dismiss() }
                }
                val titleBlock = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(12), 0, 0, 0) }
                val title = TextView(this).apply { text = "WAD 纹理库"; textSize = 18f; setTextColor(Color.WHITE) }
                val count = TextView(this).apply { text = "${names.size} 个纹理"; textSize = 12f; setTextColor(Color.LTGRAY) }
                titleBlock.addView(title); titleBlock.addView(count)
                leftHeader.addView(close); leftHeader.addView(titleBlock, LinearLayout.LayoutParams(0, -2, 1f))
                val addWad = TextView(this).apply {
                    text = "＋WAD"; textSize = 12f; gravity = Gravity.CENTER
                    setTextColor(Color.WHITE); setPadding(dp(10), 0, dp(10), 0)
                    setBackgroundColor(Color.rgb(62, 91, 112))
                    setOnClickListener { dialog.dismiss(); chooseWads() }
                }
                leftHeader.addView(addWad, LinearLayout.LayoutParams(-2, dp(40)))
                left.addView(leftHeader, LinearLayout.LayoutParams(-1, dp(48)))

                val wadOptions = arrayListOf("全部 WAD（${names.size}）")
                wadFileNames.forEachIndexed { index, fileName ->
                    val countInArchive = archiveTextureNames[index]?.size ?: 0
                    wadOptions.add("${fileName}（${countInArchive}）")
                }
                val savedWadFilter = preferences.getInt("wad_filter", -1)
                var selectedWadIndex = savedWadFilter.takeIf { it in -1 until wadFileNames.size } ?: -1
                val wadSpinner = android.widget.Spinner(this).apply {
                    adapter = android.widget.ArrayAdapter(this@MainActivity, android.R.layout.simple_spinner_dropdown_item, wadOptions)
                    setSelection(selectedWadIndex + 1)
                    background = android.graphics.drawable.GradientDrawable().apply {
                        setColor(Color.rgb(28, 31, 36)); cornerRadius = dp(5).toFloat()
                        setStroke(dp(1), Color.rgb(76, 82, 91))
                    }
                }
                left.addView(wadSpinner, LinearLayout.LayoutParams(-1, dp(42)).apply { topMargin = dp(8); bottomMargin = dp(2) })

                val search = EditText(this).apply {
                    setSingleLine(true)
                    hint = "搜索纹理名称…"
                    setTextColor(Color.WHITE)
                    setHintTextColor(Color.rgb(150, 155, 164))
                    textSize = 14f
                    inputType = android.text.InputType.TYPE_CLASS_TEXT
                    setPadding(dp(12), 0, dp(12), 0)
                    setBackground(android.graphics.drawable.GradientDrawable().apply {
                        setColor(Color.rgb(28, 31, 36)); cornerRadius = dp(5).toFloat()
                        setStroke(dp(1), Color.rgb(76, 82, 91))
                    })
                }
                left.addView(search, LinearLayout.LayoutParams(-1, dp(44)).apply { topMargin = dp(8); bottomMargin = dp(6) })

                val selectedName = TextView(this).apply {
                    text = "尚未选择纹理"; textSize = 19f; setTextColor(Color.WHITE)
                    gravity = Gravity.CENTER; setPadding(dp(8), dp(10), dp(8), dp(10))
                }
                val previewFrame = FrameLayout(this).apply { setBackgroundColor(Color.rgb(27, 29, 33)) }
                val selectedPreview = ImageView(this).apply {
                    scaleType = ImageView.ScaleType.FIT_CENTER; adjustViewBounds = true
                    setPadding(dp(8), dp(8), dp(8), dp(8))
                }
                val previewHint = TextView(this).apply {
                    text = "从左侧选择纹理"; textSize = 14f; setTextColor(Color.LTGRAY); gravity = Gravity.CENTER
                }
                previewFrame.addView(selectedPreview, FrameLayout.LayoutParams(-1, -1))
                previewFrame.addView(previewHint, FrameLayout.LayoutParams(-1, -1))
                val dimensions = TextView(this).apply {
                    text = "纹理尺寸：—"; textSize = 13f; setTextColor(Color.LTGRAY)
                    setPadding(0, dp(10), 0, dp(4))
                }
                val description = TextView(this).apply {
                    text = "点击左侧缩略图选择。确认后将纹理应用到当前选中的 MAP 表面。"
                    textSize = 12f; setTextColor(Color.LTGRAY); setPadding(0, dp(4), 0, dp(10))
                }
                val confirm = Button(this).apply { text = "确认并应用到选中面"; isEnabled = false }
                val cullFace = Button(this).apply { text = "剔除选中面（NULL）" }
                val skyFace = Button(this).apply { text = "设为天空面（sky）" }
                cullFace.setOnClickListener { applySpecialFaceTexture("NULL", "已将选中面设为 NULL 剔除面。", dialog); dialog.dismiss() }
                skyFace.setOnClickListener { applySpecialFaceTexture("sky", "已将选中面设为天空面。", dialog); dialog.dismiss() }
                right.addView(selectedName, LinearLayout.LayoutParams(-1, dp(54)))
                right.addView(previewFrame, LinearLayout.LayoutParams(-1, 0, 1f))
                right.addView(dimensions, LinearLayout.LayoutParams(-1, -2))
                right.addView(description, LinearLayout.LayoutParams(-1, -2))
                right.addView(confirm, LinearLayout.LayoutParams(-1, dp(48)))
                right.addView(cullFace, LinearLayout.LayoutParams(-1, dp(44)))
                right.addView(skyFace, LinearLayout.LayoutParams(-1, dp(44)))
                val divider = View(this).apply { setBackgroundColor(Color.rgb(75, 79, 86)) }
                root.addView(left, LinearLayout.LayoutParams(0, -1, 1.55f))
                root.addView(divider, LinearLayout.LayoutParams(dp(1), -1))
                root.addView(right, LinearLayout.LayoutParams(0, -1, 1f))

                val thumbnailCache = HashMap<String, Bitmap>()
                val pending = HashSet<String>()
                val filteredNames = ArrayList(names)
                var currentSelection: String? = savedSelection?.takeIf { names.contains(it) }
                var dialogActive = true
                lateinit var grid: GridView
                var adapter: BaseAdapter? = null

                fun decodePreview(data: IntArray?): Bitmap? {
                    if (data == null || data.size < 3) return null
                    val width = data[0]; val height = data[1]
                    if (width <= 0 || height <= 0 || width > 1024 || height > 1024 || data.size != width * height + 2) return null
                    return Bitmap.createBitmap(data, 2, width, width, height, Bitmap.Config.ARGB_8888)
                }
                fun requestTexture(name: String, thumbnail: Boolean) {
                    val archiveIndex = if (selectedWadIndex >= 0) selectedWadIndex else textureSources[name] ?: -1
                    val cacheKey = "$archiveIndex:$name"
                    if (archiveIndex < 0) return
                    if (thumbnail && (thumbnailCache.containsKey(cacheKey) || pending.contains(cacheKey))) return
                    if (thumbnail) pending.add(cacheKey)
                    surface.queueEvent {
                        val bitmap = decodePreview(nativeGetTexturePreviewFromArchive(name, archiveIndex))
                        runOnUiThread {
                            if (thumbnail) pending.remove(cacheKey)
                            if (!dialogActive) { bitmap?.recycle(); return@runOnUiThread }
                            if (bitmap == null) {
                                if (!thumbnail && currentSelection == name) {
                                    previewHint.visibility = View.VISIBLE; previewHint.text = "无法解码该纹理"
                                }
                                return@runOnUiThread
                            }
                            if (thumbnail) {
                                val thumb = Bitmap.createScaledBitmap(bitmap, 88, 88, false)
                                if (thumb !== bitmap) bitmap.recycle()
                                thumbnailCache[cacheKey] = thumb
                                adapter?.notifyDataSetChanged()
                            } else if (currentSelection == name) {
                                selectedPreview.setImageBitmap(bitmap)
                                previewHint.visibility = View.GONE
                                dimensions.text = "纹理尺寸：${bitmap.width} × ${bitmap.height}"
                            } else bitmap.recycle()
                        }
                    }
                }

                grid = GridView(this).apply {
                    numColumns = 4; horizontalSpacing = dp(6); verticalSpacing = dp(6)
                    stretchMode = GridView.STRETCH_COLUMN_WIDTH
                    selector = android.graphics.drawable.ColorDrawable(Color.TRANSPARENT)
                    setPadding(dp(2), dp(8), dp(2), dp(4)); clipToPadding = false
                }
                adapter = object : BaseAdapter() {
                    override fun getCount(): Int = filteredNames.size
                    override fun getItem(position: Int): Any = filteredNames[position]
                    override fun getItemId(position: Int): Long = position.toLong()
                    override fun getView(position: Int, convertView: View?, parent: ViewGroup): View {
                        val tile = (convertView as? LinearLayout) ?: LinearLayout(this@MainActivity).apply {
                            orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER
                            setPadding(dp(4), dp(6), dp(4), dp(6))
                            background = android.graphics.drawable.GradientDrawable().apply {
                                setColor(Color.rgb(51, 55, 62)); cornerRadius = dp(4).toFloat()
                            }
                            val image = ImageView(this@MainActivity).apply {
                                scaleType = ImageView.ScaleType.FIT_CENTER; setBackgroundColor(Color.rgb(29, 31, 35))
                            }
                            addView(image, LinearLayout.LayoutParams(-1, dp(76)))
                            val label = TextView(this@MainActivity).apply {
                                textSize = 10f; gravity = Gravity.CENTER
                                setTextColor(Color.rgb(225, 228, 233)); maxLines = 2
                                ellipsize = android.text.TextUtils.TruncateAt.END; setPadding(0, dp(5), 0, 0)
                            }
                            addView(label, LinearLayout.LayoutParams(-1, dp(34)))
                        }
                        val name = filteredNames[position]
                        val image = tile.getChildAt(0) as ImageView
                        val label = tile.getChildAt(1) as TextView
                        val archiveIndex = if (selectedWadIndex >= 0) selectedWadIndex else textureSources[name] ?: -1
                        val cacheKey = "$archiveIndex:$name"
                        label.text = name; image.setImageBitmap(thumbnailCache[cacheKey])
                        if (!thumbnailCache.containsKey(cacheKey)) requestTexture(name, true)
                        tile.setOnClickListener {
                            currentSelection = name
                            preferences.edit().putString("selected_texture", name).apply()
                            selectedName.text = name
                            selectedPreview.setImageDrawable(null)
                            previewHint.visibility = View.VISIBLE; previewHint.text = "正在读取纹理……"
                            dimensions.text = "纹理尺寸：读取中"; confirm.isEnabled = true
                            requestTexture(name, false)
                        }
                        return tile
                    }
                }
                grid.adapter = adapter
                left.addView(grid, LinearLayout.LayoutParams(-1, 0, 1f))

                fun applyFilter(query: String) {
                    val normalized = query.trim()
                    filteredNames.clear()
                    filteredNames.addAll(names.filter { name ->
                        name.contains(normalized, ignoreCase = true) &&
                            (selectedWadIndex < 0 || archiveTextureNames[selectedWadIndex]?.contains(name) == true)
                    })
                    val scope = if (selectedWadIndex < 0) "全部 WAD" else wadFileNames.getOrNull(selectedWadIndex) ?: "WAD"
                    val total = if (selectedWadIndex < 0) names.size else archiveTextureNames[selectedWadIndex]?.size ?: 0
                    count.text = "${filteredNames.size} / ${total} 个纹理 · ${scope}"
                    adapter?.notifyDataSetChanged()
                    grid.setSelection(0)
                }
                wadSpinner.onItemSelectedListener = object : android.widget.AdapterView.OnItemSelectedListener {
                    override fun onNothingSelected(parent: android.widget.AdapterView<*>?) {}
                    override fun onItemSelected(parent: android.widget.AdapterView<*>?, view: View?, position: Int, id: Long) {
                        selectedWadIndex = position - 1
                        preferences.edit().putInt("wad_filter", selectedWadIndex).apply()
                        applyFilter(search.text?.toString().orEmpty())
                        val selected = currentSelection
                        if (selected != null && filteredNames.contains(selected)) {
                            selectedPreview.setImageDrawable(null)
                            previewHint.visibility = View.VISIBLE
                            previewHint.text = "正在读取纹理……"
                            dimensions.text = "纹理尺寸：读取中"
                            requestTexture(selected, false)
                        } else if (selected != null) {
                            selectedPreview.setImageDrawable(null)
                            previewHint.visibility = View.VISIBLE
                            previewHint.text = "当前 WAD 中没有该纹理"
                            dimensions.text = "纹理尺寸：—"
                        }
                    }
                }
                search.addTextChangedListener(object : android.text.TextWatcher {
                    override fun beforeTextChanged(s: CharSequence?, start: Int, count: Int, after: Int) {}
                    override fun onTextChanged(s: CharSequence?, start: Int, before: Int, count: Int) {
                        val query = s?.toString().orEmpty()
                        preferences.edit().putString("query", query).apply()
                        applyFilter(query)
                    }
                    override fun afterTextChanged(s: android.text.Editable?) {}
                })

                confirm.setOnClickListener {
                    val name = currentSelection ?: return@setOnClickListener
                    confirm.isEnabled = false
                    surface.queueEvent {
                        val error = nativeApplyTextureToSelectedFace(name)
                        if (error == null) surface.requestRender()
                        val wireframe = if (error == null) nativeGetWireframe() else null
                        val selected = if (error == null) nativeGetSelectedWireframe() else null
                        val topVertices = if (error == null) nativeGetSelectedBrushVertices(0) else null
                        val frontVertices = if (error == null) nativeGetSelectedBrushVertices(1) else null
                        val sideVertices = if (error == null) nativeGetSelectedBrushVertices(2) else null
                        runOnUiThread {
                            confirm.isEnabled = true
                            if (error != null) showMessage(error) else {
                                nativeWireframeCache = wireframe!!
                                topView.setWireframe(wireframe, false); frontView.setWireframe(wireframe, false); sideView.setWireframe(wireframe, false)
                                topView.setSelectedWireframe(selected!!); frontView.setSelectedWireframe(selected); sideView.setSelectedWireframe(selected)
                                topView.setSelectedVertices(topVertices!!); frontView.setSelectedVertices(frontVertices!!); sideView.setSelectedVertices(sideVertices!!)
                                status.text = "已将纹理 $name 应用到选中的表面。"
                                dialog.dismiss()
                            }
                        }
                    }
                }
                dialog.setOnDismissListener {
                    val first = grid.firstVisiblePosition.coerceAtLeast(0)
                    val child = grid.getChildAt(0)
                    preferences.edit()
                        .putInt("first_visible_position", first)
                        .putInt("top_offset", child?.top ?: 0)
                        .putString("selected_texture", currentSelection)
                        .apply()
                    dialogActive = false
                    if (activeTool == 4) {
                        activeTool = 0
                        for (i in 0 until toolButtons.childCount) {
                            val selected = i == 0
                            toolButtons.getChildAt(i).setBackgroundColor(
                                if (selected) Color.rgb(83, 91, 101) else Color.rgb(58, 62, 69))
                            (toolButtons.getChildAt(i) as TextView).setTextColor(
                                if (selected) Color.WHITE else Color.rgb(190, 196, 204))
                        }
                    }
                    thumbnailCache.values.forEach { if (!it.isRecycled) it.recycle() }
                    selectedPreview.setImageDrawable(null)
                }
                dialog.setContentView(root)
                dialog.show()
                dialog.window?.setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)

                search.setText(savedQuery)
                if (currentSelection != null) {
                    val selected = currentSelection!!
                    selectedName.text = selected
                    confirm.isEnabled = true
                    previewHint.text = "正在读取纹理……"
                    dimensions.text = "纹理尺寸：读取中"
                    requestTexture(selected, false)
                }
                grid.post {
                    val position = savedFirstPosition.coerceIn(0, (filteredNames.size - 1).coerceAtLeast(0))
                    grid.setSelectionFromTop(position, savedTopOffset)
                }
            }
        }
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
                    val displayName = contentResolver.query(
                        uri, arrayOf(android.provider.OpenableColumns.DISPLAY_NAME), null, null, null
                    )?.use { cursor ->
                        if (cursor.moveToFirst()) cursor.getString(0) else null
                    }?.takeIf { it.isNotBlank() }
                        ?: uri.lastPathSegment?.substringAfterLast('/')?.substringAfterLast(':')
                        ?: "WAD ${wadFiles.size + 1}"
                    contentResolver.openInputStream(uri)?.use { stream ->
                        wadFiles.add(stream.readBytes())
                        wadFileNames.add(displayName)
                    } ?: throw IllegalStateException("Cannot read selected WAD")
                }
                persistWadArchives()
                status.text = "正在挂载 WAD 贴图包……"
                loadedWadSnapshot = wadFiles.toTypedArray()
                val currentBsp = loadedBspBytes
                val currentMap = loadedMapBytes
                if (currentBsp != null) {
                    loadBspIntoRenderer(currentBsp, loadedWadSnapshot)
                } else if (currentMap != null) {
                    surface.queueEvent {
                        val error = nativeLoadMap(currentMap, loadedWadSnapshot)
                        if (error == null) surface.requestRender()
                        runOnUiThread {
                            if (error != null) status.text = "WAD 加载失败：${localizeMessage(error)}"
                            else status.text = "已加载 ${wadFiles.size} 个 WAD；MAP 纹理已更新。"
                        }
                    }
                } else {
                    surface.queueEvent {
                        val error = nativeMountWads(loadedWadSnapshot)
                        runOnUiThread {
                            if (error != null) status.text = "WAD 加载失败：${localizeMessage(error)}"
                            else status.text = "已加载 ${wadFiles.size} 个 WAD 贴图包，可打开纹理浏览器。"
                        }
                    }
                }
            } else if (requestCode == requestBsp) {
                val uri = data.data ?: return
                val bytes = contentResolver.openInputStream(uri)?.use { it.readBytes() }
                    ?: throw IllegalStateException("Cannot read selected BSP")
                loadedBspBytes = bytes
                loadedMapBytes = null
                loadedWadSnapshot = wadFiles.toTypedArray()
                loadBspIntoRenderer(bytes, loadedWadSnapshot)
            } else if (requestCode == requestMap) {
                val uri = data.data ?: return
                val bytes = contentResolver.openInputStream(uri)?.use { it.readBytes() }
                    ?: throw IllegalStateException("Cannot read selected MAP")
                loadMapDocument(bytes, uri.lastPathSegment ?: "外部 MAP")
            }
        } catch (error: Exception) {
            showMessage(error.message ?: "File access failed")
        }
    }

    private fun loadBspIntoRenderer(bytes: ByteArray, wadArray: Array<ByteArray>) {
        status.text = "正在解析 BSP，并加载内置与外部 WAD 贴图……"
        surface.queueEvent {
            val error = nativeLoadBsp(bytes, wadArray)
            if (error == null) surface.requestRender()
            if (error == null) {
                val wireframe = nativeGetWireframe()
                runOnUiThread {
                    setMapWireframe(wireframe)
                    status.text = "BSP 已加载  |  外部 WAD：${wadArray.size} 个  |  四视图已更新"
                }
            } else runOnUiThread { status.text = "BSP 加载失败：${localizeMessage(error)}" }
        }
    }

    private fun localizeMessage(message: String): String {
        val translations = listOf(
            "BSP file is empty or could not be read" to "BSP 文件为空或无法读取",
            "Only GoldSrc BSP30 files can be decompiled." to "仅支持 GoldSrc BSP30 格式",
            "BSP contains no models." to "BSP 文件不包含模型",
            "BSP contains no renderable polygon surfaces." to "BSP 中没有可渲染的多边形表面",
            "OpenGL viewport is not initialized" to "OpenGL 视图尚未初始化",
            "BSP imports are read-only." to "BSP 导入内容为只读",
            "Open a MAP document first; BSP imports are read-only." to "请先打开 MAP 文件；BSP 导入内容为只读",
            "Open a MAP file first. BSP imports are read-only." to "请先打开 MAP 文件；BSP 导入内容为只读",
            "Nothing is selected." to "当前没有选中对象",
            "Property key and value are required." to "属性名称和值不能为空",
            "Could not read property." to "无法读取属性",
            "Could not read entity classname." to "无法读取实体类名",
            "Entity classname is empty." to "实体类名不能为空",
            "Invalid entity classname or origin." to "实体类名或坐标无效",
            "Nothing to undo." to "没有可撤销的操作",
            "Nothing to redo." to "没有可重做的操作",
            "No structural issues found." to "未发现地图结构问题。",
            "Found " to "发现 ",
            " issue(s):" to " 个问题：",
            "[ERROR] " to "[错误] ",
            "[WARNING] " to "[警告] ",
            "Entity " to "实体 ",
            ", Brush " to "，实体块 ",
            ", Face " to "，面 ",
            "document contains no entities" to "地图不包含任何实体",
            "entity has no classname property" to "实体缺少 classname 属性",
            "classname is empty" to "classname 不能为空",
            "entity contains an empty property key" to "实体包含空属性名称",
            "duplicate entity property key: " to "重复的实体属性名称：",
            "duplicate targetname: " to "重复的 targetname：",
            "point entity has no origin" to "点实体缺少 origin 坐标",
            "origin must contain exactly three finite coordinates" to "origin 必须包含三个有效的有限数值坐标",
            "worldspawn should be the first entity" to "worldspawn 应当是地图中的第一个实体",
            "worldspawn has no brushes" to "worldspawn 不包含任何实体块",
            "brush has fewer than four faces" to "实体块的面数少于四个",
            "face has an empty texture name" to "面缺少纹理名称",
            "face contains invalid texture projection values" to "面的纹理投影参数无效",
            "face points are collinear or coincident" to "面的三个定义点共线或重合",
            "expected exactly one worldspawn entity" to "地图必须且只能包含一个 worldspawn 实体",
        )
        var result = message
        for ((english, chinese) in translations) result = result.replace(english, chinese)
        return result
    }

    private fun showMessage(message: String) {
        Toast.makeText(this, localizeMessage(message), Toast.LENGTH_LONG).show()
    }

    override fun onPause() {
        autosaveHandler.removeCallbacks(autosaveTask)
        saveRecoverySnapshot()
        surface.onPause()
        super.onPause()
    }

    override fun onBackPressed() {
        if (currentMapFileName != null && loadedBspBytes == null) saveRecoverySnapshot()
        super.onBackPressed()
    }

    override fun onResume() {
        super.onResume()
        surface.onResume()
        autosaveHandler.removeCallbacks(autosaveTask)
        autosaveHandler.postDelayed(autosaveTask, 15_000L)
    }

    override fun onDestroy() {
        if (::surface.isInitialized) surface.queueEvent { nativeRelease() }
        super.onDestroy()
    }

    companion object {
        init { System.loadLibrary("goldsrc_studio") }
    }
}
