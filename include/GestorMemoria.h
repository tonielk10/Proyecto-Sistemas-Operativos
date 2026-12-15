/**
 * @file GestorMemoria.h
 * @brief Dueno unico y thread-safe de los 8 marcos fisicos de RAM (64 KB), tablas de paginas
 *        por PID, generador de referencias e historial de eventos/metricas de memoria.
 *
 * Dependencias: <pthread.h>, <array>, <map>, <random>, <string>, <vector>,
 *               ConstantesMemoria.h, TablaPaginas.h, Cerrojo.h
 *
 * Regla de locking: GestorMemoria posee un unico pthread_mutex_t (mutex_) adquirido
 * exclusivamente mediante Cerrojo. Ningun metodo publico accede a marcos_, tablas_,
 * rng_ ni al historial sin Cerrojo, ni devuelve punteros o referencias internas, ni adquiere
 * locks de otros modulos (cero locks anidados).
 */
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

/** @brief Tipo de evento registrado en cada acceso a memoria de la MMU. */
enum class TipoEventoMemoria {
    PAGE_HIT,
    PAGE_FAULT_ASIGNACION,
    PAGE_FAULT_REEMPLAZO,
    PAGE_FAULT_REEMPLAZO_GLOBAL,
    PAGE_FAULT_SIN_MARCO
};

/** @brief Registro cronologico de un acceso a pagina en la MMU. */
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

/** @brief Metricas acumuladas de accesos, hits, faults y reemplazos de memoria. */
struct ResumenMemoria {
    int total_referencias = 0;
    int total_hits = 0;
    int total_faults = 0;
    int total_reemplazos = 0;

    /**
     * @brief Calcula el porcentaje de Page Hits respecto a total_referencias.
     *
     * Invariante: evita division por cero devolviendo 0.0 cuando total_referencias == 0.
     * No adquiere mutex (opera sobre copia de snapshot).
     *
     * @return Porcentaje en [0.0, 100.0].
     */
    double porcentaje_hits() const {
        if (total_referencias == 0) {
            return 0.0;
        }
        return (100.0 * total_hits) / total_referencias;
    }

    /**
     * @brief Calcula el porcentaje de Page Faults respecto a total_referencias.
     *
     * Invariante: evita division por cero devolviendo 0.0 cuando total_referencias == 0.
     * No adquiere mutex (opera sobre copia de snapshot).
     *
     * @return Porcentaje en [0.0, 100.0].
     */
    double porcentaje_faults() const {
        if (total_referencias == 0) {
            return 0.0;
        }
        return (100.0 * total_faults) / total_referencias;
    }
};

/** @brief Copia inmutable del estado de los TOTAL_MARCOS (8) marcos fisicos de RAM. */
struct SnapshotRam {
    std::array<MarcoFisico, TOTAL_MARCOS> marcos{};
    int marcos_ocupados = 0;

    /**
     * @brief Calcula el porcentaje de ocupacion fisica de RAM respecto a TOTAL_MARCOS.
     *
     * Invariante: evita division por cero si TOTAL_MARCOS == 0. No adquiere mutex.
     *
     * @return Porcentaje en [0.0, 100.0].
     */
    double porcentaje_ocupacion() const {
        if (TOTAL_MARCOS == 0) {
            return 0.0;
        }
        return (100.0 * marcos_ocupados) / TOTAL_MARCOS;
    }
};

/** @brief Copia inmutable del historial cronologico de eventos y del ResumenMemoria. */
struct SnapshotHistorial {
    std::vector<EventoMemoria> eventos;
    ResumenMemoria resumen;
};

/**
 * @brief Gestor thread-safe de la memoria fisica simulada (8 marcos de 8 KB = 64 KB).
 *
 * Invariantes:
 * - Todo acceso a marcos_, tablas_, eventos_, resumen_ y rng_ ocurre bajo mutex_.
 * - Vinculacion por PID: cada proceso ocupa como maximo MAX_MARCOS_POR_PROCESO (3) marcos.
 * - Contadores: resumen_.total_hits + resumen_.total_faults == resumen_.total_referencias.
 */
class GestorMemoria {
public:
    /**
     * @brief Inicializa los 8 marcos en FREE, el mutex_ y el RNG con std::random_device.
     * No adquiere mutex_ durante la construccion.
     */
    GestorMemoria();

    /**
     * @brief Inicializa los 8 marcos en FREE, el mutex_ y el RNG con semilla explicita.
     * @param semilla Semilla determinista para std::mt19937 (pruebas unitarias).
     */
    explicit GestorMemoria(unsigned int semilla);

