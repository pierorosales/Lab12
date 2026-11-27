// chroma_util.cpp - utilidades: mascara->RGBA, redimensionado, escenas de prueba.
#include "chroma.h"
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace chroma {

double ahora_ms() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

void mascara_a_rgba(const uint8_t* mask, uint8_t* rgba, size_t npix) {
    for (size_t i = 0; i < npix; ++i) {
        rgba[4 * i] = rgba[4 * i + 1] = rgba[4 * i + 2] = mask[i];
        rgba[4 * i + 3] = 255;
    }
}

void redimensionar_cover(const uint8_t* src, int sw, int sh, uint8_t* dst, int dw, int dh) {
    // Vecino mas cercano. Escala = max(dw/sw, dh/sh) y recorte centrado.
    double esc = std::fmax((double)dw / sw, (double)dh / sh);
    double ox = (sw - dw / esc) / 2.0, oy = (sh - dh / esc) / 2.0;
    for (int y = 0; y < dh; ++y) {
        int sy = (int)(oy + (y + 0.5) / esc);
        sy = sy < 0 ? 0 : (sy >= sh ? sh - 1 : sy);
        for (int x = 0; x < dw; ++x) {
            int sx = (int)(ox + (x + 0.5) / esc);
            sx = sx < 0 ? 0 : (sx >= sw ? sw - 1 : sx);
            const uint8_t* s = src + 4 * ((size_t)sy * sw + sx);
            uint8_t* d = dst + 4 * ((size_t)y * dw + x);
            d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
        }
    }
}

static uint32_t rng(uint32_t& s) { s = s * 1664525u + 1013904223u; return s >> 8; }

static float suave(float d, float w) {  // 1 dentro, 0 fuera, borde suave de ancho w
    float t = 0.5f - d / w;
    return t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
}

void escena_sintetica(uint8_t* p, int w, int h, int semilla) {
    uint32_t s = 12345u + (uint32_t)semilla * 7919u;
    float cx = w * (0.40f + 0.04f * (semilla % 4)), cy = h * 0.55f, u = h / 100.f;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            // pantalla verde con iluminacion desigual y ruido
            float gx = (float)x / w, gy = (float)y / h;
            float lum = 0.82f + 0.18f * std::sin(gx * 3.1f + gy * 1.7f);
            float R = 20 * lum, G = 200 * lum, B = 35 * lum;
            // sujeto: cabeza (elipse) + torso (elipse) + brazo (rectangulo)
            float d_cab = std::sqrt(std::pow((x - cx) / (9 * u), 2) + std::pow((y - (cy - 26 * u)) / (11 * u), 2)) - 1.f;
            float d_tor = std::sqrt(std::pow((x - cx) / (22 * u), 2) + std::pow((y - (cy + 6 * u)) / (30 * u), 2)) - 1.f;
            float dbx = std::fabs(x - (cx + 26 * u)) - 5 * u, dby = std::fabs(y - (cy + 4 * u)) - 22 * u;
            float d_bra = std::fmax(dbx, dby);
            float a_cab = suave(d_cab * 9 * u, 2.5f), a_tor = suave(d_tor * 22 * u, 2.5f), a_bra = suave(d_bra, 2.5f);
            float a = std::fmax(a_cab, std::fmax(a_tor, a_bra));
            float sr, sg, sb;
            if (a_cab >= a_tor && a_cab >= a_bra) { sr = 224; sg = 172; sb = 140; }          // piel
            else if (a_bra > a_tor)               { sr = 224; sg = 172; sb = 140; }
            else                                  { sr = 190 + 40 * gx; sg = 40; sb = 60 + 60 * gy; }  // camisa roja
            // derrame de verde en el borde (spill) para que el alpha gradual tenga sentido
            float spill = (a > 0.f && a < 1.f) ? 0.25f : 0.f;
            sg += spill * (200 - sg);
            R = R * (1 - a) + sr * a; G = G * (1 - a) + sg * a; B = B * (1 - a) + sb * a;
            float ruido = (float)((int)(rng(s) % 9) - 4);
            auto cl = [](float v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v + 0.5f)); };
            uint8_t* q = p + 4 * ((size_t)y * w + x);
            q[0] = cl(R + ruido); q[1] = cl(G + ruido); q[2] = cl(B + ruido); q[3] = 255;
        }
}

void fondo_sintetico(uint8_t* p, int w, int h) {
    auto cl = [](float v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float gx = (float)x / w, gy = (float)y / h;
            float mont = 0.62f + 0.10f * std::sin(gx * 9.f) + 0.06f * std::sin(gx * 23.f + 1.f);
            uint8_t* q = p + 4 * ((size_t)y * w + x);
            if (gy < mont) {  // cielo (degradado naranja -> azul) con sol
                float sol = std::hypot(gx - 0.75f, (gy - 0.25f) * h / (float)w) < 0.07f ? 1.f : 0.f;
                q[0] = cl(255 * (1 - gy) * 0.9f + 40 + 160 * sol);
                q[1] = cl(120 + 90 * (1 - gy) + 40 * sol);
                q[2] = cl(200 * gy + 80 + 70 * sol);
            } else {          // montanas
                q[0] = 60; q[1] = cl(50 + 60 * (gy - mont)); q[2] = 90;
            }
            q[3] = 255;
        }
}

}  // namespace chroma
