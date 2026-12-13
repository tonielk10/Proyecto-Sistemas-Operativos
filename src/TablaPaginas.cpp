// TablaPaginas.cpp - Implementacion de la construccion de TablaPaginas.
// Dependencias: TablaPaginas.h
#include "TablaPaginas.h"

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
