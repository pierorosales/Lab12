// native_lib.cpp - Puente JNI entre Kotlin y el nucleo C++ de Chroma Key.
// Mantiene un "motor" global con los buffers: cuadro original (ya rotado y sin
// padding), fondo ajustado al tamano del cuadro, salida y mascara.
#include <android/bitmap.h>
#include <jni.h>
#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>
#include "chroma.h"

using namespace chroma;

namespace {
struct Motor {
    std::mutex m;
    int w = 0, h = 0;
    std::vector<uint8_t> frame, out, mask, mrgba;
    std::vector<uint8_t> bgOrig, bgFit;
    int bgW = 0, bgH = 0;
    bool bgSucio = true;
} M;
}  // namespace

extern "C" {

// Copia el cuadro de la camara (filas de 'rowStride' bytes, orientacion 'rot') a un
// arreglo contiguo RGBA ya girado. Devuelve ms usados (parte de la "adquisicion").
JNIEXPORT jdouble JNICALL Java_pe_pucp_lab12_chromakey_ChromaNative_setFrame(
        JNIEnv* env, jobject, jobject buf, jint sw, jint sh, jint rowStride, jint rot) {
    double t0 = ahora_ms();
    const uint8_t* src = (const uint8_t*)env->GetDirectBufferAddress(buf);
    if (!src) return -1.0;
    std::lock_guard<std::mutex> lk(M.m);
    int dw = (rot == 90 || rot == 270) ? sh : sw;
    int dh = (rot == 90 || rot == 270) ? sw : sh;
    if (dw != M.w || dh != M.h) {
        M.w = dw; M.h = dh;
        size_t n = (size_t)dw * dh;
        M.frame.assign(4 * n, 0); M.out.assign(4 * n, 0);
        M.mask.assign(n, 0); M.mrgba.assign(4 * n, 0);
        M.bgSucio = true;
    }
    for (int y = 0; y < dh; ++y) {
        uint8_t* d = &M.frame[(size_t)y * dw * 4];
        if (rot == 0) {
            memcpy(d, src + (size_t)y * rowStride, (size_t)dw * 4);
        } else {
            for (int x = 0; x < dw; ++x) {
                int sx, sy;
                if (rot == 90)       { sx = y;          sy = sh - 1 - x; }
                else if (rot == 180) { sx = sw - 1 - x; sy = sh - 1 - y; }
                else                 { sx = sw - 1 - y; sy = x; }  // 270
                memcpy(d + 4 * x, src + (size_t)sy * rowStride + 4 * sx, 4);
            }
        }
    }
    return ahora_ms() - t0;
}

JNIEXPORT jint JNICALL Java_pe_pucp_lab12_chromakey_ChromaNative_width(JNIEnv*, jobject) { return M.w; }
JNIEXPORT jint JNICALL Java_pe_pucp_lab12_chromakey_ChromaNative_height(JNIEnv*, jobject) { return M.h; }

// Guarda el fondo elegido (se reescala al tamano del cuadro al procesar).
JNIEXPORT jboolean JNICALL Java_pe_pucp_lab12_chromakey_ChromaNative_setBackground(
        JNIEnv* env, jobject, jobject bitmap) {
    AndroidBitmapInfo info;
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS) return JNI_FALSE;
    if (info.format != ANDROID_BITMAP_FORMAT_RGBA_8888) return JNI_FALSE;
    void* px = nullptr;
    if (AndroidBitmap_lockPixels(env, bitmap, &px) != ANDROID_BITMAP_RESULT_SUCCESS) return JNI_FALSE;
    {
        std::lock_guard<std::mutex> lk(M.m);
        M.bgW = (int)info.width; M.bgH = (int)info.height;
        M.bgOrig.resize((size_t)M.bgW * M.bgH * 4);
        for (int y = 0; y < M.bgH; ++y)
            memcpy(&M.bgOrig[(size_t)y * M.bgW * 4], (uint8_t*)px + (size_t)y * info.stride, (size_t)M.bgW * 4);
        M.bgSucio = true;
    }
    AndroidBitmap_unlockPixels(env, bitmap);
    return JNI_TRUE;
}

