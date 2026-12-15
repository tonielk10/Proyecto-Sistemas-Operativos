// GestorMemoria.h - Dueno unico y thread-safe de los marcos fisicos de RAM, tablas de paginas por PID,
// generador de referencias e historial de eventos/metricas de memoria.
// Dependencias: <pthread.h>, <array>, <map>, <random>, <string>, <vector>,
//               ConstantesMemoria.h, TablaPaginas.h, Cerrojo.h
//
// Regla de locking: GestorMemoria posee un unico pthread_mutex_t (mutex_) adquirido
// exclusivamente mediante Cerrojo. Ningun metodo publico accede a marcos_, tablas_,
// rng_ ni al historial sin Cerrojo, ni devuelve punteros o referencias internas.
#ifndef GESTOR_MEMORIA_H
#define GESTOR_MEMORIA_H

#include <pthread.h>
#include <array>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "Cerrojo.h"
#include "ConstantesMemoria.h"
#include "TablaPaginas.h"

/** Tipo de evento registrado en cada acceso a memoria de la MMU. */
enum class TipoEventoMemoria {
    PAGE_HIT,
    PAGE_FAULT_ASIGNACION,
    PAGE_FAULT_REEMPLAZO,
    PAGE_FAULT_REEMPLAZO_GLOBAL,
    PAGE_FAULT_SIN_MARCO
};

/** Registro cronologico de un acceso a pagina en la MMU. */
struct EventoMemoria {
    int tick = 0;
    int pid = 0;
    std::string nombre_proceso;
    int pagina_solicitada = -1;
    TipoEventoMemoria tipo = TipoEventoMemoria::PAGE_HIT;
    int marco_asignado = -1;
    PoliticaReemplazo politica_usada = PoliticaReemplazo::FIFO;
    int pagina_victima = -1; // -1 si no hubo reemplazo
};

/** Metricas acumuladas de accesos, hits, faults y reemplazos de memoria. */
struct ResumenMemoria {
    int total_referencias = 0;
    int total_hits = 0;
    int total_faults = 0;
    int total_reemplazos = 0;

    /** Porcentaje de hits respecto a total_referencias (0.0 si total_referencias == 0). */
    double porcentaje_hits() const {
        if (total_referencias == 0) {
            return 0.0;
        }
        return (100.0 * total_hits) / total_referencias;
    }

    /** Porcentaje de faults respecto a total_referencias (0.0 si total_referencias == 0). */
    double porcentaje_faults() const {
        if (total_referencias == 0) {
            return 0.0;
        }
        return (100.0 * total_faults) / total_referencias;
    }
};

/** Copia inmutable del estado de los TOTAL_MARCOS marcos fisicos de RAM. */
struct SnapshotRam {
    std::array<MarcoFisico, TOTAL_MARCOS> marcos{};
    int marcos_ocupados = 0;

    /** Porcentaje de ocupacion de RAM respecto a TOTAL_MARCOS. */
    double porcentaje_ocupacion() const {
        if (TOTAL_MARCOS == 0) {
            return 0.0;
        }
        return (100.0 * marcos_ocupados) / TOTAL_MARCOS;
    }
};

/** Copia inmutable del historial de eventos y del resumen de metricas de memoria. */
struct SnapshotHistorial {
    std::vector<EventoMemoria> eventos;
    ResumenMemoria resumen;
};

/**
 * Gestor thread-safe de la memoria fisica simulada (TOTAL_MARCOS marcos de 8 KB).
 * Invariante: todo acceso a marcos_, tablas_, eventos_, resumen_ y rng_ ocurre bajo mutex_.
 */
class GestorMemoria {
public:
    /** Inicializa los 8 marcos en FREE, el mutex y el generador con std::random_device. */
    GestorMemoria();
    /** Inicializa con semilla explicita para pruebas deterministas. */
    explicit GestorMemoria(unsigned int semilla);
    /** Destruye el mutex limpiamente. */
    ~GestorMemoria();

    GestorMemoria(const GestorMemoria&) = delete;
    GestorMemoria& operator=(const GestorMemoria&) = delete;

    /**
     * Toma el mutex. Valida pid > 0, burst_time > 0, tam_kb en [TAM_KB_MIN, TAM_KB_MAX]
     * y PID no duplicado. Crea TablaPaginas con P = 0 y marco = -1, genera exactamente
     * burst_time referencias aleatorias en [0, total_paginas - 1] y la inserta en tablas_.
     */
    bool registrar_proceso(int pid, const std::string& nombre, int burst_time, int tam_kb);

    /**
     * Toma el mutex. Sobrecarga determinista para pruebas unitarias.
     * Valida pid > 0, tam_kb en rango, PID no duplicado, secuencia no vacia y cada
     * pagina en [0, total_paginas - 1].
     */
    bool registrar_proceso(int pid,
                           const std::string& nombre,
                           int tam_kb,
                           const std::vector<int>& secuencia_explicita);

    /**
     * Toma el mutex. Procesa el acceso a secuencia_referencias[indice_ref] del proceso pid
     * en tick_evento usando la politica indicada (FIFO o LRU).
     * Valida existencia de pid, indice_ref en rango y pagina valida; ante invalidez
     * retorna false sin mutar estado.
     * Actualiza tabla de paginas, marcos fisicos, historial y resumen; si evento_out
     * no es nulo, copia en el el EventoMemoria generado y retorna true.
     */
    bool acceder_pagina(int pid,
                        int indice_ref,
                        int tick_evento,
                        PoliticaReemplazo politica,
                        EventoMemoria* evento_out = nullptr);

    /**
     * Toma el mutex. Libera a FREE unicamente los marcos de marcos_ pertenecientes a pid.
     * Si pid existe en tablas_, reinicia sus entradas a presente = false, marco_fisico = -1
     * y marcos_asignados = 0, conservando secuencia_referencias y metadatos.
     * Si pid no existe, retorna limpiamente sin error.
     */
    void liberar_proceso(int pid);

    /** Toma el mutex. Devuelve copia de los 8 marcos fisicos y conteo de ocupados. */
    SnapshotRam obtener_snapshot_ram() const;

    /**
     * Toma el mutex. Si pid existe, copia su TablaPaginas en out y retorna true;
     * en caso contrario retorna false sin modificar out.
     */
    bool obtener_snapshot_tabla(int pid, TablaPaginas& out) const;

    /** Toma el mutex. Devuelve copia del historial de eventos y del ResumenMemoria. */
    SnapshotHistorial obtener_snapshot_historial() const;

private:
    void inicializar_marcos();
    std::vector<int> generar_secuencia_referencias(int burst_time, int total_paginas);
    int buscar_marco_libre() const;
    int seleccionar_victima_local(const TablaPaginas& tabla, PoliticaReemplazo politica) const;

    mutable pthread_mutex_t mutex_;
    std::array<MarcoFisico, TOTAL_MARCOS> marcos_;
    std::map<int, TablaPaginas> tablas_;
    std::vector<EventoMemoria> eventos_;
    ResumenMemoria resumen_;
    std::mt19937 rng_;
};

#endif
