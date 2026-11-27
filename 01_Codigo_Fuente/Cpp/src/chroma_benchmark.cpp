// chroma_benchmark.cpp - Mide todas las implementaciones y devuelve un CSV.
// Una fila POR REPETICION (asi el analisis puede calcular promedio, mediana,
// desviacion estandar y mejor tiempo). Solo se mide el ALGORITMO (procesar());
// la adquisicion y la visualizacion se miden aparte en la aplicacion.
#include "chroma.h"
#include <cstdio>
#include <vector>

namespace chroma {

std::string benchmark_csv(int reps, int max_hilos) {
    struct Res { int w, h; };
    const Res resoluciones[] = {{320, 240}, {640, 480}, {1280, 720}, {1920, 1080}};
    std::vector<int> hilos_lista;
    for (int h = 2; h <= max_hilos; h *= 2) hilos_lista.push_back(h);
    if (hilos_lista.empty()) hilos_lista.push_back(2);

    std::string csv = "resolucion,pixeles,algoritmo,implementacion,simd,multithreading,hilos,modo_hilos,repeticion,tiempo_ms\n";
    char fila[256];
    for (const Res& r : resoluciones) {
        size_t n = (size_t)r.w * r.h;
        std::vector<uint8_t> src(4 * n), bg(4 * n), dst(4 * n), mask(n);
        escena_sintetica(src.data(), r.w, r.h, 0);
        fondo_sintetico(bg.data(), r.w, r.h);
        for (int alg = 0; alg < 2; ++alg) {
            Params p; p.algoritmo = alg; p.r0 = 20; p.g0 = 200; p.b0 = 35; p.t1 = 60; p.t2 = 140;
            auto medir = [&](const char* impl, bool simd, bool mt, int hilos, bool spawn) {
                for (int w = 0; w < 3; ++w) procesar(src.data(), bg.data(), dst.data(), mask.data(), n, p, simd, hilos, spawn);  // calentamiento
                for (int k = 0; k < reps; ++k) {
                    double t0 = ahora_ms();
                    procesar(src.data(), bg.data(), dst.data(), mask.data(), n, p, simd, hilos, spawn);
                    double t1 = ahora_ms();
                    snprintf(fila, sizeof fila, "%dx%d,%zu,%s,%s,%d,%d,%d,%s,%d,%.5f\n", r.w, r.h, n,
                             alg == BINARIO ? "binario" : "gradual", impl, simd, mt, hilos,
                             hilos <= 1 ? "-" : (spawn ? "crear_cada_cuadro" : "pool"), k, t1 - t0);
                    csv += fila;
                }
            };
            medir("secuencial", false, false, 1, false);
            medir("simd", true, false, 1, false);
            for (int h : hilos_lista) for (int spawn = 0; spawn < 2; ++spawn) {
                medir("multithreading", false, true, h, spawn);
                medir("hibrida", true, true, h, spawn);
            }
        }
    }
    return csv;
}

}  // namespace chroma
