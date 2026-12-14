package de.lichtwerk.atelier

import android.content.ContentValues
import android.content.Context
import android.graphics.Bitmap
import android.graphics.ColorSpace
import android.graphics.ImageDecoder
import android.graphics.ImageFormat
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.media.ExifInterface
import android.media.Image
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaCodecInfo.CodecProfileLevel as Profile
import android.media.MediaExtractor
import android.media.MediaFormat
import android.net.Uri
import android.opengl.GLES31 as G
import android.os.Environment
import android.provider.MediaStore
import android.provider.OpenableColumns
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

fun displayName(ctx: Context, uri: Uri): String =
    ctx.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
        if (it.moveToFirst()) it.getString(0) else null
    } ?: uri.lastPathSegment ?: "Datei"

fun isPhoto(ctx: Context, uri: Uri): Boolean {
    val type = ctx.contentResolver.getType(uri) ?: ""
    if (type.startsWith("image/")) return true
    val n = displayName(ctx, uri).lowercase()
    return listOf(".dng", ".jpg", ".jpeg", ".heic", ".heif", ".png", ".tif", ".tiff").any { n.endsWith(it) }
}

// What Movie::open and detect() read from a video.
class Clip(ctx: Context, val uri: Uri) {
    val extractor = MediaExtractor()
    val track: Int
    val format: MediaFormat
    val mime: String
    val w: Int; val h: Int; val rot: Int
    val fps: Float
    val durationUs: Long
    val hdrTransfer: Int
    val tenBit: Boolean
    val mode: Int        // 0 = O-Log2, 2 = Rec.709 (Library.h detect)
    val full: Boolean
    val kr: Float; val kb: Float
    val bitrate: Int
    init {
        extractor.setDataSource(ctx, uri, null)
        track = (0 until extractor.trackCount).first { extractor.getTrackFormat(it).getString(MediaFormat.KEY_MIME)!!.startsWith("video/") }
        extractor.selectTrack(track)
        format = extractor.getTrackFormat(track)
        mime = format.getString(MediaFormat.KEY_MIME)!!
        w = format.getInteger(MediaFormat.KEY_WIDTH); h = format.getInteger(MediaFormat.KEY_HEIGHT)
        rot = if (format.containsKey(MediaFormat.KEY_ROTATION)) format.getInteger(MediaFormat.KEY_ROTATION) else 0
        fps = if (format.containsKey(MediaFormat.KEY_FRAME_RATE)) format.getNumber(MediaFormat.KEY_FRAME_RATE)?.toFloat()?.takeIf { it in 1f..480f } ?: 30f else 30f
        durationUs = if (format.containsKey(MediaFormat.KEY_DURATION)) format.getLong(MediaFormat.KEY_DURATION) else 0
        val profile = if (format.containsKey(MediaFormat.KEY_PROFILE)) format.getInteger(MediaFormat.KEY_PROFILE) else -1
        val standard = if (format.containsKey(MediaFormat.KEY_COLOR_STANDARD)) format.getInteger(MediaFormat.KEY_COLOR_STANDARD) else 0
        val transfer = if (format.containsKey(MediaFormat.KEY_COLOR_TRANSFER)) format.getInteger(MediaFormat.KEY_COLOR_TRANSFER) else 0
        full = format.containsKey(MediaFormat.KEY_COLOR_RANGE) && format.getInteger(MediaFormat.KEY_COLOR_RANGE) == MediaFormat.COLOR_RANGE_FULL
        hdrTransfer = when (transfer) {
            MediaFormat.COLOR_TRANSFER_HLG -> 1
            MediaFormat.COLOR_TRANSFER_ST2084 -> 2
            else -> 0
        }
        tenBit = hdrTransfer != 0 || (mime == MediaFormat.MIMETYPE_VIDEO_HEVC && profile in listOf(Profile.HEVCProfileMain10, Profile.HEVCProfileMain10HDR10, Profile.HEVCProfileMain10HDR10Plus)) ||
            standard == MediaFormat.COLOR_STANDARD_BT2020
        mode = if (standard == MediaFormat.COLOR_STANDARD_BT2020 && transfer == MediaFormat.COLOR_TRANSFER_SDR_VIDEO) 0 else 2
        val wide = standard == MediaFormat.COLOR_STANDARD_BT2020
        val sd = standard == MediaFormat.COLOR_STANDARD_BT601_PAL || standard == MediaFormat.COLOR_STANDARD_BT601_NTSC
        kr = if (wide) .2627f else if (sd) .299f else .2126f
        kb = if (wide) .0593f else if (sd) .114f else .0722f
        bitrate = if (format.containsKey(MediaFormat.KEY_BIT_RATE)) format.getInteger(MediaFormat.KEY_BIT_RATE) else 0
    }
    val ow get() = if (rot % 180 != 0) h else w
    val oh get() = if (rot % 180 != 0) w else h
    fun release() = extractor.release()
}

