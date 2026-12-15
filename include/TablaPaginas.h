/**
 * @file TablaPaginas.h
 * @brief Estructuras base de la MMU desacopladas de PCB (vinculadas exclusivamente por PID).
 *
 * Invariantes: cada marco fisico pertenece a lo sumo a un PID y cada TablaPaginas mantiene
 * 0 <= marcos_asignados <= MAX_MARCOS_POR_PROCESO (3) y total_paginas == calcular_total_paginas(tam_kb).
 * Dependencias: <string>, <vector>, ConstantesMemoria.h
 */
#ifndef TABLA_PAGINAS_H
#define TABLA_PAGINAS_H

#include <string>
#include <vector>
#include "ConstantesMemoria.h"

/** @brief Representa un marco fisico de RAM (id_marco en [0, TOTAL_MARCOS - 1]). */
struct MarcoFisico {
    int id_marco = 0;
    bool ocupado = false;
    int pid = -1;
    int pagina_logica = -1;
};

/** @brief Entrada individual de la tabla de paginas de un proceso. */
struct EntradaPagina {
    int pagina_logica = 0;
    int marco_fisico = -1;
    bool presente = false;
    int tick_carga = -1;
    int tick_ultimo_uso = -1;
};

/** @brief Tabla de paginas y secuencia de referencias de un proceso identificado por PID. */
struct TablaPaginas {
    int pid = 0;
    std::string nombre_proceso;
    int tam_kb = 0;
    int total_paginas = 0;
    int marcos_asignados = 0;
    std::vector<EntradaPagina> entradas;
    std::vector<int> secuencia_referencias;

    /** @brief Constructor por defecto; inicializa una tabla vacia sin paginas ni marcos. */
    TablaPaginas() = default;

    /**
     * @brief Construye la tabla de paginas para un proceso dado su PID, nombre y tamano en KB.
     *
     * Inicializa total_paginas = calcular_total_paginas(tam_kb), marcos_asignados = 0
     * y crea total_paginas entradas con presente = false y marco_fisico = -1.
     * No adquiere mutex (sincronizacion externa en GestorMemoria).
     *
     * @param pid Identificador unico del proceso (> 0 en procesos registrados).
     * @param nombre_proceso Nombre del proceso vinculado por PID.
     * @param tam_kb Tamano del proceso en KB.
     */
    TablaPaginas(int pid, const std::string& nombre_proceso, int tam_kb);
};

#endif
