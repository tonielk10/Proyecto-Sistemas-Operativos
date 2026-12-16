// InterfazGrafica.h - Ventana grafica opcional (Dear ImGui + GLFW + OpenGL3) en hilo dedicado.
// Dependencias: <pthread.h>
//
// Cuando se compila sin -DHABILITAR_GUI, expone la misma interfaz con stubs seguros.
#ifndef INTERFAZ_GRAFICA_H
#define INTERFAZ_GRAFICA_H

#include <pthread.h>
#ifdef HABILITAR_GUI
#include <string>
#endif

struct ContextoCli;

class InterfazGrafica {
public:
    explicit InterfazGrafica(ContextoCli& ctx);
    ~InterfazGrafica();

    InterfazGrafica(const InterfazGrafica&) = delete;
    InterfazGrafica& operator=(const InterfazGrafica&) = delete;

    /**
     * Abre la ventana grafica en un hilo propio.
     * Devuelve false si ya estaba abierta o si la GUI no esta habilitada en compilacion.
     */
    bool abrir();

    /** Solicita el cierre de la ventana (no bloqueante). */
    void solicitar_cierre();

    /** Solicita el cierre y espera (pthread_join) a que termine el hilo GUI. */
    void detener_y_unir();

    /** Thread-safe. Indica si la ventana grafica esta abierta actualmente. */
    bool esta_abierta() const;

#ifdef HABILITAR_GUI
    /**
     * Solicita al hilo GUI capturar el framebuffer en formato PPM P6 tras renderizar
     * frames_espera frames completos. Bloquea hasta completar o agotar timeout_ms.
     */
    bool capturar_siguiente_frame(const std::string& ruta_ppm, int frames_espera = 4, int timeout_ms = 5000);

    /** Thread-safe. Enfoca el PID indicado en TABLA DE PAGINAS en el siguiente frame. */
    void seleccionar_pid(int pid);
#endif

private:
    static void* punto_entrada(void* arg);
    void bucle_gui();

    ContextoCli& ctx_;
    mutable pthread_mutex_t mutex_;
    pthread_t hilo_;
    bool hilo_creado_;
    bool abierta_;
    bool cierre_solicitado_;
#ifdef HABILITAR_GUI
    pthread_cond_t cond_captura_;
    bool captura_pendiente_;
    int captura_frames_restantes_;
    bool captura_exito_;
    std::string captura_ruta_;
    int pid_solicitado_;
#endif
};

#endif // INTERFAZ_GRAFICA_H