// Hardware decoder in buffer mode: the planes arrive as Images (10 bit as P010), so the shader
// unpacks exactly the values Export.h unpacks, without a driver colour conversion in between.
const val EXTERNAL = "#define DIRECT_YUV\n#extension GL_OES_EGL_image_external_essl3 : require\n#extension GL_EXT_YUV_target : require\n"

// Direct hardware decoder output. EXT_YUV_target gives us the original Y, Cb and Cr
// without the system applying a second colour transform to log footage.
class ExternalFrames(private val width: Int, private val height: Int) {
    private val target = android.opengl.GLES11Ext.GL_TEXTURE_EXTERNAL_OES
    private val texture = IntArray(1)
    private val frames = java.util.concurrent.Semaphore(0)
    private val matrix = FloatArray(16)
    private val stream: android.graphics.SurfaceTexture
    val surface: android.view.Surface
    init {
        G.glGenTextures(1, texture, 0)
        G.glActiveTexture(G.GL_TEXTURE0)
        G.glBindTexture(target, texture[0])
        G.glTexParameteri(target, G.GL_TEXTURE_MIN_FILTER, G.GL_NEAREST)
        G.glTexParameteri(target, G.GL_TEXTURE_MAG_FILTER, G.GL_NEAREST)
        stream = android.graphics.SurfaceTexture(texture[0])
        stream.setOnFrameAvailableListener({ frames.release() }, android.os.Handler(android.os.Looper.getMainLooper()))
        surface = android.view.Surface(stream)
    }
    // SurfaceTexture insets cropped YUV planes by one texel to protect bilinear samples.
    // Nearest sampling needs those pixels back, or a full-size export duplicates two rows.
    private fun restoreEdge(axis: Int, offset: Int, size: Int) {
        val scale = kotlin.math.abs(matrix[axis])
        if (scale <= 0f || scale >= 1f || size <= 2) return
        val padded = (size - 2) / scale
        val n = padded.roundToInt()
        if (n <= size || kotlin.math.abs(padded - n) > .005f) return
        val direction = if (matrix[axis] > 0) 1 else -1
        val edge = matrix[offset] * n
        if (kotlin.math.abs(edge - edge.roundToInt()) > .005f) return
        val origin = edge.roundToInt() - direction
        if (origin !in 0..n || origin + direction * size !in 0..n) return
        matrix[axis] = direction * size.toFloat() / n
        matrix[offset] = origin.toFloat() / n
    }
    fun acquire() {
        check(frames.tryAcquire(2, java.util.concurrent.TimeUnit.SECONDS)) { "Decoder liefert keine Oberfläche" }
        G.glActiveTexture(G.GL_TEXTURE0)
        stream.updateTexImage()
        stream.getTransformMatrix(matrix)
        if (matrix[1] == 0f && matrix[4] == 0f) {
            restoreEdge(0, 12, width)
            restoreEdge(5, 13, height)
        }
    }
    fun bind(p: Program) {
        G.glActiveTexture(G.GL_TEXTURE0)
        G.glBindTexture(target, texture[0])
        G.glUniform1i(p.loc("decoded"), 0)
        G.glUniformMatrix4fv(p.loc("transform"), 1, false, matrix, 0)
    }
    fun release() {
        surface.release(); stream.release(); G.glDeleteTextures(1, texture, 0)
    }
}

