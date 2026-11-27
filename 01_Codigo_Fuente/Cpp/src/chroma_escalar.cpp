// chroma_escalar.cpp - Version SECUENCIAL de referencia (inciso 1).
// Se compila con la autovectorizacion DESACTIVADA (ver CMakeLists.txt):
//   clang: -fno-vectorize -fno-slp-vectorize    gcc: -fno-tree-vectorize -fno-tree-slp-vectorize
#include "chroma_common.h"

namespace chroma {

Const hacer_const(const Params& p) {
    Const c;
    int t2 = p.t2 < 0 ? 0 : p.t2;
    int t1 = p.t1 < 0 ? 0 : p.t1;
    if (p.algoritmo == GRADUAL) {  // exige T1 < T2 (ec. 6)
        if (t2 < 1) t2 = 1;        // con T2 = 0 no hay intervalo: T2 = 1 equivale a binario con T = 0
        if (t1 >= t2) t1 = t2 - 1;
    }
    c.t1sq = t1 * t1;
    c.t2sq = t2 * t2;
    int den = c.t2sq - c.t1sq;
    c.inv = den > 0 ? 1.0f / (float)den : 0.0f;
    c.r0 = (uint8_t)p.r0; c.g0 = (uint8_t)p.g0; c.b0 = (uint8_t)p.b0;
    return c;
}

void procesar_escalar(const uint8_t* src, const uint8_t* bg, uint8_t* dst,
                      uint8_t* mask, size_t npix, const Const& c, int algoritmo) {
    for (size_t i = 0; i < npix; ++i)
        pixel(src + 4 * i, bg + 4 * i, dst + 4 * i, mask ? mask + i : nullptr, c, algoritmo);
}

}  // namespace chroma
