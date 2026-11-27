# CMake para PC (pruebas, imagenes de ejemplo y benchmark de escritorio).
# La app Android usa su propio CMakeLists en Android/app/src/main/cpp/.
cmake_minimum_required(VERSION 3.16)
project(ChromaKeyLab12 CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-O2 -ffp-contract=off -Wno-deprecated-declarations)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
  set(NEON_FLAGS "")
else()
  set(NEON_FLAGS -msse4.2)               # NEON_2_SSE.h traduce NEON -> SSE
  include_directories(third_party)
endif()

add_library(chroma STATIC src/chroma_escalar.cpp src/chroma_neon.cpp src/chroma_hilos.cpp
                          src/chroma_util.cpp src/chroma_benchmark.cpp)
# Referencia secuencial SIN autovectorizacion (requisito del enunciado)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  set_source_files_properties(src/chroma_escalar.cpp PROPERTIES COMPILE_OPTIONS "-fno-vectorize;-fno-slp-vectorize")
else()
  set_source_files_properties(src/chroma_escalar.cpp PROPERTIES COMPILE_OPTIONS "-fno-tree-vectorize;-fno-tree-slp-vectorize")
endif()
set_source_files_properties(src/chroma_neon.cpp PROPERTIES COMPILE_OPTIONS "${NEON_FLAGS}")
find_package(Threads REQUIRED)
target_link_libraries(chroma Threads::Threads)

add_executable(test_equivalencia tests/test_equivalencia.cpp)
target_link_libraries(test_equivalencia chroma)
add_executable(chroma_cli tools/chroma_cli.cpp)
target_link_libraries(chroma_cli chroma)