// Procesa el cuadro actual. Devuelve SOLO el tiempo del algoritmo en ms.
JNIEXPORT jdouble JNICALL Java_pe_pucp_lab12_chromakey_ChromaNative_process(
        JNIEnv*, jobject, jint algoritmo, jint t1, jint t2, jint r, jint g, jint b,
        jboolean simd, jint hilos, jboolean crearCadaCuadro) {
    std::lock_guard<std::mutex> lk(M.m);
    if (M.w == 0) return 0.0;
    size_t n = (size_t)M.w * M.h;
    if (M.bgSucio || M.bgFit.size() != 4 * n) {
        M.bgFit.assign(4 * n, 0);
        if (M.bgOrig.empty()) fondo_sintetico(M.bgFit.data(), M.w, M.h);  // fondo por defecto
        else redimensionar_cover(M.bgOrig.data(), M.bgW, M.bgH, M.bgFit.data(), M.w, M.h);
        M.bgSucio = false;
    }
    Params p;
    p.algoritmo = algoritmo; p.r0 = r; p.g0 = g; p.b0 = b; p.t1 = t1; p.t2 = t2;
    double t0 = ahora_ms();
    procesar(M.frame.data(), M.bgFit.data(), M.out.data(), M.mask.data(), n, p,
             simd, hilos, crearCadaCuadro);
    return ahora_ms() - t0;
}

// Dibuja en 'bitmap' (mismo tamano que el cuadro): which 0=original, 1=mascara, 2=procesada.
JNIEXPORT jboolean JNICALL Java_pe_pucp_lab12_chromakey_ChromaNative_render(
        JNIEnv* env, jobject, jobject bitmap, jint which) {
    AndroidBitmapInfo info;
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS) return JNI_FALSE;
    void* px = nullptr;
    if (AndroidBitmap_lockPixels(env, bitmap, &px) != ANDROID_BITMAP_RESULT_SUCCESS) return JNI_FALSE;
    bool ok = false;
    {
        std::lock_guard<std::mutex> lk(M.m);
        if ((int)info.width == M.w && (int)info.height == M.h && M.w > 0) {
            const uint8_t* s;
            if (which == 1) { mascara_a_rgba(M.mask.data(), M.mrgba.data(), (size_t)M.w * M.h); s = M.mrgba.data(); }
            else s = (which == 0) ? M.frame.data() : M.out.data();
            for (int y = 0; y < M.h; ++y)
                memcpy((uint8_t*)px + (size_t)y * info.stride, s + (size_t)y * M.w * 4, (size_t)M.w * 4);
            ok = true;
        }
    }
    AndroidBitmap_unlockPixels(env, bitmap);
    return ok ? JNI_TRUE : JNI_FALSE;
}

// Color promedio 5x5 alrededor de (x,y) del cuadro ORIGINAL -> 0xRRGGBB
JNIEXPORT jint JNICALL Java_pe_pucp_lab12_chromakey_ChromaNative_pickColor(
        JNIEnv*, jobject, jint x, jint y) {
    std::lock_guard<std::mutex> lk(M.m);
    if (M.w == 0) return 0;
    long sr = 0, sg = 0, sb = 0; int c = 0;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
            int xx = std::min(std::max(x + dx, 0), M.w - 1), yy = std::min(std::max(y + dy, 0), M.h - 1);
            const uint8_t* p = &M.frame[((size_t)yy * M.w + xx) * 4];
            sr += p[0]; sg += p[1]; sb += p[2]; ++c;
        }
    return (int)(((sr / c) << 16) | ((sg / c) << 8) | (sb / c));
}

JNIEXPORT jstring JNICALL Java_pe_pucp_lab12_chromakey_ChromaNative_benchmark(
        JNIEnv* env, jobject, jint reps, jint maxHilos) {
    std::string csv = benchmark_csv(reps, maxHilos);
    return env->NewStringUTF(csv.c_str());
}

}  // extern "C"
