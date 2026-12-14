package de.lichtwerk.atelier

import kotlin.math.abs

// Keep the pixel under the fingers stationary until the crop reaches an edge.
fun anchor(size:Float,fit:Float,point:Float,pan:Float,zoom:Float,next:Float):Float {
    val prev=fit*zoom
    val start=(size-prev)/2 + (.5f-pan)*maxOf(0f,prev-size)
    val extra=fit*next-size
    if (extra<=0) return .5f
    return (((point-start)*next/zoom-point)/extra).coerceIn(0f,1f)
}

fun precisionFactor(distanceDp:Float) =
    (1f + (abs(distanceDp)-24f).coerceAtLeast(0f)/20f).coerceAtMost(10f)

fun timeAt(durationUs:Long, progress:Int, steps:Int):Long =
    (durationUs * (progress.toDouble()/steps)).toLong().coerceIn(0L,durationUs)