class Decoder(private val clip: Clip, val direct: ExternalFrames? = null) {
    private val codec: MediaCodec = MediaCodec.createDecoderByType(clip.mime)
    private val info = MediaCodec.BufferInfo()
    private var submitted = false
    private var inputDone = false
    var ended = false; private set
    init {
        val f = MediaFormat(clip.format)
        if (direct == null) f.setInteger(MediaFormat.KEY_COLOR_FORMAT, if (clip.tenBit) MediaCodecInfo.CodecCapabilities.COLOR_FormatYUVP010 else MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible)
        f.setInteger(MediaFormat.KEY_PRIORITY, 0)       // real time
        f.setFloat(MediaFormat.KEY_OPERATING_RATE, clip.fps)
        try {
            if (direct != null) {
                f.setInteger(MediaFormat.KEY_ROTATION, 0)
                codec.configure(f, direct.surface, null, 0)
            } else {
                try { codec.configure(f, null, null, 0) } catch (e: Exception) {
                    codec.reset()
                    f.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible)
                    codec.configure(f, null, null, 0)
                }
            }
            codec.start()
        } catch (e: Exception) { codec.release(); throw e }
    }
    fun transfer(index: Int, s: Source) {
        if (direct != null) {
            codec.releaseOutputBuffer(index, true)
            direct.acquire()
            s.external = direct
            s.w = clip.w; s.h = clip.h; s.bits = if (clip.tenBit) 10 else 8
        } else {
            s.external = null
            try { checkNotNull(image(index)) { "Decoder liefert kein Bild" }.use { Planes.upload(it, s) } }
            finally { done(index) }
        }
    }
    fun seek(us: Long) {
        clip.extractor.seekTo(us, MediaExtractor.SEEK_TO_PREVIOUS_SYNC)
        // Flushing immediately after start may discard the codec configuration (HEVC VPS/SPS/PPS).
        if (submitted) codec.flush()
        inputDone = false; ended = false
    }
    private fun feed() {
        while (!inputDone) {
            val i = codec.dequeueInputBuffer(0)
            if (i < 0) return
            submitted = true
            val n = clip.extractor.readSampleData(codec.getInputBuffer(i)!!, 0)
            if (n < 0) { codec.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM); inputDone = true }
            else { codec.queueInputBuffer(i, 0, n, clip.extractor.sampleTime, 0); clip.extractor.advance() }
        }
    }
    // A decoded frame or null after timeoutUs. Call done(index) when finished with the image.
    fun next(timeoutUs: Long): Pair<Int, Long>? {
        if (ended) return null
        val until = System.nanoTime() + timeoutUs * 1000
        while (true) {
            feed()
            val o = codec.dequeueOutputBuffer(info, 2000)
            if (o >= 0) {
                ended = info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0
                if (info.size == 0) {
                    codec.releaseOutputBuffer(o, false)
                    if (ended) return null
                    continue
                }
                return o to info.presentationTimeUs
            }
            if (System.nanoTime() > until) return null
        }
    }
    fun image(index: Int): Image? = codec.getOutputImage(index)
    fun done(index: Int) = codec.releaseOutputBuffer(index, false)
    fun release() { try { codec.stop() } catch (_: Exception) {}; codec.release(); direct?.release() }
}

