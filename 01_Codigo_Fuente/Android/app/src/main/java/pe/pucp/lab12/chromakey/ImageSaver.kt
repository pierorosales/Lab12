package pe.pucp.lab12.chromakey

import android.content.ContentValues
import android.content.Context
import android.graphics.Bitmap
import android.os.Environment
import android.provider.MediaStore

/** Guarda archivos con MediaStore (Android 10+): no necesita permisos de almacenamiento. */
object ImageSaver {
    /** Guarda un PNG en Pictures/Laboratorio12/<nombre>.png */
    fun guardarPng(ctx: Context, bmp: Bitmap, nombre: String): Boolean {
        val valores = ContentValues().apply {
            put(MediaStore.Images.Media.DISPLAY_NAME, "$nombre.png")
            put(MediaStore.Images.Media.MIME_TYPE, "image/png")
            put(MediaStore.Images.Media.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/Laboratorio12")
        }
        val uri = ctx.contentResolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, valores) ?: return false
        ctx.contentResolver.openOutputStream(uri)?.use { bmp.compress(Bitmap.CompressFormat.PNG, 100, it) } ?: return false
        return true
    }

    /** Guarda texto (CSV, info) en Download/Laboratorio12/<nombre> */
    fun guardarTexto(ctx: Context, nombre: String, mime: String, texto: String): Boolean {
        val valores = ContentValues().apply {
            put(MediaStore.Downloads.DISPLAY_NAME, nombre)
            put(MediaStore.Downloads.MIME_TYPE, mime)
            put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/Laboratorio12")
        }
        val uri = ctx.contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, valores) ?: return false
        ctx.contentResolver.openOutputStream(uri)?.use { it.write(texto.toByteArray()) } ?: return false
        return true
    }
}
