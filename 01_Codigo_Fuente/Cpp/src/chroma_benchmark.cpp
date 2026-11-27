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

    struct Config { const char* impl; bool simd, mt; int hilos; bool spawn; };
    std::vector<Config> configs = {{"secuencial", false, false, 1, false}, {"simd", true, false, 1, false}};
    for (int h : hilos_lista) for (int spawn = 0; spawn < 2; ++spawn) {
        configs.push_back({"multithreading", false, true, h, spawn != 0});
        configs.push_back({"hibrida", true, true, h, spawn != 0});
    }

    std::string csv = "resolucion,pixeles,algoritmo,implementacion,simd,multithreading,hilos,modo_hilos,repeticion,tiempo_ms\n";
    char fila[256];
    for (const Res& r : resoluciones) {
        size_t n = (size_t)r.w * r.h;
        std::vector<uint8_t> src(4 * n), bg(4 * n), dst(4 * n), mask(n);
        escena_sintetica(src.data(), r.w, r.h, 0);
        fondo_sintetico(bg.data(), r.w, r.h);
        for (int alg = 0; alg < 2; ++alg) {
            Params p; p.algoritmo = alg; p.r0 = 20; p.g0 = 200; p.b0 = 35; p.t1 = 60; p.t2 = 140;
            auto correr = [&](const Config& q) {
                procesar(src.data(), bg.data(), dst.data(), mask.data(), n, p, q.simd, q.hilos, q.spawn);
            };
            for (int w = 0; w < 3; ++w) for (const Config& q : configs) correr(q);  // calentamiento inicial
            // Por rondas: cada ronda mide una vez TODAS las configuraciones, asi un cambio de
            // frecuencia o de carga del equipo afecta a todas por igual (tambien a la base
            // secuencial). El orden rota para que ninguna tenga siempre la misma antecesora.
            for (int k = 0; k < reps; ++k)
                for (size_t i = 0; i < configs.size(); ++i) {
                    const Config& q = configs[(i + k) % configs.size()];
                    correr(q);  // calentamiento propio (no se mide)
                    double t0 = ahora_ms();
                    correr(q);
                    double t1 = ahora_ms();
                    snprintf(fila, sizeof fila, "%dx%d,%zu,%s,%s,%d,%d,%d,%s,%d,%.5f\n", r.w, r.h, n,
                             alg == BINARIO ? "binario" : "gradual", q.impl, q.simd, q.mt, q.hilos,
                             q.hilos <= 1 ? "-" : (q.spawn ? "crear_cada_cuadro" : "pool"), k, t1 - t0);
                    csv += fila;
                }
        }
    }
    return csv;
}

}  // namespace chroma