// Decoder planes into integer textures (the grade kernel's Yt / UVt / Vt).
object Planes {
    fun texture(format: Int, w: Int, h: Int): Int {
        val t = IntArray(1); G.glGenTextures(1, t, 0)
        G.glBindTexture(G.GL_TEXTURE_2D, t[0])
        G.glTexStorage2D(G.GL_TEXTURE_2D, 1, format, w, h)
        G.glTexParameteri(G.GL_TEXTURE_2D, G.GL_TEXTURE_MIN_FILTER, G.GL_NEAREST)
        G.glTexParameteri(G.GL_TEXTURE_2D, G.GL_TEXTURE_MAG_FILTER, G.GL_NEAREST)
        return t[0]
    }
    private var spare: ByteBuffer? = null
    // One plane; the last row of a plane buffer may stop at its last sample, so send it separately.
    private fun plane(tex: Int, buf: ByteBuffer, rowStride: Int, texel: Int, w: Int, h: Int, format: Int, type: Int) {
        G.glBindTexture(G.GL_TEXTURE_2D, tex)
        G.glPixelStorei(G.GL_UNPACK_ALIGNMENT, 1)
        G.glPixelStorei(G.GL_UNPACK_ROW_LENGTH, rowStride / texel)
        val b = buf.duplicate(); b.position(0)
        val need = rowStride.toLong() * (h - 1) + w.toLong() * texel
        if (b.remaining() >= need) { G.glTexSubImage2D(G.GL_TEXTURE_2D, 0, 0, 0, w, h, format, type, b); return }
        if (h > 1) G.glTexSubImage2D(G.GL_TEXTURE_2D, 0, 0, 0, w, h - 1, format, type, b)
        val last = w * texel
        if (spare == null || spare!!.capacity() < last) spare = ByteBuffer.allocateDirect(last).order(ByteOrder.nativeOrder())
        val s = spare!!; s.clear()
        val from = b.duplicate(); from.position(rowStride * (h - 1)); from.limit(min(b.capacity(), from.position() + last))
        s.put(from); while (s.position() < last) s.put(0); s.flip()
        G.glPixelStorei(G.GL_UNPACK_ROW_LENGTH, 0)
        G.glTexSubImage2D(G.GL_TEXTURE_2D, 0, 0, h - 1, w, 1, format, type, s)
    }
    fun upload(img: Image, s: Source) {
        val p = img.planes
        val bits = if (img.format == ImageFormat.YCBCR_P010) 10 else 8
        val planar = p[1].pixelStride == (if (bits == 10) 2 else 1)
        val crop = img.cropRect
        val w = crop.width(); val h = crop.height()
        check(crop.left == 0 && crop.top == 0) { "Unerwarteter Bildausschnitt $crop" }
        if (s.yTex == 0 || s.w != w || s.h != h || s.bits != bits || s.planar != planar) {
            android.util.Log.i(TAG, "Eingang ${img.width}×${img.height} → ${w}×$h, $bits Bit, ${p.map { it.rowStride to it.pixelStride }}")
            val old = intArrayOf(s.yTex, s.uvTex, s.vTex).filter { it != 0 }.toIntArray()
            if (old.isNotEmpty()) G.glDeleteTextures(old.size, old, 0)
            s.w = w; s.h = h; s.bits = bits; s.planar = planar
            val one = if (bits == 10) G.GL_R16UI else G.GL_R8UI; val two = if (bits == 10) G.GL_RG16UI else G.GL_RG8UI
            s.yTex = texture(one, w, h)
            s.uvTex = texture(if (planar) one else two, w / 2, h / 2)
            s.vTex = if (planar) texture(one, w / 2, h / 2) else 0
        }
        val sample = if (bits == 10) 2 else 1
        val type = if (bits == 10) G.GL_UNSIGNED_SHORT else G.GL_UNSIGNED_BYTE
        plane(s.yTex, p[0].buffer, p[0].rowStride, sample, w, h, G.GL_RED_INTEGER, type)
        if (planar) {
            plane(s.uvTex, p[1].buffer, p[1].rowStride, sample, w / 2, h / 2, G.GL_RED_INTEGER, type)
            plane(s.vTex, p[2].buffer, p[2].rowStride, sample, w / 2, h / 2, G.GL_RED_INTEGER, type)
        } else plane(s.uvTex, p[1].buffer, p[1].rowStride, 2 * sample, w / 2, h / 2, G.GL_RG_INTEGER, type)
        G.glPixelStorei(G.GL_UNPACK_ROW_LENGTH, 0)
    }
}

