// ============================================================================
// chroma.h  -  Interfaz publica del nucleo de Chroma Key (Laboratorio 12)
// Formato de pixel: RGBA 8 bits entrelazado (R,G,B,A), igual que Bitmap
// ARGB_8888 de Android en memoria. Todas las implementaciones producen el
// MISMO resultado bit a bit (se verifica en tests/test_equivalencia.cpp).
// ============================================================================
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace chroma {

enum Algoritmo { BINARIO = 0, GRADUAL = 1 };

struct Params {
    int algoritmo = GRADUAL;  // BINARIO o GRADUAL
    int r0 = 0, g0 = 255, b0 = 0;  // color de referencia C0
    int t1 = 60;   // umbral interno (solo GRADUAL), en unidades de distancia 0..441
    int t2 = 120;  // umbral externo; en BINARIO es el umbral T
};

// Constantes derivadas (se calculan una sola vez por cuadro, no por pixel).
struct Const {
    int32_t t1sq, t2sq;  // T1^2 y T2^2 (la distancia NO usa raiz cuadrada)
    float inv;           // 1 / (T2^2 - T1^2)
    uint8_t r0, g0, b0;
};
Const hacer_const(const Params& p);

// --- Implementaciones sobre un rango plano de 'npix' pixeles -----------------
// src: imagen de camara I, bg: fondo F (mismo tamano), dst: salida O,
// mask: mascara 8 bits (255 = se conserva I, 0 = se reemplaza por F). Puede ser nullptr.
void procesar_escalar(const uint8_t* src, const uint8_t* bg, uint8_t* dst,
                      uint8_t* mask, size_t npix, const Const& c, int algoritmo);
void procesar_neon(const uint8_t* src, const uint8_t* bg, uint8_t* dst,
                   uint8_t* mask, size_t npix, const Const& c, int algoritmo);

// --- Ejecutor general: SIMD si/no, multithreading si/no ---------------------
// hilos <= 1 => sin multithreading. crear_hilos_cada_cuadro=true crea y une
// std::thread en cada llamada (para medir el costo de crear hilos); false usa
// un pool persistente con sincronizacion por condition_variable.
void procesar(const uint8_t* src, const uint8_t* bg, uint8_t* dst, uint8_t* mask,
              size_t npix, const Params& p, bool simd, int hilos,
              bool crear_hilos_cada_cuadro);

// --- Utilidades --------------------------------------------------------------
void mascara_a_rgba(const uint8_t* mask, uint8_t* rgba, size_t npix);
// Escala 'cover' (llena todo el destino conservando proporcion y recortando).
void redimensionar_cover(const uint8_t* src, int sw, int sh, uint8_t* dst, int dw, int dh);
// Escena sintetica reproducible (pantalla verde + sujeto) para pruebas/benchmark.
void escena_sintetica(uint8_t* rgba, int w, int h, int semilla);
void fondo_sintetico(uint8_t* rgba, int w, int h);
// Benchmark completo -> texto CSV (una fila por repeticion).
std::string benchmark_csv(int repeticiones, int max_hilos);
double ahora_ms();

}  // namespace chroma
