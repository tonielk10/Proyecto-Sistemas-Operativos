// InterfazGrafica.h - Ventana grafica opcional (Dear ImGui + GLFW + OpenGL3) en hilo dedicado.
// Dependencias: <pthread.h>
//
// Cuando se compila sin -DHABILITAR_GUI, expone la misma interfaz con stubs seguros.
#ifndef INTERFAZ_GRAFICA_H
#define INTERFAZ_GRAFICA_H

#include <pthread.h>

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

private:
    static void* punto_entrada(void* arg);
    void bucle_gui();

    ContextoCli& ctx_;
    mutable pthread_mutex_t mutex_;
    pthread_t hilo_;
    bool hilo_creado_;
    bool abierta_;
    bool cierre_solicitado_;
};

#endif // INTERFAZ_GRAFICA_H
