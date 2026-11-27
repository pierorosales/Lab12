package pe.pucp.lab12.chromakey

import android.graphics.Bitmap
import java.nio.ByteBuffer

/** Puente hacia el codigo C++ (libchromakey.so). Cada funcion external tiene su Java_..._ en native_lib.cpp */
object ChromaNative {
    init { System.loadLibrary("chromakey") }

    /** Copia/gira el cuadro de la camara. Devuelve ms usados (parte de la adquisicion). */
    external fun setFrame(buf: ByteBuffer, w: Int, h: Int, rowStride: Int, rotation: Int): Double
    external fun width(): Int
    external fun height(): Int
    external fun setBackground(bitmap: Bitmap): Boolean
    /** Ejecuta el Chroma Key. Devuelve SOLO el tiempo del algoritmo en ms. */
    external fun process(
        algoritmo: Int, t1: Int, t2: Int, r: Int, g: Int, b: Int,
        simd: Boolean, hilos: Int, crearCadaCuadro: Boolean
    ): Double
    /** which: 0 = original, 1 = mascara, 2 = procesada */
    external fun render(bitmap: Bitmap, which: Int): Boolean
    external fun pickColor(x: Int, y: Int): Int
    external fun benchmark(reps: Int, maxHilos: Int): String
}
