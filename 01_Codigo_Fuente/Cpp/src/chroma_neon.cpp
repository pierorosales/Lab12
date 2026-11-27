// chroma_neon.cpp - Version con intrinsecos SIMD ARM NEON (inciso 3b).
// En arm64 se usa <arm_neon.h> real. En el emulador x86_64 de Android Studio
// no existe NEON, asi que se usa NEON_2_SSE.h (Intel), que traduce cada
// intrinseco NEON a SSE. El codigo fuente es el mismo en ambos casos.
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#else
#include "NEON_2_SSE.h"
#endif
#include "chroma_common.h"

namespace chroma {

// Procesa 16 pixeles por iteracion.
//  - vld4q_u8 carga 64 bytes y los DESENTRELAZA en 4 vectores: R[16],G[16],B[16],A[16].
//  - Diferencias: |canal - C0| en u8 (vabdq_u8), luego cuadrado en u16 (vmull_u8,
//    max 255^2 = 65025 cabe en 16 bits).
//  - La suma de 3 cuadrados (max 195075) NO cabe en 16 bits => se ensancha a u32.
void procesar_neon(const uint8_t* src, const uint8_t* bg, uint8_t* dst,
                   uint8_t* mask, size_t npix, const Const& c, int algoritmo) {
    const uint8x16_t r0 = vdupq_n_u8(c.r0), g0 = vdupq_n_u8(c.g0), b0 = vdupq_n_u8(c.b0);
    const uint32x4_t t2sq = vdupq_n_u32((uint32_t)c.t2sq);
    const float32x4_t t1f = vdupq_n_f32((float)c.t1sq);
    const float32x4_t inv = vdupq_n_f32(c.inv);
    const float32x4_t cero = vdupq_n_f32(0.f), uno = vdupq_n_f32(1.f);
    const float32x4_t k255 = vdupq_n_f32(255.f), medio = vdupq_n_f32(0.5f);
    const uint8x16_t opaco = vdupq_n_u8(255);
    const uint16x8_t k128 = vdupq_n_u16(128);

    size_t i = 0;
    for (; i + 16 <= npix; i += 16) {
        uint8x16x4_t s = vld4q_u8(src + 4 * i);
        uint8x16x4_t f = vld4q_u8(bg + 4 * i);

        // |I - C0| por canal y su cuadrado (mitad baja y alta de 8 pixeles)
        uint8x16_t dr = vabdq_u8(s.val[0], r0);
        uint8x16_t dg = vabdq_u8(s.val[1], g0);
        uint8x16_t db = vabdq_u8(s.val[2], b0);
        uint16x8_t rl = vmull_u8(vget_low_u8(dr), vget_low_u8(dr));
        uint16x8_t rh = vmull_u8(vget_high_u8(dr), vget_high_u8(dr));
        uint16x8_t gl = vmull_u8(vget_low_u8(dg), vget_low_u8(dg));
        uint16x8_t gh = vmull_u8(vget_high_u8(dg), vget_high_u8(dg));
        uint16x8_t bl = vmull_u8(vget_low_u8(db), vget_low_u8(db));
        uint16x8_t bh = vmull_u8(vget_high_u8(db), vget_high_u8(db));
        // D en 32 bits: 4 vectores x 4 pixeles = 16 pixeles
        uint32x4_t D0 = vaddw_u16(vaddl_u16(vget_low_u16(rl), vget_low_u16(gl)), vget_low_u16(bl));
        uint32x4_t D1 = vaddw_u16(vaddl_u16(vget_high_u16(rl), vget_high_u16(gl)), vget_high_u16(bl));
        uint32x4_t D2 = vaddw_u16(vaddl_u16(vget_low_u16(rh), vget_low_u16(gh)), vget_low_u16(bh));
        uint32x4_t D3 = vaddw_u16(vaddl_u16(vget_high_u16(rh), vget_high_u16(gh)), vget_high_u16(bh));

        uint8x16x4_t o;
        uint8x16_t m8;  // mascara/alpha de 16 bytes

        if (algoritmo == BINARIO) {
            // M = (D > T^2) -> 0xFFFFFFFF/0 por pixel; se estrecha 32->16->8 bits
            uint32x4_t m0 = vcgtq_u32(D0, t2sq), m1 = vcgtq_u32(D1, t2sq);
            uint32x4_t m2 = vcgtq_u32(D2, t2sq), m3 = vcgtq_u32(D3, t2sq);
            uint16x8_t ma = vcombine_u16(vmovn_u32(m0), vmovn_u32(m1));
            uint16x8_t mb = vcombine_u16(vmovn_u32(m2), vmovn_u32(m3));
            m8 = vcombine_u8(vmovn_u16(ma), vmovn_u16(mb));
            // Seleccion bit a bit: donde m8=FF toma I, donde 00 toma F (ec. 5)
            o.val[0] = vbslq_u8(m8, s.val[0], f.val[0]);
            o.val[1] = vbslq_u8(m8, s.val[1], f.val[1]);
            o.val[2] = vbslq_u8(m8, s.val[2], f.val[2]);
        } else {
            // alpha = clamp((D - T1^2) * inv, 0, 1), cuantizado a 8 bits (ec. 7)
            auto alfa4 = [&](uint32x4_t D) -> uint32x4_t {
                float32x4_t a = vmulq_f32(vsubq_f32(vcvtq_f32_u32(D), t1f), inv);
                a = vminq_f32(vmaxq_f32(a, cero), uno);
                return vcvtq_u32_f32(vaddq_f32(vmulq_f32(a, k255), medio));
            };
            uint16x8_t aa = vcombine_u16(vmovn_u32(alfa4(D0)), vmovn_u32(alfa4(D1)));
            uint16x8_t ab = vcombine_u16(vmovn_u32(alfa4(D2)), vmovn_u32(alfa4(D3)));
            m8 = vcombine_u8(vmovn_u16(aa), vmovn_u16(ab));
            uint8x16_t ia = vmvnq_u8(m8);  // 255 - alpha
            // O = (I*a + F*(255-a) + 128) / 255 con division exacta por desplazamientos
            for (int ch = 0; ch < 3; ++ch) {
                uint16x8_t tl = vmull_u8(vget_low_u8(s.val[ch]), vget_low_u8(m8));
                tl = vmlal_u8(tl, vget_low_u8(f.val[ch]), vget_low_u8(ia));
                uint16x8_t th = vmull_u8(vget_high_u8(s.val[ch]), vget_high_u8(m8));
                th = vmlal_u8(th, vget_high_u8(f.val[ch]), vget_high_u8(ia));
                tl = vaddq_u16(tl, k128);
                th = vaddq_u16(th, k128);
                tl = vsraq_n_u16(tl, tl, 8);  // t + (t >> 8)
                th = vsraq_n_u16(th, th, 8);
                o.val[ch] = vcombine_u8(vshrn_n_u16(tl, 8), vshrn_n_u16(th, 8));
            }
        }
        o.val[3] = opaco;
        vst4q_u8(dst + 4 * i, o);          // vuelve a entrelazar y guarda 64 bytes
        if (mask) vst1q_u8(mask + i, m8);
    }
    // Elementos residuales (<16 pixeles): se resuelven con la version escalar
    for (; i < npix; ++i)
        pixel(src + 4 * i, bg + 4 * i, dst + 4 * i, mask ? mask + i : nullptr, c, algoritmo);
}

}  // namespace chroma
