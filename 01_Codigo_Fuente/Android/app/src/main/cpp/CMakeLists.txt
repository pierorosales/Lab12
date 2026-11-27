# CMake de la app Android. Reutiliza EXACTAMENTE el mismo codigo C++ de la carpeta Cpp/
# (una sola fuente de verdad para escritorio y Android).
cmake_minimum_required(VERSION 3.22.1)
project(chromakey CXX)
set(CMAKE_CXX_STANDARD 17)

# Android/app/src/main/cpp -> 5 niveles arriba = 01_Codigo_Fuente
set(CPP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../Cpp)

# -O2 SIEMPRE (tambien en debug) para que las mediciones tengan sentido.
# -ffp-contract=off evita FMA, que cambiaria el redondeo respecto a la version NEON
# y rompería la equivalencia exacta entre implementaciones.
add_compile_options(-O2 -ffp-contract=off -Wno-deprecated-declarations)

add_library(chromakey SHARED
    native_lib.cpp
    ${CPP_DIR}/src/chroma_escalar.cpp
    ${CPP_DIR}/src/chroma_neon.cpp
    ${CPP_DIR}/src/chroma_hilos.cpp
    ${CPP_DIR}/src/chroma_util.cpp
    ${CPP_DIR}/src/chroma_benchmark.cpp)
target_include_directories(chromakey PRIVATE ${CPP_DIR}/src ${CPP_DIR}/third_party)

# Referencia secuencial SIN vectorizacion automatica (exigencia del enunciado).
set_source_files_properties(${CPP_DIR}/src/chroma_escalar.cpp
    PROPERTIES COMPILE_OPTIONS "-fno-vectorize;-fno-slp-vectorize")

# En x86_64 (emulador en PC) no hay NEON: NEON_2_SSE.h necesita SSE4.2.
if(ANDROID_ABI STREQUAL "x86_64" OR ANDROID_ABI STREQUAL "x86")
    set_source_files_properties(${CPP_DIR}/src/chroma_neon.cpp PROPERTIES COMPILE_OPTIONS "-msse4.2")
endif()

find_library(log-lib log)
target_link_libraries(chromakey ${log-lib} jnigraphics)