// The original sound, decoded and played on its own thread from a start time.
class Sound(private val ctx: Context, private val uri: Uri, private val fromUs: Long, @Volatile private var muted: Boolean) : Thread("Ton") {
    @Volatile private var stop = false
    private var track: AudioTrack? = null
    override fun run() {
        val ex = MediaExtractor()
        var decoder: MediaCodec? = null
        try {
            ex.setDataSource(ctx, uri, null)
            val t = (0 until ex.trackCount).firstOrNull { ex.getTrackFormat(it).getString(MediaFormat.KEY_MIME)!!.startsWith("audio/") } ?: return
            ex.selectTrack(t); ex.seekTo(fromUs, MediaExtractor.SEEK_TO_CLOSEST_SYNC)
            val f = ex.getTrackFormat(t)
            val codec = MediaCodec.createDecoderByType(f.getString(MediaFormat.KEY_MIME)!!)
            decoder = codec
            codec.configure(f, null, null, 0); codec.start()
            val info = MediaCodec.BufferInfo(); var inDone = false
            while (!stop) {
                if (!inDone) {
                    val i = codec.dequeueInputBuffer(2000)
                    if (i >= 0) {
                        val n = ex.readSampleData(codec.getInputBuffer(i)!!, 0)
                        if (n < 0) { codec.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM); inDone = true }
                        else { codec.queueInputBuffer(i, 0, n, ex.sampleTime, 0); ex.advance() }
                    }
                }
                val o = codec.dequeueOutputBuffer(info, 2000)
                if (track == null && (o == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED || o >= 0)) {
                    val of = codec.outputFormat
                    val rate = of.getInteger(MediaFormat.KEY_SAMPLE_RATE); val ch = of.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
                    val mask = if (ch == 1) AudioFormat.CHANNEL_OUT_MONO else AudioFormat.CHANNEL_OUT_STEREO
                    track = AudioTrack.Builder()
                        .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MOVIE).build())
                        .setAudioFormat(AudioFormat.Builder().setSampleRate(rate).setChannelMask(mask).setEncoding(AudioFormat.ENCODING_PCM_16BIT).build())
                        .setBufferSizeInBytes(AudioTrack.getMinBufferSize(rate, mask, AudioFormat.ENCODING_PCM_16BIT) * 2)
                        .build().also { if (muted) it.setVolume(0f); it.play() }
                }
                if (o >= 0) {
                    if (info.presentationTimeUs >= fromUs && info.size > 0) {
                        val b = codec.getOutputBuffer(o)!!; b.position(info.offset); b.limit(info.offset + info.size)
                        while (!stop && b.hasRemaining()) {
                            val n = track?.write(b, b.remaining(), AudioTrack.WRITE_NON_BLOCKING) ?: break
                            if (n < 0) break
                            if (n == 0) sleep(3)
                        }
                    }
                    codec.releaseOutputBuffer(o, false)
                    if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) break
                }
            }
            if (!stop) track?.stop()
        } catch (e: Exception) {
            android.util.Log.w(TAG, "Tonspur", e)
        } finally {
            synchronized(this) {
                val player = track
                track = null
                if (stop) runCatching { player?.pause(); player?.flush() }
                player?.release()
            }
            decoder?.release()
            ex.release()
        }
    }
    @Synchronized fun mute(m: Boolean) { muted = m; track?.setVolume(if (m) 0f else 1f) }
    // Only the sound thread touches the playback lifecycle, including after natural EOS.
    fun finish() { stop = true; join(300) }
}

