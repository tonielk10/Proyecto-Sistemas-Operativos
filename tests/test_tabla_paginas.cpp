// Pruebas unitarias de ConstantesMemoria.h y TablaPaginas.h/.cpp.
#include "../include/ConstantesMemoria.h"
#include "../include/TablaPaginas.h"

#include <cstdio>
#include <cstring>

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FALLO linea %d: %s\n", __LINE__, #cond);            \
            return 1;                                                        \
        }                                                                    \
    } while (0)

int main() {
    // 1. Constantes fijas de arquitectura
    CHECK(MEM_TOTAL_KB == 64);
    CHECK(TAM_PAGINA_KB == 8);
    CHECK(TOTAL_MARCOS == 8);
    CHECK(MAX_MARCOS_POR_PROCESO == 3);
    CHECK(TAM_KB_MIN == 1);
    CHECK(TAM_KB_MAX == 64);

    // 2. calcular_total_paginas (casos borde y nominales)
    CHECK(calcular_total_paginas(0) == 0);
    CHECK(calcular_total_paginas(-8) == 0);
    CHECK(calcular_total_paginas(1) == 1);
    CHECK(calcular_total_paginas(8) == 1);
    CHECK(calcular_total_paginas(9) == 2);
    CHECK(calcular_total_paginas(16) == 2);
    CHECK(calcular_total_paginas(24) == 3);
    CHECK(calcular_total_paginas(32) == 4);
    CHECK(calcular_total_paginas(40) == 5);

    // 3. Conversion a texto de PoliticaReemplazo
    CHECK(std::strcmp(nombrePoliticaReemplazo(PoliticaReemplazo::FIFO), "FIFO") == 0);
    CHECK(std::strcmp(nombrePoliticaReemplazo(PoliticaReemplazo::LRU), "LRU") == 0);

    // 4. Construccion de TablaPaginas para tam_kb = 16, 32, 40 y 0
    const int tamanos[] = {16, 32, 40};
    const int esperados[] = {2, 4, 5};
    for (int idx = 0; idx < 3; ++idx) {
        TablaPaginas tp(idx + 1, "proc", tamanos[idx]);
        CHECK(tp.pid == idx + 1);
        CHECK(tp.nombre_proceso == "proc");
        CHECK(tp.tam_kb == tamanos[idx]);
        CHECK(tp.total_paginas == esperados[idx]);
        CHECK(tp.marcos_asignados == 0);
        CHECK(static_cast<int>(tp.entradas.size()) == esperados[idx]);
        for (int i = 0; i < esperados[idx]; ++i) {
            CHECK(tp.entradas[i].pagina_logica == i);
            CHECK(tp.entradas[i].marco_fisico == -1);
            CHECK(!tp.entradas[i].presente);
            CHECK(tp.entradas[i].tick_carga == -1);
            CHECK(tp.entradas[i].tick_ultimo_uso == -1);
        }
    }

    TablaPaginas tp_cero(99, "vacio", 0);
    CHECK(tp_cero.total_paginas == 0);
    CHECK(tp_cero.marcos_asignados == 0);
    CHECK(tp_cero.entradas.empty());

    // 5. Inicializacion por defecto de MarcoFisico
    MarcoFisico mf;
    CHECK(mf.id_marco == 0);
    CHECK(!mf.ocupado);
    CHECK(mf.pid == -1);
    CHECK(mf.pagina_logica == -1);

    std::printf("OK test_tabla_paginas\n");
    return 0;
}
