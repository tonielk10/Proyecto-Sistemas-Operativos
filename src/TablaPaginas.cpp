/**
 * @file TablaPaginas.cpp
 * @brief Implementacion del constructor de TablaPaginas.
 * Dependencias: TablaPaginas.h
 */
#include "TablaPaginas.h"

/**
 * @brief Inicializa las entradas de pagina logica para un proceso.
 *
 * Invariante: genera total_paginas = calcular_total_paginas(tam_kb) entradas con
 * presente = false, marco_fisico = -1 y marcos_asignados = 0. No adquiere mutex.
 *
 * @param pid Identificador del proceso.
 * @param nombre_proceso Nombre del proceso.
 * @param tam_kb Tamano del proceso en KB.
 */
TablaPaginas::TablaPaginas(int pid, const std::string& nombre_proceso, int tam_kb)
    : pid(pid),
      nombre_proceso(nombre_proceso),
      tam_kb(tam_kb),
      total_paginas(calcular_total_paginas(tam_kb)),
      marcos_asignados(0) {
    entradas.reserve(static_cast<std::size_t>(total_paginas));
    for (int i = 0; i < total_paginas; ++i) {
        EntradaPagina e;
        e.pagina_logica = i;
        entradas.push_back(e);
    }
}
