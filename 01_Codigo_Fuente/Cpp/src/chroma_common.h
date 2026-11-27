// chroma_common.h - funciones por pixel compartidas por escalar y NEON.
// Usar las MISMAS formulas en ambos garantiza resultados identicos.
#pragma once
#include "chroma.h"

namespace chroma {

// Distancia euclidiana cuadratica D (ec. 3). Maximo 3*255^2 = 195075 (cabe en int32).
static inline int32_t dist2(int r, int g, int b, const Const& c) {
    int dr = r - c.r0, dg = g - c.g0, db = b - c.b0;
    return dr * dr + dg * dg + db * db;
}

// Alpha cuantizado a 8 bits (0..255) a partir de D (ec. 7).
// Se usa float con las mismas operaciones que la version NEON
// (convertir, restar, multiplicar, saturar, *255, +0.5, truncar).
static inline uint8_t alpha8(int32_t D, const Const& c) {
    float a = ((float)D - (float)c.t1sq) * c.inv;
    a = a < 0.f ? 0.f : a;
    a = a > 1.f ? 1.f : a;
    return (uint8_t)(a * 255.0f + 0.5f);
}

// Mezcla entera exacta: round((x*a + y*(255-a)) / 255) sin dividir.
static inline uint8_t mezcla(uint8_t x, uint8_t y, uint8_t a) {
    uint32_t t = (uint32_t)x * a + (uint32_t)y * (255 - a) + 128;
    return (uint8_t)((t + (t >> 8)) >> 8);
}

// Un pixel completo (usado por la version escalar y por los residuos de NEON).
static inline void pixel(const uint8_t* s, const uint8_t* f, uint8_t* d,
                         uint8_t* m, const Const& c, int algoritmo) {
    int32_t D = dist2(s[0], s[1], s[2], c);
    if (algoritmo == BINARIO) {
        bool conserva = D > c.t2sq;  // M=1 si D > T^2 (ec. 4)
        const uint8_t* o = conserva ? s : f;
        d[0] = o[0]; d[1] = o[1]; d[2] = o[2]; d[3] = 255;
        if (m) *m = conserva ? 255 : 0;
    } else {
        uint8_t a = alpha8(D, c);
        d[0] = mezcla(s[0], f[0], a);
        d[1] = mezcla(s[1], f[1], a);
        d[2] = mezcla(s[2], f[2], a);
        d[3] = 255;
        if (m) *m = a;
    }
}

}  // namespace chroma
