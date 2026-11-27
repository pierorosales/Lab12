// test_equivalencia.cpp - Verifica que TODAS las implementaciones den el mismo resultado.
//  1) escalar vs SIMD vs multithreading vs hibrida: deben ser IGUALES bit a bit.
//  2) escalar vs formula matematica en doble precision (ec. 5 y 8): error <= 1 nivel.
// Incluye tamanos "feos" (1x1, 17x3, 33x31...) para probar los residuos de NEON.
#include "../src/chroma.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace chroma;

int main() {
    srand(7);
    const int tam[][2] = {{1, 1}, {7, 1}, {16, 1}, {17, 3}, {33, 31}, {64, 48}, {101, 57}, {320, 240}, {641, 479}};
    int fallos = 0, casos = 0;
    int maxdif_ref = 0;
    for (auto& t : tam) {
        int w = t[0], h = t[1]; size_t n = (size_t)w * h;
        std::vector<uint8_t> src(4 * n), bg(4 * n);
        for (auto& v : src) v = rand() & 255;
        for (auto& v : bg) v = rand() & 255;
        // mezcla: parte de la imagen cerca del color de referencia para ejercitar la zona de transicion
        for (size_t i = 0; i < n; i += 3) { src[4*i] = 20 + rand()%40; src[4*i+1] = 190 + rand()%60; src[4*i+2] = 30 + rand()%40; }
        for (int alg = 0; alg < 2; ++alg)
        for (int rep = 0; rep < 6; ++rep) {
            Params p; p.algoritmo = alg;
            p.r0 = rand() % 256; p.g0 = rand() % 256; p.b0 = rand() % 256;
            if (rep == 0) { p.r0 = 0; p.g0 = 255; p.b0 = 0; }
            p.t2 = 1 + rand() % 440; p.t1 = rand() % p.t2;
            if (rep == 1) { p.t1 = 0; p.t2 = 441; }
            if (rep == 2) {  // caso limite T2 = 0; el primer pixel es el color de referencia (D = 0)
                p.t1 = 0; p.t2 = 0;
                src[0] = p.r0; src[1] = p.g0; src[2] = p.b0;
            }
            std::vector<uint8_t> ref(4 * n), refm(n);
            procesar(src.data(), bg.data(), ref.data(), refm.data(), n, p, false, 1, false);
            // contra formula matematica en double
            Const c = hacer_const(p);
            for (size_t i = 0; i < n; ++i) {
                double D = std::pow(src[4*i]-p.r0,2) + std::pow(src[4*i+1]-p.g0,2) + std::pow(src[4*i+2]-p.b0,2);
                double a;
                if (alg == BINARIO) a = D > (double)c.t2sq ? 1.0 : 0.0;
                else a = D <= c.t1sq ? 0.0 : (D >= c.t2sq ? 1.0 : (D - c.t1sq) / (double)(c.t2sq - c.t1sq));
                for (int k = 0; k < 3; ++k) {
                    double o = a * src[4*i+k] + (1 - a) * bg[4*i+k];
                    int d = std::abs((int)std::lround(o) - (int)ref[4*i+k]);
                    if (d > maxdif_ref) maxdif_ref = d;
                }
            }
            for (int simd = 0; simd < 2; ++simd)
            for (int hilos : {1, 2, 3, 4, 8})
            for (int spawn = 0; spawn < 2; ++spawn) {
                if (!simd && hilos == 1) continue;
                std::vector<uint8_t> out(4 * n, 0xAB), m(n, 0xAB);
                procesar(src.data(), bg.data(), out.data(), m.data(), n, p, simd, hilos, spawn);
                ++casos;
                if (out != ref || m != refm) {
                    ++fallos;
                    if (fallos < 10) printf("FALLO: %dx%d alg=%d simd=%d hilos=%d spawn=%d\n", w, h, alg, simd, hilos, spawn);
                }
            }
        }
    }
    printf("Casos comparados: %d, fallos (distintos del escalar): %d\n", casos, fallos);
    printf("Maxima diferencia escalar vs formula en double: %d nivel(es) de 255\n", maxdif_ref);
    bool ok = fallos == 0 && maxdif_ref <= 1;
    printf(ok ? "RESULTADO: OK\n" : "RESULTADO: FALLO\n");
    return ok ? 0 : 1;
}
