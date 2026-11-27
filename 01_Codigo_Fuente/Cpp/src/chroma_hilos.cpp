// chroma_hilos.cpp - Multithreading (inciso 3a) y ejecutor general.
// Los pixeles de la imagen (arreglo plano) se reparten en 'hilos' bloques
// contiguos. Cada hilo escribe en una zona distinta de dst/mask, por lo que no
// hay condiciones de carrera ni necesidad de mutex sobre los datos.
#include "chroma.h"
#include <algorithm>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace chroma {
namespace {

// Pool persistente: los hilos se crean una vez y duermen en una condition_variable.
class Pool {
public:
    ~Pool() { detener(); }
    // Ejecuta tarea(k) para k = 0..n-1. El hilo que llama ejecuta k = 0.
    void ejecutar(int n, const std::function<void(int)>& tarea) {
        std::lock_guard<std::mutex> serial(uso_);  // una llamada a la vez
        asegurar(n - 1);
        {
            std::lock_guard<std::mutex> lk(m_);
            tarea_ = &tarea; n_ = n; pendientes_ = n - 1; ++generacion_;
        }
        cv_trabajo_.notify_all();
        tarea(0);
        std::unique_lock<std::mutex> lk(m_);
        cv_fin_.wait(lk, [&] { return pendientes_ == 0; });
    }
private:
    void asegurar(int trabajadores) {
        while ((int)hilos_.size() < trabajadores) {
            int id = (int)hilos_.size() + 1;  // el trabajador 'id' ejecuta k = id
            hilos_.emplace_back([this, id] { bucle(id); });
        }
    }
    void bucle(int id) {
        uint64_t vista = 0;
        for (;;) {
            const std::function<void(int)>* t; int n;
            {
                std::unique_lock<std::mutex> lk(m_);
                cv_trabajo_.wait(lk, [&] { return fin_ || generacion_ != vista; });
                if (fin_) return;
                vista = generacion_; t = tarea_; n = n_;
            }
            if (id < n) {  // si hay mas hilos que bloques, los sobrantes no hacen nada
                (*t)(id);
                std::lock_guard<std::mutex> lk(m_);
                if (--pendientes_ == 0) cv_fin_.notify_one();
            }
        }
    }
    void detener() {
        { std::lock_guard<std::mutex> lk(m_); fin_ = true; }
        cv_trabajo_.notify_all();
        for (auto& h : hilos_) h.join();
        hilos_.clear();
    }
    std::mutex uso_, m_;
    std::condition_variable cv_trabajo_, cv_fin_;
    std::vector<std::thread> hilos_;
    const std::function<void(int)>* tarea_ = nullptr;
    int n_ = 0, pendientes_ = 0;
    uint64_t generacion_ = 0;
    bool fin_ = false;
};

Pool& pool() { static Pool p; return p; }

}  // namespace

void procesar(const uint8_t* src, const uint8_t* bg, uint8_t* dst, uint8_t* mask,
              size_t npix, const Params& p, bool simd, int hilos,
              bool crear_hilos_cada_cuadro) {
    const Const c = hacer_const(p);
    auto f = simd ? procesar_neon : procesar_escalar;
    if (hilos <= 1 || npix < 64) {  // sin multithreading
        f(src, bg, dst, mask, npix, c, p.algoritmo);
        return;
    }
    // Bloques multiplos de 16 pixeles (para no romper el bucle de 16 en NEON)
    size_t bloque = ((npix + hilos - 1) / hilos + 15) / 16 * 16;
    auto trabajo = [&](int k) {
        size_t ini = std::min(npix, (size_t)k * bloque);
        size_t fin = std::min(npix, ini + bloque);
        if (fin > ini)
            f(src + 4 * ini, bg + 4 * ini, dst + 4 * ini, mask ? mask + ini : nullptr,
              fin - ini, c, p.algoritmo);
    };
    if (crear_hilos_cada_cuadro) {
        std::vector<std::thread> v;
        for (int k = 1; k < hilos; ++k) v.emplace_back(trabajo, k);
        trabajo(0);
        for (auto& t : v) t.join();
    } else {
        pool().ejecutar(hilos, trabajo);
    }
}

}  // namespace chroma
