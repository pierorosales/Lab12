// chroma_cli.cpp - Herramienta de escritorio (solo para generar imagenes y mediciones).
// Las bibliotecas stb se usan UNICAMENTE para leer/escribir archivos PNG/JPG,
// no para el algoritmo (permitido por el enunciado).
//   chroma_cli bench <reps> <max_hilos> <salida.csv>
//   chroma_cli demo  <carpeta_Imagenes>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image.h"
#include "../third_party/stb_image_write.h"
#include "../src/chroma.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>
using namespace chroma;

int main(int argc, char** argv) {
    if (argc >= 5 && !strcmp(argv[1], "bench")) {
        std::string csv = benchmark_csv(atoi(argv[2]), atoi(argv[3]));
        std::ofstream(argv[4]) << csv;
        printf("CSV escrito en %s\n", argv[4]);
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "demo")) {
        std::string d = argv[2];
        const int w = 960, h = 540; size_t n = (size_t)w * h;
        std::vector<uint8_t> bg(4 * n), bgm(4 * n);
        fondo_sintetico(bg.data(), w, h);
        stbi_write_png((d + "/Originales/fondo_01.png").c_str(), w, h, 4, bg.data(), w * 4);
        for (int e = 0; e < 3; ++e) {
            std::vector<uint8_t> src(4 * n), dst(4 * n), mask(n), mrgba(4 * n);
            escena_sintetica(src.data(), w, h, e);
            stbi_write_png((d + "/Originales/escena_0" + std::to_string(e + 1) + ".png").c_str(), w, h, 4, src.data(), w * 4);
            for (int alg = 0; alg < 2; ++alg) {
                Params p; p.algoritmo = alg; p.r0 = 20; p.g0 = 200; p.b0 = 35;
                p.t1 = 80; p.t2 = alg == BINARIO ? 110 : 150;  // T1 = 80 cubre las zonas oscuras del verde
                procesar(src.data(), bg.data(), dst.data(), mask.data(), n, p, true, 4, false);
                mascara_a_rgba(mask.data(), mrgba.data(), n);
                std::string tag = std::string(alg == BINARIO ? "binario" : "gradual") + "_0" + std::to_string(e + 1) + ".png";
                stbi_write_png((d + "/Mascaras/mascara_" + tag).c_str(), w, h, 4, mrgba.data(), w * 4);
                stbi_write_png((d + "/Procesadas/procesada_" + tag).c_str(), w, h, 4, dst.data(), w * 4);
            }
        }
        printf("Imagenes generadas en %s\n", argv[2]);
        return 0;
    }
    fprintf(stderr, "uso: chroma_cli bench <reps> <max_hilos> <csv> | demo <carpeta>\n");
    return 1;
}
