package de.lichtwerk.atelier

import android.app.Instrumentation
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.Bundle
import android.util.Log
import android.view.View as Widget
import android.view.ViewGroup
import kotlin.math.min

/** Debug-only layout regression check. Draw only the editor's own view tree, excluding the SurfaceView. */
class LayoutCheck : Instrumentation() {
    override fun onCreate(arguments: Bundle?) { super.onCreate(arguments); start() }
    override fun onStart() {
        val ctx=targetContext
        val screen=startActivitySync(Intent(ctx, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MainActivity
        val cls=MainActivity::class.java
        fun field(name:String)=cls.getDeclaredField(name).apply { isAccessible=true }
        fun call(name:String) = cls.getDeclaredMethod(name).apply { isAccessible=true }.invoke(screen)
        val results=StringBuilder()
        fun inspect(tag:String, w:Int, h:Int, aspect:Float, tab:Int) {
            val root=field("editor").get(screen) as ViewGroup
            val preview=(field("stage").get(screen) as ViewGroup).getChildAt(1)
            val panel=field("panel").get(screen) as ViewGroup
            val strip=field("lookStrip").get(screen) as ViewGroup
            val sliders=field("sliders").get(screen) as ViewGroup
            field("lastLayout").set(screen,"")
            field("tab").setInt(screen,tab)
            field("frameAspect").setFloat(screen,aspect)
            fun layout() {
                root.measure(Widget.MeasureSpec.makeMeasureSpec(w,Widget.MeasureSpec.EXACTLY),
                    Widget.MeasureSpec.makeMeasureSpec(h,Widget.MeasureSpec.EXACTLY))
                root.layout(0,0,w,h)
            }
            layout(); call("sizeEditor"); layout(); call("revealLook")
            val viewW=min(preview.width.toFloat(), preview.height*aspect)
            check(viewW>0 && panel.width>0 && panel.height>0)
            val overflow=if(tab<0) strip.getChildAt(0).height-strip.height else sliders.height-(sliders.parent.parent as Widget).height
            val dims="$tag ${w}x$h image=${viewW.toInt()}x${(viewW/aspect).toInt()} panel=${panel.width}x${panel.height} overflow=$overflow"
            results.appendLine(dims)
            Log.i(TAG,dims)
            call("alignSelection")
            check(overflow<=0 || tab>=0) { "Clipped thumbnails" }
            val image=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888)
            val canvas=Canvas(image)
            canvas.drawColor(0xff101114.toInt())
            root.draw(canvas)
            val engine = field("engine").get(screen) as Engine
            val reader = android.media.ImageReader.newInstance(preview.width,preview.height,android.graphics.PixelFormat.RGBA_8888,3)
            engine.surface(reader.surface,preview.width,preview.height)
            try {
                for (i in 0..80) {
                    val frame = reader.acquireLatestImage()
                    if(frame!=null) {
                        frame.use {
                            val p = it.planes[0]
                            val bmp=Bitmap.createBitmap(p.rowStride/4,it.height,Bitmap.Config.ARGB_8888)
                            bmp.copyPixelsFromBuffer(p.buffer)
                            canvas.drawBitmap(bmp,android.graphics.Rect(0,0,it.width,it.height),
                                android.graphics.Rect(preview.left,preview.top,preview.right,preview.bottom),null)
                            bmp.recycle()
                        }
                        break
                    }
                    Thread.sleep(8)
                }
            } finally { engine.surface(null,0,0); reader.close() }
            val ratio=1200f/maxOf(w,h)
            val proof=Bitmap.createScaledBitmap(image,(w*ratio).toInt(),(h*ratio).toInt(),true)
            ctx.openFileOutput("layout-$tag.jpg",0).use { proof.compress(Bitmap.CompressFormat.JPEG,93,it) }
            proof.recycle()
            image.recycle()
        }
        try {
            for(i in 0..60) {
                var ready=false
                runOnMainSync { ready=field("loaded").getBoolean(screen) && (field("thumbs").get(screen) as List<*>).isNotEmpty() }
                if(ready) break
                Thread.sleep(100)
            }
            runOnMainSync {
                try {
                    inspect("wide",2280,1080,3840f/1608,-1)
                    inspect("wide-tools",2280,1080,3840f/1608,3)
                    inspect("portrait",1080,2184,3840f/1608,-1)
                    inspect("portrait-tools",1080,2184,3840f/1608,3)
                    inspect("vertical",1080,2184,9f/16,-1)
                    inspect("standard",2280,1080,16f/9,-1)
                } catch(e: Throwable) { results.appendLine("Error: $e"); Log.e(TAG,"layout",e) }
            }
        } finally {
            finish(if ("Error:" in results) 0 else -1, Bundle().apply { putString("layout",results.toString()) })
        }
    }
}