// A photo in linear light. Android: the system decoder renders RAW (DNG) files; white balance,
// exposure and highlight recovery then work on its linear output in the shader (gradeRGB).
class Photo(val w: Int, val h: Int, val pixels: ByteBuffer, val info: String, val fullW: Int, val fullH: Int) {
    companion object {
        // longSide 0 = full size; never more than maxPixels (what one GPU buffer can hold).
        fun load(ctx: Context, uri: Uri, longSide: Int, maxPixels: Long = Long.MAX_VALUE): Photo {
            var fw = 0; var fh = 0
            val src = ImageDecoder.createSource(ctx.contentResolver, uri)
            var bmp = ImageDecoder.decodeBitmap(src) { d, info, _ ->
                fw = info.size.width; fh = info.size.height
                d.allocator = ImageDecoder.ALLOCATOR_SOFTWARE
                d.setTargetColorSpace(ColorSpace.get(ColorSpace.Named.LINEAR_EXTENDED_SRGB))
                val s = minOf(1.0, if (longSide > 0) longSide.toDouble() / max(fw, fh) else 1.0,
                    Math.sqrt(maxPixels.toDouble() / (fw.toLong() * fh)))
                if (s < 1) {
                    d.setTargetSize((fw * s).roundToInt().coerceAtLeast(1), (fh * s).roundToInt().coerceAtLeast(1))
                }
            }
            if (bmp.config != Bitmap.Config.RGBA_F16) {
                val c = Bitmap.createBitmap(bmp.width, bmp.height, Bitmap.Config.RGBA_F16, true, ColorSpace.get(ColorSpace.Named.LINEAR_EXTENDED_SRGB))
                android.graphics.Canvas(c).drawBitmap(bmp, 0f, 0f, null); bmp.recycle(); bmp = c
            }
            val buf = ByteBuffer.allocateDirect(bmp.byteCount).order(ByteOrder.nativeOrder())
            bmp.copyPixelsToBuffer(buf); buf.flip()
            val p = Photo(bmp.width, bmp.height, buf, describe(ctx, uri), fw, fh)
            bmp.recycle()
            return p
        }
        fun describe(ctx: Context, uri: Uri): String = try {
            ctx.contentResolver.openInputStream(uri)!!.use { s ->
                val x = ExifInterface(s)
                listOfNotNull(
                    x.getAttribute(ExifInterface.TAG_MODEL),
                    x.getAttribute(ExifInterface.TAG_ISO_SPEED_RATINGS)?.let { "ISO $it" },
                    x.getAttributeDouble(ExifInterface.TAG_EXPOSURE_TIME, 0.0).takeIf { it > 0 }?.let { if (it < 1) "1/%.0f s".format(1 / it) else "%.1f s".format(it) },
                    x.getAttributeDouble(ExifInterface.TAG_F_NUMBER, 0.0).takeIf { it > 0 }?.let { "f/%.1f".format(it) },
                ).joinToString("  ·  ")
            }
        } catch (_: Exception) { "" }
    }
}

