# Guion sugerido para demostracion.mp4 (reemplaza este archivo por tu video)

Entrega: sabado 28 de noviembre, 23:59. Graba la pantalla de Android Studio + emulador.

1. (20 s) Mostrar la estructura de carpetas y explicar que el nucleo C++ es el mismo para PC y Android.
2. (30 s) Correr `test_equivalencia` en el Run/terminal: "RESULTADO: OK".
3. (60 s) App en el emulador: tocar el fondo verde para elegir el color, mover T1/T2, cambiar binario/gradual.
4. (30 s) Cambiar la vista: original, mascara, procesada y las tres.
5. (60 s) Activar/desactivar SIMD y multithreading por separado y cambiar el numero de hilos; mostrar como cambian
   "Algoritmo (ms)" y FPS. Probar "Crear hilos en cada cuadro".
6. (30 s) Elegir una imagen de fondo de la galeria.
7. (30 s) "Guardar 3 imagenes" y mostrarlas en Device Explorer (/sdcard/Pictures/Laboratorio12).
8. (60 s) "Ejecutar benchmark", mostrar el CSV en /sdcard/Download/Laboratorio12 y el analisis.pdf generado con analizar.py.
9. (30 s) Explicar con tus palabras un fragmento de chroma_neon.cpp (vld4q, ensanchar a 32 bits, vbslq, residuos).
