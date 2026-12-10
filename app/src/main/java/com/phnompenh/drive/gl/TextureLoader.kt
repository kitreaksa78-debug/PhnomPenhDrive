package com.phnompenh.drive.gl

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.opengl.GLES30
import java.nio.ByteBuffer
import java.nio.ByteOrder

internal object TextureLoader {
    private const val GL_TEXTURE_MAX_ANISOTROPY_EXT = 0x84FE

    private fun isPptex(bytes: ByteArray): Boolean {
        if (bytes.size < 16) return false
        return bytes[0] == 'P'.code.toByte() &&
            bytes[1] == 'P'.code.toByte() &&
            bytes[2] == 'T'.code.toByte() &&
            bytes[3] == 'X'.code.toByte() &&
            bytes[4] == '0'.code.toByte() &&
            bytes[5] == '0'.code.toByte() &&
            bytes[6] == '0'.code.toByte() &&
            bytes[7] == '1'.code.toByte()
    }

    fun loadTextureFromBytes(bytes: ByteArray, repeat: Boolean = false): Int {
        if (bytes.size < 16) return 0
        val w: Int
        val h: Int
        val buf: ByteBuffer
        if (isPptex(bytes)) {
            w = (bytes[8].toInt() and 0xFF) or ((bytes[9].toInt() and 0xFF) shl 8)
            h = (bytes[10].toInt() and 0xFF) or ((bytes[11].toInt() and 0xFF) shl 8)
            val need = 14 + w * h * 4
            if (w <= 0 || h <= 0 || bytes.size < need) return 0
            buf = ByteBuffer.allocateDirect(w * h * 4).order(ByteOrder.nativeOrder())
            buf.put(bytes, 14, w * h * 4)
            buf.position(0)
        } else {
            val opts = BitmapFactory.Options().apply {
                inPremultiplied = false
                inScaled = false
                inPreferredConfig = Bitmap.Config.ARGB_8888
            }
            val bmp = BitmapFactory.decodeByteArray(bytes, 0, bytes.size, opts) ?: return 0
            w = bmp.width
            h = bmp.height
            val argbBmp = if (bmp.config == Bitmap.Config.ARGB_8888) {
                bmp
            } else {
                val copy = bmp.copy(Bitmap.Config.ARGB_8888, false)
                bmp.recycle()
                copy
            } ?: return 0
            buf = ByteBuffer.allocateDirect(argbBmp.byteCount).order(ByteOrder.nativeOrder())
            argbBmp.copyPixelsToBuffer(buf)
            buf.position(0)
            argbBmp.recycle()
        }
        return uploadRgbaBuffer(buf, w, h, repeat)
    }

    fun uploadRgbaBytes(rgba: ByteArray, w: Int, h: Int, repeat: Boolean = true): Int {
        val buf = ByteBuffer.allocateDirect(rgba.size).order(ByteOrder.nativeOrder())
        buf.put(rgba)
        buf.position(0)
        return uploadRgbaBuffer(buf, w, h, repeat)
    }

    private fun uploadRgbaBuffer(buf: ByteBuffer, w: Int, h: Int, repeat: Boolean): Int {
        val ids = IntArray(1)
        GLES30.glGenTextures(1, ids, 0)
        val tex = ids[0]
        if (tex == 0) return 0
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, tex)
        GLES30.glPixelStorei(GLES30.GL_UNPACK_ALIGNMENT, 4)
        GLES30.glTexImage2D(
            GLES30.GL_TEXTURE_2D,
            0,
            GLES30.GL_RGBA,
            w,
            h,
            0,
            GLES30.GL_RGBA,
            GLES30.GL_UNSIGNED_BYTE,
            buf
        )
        GLES30.glGenerateMipmap(GLES30.GL_TEXTURE_2D)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MIN_FILTER, GLES30.GL_LINEAR_MIPMAP_LINEAR)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MAG_FILTER, GLES30.GL_LINEAR)
        val wrap = if (repeat) GLES30.GL_REPEAT else GLES30.GL_CLAMP_TO_EDGE
        val ext = GLES30.glGetString(GLES30.GL_EXTENSIONS)
        if (ext != null && ext.contains("GL_EXT_texture_filter_anisotropic")) {
            GLES30.glTexParameterf(GLES30.GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4.0f)
        }
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_S, wrap)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_T, wrap)
        return tex
    }
}
