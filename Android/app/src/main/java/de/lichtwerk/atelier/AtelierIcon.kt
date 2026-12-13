package de.lichtwerk.atelier

import android.graphics.*
import android.graphics.drawable.Drawable

/** Consistent, density-independent 24-unit symbols for the edit controls. */
class AtelierIcon(private val symbol: String, private val ink: Int, private val pixels: Int) : Drawable() {
    private val pen = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ink
        strokeWidth = 1.8f
        strokeCap = Paint.Cap.ROUND
        strokeJoin = Paint.Join.ROUND
        style = Paint.Style.STROKE
    }
    private val path = Path()
    override fun getIntrinsicWidth() = pixels
    override fun getIntrinsicHeight() = pixels
    override fun draw(c: Canvas) {
        c.save()
        c.translate(bounds.left.toFloat(), bounds.top.toFloat())
        c.scale(bounds.width()/24f,bounds.height()/24f)
        fun line(vararg v: Int) {
            path.reset()
            path.moveTo(v[0].toFloat(),v[1].toFloat())
            for (i in 2 until v.size step 2) path.lineTo(v[i].toFloat(),v[i+1].toFloat())
            c.drawPath(path,pen)
        }
        fun arc(l:Float,t:Float,r:Float,b:Float,start:Float,sweep:Float) =
            c.drawArc(l,t,r,b,start,sweep,false,pen)
        when(symbol) {
            "folder" -> {
                line(2,18,2,5,9,5,11,7,21,7,21,10)
                line(2,19,5,10,23,10,20,19,2,19)
            }
            "export" -> { line(12,15,12,3); line(7,8,12,3,17,8); line(4,14,4,20,20,20,20,14) }
            "undo", "redo" -> {
                if(symbol=="redo") c.scale(-1f,1f,12f,12f)
                line(8,5,3,10,8,15); line(3,10,15,10)
                arc(9f,10f,21f,22f,-90f,108f)
            }
            "reset" -> { arc(4f,4f,20f,20f,-145f,294f); line(5,3,5,9,11,9) }
            "back", "next" -> {
                if(symbol=="next") c.scale(-1f,1f,12f,12f)
                line(15,5,8,12,15,19)
            }
            "play" -> { pen.style = Paint.Style.FILL; line(6,3,21,12,6,21,6,3) }
            "pause" -> { pen.strokeWidth = 4f; line(8,5,8,19); line(16,5,16,19) }
            "sound", "mute" -> {
                line(3,9,7,9,12,5,12,19,7,15,3,15,3,9)
                if(symbol=="mute") { line(16,10,21,15); line(16,15,21,10) }
                else { arc(9f,7f,17f,17f,-42f,84f); arc(5f,3f,21f,21f,-45f,90f) }
            }
            "expand" -> repeat(4) { line(3,9,3,4,8,4); c.rotate(90f,12f,12f) }
            "split" -> {
                c.drawRoundRect(3f,5f,21f,19f,2f,2f,pen); line(12,2,12,22)
                line(6,8,6,16); line(9,8,9,16)
            }
            "close" -> { line(6,6,18,18); line(6,18,18,6) }
            "check" -> { pen.strokeWidth=2.8f; line(5,12,10,17,19,7) }
            "Looks" -> {
                c.drawRoundRect(3f,3f,14f,17f,2f,2f,pen)
                line(17,7,21,8,17,21,7,19); line(6,13,11,13)
            }
            "Licht" -> {
                c.drawCircle(12f,12f,5f,pen)
                repeat(8) { line(12,2,12,4); c.rotate(45f,12f,12f) }
            }
            "Farbe" -> {
                c.drawCircle(12f,8f,5.4f,pen)
                c.drawCircle(8f,15f,5.4f,pen);c.drawCircle(16f,15f,5.4f,pen)
            }
            "Schein" -> {
                line(10,4,12,10,18,12,12,14,10,20,8,14,2,12,8,10,10,4)
                line(19,3,19,8);line(16,5,22,5)
            }
            "Textur" -> {
                pen.style = Paint.Style.FILL
                for(y in 0..3) for(x in 0..3) c.drawCircle(4.5f+5*x,4.5f+5*y,1.9f-.34f*x,pen)
            }
            "Bild" -> { c.drawRoundRect(3f,4f,21f,20f,2f,2f,pen); c.drawCircle(8f,9f,1.5f,pen);line(4,18,10,13,13,16,17,11,21,15) }
        }
        c.restore()
    }
    override fun setAlpha(alpha: Int) { pen.alpha=alpha; invalidateSelf() }
    override fun setColorFilter(filter: ColorFilter?) { pen.colorFilter=filter; invalidateSelf() }
    @Deprecated("Deprecated in Java") override fun getOpacity() = PixelFormat.TRANSLUCENT
}
