package de.lichtwerk.atelier

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Gainmap
import android.media.MediaCodecInfo
import android.media.MediaCodecInfo.CodecProfileLevel as Profile
import android.media.MediaCodecList
import android.media.MediaExtractor
import android.media.MediaFormat
import android.net.Uri
import java.nio.ByteBuffer
import kotlin.math.log2
import kotlin.math.pow
import kotlin.math.roundToInt

enum class Output(val label: String) {
    CAMERA("Kamera HDR · OPPO (Dolby Vision)"), CAMERA_HLG("Kamera HDR · HLG"),
    SDR("SDR"), CHAT("WhatsApp · SDR (H.264)"), HLG("HDR · HLG 10 Bit"), MOBILE("HDR · Handy (helleres HLG)"), DOLBY("Dolby Vision 8.4 · HLG"), PHOTO("Ultra HDR · JPEG");

    val hdrMode get() = when (this) { CAMERA, CAMERA_HLG -> 3; MOBILE -> 2; DOLBY, HLG -> 1; else -> 0 }
    val mime get() = when (this) {
        CHAT -> MediaFormat.MIMETYPE_VIDEO_AVC
        CAMERA, DOLBY -> MediaFormat.MIMETYPE_VIDEO_DOLBY_VISION
        else -> MediaFormat.MIMETYPE_VIDEO_HEVC
    }
    val profile get() = if (this == DOLBY || this == CAMERA) Profile.DolbyVisionProfileDvheSt else Profile.HEVCProfileMain10

    fun encoder(tenBit: Boolean, w: Int, h: Int): Pair<String, Int>? {
        require(tenBit || hdrMode == 0)
        val want = if (tenBit) MediaCodecInfo.CodecCapabilities.COLOR_FormatYUVP010 else MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible
        for (info in MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos) {
            if (!info.isEncoder || !info.isHardwareAccelerated || mime !in info.supportedTypes) continue
            val caps = info.getCapabilitiesForType(mime)
            if (want !in caps.colorFormats) continue
            if (tenBit && caps.profileLevels.none { it.profile == profile }) continue
            if (this != SDR && caps.videoCapabilities?.isSizeSupported(w, h) == false) continue
            return info.name to want
        }
        return null
    }

    // Check the final container as read by Android before publishing it to the gallery.
    fun verifyVideo(fd: java.io.FileDescriptor) {
        val ex = MediaExtractor()
        try {
            ex.setDataSource(fd)
            check((0 until ex.trackCount).any {
                val f = ex.getTrackFormat(it)
                f.getString(MediaFormat.KEY_MIME) == mime &&
                    f.getInteger(MediaFormat.KEY_PROFILE, -1) == profile &&
                    f.getInteger(MediaFormat.KEY_COLOR_STANDARD, -1) == MediaFormat.COLOR_STANDARD_BT2020 &&
                    f.getInteger(MediaFormat.KEY_COLOR_TRANSFER, -1) == MediaFormat.COLOR_TRANSFER_HLG &&
                    f.getInteger(MediaFormat.KEY_COLOR_RANGE, MediaFormat.COLOR_RANGE_LIMITED) == MediaFormat.COLOR_RANGE_LIMITED
            }) { "Encoder hat $label nicht korrekt geschrieben. " + if (this == DOLBY || this == CAMERA) "Bitte HDR · HLG wählen." else "Bitte SDR wählen." }
        } finally { ex.release() }
    }
}

@android.annotation.TargetApi(34)
object UltraHdr {
    // Same highlight curve as video, using the JPEG base's sRGB transfer.
    // The map stores log2(gain) / log2(4). Average 2x2 blocks, including odd edges.
    private val codes = IntArray(256) {
        val c = it / 255.0
        val x = if (c <= .04045) c / 12.92 else ((c + .055) / 1.055).pow(2.4)
        (127.5 * log2(1 + 3*x*x)).roundToInt()
    }
    fun attach(base: Bitmap) {
        val w = base.width
        val map = Bitmap.createBitmap((w+1)/2, (base.height+1)/2, Bitmap.Config.ALPHA_8)
        val data = ByteBuffer.allocateDirect(map.byteCount)
        val rows = IntArray(w*2)
        for (y in 0 until map.height) {
            val count = minOf(2, base.height - 2*y)
            base.getPixels(rows, 0, w, 0, 2*y, w, count)
            for (x in 0 until map.width) {
                val cols = minOf(2, w - 2*x)
                var sum = 0
                for (j in 0 until count) for (i in 0 until cols) {
                    val p = rows[j*w + 2*x + i]
                    sum += codes[maxOf((p shr 16) and 255, (p shr 8) and 255, p and 255)]
                }
                data.put(y*map.rowBytes+x, (sum / (count*cols)).toByte())
            }
        }
        map.copyPixelsFromBuffer(data)
        base.gainmap = Gainmap(map).apply {
            setRatioMin(1f, 1f, 1f)
            setRatioMax(4f, 4f, 4f)
            setGamma(1f, 1f, 1f)
            setEpsilonSdr(0f, 0f, 0f)
            setEpsilonHdr(0f, 0f, 0f)
            setMinDisplayRatioForHdrTransition(1f)
            setDisplayRatioForFullHdr(4f)
        }
    }
    fun verify(ctx: Context, target: Uri) {
        val opts = BitmapFactory.Options().apply { inSampleSize = 4 }
        val saved = ctx.contentResolver.openInputStream(target)?.use { BitmapFactory.decodeStream(it, null, opts) }
        try {
            check(saved?.hasGainmap() == true) { "Android hat keine HDR-Helligkeitskarte gespeichert." }
        } finally { saved?.recycle() }
    }
}