// MediaStore targets: Movies/Lichtwerk and Pictures/Lichtwerk.
object Store {
    fun create(ctx: Context, name: String, video: Boolean): Uri {
        val values = ContentValues().apply {
            put(MediaStore.MediaColumns.DISPLAY_NAME, name)
            put(MediaStore.MediaColumns.MIME_TYPE, if (video) "video/mp4" else "image/jpeg")
            put(MediaStore.MediaColumns.RELATIVE_PATH, (if (video) Environment.DIRECTORY_MOVIES else Environment.DIRECTORY_PICTURES) + "/Lichtwerk")
            put(MediaStore.MediaColumns.IS_PENDING, 1)
        }
        val coll = if (video) MediaStore.Video.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY)
                   else MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY)
        return ctx.contentResolver.insert(coll, values)!!
    }
    // A ZIP is shared as a document, so media optimizers never see the enclosed MP4 or JPEG.
    fun archive(ctx: Context, source: Uri, cancel: java.util.concurrent.atomic.AtomicBoolean, progress: (Int) -> Unit): Uri {
        val name = displayName(ctx, source).substringAfterLast('/').substringAfterLast('\\')
        val values = ContentValues().apply {
            put(MediaStore.MediaColumns.DISPLAY_NAME, "$name.zip")
            put(MediaStore.MediaColumns.MIME_TYPE, "application/zip")
            put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/Lichtwerk")
            put(MediaStore.MediaColumns.IS_PENDING, 1)
        }
        val resolver = ctx.contentResolver
        val downloads = MediaStore.Downloads.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY)
        val zip = checkNotNull(resolver.insert(downloads, values)) { "ZIP konnte nicht angelegt werden" }
        try {
            resolver.openAssetFileDescriptor(source, "r")!!.use { fd ->
                val length = fd.length
                fd.createInputStream().use { input ->
                    java.util.zip.ZipOutputStream(resolver.openOutputStream(zip)!!.buffered()).use { dst ->
                        dst.setLevel(java.util.zip.Deflater.NO_COMPRESSION)
                        dst.putNextEntry(java.util.zip.ZipEntry(name))
                        val bytes = ByteArray(256 * 1024)
                        var total = 0L
                        var last = -1
                        while (!cancel.get()) {
                            val n = input.read(bytes)
                            if (n < 0) break
                            dst.write(bytes, 0, n)
                            total += n
                            val percent = if (length > 0) (100 * total / length).toInt() else 0
                            if (percent != last) { progress(percent); last = percent }
                        }
                        if (cancel.get()) throw java.util.concurrent.CancellationException()
                        check(total > 0 && (length < 0 || total == length)) { "Datei unvollständig" }
                    }
                }
            }
            if (cancel.get()) throw java.util.concurrent.CancellationException()
            publish(ctx, zip)
            return zip
        } catch (e: Exception) {
            discard(ctx, zip)
            throw e
        }
    }
    fun publish(ctx: Context, uri: Uri) {
        ctx.contentResolver.update(uri, ContentValues().apply { put(MediaStore.MediaColumns.IS_PENDING, 0) }, null, null)
    }
    fun discard(ctx: Context, uri: Uri) { try { ctx.contentResolver.delete(uri, null, null) } catch (_: Exception) {} }
    // Camera data of the original into the developed JPEG (orientation: the pixels are upright).
    fun copyExif(ctx: Context, from: Uri, to: Uri) = try {
        val src = ctx.contentResolver.openInputStream(from)!!.use { ExifInterface(it) }
        ctx.contentResolver.openFileDescriptor(to, "rw")!!.use { fd ->
            val dst = ExifInterface(fd.fileDescriptor)
            for (t in listOf(ExifInterface.TAG_MAKE, ExifInterface.TAG_MODEL, ExifInterface.TAG_DATETIME, ExifInterface.TAG_DATETIME_ORIGINAL,
                    ExifInterface.TAG_ISO_SPEED_RATINGS, ExifInterface.TAG_EXPOSURE_TIME, ExifInterface.TAG_F_NUMBER,
                    ExifInterface.TAG_FOCAL_LENGTH, ExifInterface.TAG_FOCAL_LENGTH_IN_35MM_FILM, "LensModel",
                    ExifInterface.TAG_GPS_LATITUDE, ExifInterface.TAG_GPS_LATITUDE_REF, ExifInterface.TAG_GPS_LONGITUDE,
                    ExifInterface.TAG_GPS_LONGITUDE_REF, ExifInterface.TAG_GPS_ALTITUDE, ExifInterface.TAG_GPS_ALTITUDE_REF))
                src.getAttribute(t)?.let { dst.setAttribute(t, it) }
            dst.setAttribute(ExifInterface.TAG_ORIENTATION, ExifInterface.ORIENTATION_NORMAL.toString())
            dst.setAttribute(ExifInterface.TAG_SOFTWARE, "Lichtwerk Atelier")
            dst.saveAttributes()
        }
    } catch (_: Exception) {}
}
