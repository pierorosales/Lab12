# Laboratorio 12 - Chroma Key en tiempo real con SIMD (ARM NEON) y multithreading

IEE06 Arquitectura de Computadoras. Aplicación Android (Kotlin + C++ por JNI).

## Estructura

```
01_Codigo_Fuente/
├── Cpp/                       Núcleo del algoritmo (C++17). ÚNICA fuente: Android lo reutiliza.
│   ├── src/chroma.h             Interfaz pública
│   ├── src/chroma_common.h      Fórmulas por píxel (D, alpha, mezcla) compartidas
│   ├── src/chroma_escalar.cpp   Inciso 1: versión secuencial (sin autovectorización)
│   ├── src/chroma_neon.cpp      Inciso 3b: intrínsecos NEON (16 píxeles por iteración)
│   ├── src/chroma_hilos.cpp     Inciso 3a: multithreading (pool persistente o hilos por cuadro)
│   ├── src/chroma_util.cpp      Máscara->RGBA, reescalado, escenas sintéticas
│   ├── src/chroma_benchmark.cpp Inciso 6: genera el CSV de mediciones
│   ├── tests/test_equivalencia.cpp  Verifica que las 4 implementaciones sean idénticas
│   ├── tools/chroma_cli.cpp     Herramienta de PC: imágenes de ejemplo y benchmark
│   └── third_party/             NEON_2_SSE.h (Intel, solo x86), stb_*.h (solo lectura/escritura de PNG en PC)
└── Android/                   Proyecto de Android Studio (app/src/main/...)
    ├── cpp/native_lib.cpp       Puente JNI
    └── java/.../MainActivity.kt Cámara, UI, color de referencia, guardado, benchmark
```

## Cómo compilar y ejecutar la app (Android Studio)

1. Android Studio -> **Open** -> carpeta `01_Codigo_Fuente/Android`.
2. *Tools -> SDK Manager -> SDK Tools*: instalar **NDK (Side by side)** y **CMake 3.22.1**.
3. Crear un emulador (*Device Manager*), API 29 o superior:
   - PC Intel/AMD: imagen **x86_64**. NEON no existe en x86, por eso el código usa `NEON_2_SSE.h`,
     que traduce cada intrínseco NEON a SSE (el código fuente es el mismo).
   - Mac Apple Silicon: imagen **arm64-v8a** (NEON real).
4. *Advanced Settings* del emulador -> Camera: Back = `VirtualScene` o `Webcam0`.
5. Run. Aceptar el permiso de cámara.

## Uso de la app

- **Tocar la imagen**: elige el color a eliminar (promedio de 5x5 píxeles del cuadro original).
- **Vista**: original / máscara / procesada / las tres.
- **Algoritmo**: binario (usa T = T2) o transparencia gradual (T1 < T2).
- **SIMD**, **Multithreading** y **número de hilos** se activan de forma independiente. El interruptor
  "Crear hilos en cada cuadro" permite medir el costo de crear hilos frente al pool.
- **Elegir fondo**: imagen de la galería (se escala tipo *cover* al tamaño del cuadro).
- **Guardar 3 imágenes**: PNG de original, máscara y procesada en `Pictures/Laboratorio12`.
- **Benchmark**: mide todas las implementaciones y escribe `mediciones_*.csv` e `info_dispositivo_*.txt`
  en `Download/Laboratorio12` (verlos en *View -> Tool Windows -> Device Explorer* -> `/sdcard/Download/Laboratorio12`).
- La barra de texto muestra tiempo del **algoritmo**, **adquisición**, **visualización**, **total** y **FPS**.

## Pruebas en PC (sin Android)

```
cd Cpp && mkdir build && cd build
cmake .. && make
./test_equivalencia            # debe imprimir RESULTADO: OK
./chroma_cli demo ../../../03_Imagenes
./chroma_cli bench 30 8 mediciones.csv
```

## Análisis de rendimiento

```
cd 04_Rendimiento
pip install pandas numpy matplotlib reportlab
python analizar.py --csv mediciones.csv --dispositivo "Pixel 6 API 34 (emulador x86_64)" --nucleos 4 --simd-real no
```
(`--simd-real si` si el emulador es arm64). Regenera `graficos/`, `estadisticas.csv` y `analisis.pdf`.

## Decisiones de diseño

- Píxel RGBA de 8 bits, igual al Bitmap ARGB_8888 de Android.
- D = (R-R0)² + (G-G0)² + (B-B0)² en enteros, sin raíz. Máximo 195075: **no cabe en 16 bits**, por eso NEON ensancha a 32 bits.
- Binario: M = 1 si D > T². Gradual: alpha = clamp((D-T1²)/(T2²-T1²), 0, 1), cuantizado a 8 bits.
- Mezcla O = (I·a + F·(255-a) + 128) / 255 con división exacta por desplazamientos, igual en escalar y NEON.
- Residuos (< 16 píxeles) se resuelven con la función escalar del píxel.
- Multithreading: bloques contiguos de píxeles (múltiplos de 16); cada hilo escribe una zona distinta, sin mutex sobre los datos.
- `-ffp-contract=off` evita FMA para que escalar y NEON redondeen igual. La referencia secuencial se compila con
  `-fno-vectorize -fno-slp-vectorize` (clang) o `-fno-tree-vectorize` (gcc).
- Bibliotecas externas: solo cámara (CameraX), visualización (ImageView) y guardado (MediaStore).
  El algoritmo no usa ninguna.
