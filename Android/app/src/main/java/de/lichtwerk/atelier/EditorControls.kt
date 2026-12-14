package de.lichtwerk.atelier

import android.content.Context
import android.graphics.*
import android.media.MediaMetadataRetriever
import android.net.Uri
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.ViewConfiguration
import android.widget.SeekBar
import java.util.concurrent.Executors
import kotlin.math.*

/** Keep native keyboard and accessibility actions. Horizontal motion is relative
 * to the value at touch-down, so a vertical scroll never moves a dial. */
class EditTrack @JvmOverloads constructor(ctx: Context, private val film: Boolean = false) : SeekBar(ctx) {
    private val unit = resources.displayMetrics.density
    private val margin = (if (film) 5 else 9) * unit
    private val brush = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
    private val bounds = RectF()
    private val mask = Path()
    private val slop = ViewConfiguration.get(ctx).scaledTouchSlop
    private val frames = arrayOfNulls<Bitmap>(10)
    private var startX = 0f
    private var startY = 0f
    private var lastX = 0f
    private var cursor = 0f
    private var tracking = false
    private var vertical = false
    var home = 0
    var begin: () -> Unit = {}
    var change: (Int) -> Unit = {}
    var finish: () -> Unit = {}
    init {
        setWillNotDraw(false)
        thumb = null
        progressDrawable = null
        background = null
        max = if (film) 1_000_000 else 1000
        setPadding(margin.roundToInt(),0,margin.roundToInt(),0)
        setOnSeekBarChangeListener(object : OnSeekBarChangeListener {
            override fun onProgressChanged(s: SeekBar, p: Int, user: Boolean) {
                if (user) { begin(); change(p); finish() }
                invalidate()
            }
            override fun onStartTrackingTouch(s: SeekBar) {}
            override fun onStopTrackingTouch(s: SeekBar) {}
        })
    }
    fun frame(index: Int, b: Bitmap) { frames[index] = b; invalidate() }
    fun clearFrames() { frames.fill(null); invalidate() }
    private fun start() {
        tracking = true
        parent.requestDisallowInterceptTouchEvent(true)
        isPressed = true
        begin()
        invalidate()
    }
    private fun update(x: Float, y: Float, absolute: Boolean) {
        val span = (width-2*margin).coerceAtLeast(1f)
        // Slide away from the track for progressively finer control.
        val fine = precisionFactor((y-startY)/unit)
        cursor = if (absolute) (x-margin)/span else cursor + (x-lastX)/span/fine
        cursor = cursor.coerceIn(0f,1f)
        lastX = x
        var next = (cursor*max).roundToInt()
        if (!film && abs(next-home) <= 8/fine) {
            if (progress != home) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
            next = home
        }
        if (next != progress) { progress = next; change(next) }
    }
    override fun performClick() = super.performClick()
    override fun onTouchEvent(e: MotionEvent): Boolean {
        if (!isEnabled) return false
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                startX=e.x; lastX=e.x; startY=e.y; vertical=false
                cursor=progress.toFloat()/max
                if (film) { start(); update(e.x,e.y,true) }
            }
            MotionEvent.ACTION_MOVE -> {
                val dx=abs(e.x-startX); val dy=abs(e.y-startY)
                if (!tracking && dy>slop && dy>dx) vertical=true
                if (!vertical && !tracking && dx>slop) start()
                if (tracking) update(e.x,e.y,false)
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                if (e.actionMasked==MotionEvent.ACTION_UP && !vertical) {
                    if (!tracking) { start(); update(e.x,e.y,true); performClick() }
                    else update(e.x,e.y,false)
                }
                if (tracking) {
                    tracking=false; isPressed=false
                    parent.requestDisallowInterceptTouchEvent(false)
                    finish(); invalidate()
                }
            }
        }
        return true
    }
    override fun onDraw(canvas: Canvas) {
        val y = height*.5f
        val span = width-2*margin
        if (span<=0) return
        val x = margin+span*progress/max
        val accent = 0xffffac76.toInt()
        if (film) {
            bounds.set(margin,y-15*unit,width-margin,y+15*unit)
            mask.rewind(); mask.addRoundRect(bounds,6*unit,6*unit,Path.Direction.CW)
            canvas.save(); canvas.clipPath(mask); canvas.drawColor(0xff303139.toInt())
            val slot=span/frames.size
            for (i in frames.indices) {
                val b=frames[i] ?: continue
                val left=margin+i*slot
                val k=max(slot/b.width,30*unit/b.height)
                val cx=left+slot/2; val w=b.width*k/2; val h=b.height*k/2
                canvas.save(); canvas.clipRect(left,0f,left+slot+.5f,height.toFloat())
                bounds.set(cx-w,y-h,cx+w,y+h)
                canvas.drawBitmap(b,null,bounds,brush)
                canvas.restore()
            }
            brush.color=0x52000000
            canvas.drawRect(margin,0f,x,height.toFloat(),brush)
            canvas.restore()
            brush.color=accent
            canvas.drawRoundRect(x-1.3f*unit,y-19*unit,x+1.3f*unit,y+19*unit,unit,unit,brush)
            canvas.drawRoundRect(x-4*unit,y-19*unit,x+4*unit,y-15*unit,unit,unit,brush)
        } else {
            val zero=margin+span*home/max
            brush.strokeCap=Paint.Cap.ROUND; brush.strokeWidth=3*unit
            brush.color=0xff424349.toInt()
            canvas.drawLine(margin,y,width-margin,y,brush)
            brush.color=accent
            canvas.drawLine(zero,y,x,y,brush)
            brush.strokeWidth=1.5f*unit
            canvas.drawLine(zero,y-4*unit,zero,y+4*unit,brush)
            if (isPressed) {
                brush.color=0x44ffac76
                canvas.drawCircle(x,y,13*unit,brush)
            }
            brush.color=if (isPressed) accent else 0xfff6f5f1.toInt()
            canvas.drawCircle(x,y,(if (isPressed) 8 else 6)*unit,brush)
        }
    }
}

/** Separate from the preview decoder. A new clip invalidates queued work. */
class Filmstrip(private val track: EditTrack) {
    private val worker = Executors.newSingleThreadExecutor()
    @Volatile private var generation = 0
    fun clear() { generation++; track.clearFrames() }
    fun close() { generation++; worker.shutdownNow() }
    fun load(uri: Uri, duration: Long) {
        val ticket=++generation
        val ctx=track.context.applicationContext
        worker.execute {
            if (generation!=ticket) return@execute
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND)
            try {
                MediaMetadataRetriever().use { reader ->
                    reader.setDataSource(ctx,uri)
                    for (i in 0 until 10) {
                        if (ticket!=generation) break
                        val b=reader.getScaledFrameAtTime(duration*(2*i+1)/20,
                            MediaMetadataRetriever.OPTION_CLOSEST,144,144) ?: continue
                        track.post { if (ticket==generation) track.frame(i,b) }
                    }
                }
            } catch (_: Exception) { /* The playhead also works without thumbnails. */ }
        }
    }
}