    /** @brief Destruye mutex_ limpiamente al finalizar el ciclo de vida del simulador. */
    ~GestorMemoria();

    GestorMemoria(const GestorMemoria&) = delete;
    GestorMemoria& operator=(const GestorMemoria&) = delete;

    /**
     * @brief Registra un proceso y genera su secuencia aleatoria de referencias de pagina.
     *
     * Adquiere mutex_ mediante Cerrojo tras validar parametros de entrada.
     * Valida pid > 0, burst_time > 0, tam_kb en [TAM_KB_MIN, TAM_KB_MAX] (1..64)
     * y PID no duplicado. Crea TablaPaginas con P = 0 y marco = -1 y genera exactamente
     * burst_time referencias en [0, total_paginas - 1].
     *
     * @param pid Identificador unico del proceso (> 0).
     * @param nombre Nombre del proceso.
     * @param burst_time Cantidad de ticks/referencias del proceso (> 0).
     * @param tam_kb Tamano del proceso en KB (1..64).
     * @return true si el proceso se registro; false si algun parametro es invalido o el PID ya existe.
     */
    bool registrar_proceso(int pid, const std::string& nombre, int burst_time, int tam_kb);

    /**
     * @brief Registra un proceso con una secuencia explicita de referencias (sobrecarga determinista).
     *
     * Adquiere mutex_ mediante Cerrojo tras validar argumentos y rango de paginas.
     *
     * @param pid Identificador unico del proceso (> 0).
     * @param nombre Nombre del proceso.
     * @param tam_kb Tamano del proceso en KB (1..64).
     * @param secuencia_explicita Vector no vacio de paginas en [0, total_paginas - 1].
     * @return true si el registro fue exitoso; false en caso de datos invalidos o PID duplicado.
     */
    bool registrar_proceso(int pid,
                           const std::string& nombre,
                           int tam_kb,
                           const std::vector<int>& secuencia_explicita);

    /**
     * @brief Procesa un acceso de la MMU para secuencia_referencias[indice_ref] de un PID.
     *
     * Adquiere mutex_ mediante Cerrojo durante todo el acceso y actualizacion de metricas.
     * Ante PID inexistente, indice fuera de rango o pagina invalida retorna false sin mutar estado.
     * Actualiza tabla de paginas (tick_carga y tick_ultimo_uso), marcos fisicos, eventos_ y resumen_.
     *
     * @param pid PID del proceso en ejecucion.
     * @param indice_ref Indice dentro de secuencia_referencias.
     * @param tick_evento Numero de tick mostrado en el historial (convencion reloj + 1).
     * @param politica Politica de reemplazo activa (FIFO o LRU).
     * @param evento_out Puntero opcional donde se copia el EventoMemoria generado (puede ser nullptr).
     * @return true si el acceso fue valido y procesado; false si los parametros son invalidos.
     */
    bool acceder_pagina(int pid,
                        int indice_ref,
                        int tick_evento,
                        PoliticaReemplazo politica,
                        EventoMemoria* evento_out = nullptr);

    /**
     * @brief Libera a FREE unicamente los marcos fisicos pertenecientes a un PID.
     *
     * Adquiere mutex_ mediante Cerrojo. Si pid existe, reinicia presente = false,
     * marco_fisico = -1 y marcos_asignados = 0 conservando secuencia_referencias para consulta.
     * Si pid no existe, retorna limpiamente sin error.
     *
     * @param pid PID del proceso finalizado a liberar.
     */
    void liberar_proceso(int pid);

    /**
     * @brief Obtiene una copia consistente de los 8 marcos fisicos y su ocupacion.
     *
     * Adquiere mutex_ mediante Cerrojo.
     *
     * @return Copia inmutable SnapshotRam con el estado actual de la RAM.
     */
    SnapshotRam obtener_snapshot_ram() const;

    /**
     * @brief Obtiene una copia consistente de la TablaPaginas de un proceso.
     *
     * Adquiere mutex_ mediante Cerrojo.
     *
     * @param pid PID del proceso consultado.
     * @param out Referencia de salida donde se copia la tabla si existe (no se modifica si falla).
     * @return true si el PID existe en tablas_; false en caso contrario.
     */
    bool obtener_snapshot_tabla(int pid, TablaPaginas& out) const;

    /**
     * @brief Obtiene una copia consistente del historial de eventos y del resumen de memoria.
     *
     * Adquiere mutex_ mediante Cerrojo.
     *
     * @return Copia inmutable SnapshotHistorial con eventos y ResumenMemoria.
     */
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
