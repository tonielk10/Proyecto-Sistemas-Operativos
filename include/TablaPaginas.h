// TablaPaginas.h - Estructuras base de la MMU desacopladas de PCB (vinculadas por PID).
// Dependencias: <string>, <vector>, ConstantesMemoria.h
#ifndef TABLA_PAGINAS_H
#define TABLA_PAGINAS_H

#include <string>
#include <vector>
#include "ConstantesMemoria.h"

/** Representa un marco fisico de RAM (0..TOTAL_MARCOS-1). */
struct MarcoFisico {
    int id_marco = 0;
    bool ocupado = false;
    int pid = -1;
    int pagina_logica = -1;
};

/** Entrada individual de la tabla de paginas de un proceso. */
struct EntradaPagina {
    int pagina_logica = 0;
    int marco_fisico = -1;
    bool presente = false;
    int tick_carga = -1;
    int tick_ultimo_uso = -1;
};

/** Tabla de paginas y metadatos de memoria de un proceso identificado por PID. */
struct TablaPaginas {
    int pid = 0;
    std::string nombre_proceso;
    int tam_kb = 0;
    int total_paginas = 0;
    int marcos_asignados = 0;
    std::vector<EntradaPagina> entradas;
    std::vector<int> secuencia_referencias;

    TablaPaginas() = default;

    /**
     * Construye la tabla de paginas para un proceso dado su PID, nombre y tamano en KB.
     * Inicializa total_paginas = calcular_total_paginas(tam_kb), marcos_asignados = 0
     * y crea total_paginas entradas con presente = false y marco_fisico = -1.
     */
    TablaPaginas(int pid, const std::string& nombre_proceso, int tam_kb);
};

#endif
