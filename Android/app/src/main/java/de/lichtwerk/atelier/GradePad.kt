package de.lichtwerk.atelier

import android.content.Context
import android.graphics.*
import android.view.MotionEvent
import android.view.View
import android.view.HapticFeedbackConstants
import kotlin.math.*

/** A two-axis control with labelled directions. The numeric sliders remain independently usable. */
class GradePad(ctx: Context, private val tab: Int, private val edit: Edit, private val defaults: FloatArray,
    private val horizontal: Int, private val vertical: Int, private val begin: () -> Unit,
    private val update: () -> Unit, private val end: () -> Unit) : View(ctx) {
    private val unit = resources.displayMetrics.density
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val rect = RectF()
    private var gradient: Shader? = null
    private val labels = when(tab) {
        0,2 -> "Kühl  ·  Warm" to "Grün  ·  Magenta"
        1 -> "Tiefen" to "Lichter"
        3 -> "Rot  ·  Gold" to "Halation"
        else -> "Fein  ·  Grob" to "Filmkorn"
    }
    init { contentDescription = "${labels.first} horizontal, ${labels.second} vertikal" }
    override fun onSizeChanged(w:Int,h:Int,oldw:Int,oldh:Int) {
        rect.set(0f,0f,w.toFloat(),h.toFloat())
        val colors = when(tab) {
            0,2 -> intArrayOf(0xff214a68.toInt(),0xff383a40.toInt(),0xff805830.toInt())
            1 -> intArrayOf(0xff24262e.toInt(),0xff3d4048.toInt(),0xff63656b.toInt())
            3 -> intArrayOf(0xff812721.toInt(),0xff934321.toInt(),0xff97641e.toInt())
            else -> intArrayOf(0xff36383e.toInt(),0xff494a50.toInt())
        }
        gradient = LinearGradient(0f,0f,w.toFloat(),0f,colors,null,Shader.TileMode.CLAMP)
    }
    override fun onDraw(canvas:Canvas) {
        val w = width.toFloat(); val h = height.toFloat()
        paint.style = Paint.Style.FILL; paint.shader = gradient
        canvas.drawRoundRect(rect,11*unit,11*unit,paint)
        paint.shader = null
        if (tab == 4) {
            val rnd = java.util.Random(22)
            repeat(1800) {
                val x = rnd.nextFloat(); val y = rnd.nextFloat()
                paint.color = Color.argb((80*(1-y)).toInt(),235,235,235)
                canvas.drawCircle(x*w,y*h,(.24f + x*.82f)*unit,paint)
            }
        }
        val pad = 12*unit
        fun norm(d: Int) = ((edit.v[d]-controls[d].low)/(controls[d].high-controls[d].low)).coerceIn(0f,1f)
        val x = pad + norm(horizontal)*(w-2*pad)
        val y = pad + (1-norm(vertical))*(h-2*pad)
        paint.strokeWidth = unit*.65f
        for(i in 1..3) {
            paint.color = if(i==2) 0x55ffffff else 0x21ffffff
            canvas.drawLine(w*i/4,0f,w*i/4,h,paint)
            canvas.drawLine(0f,h*i/4,w,h*i/4,paint)
        }
        paint.color = 0x99ffffff.toInt()
        canvas.drawLine(x,0f,x,h,paint); canvas.drawLine(0f,y,w,y,paint)
        paint.color = Color.WHITE; paint.textSize = 11*unit
        paint.setShadowLayer(4*unit,0f,unit,Color.BLACK)
        canvas.drawText(labels.second+"  ↑",10*unit,17*unit,paint)
        paint.textAlign = Paint.Align.RIGHT
        canvas.drawText(labels.first+"  →",w-10*unit,h-10*unit,paint)
        paint.textAlign = Paint.Align.LEFT; paint.clearShadowLayer()
        paint.color = 0xff16171b.toInt()
        canvas.drawCircle(x,y,9*unit,paint)
        paint.color = Color.WHITE
        canvas.drawCircle(x,y,7.5f*unit,paint)
        paint.color = 0xff222328.toInt()
        canvas.drawCircle(x,y,4.7f*unit,paint)
    }
    override fun onTouchEvent(event:MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> { parent.requestDisallowInterceptTouchEvent(true); begin() }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> { end(); return true }
            MotionEvent.ACTION_MOVE -> Unit
            else -> return true
        }
        val pad = 12*unit
        fun set(d:Int, f:Float) {
            val c = controls[d]
            val raw = c.low + f.coerceIn(0f,1f)*(c.high-c.low)
            val home = abs(raw-defaults[d])<(c.high-c.low)*.018f
            if (home && edit.v[d]!=defaults[d]) performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
            edit.v[d] = if (home) defaults[d] else if (c.high-c.low <= 6) round(raw*100)/100 else round(raw)
        }
        set(horizontal,(event.x-pad)/(width-2*pad))
        set(vertical,1-(event.y-pad)/(height-2*pad))
        invalidate(); update()
        return true
    }
}
