// Pruebas unitarias deterministas de la MMU (docs/DESIGN_FASE2.md).
#include "../include/ColaListos.h"
#include "../include/ConstantesMemoria.h"
#include "../include/EstadoSimulador.h"
#include "../include/GestorMemoria.h"
#include "../include/GestorProcesos.h"
#include "../include/ListaLlegadas.h"
#include "../include/Motor.h"
#include "../include/RegistroGantt.h"
#include "../include/TablaProcesos.h"

#include <unistd.h>
#include <iostream>
#include <vector>

#define CHECK(cond) do { if (!(cond)) { \
    std::cerr << "FALLO linea " << __LINE__ << ": " #cond "\n"; return 1; } } while (0)

namespace {

bool verificar_traza_1(PoliticaReemplazo pol_inicial,
                       PoliticaReemplazo pol_tick5,
                       int victima_esperada,
                       int marco_reemplazo,
                       const std::vector<int>& marcos_finales_esperados) {
    GestorMemoria gm;
    if (!gm.registrar_proceso(1, "P_T1", 32, {0, 1, 2, 0, 3})) return false;

    EventoMemoria ev;
    // Ticks 1..3: asignacion inicial en marcos 0, 1, 2
    for (int i = 0; i < 3; ++i) {
        if (!gm.acceder_pagina(1, i, i + 1, pol_inicial, &ev)) return false;
        if (ev.tipo != TipoEventoMemoria::PAGE_FAULT_ASIGNACION || ev.marco_asignado != i ||
            ev.pagina_victima != -1 || ev.tick != i + 1) {
            return false;
        }
    }

    // Tick 4: ref pagina 0 -> PAGE_HIT en marco 0
    if (!gm.acceder_pagina(1, 3, 4, pol_inicial, &ev)) return false;
    if (ev.tipo != TipoEventoMemoria::PAGE_HIT || ev.marco_asignado != 0 ||
        ev.pagina_victima != -1 || ev.tick != 4) {
        return false;
    }

    // Tick 5: ref pagina 3 -> PAGE_FAULT_REEMPLAZO local
    if (!gm.acceder_pagina(1, 4, 5, pol_tick5, &ev)) return false;
    if (ev.tipo != TipoEventoMemoria::PAGE_FAULT_REEMPLAZO || ev.pagina_victima != victima_esperada ||
        ev.marco_asignado != marco_reemplazo || ev.politica_usada != pol_tick5 || ev.tick != 5) {
        return false;
    }

    const SnapshotHistorial hist = gm.obtener_snapshot_historial();
    if (hist.resumen.total_referencias != 5 || hist.resumen.total_hits != 1 ||
        hist.resumen.total_faults != 4 || hist.resumen.total_reemplazos != 1) {
        return false;
    }

    const SnapshotRam ram = gm.obtener_snapshot_ram();
    if (ram.marcos_ocupados != 3) return false;
    for (int m = 0; m < 3; ++m) {
        if (!ram.marcos[static_cast<std::size_t>(m)].ocupado ||
            ram.marcos[static_cast<std::size_t>(m)].pagina_logica !=
                marcos_finales_esperados[static_cast<std::size_t>(m)]) {
            return false;
        }
    }
    return true;
}

} // namespace

int main() {
    // 1. calcular_total_paginas: bordes, multiplos exactos y no multiplos
    {
        CHECK(calcular_total_paginas(-8) == 0);
        CHECK(calcular_total_paginas(0) == 0);
        CHECK(calcular_total_paginas(1) == 1);
        CHECK(calcular_total_paginas(8) == 1);
        CHECK(calcular_total_paginas(9) == 2);
        CHECK(calcular_total_paginas(16) == 2);
        CHECK(calcular_total_paginas(24) == 3);
        CHECK(calcular_total_paginas(32) == 4);
        CHECK(calcular_total_paginas(40) == 5);
        CHECK(calcular_total_paginas(64) == 8);
        std::cout << "OK calcular_total_paginas\n";
    }

    // 2. Traza 1 [0, 1, 2, 0, 3] bajo FIFO y bajo LRU (DESIGN_FASE2.md)
    {
        // FIFO: expulsa Pag 0 (M0) -> [3, 1, 2]
        CHECK(verificar_traza_1(PoliticaReemplazo::FIFO, PoliticaReemplazo::FIFO, 0, 0, {3, 1, 2}));
        // LRU: Hit en T4 actualiza Pag 0, expulsa Pag 1 (M1) -> [0, 3, 2]
        CHECK(verificar_traza_1(PoliticaReemplazo::LRU, PoliticaReemplazo::LRU, 1, 1, {0, 3, 2}));
        std::cout << "OK traza [0,1,2,0,3] FIFO y LRU\n";
    }

    // 3. Reemplazo estrictamente local con 2 procesos simultaneos
    {
        GestorMemoria gm;
        CHECK(gm.registrar_proceso(1, "P1", 32, {0, 1, 2, 3}));
        CHECK(gm.registrar_proceso(2, "P2", 32, {0, 1, 2, 3}));

        EventoMemoria ev;
        int tick = 1;
        for (int i = 0; i < 4; ++i) {
            CHECK(gm.acceder_pagina(1, i, tick++, PoliticaReemplazo::FIFO, &ev));
            CHECK(gm.acceder_pagina(2, i, tick++, PoliticaReemplazo::FIFO, &ev));
        }

        TablaPaginas tp1;
        TablaPaginas tp2;
        CHECK(gm.obtener_snapshot_tabla(1, tp1));
        CHECK(gm.obtener_snapshot_tabla(2, tp2));
        CHECK(tp1.marcos_asignados == MAX_MARCOS_POR_PROCESO);
        CHECK(tp2.marcos_asignados == MAX_MARCOS_POR_PROCESO);
        // P1 obtuvo marcos 0,2,4 y reemplazo solo su marco 0; P2 obtuvo 1,3,5 y reemplazo solo su marco 1
        CHECK(!tp1.entradas[0].presente && tp1.entradas[3].presente && tp1.entradas[3].marco_fisico == 0);
        CHECK(!tp2.entradas[0].presente && tp2.entradas[3].presente && tp2.entradas[3].marco_fisico == 1);

        const SnapshotRam ram = gm.obtener_snapshot_ram();
        CHECK(ram.marcos_ocupados == 6);
        CHECK(ram.marcos[0].pid == 1 && ram.marcos[2].pid == 1 && ram.marcos[4].pid == 1);
        CHECK(ram.marcos[1].pid == 2 && ram.marcos[3].pid == 2 && ram.marcos[5].pid == 2);
        std::cout << "OK reemplazo local con 2 procesos simultaneos\n";
    }

    // 4. Liberacion de marcos al finalizar procesos (directo y via Motor/TERMINATED)
    {
        GestorMemoria gm;
        CHECK(gm.registrar_proceso(1, "A", 24, {0, 1, 2}));
        CHECK(gm.registrar_proceso(2, "B", 24, {0, 1, 2}));
        for (int i = 0; i < 3; ++i) {
            CHECK(gm.acceder_pagina(1, i, i + 1, PoliticaReemplazo::FIFO));
            CHECK(gm.acceder_pagina(2, i, i + 4, PoliticaReemplazo::FIFO));
        }
        CHECK(gm.obtener_snapshot_ram().marcos_ocupados == 6);

        gm.liberar_proceso(1);
        const SnapshotRam ram_mid = gm.obtener_snapshot_ram();
        CHECK(ram_mid.marcos_ocupados == 3);
        // Al alternar accesos, PID 1 ocupo marcos pares (0, 2, 4) y PID 2 impares (1, 3, 5)
        for (int m = 0; m < 6; m += 2) CHECK(!ram_mid.marcos[static_cast<std::size_t>(m)].ocupado);
        for (int m = 1; m < 6; m += 2) CHECK(ram_mid.marcos[static_cast<std::size_t>(m)].ocupado &&
                                            ram_mid.marcos[static_cast<std::size_t>(m)].pid == 2);

        TablaPaginas tp1;
        CHECK(gm.obtener_snapshot_tabla(1, tp1));
        CHECK(tp1.marcos_asignados == 0 && tp1.secuencia_referencias.size() == 3);
        for (const EntradaPagina& e : tp1.entradas) CHECK(!e.presente && e.marco_fisico == -1);

        // Integracion rapida con Motor a velocidad 0
        EstadoSimulador estado;
        TablaProcesos tabla;
        ColaListos cola;
        ListaLlegadas llegadas;
        GestorMemoria mem;
        GestorProcesos gestor{estado, tabla, cola, llegadas, mem};
        RegistroGantt gantt;
        Motor motor{estado, tabla, cola, llegadas, gestor, gantt, mem};
        estado.set_velocidad(0);
        const int pid = gestor.crear_proceso("Fin", 4, 2, 24);
        CHECK(pid == 1);
        motor.iniciar_hilo();
        estado.iniciar();
        for (int i = 0; i < 2000 && !estado.esta_pausado(); ++i) usleep(500);
        CHECK(estado.esta_pausado());
        motor.detener_y_unir();
        CHECK(mem.obtener_snapshot_ram().marcos_ocupados == 0);
        TablaPaginas tp_fin;
        CHECK(mem.obtener_snapshot_tabla(pid, tp_fin) && tp_fin.marcos_asignados == 0);
        std::cout << "OK liberacion de marcos al finalizar\n";
    }

    // 5. Cambio en caliente FIFO -> LRU y LRU -> FIFO
    {
        // FIFO -> LRU en [0, 1, 2, 0, 3]: Hit T4 actualizo ultimo_uso, al pasar a LRU sale Pag 1 (M1)
        CHECK(verificar_traza_1(PoliticaReemplazo::FIFO, PoliticaReemplazo::LRU, 1, 1, {0, 3, 2}));

        // LRU -> FIFO en [0, 1, 2, 0, 3]: al pasar a FIFO en T5 manda tick_carga, sale Pag 0 (M0)
        CHECK(verificar_traza_1(PoliticaReemplazo::LRU, PoliticaReemplazo::FIFO, 0, 0, {3, 1, 2}));
        std::cout << "OK cambio en caliente FIFO <-> LRU\n";
    }

    // 6. Proceso de 1 sola pagina (tam_kb = 8 -> 1 pagina logica, todos hits tras el primero)
    {
        GestorMemoria gm;
        CHECK(gm.registrar_proceso(1, "Uno", 8, {0, 0, 0, 0}));
        EventoMemoria ev;
        CHECK(gm.acceder_pagina(1, 0, 1, PoliticaReemplazo::FIFO, &ev));
        CHECK(ev.tipo == TipoEventoMemoria::PAGE_FAULT_ASIGNACION && ev.marco_asignado == 0);
        for (int i = 1; i < 4; ++i) {
            CHECK(gm.acceder_pagina(1, i, i + 1, PoliticaReemplazo::LRU, &ev));
            CHECK(ev.tipo == TipoEventoMemoria::PAGE_HIT && ev.marco_asignado == 0);
        }
        const SnapshotHistorial h = gm.obtener_snapshot_historial();
        CHECK(h.resumen.total_referencias == 4 && h.resumen.total_hits == 3 &&
              h.resumen.total_faults == 1 && h.resumen.total_reemplazos == 0);
        TablaPaginas tp;
        CHECK(gm.obtener_snapshot_tabla(1, tp) && tp.total_paginas == 1 && tp.marcos_asignados == 1);
        std::cout << "OK proceso de 1 sola pagina\n";
    }

    // 7. Caso borde RAM global llena (8 marcos ocupados)
    {
        GestorMemoria gm;
        CHECK(gm.registrar_proceso(1, "P1", 24, {0, 1, 2}));
        CHECK(gm.registrar_proceso(2, "P2", 24, {0, 1, 2}));
        CHECK(gm.registrar_proceso(3, "P3", 24, {0, 1, 2}));
        CHECK(gm.registrar_proceso(4, "P4", 16, std::vector<int>{0}));

        int tick = 1;
        for (int i = 0; i < 3; ++i) CHECK(gm.acceder_pagina(1, i, tick++, PoliticaReemplazo::FIFO));
        for (int i = 0; i < 3; ++i) CHECK(gm.acceder_pagina(2, i, tick++, PoliticaReemplazo::FIFO));
        // P3 toma marcos 6 y 7 -> 8/8 ocupados
        CHECK(gm.acceder_pagina(3, 0, tick++, PoliticaReemplazo::FIFO));
        CHECK(gm.acceder_pagina(3, 1, tick++, PoliticaReemplazo::FIFO));
        CHECK(gm.obtener_snapshot_ram().marcos_ocupados == TOTAL_MARCOS);

        // Proceso con >= 1 marco propio: reemplazo local sin tocar P1 ni P2
        EventoMemoria ev;
        CHECK(gm.acceder_pagina(3, 2, tick++, PoliticaReemplazo::FIFO, &ev));
        CHECK(ev.tipo == TipoEventoMemoria::PAGE_FAULT_REEMPLAZO && ev.pagina_victima == 0 && ev.marco_asignado == 6);

        // Proceso con 0 marcos propios y RAM 8/8: maneja limpiamente sin crash ni corrupcion (PAGE_FAULT_SIN_MARCO)
        CHECK(gm.acceder_pagina(4, 0, tick++, PoliticaReemplazo::LRU, &ev));
        CHECK(ev.tipo == TipoEventoMemoria::PAGE_FAULT_SIN_MARCO && ev.marco_asignado == -1 && ev.pagina_victima == -1);
        CHECK(gm.obtener_snapshot_ram().marcos_ocupados == TOTAL_MARCOS);
        std::cout << "OK RAM global llena (8 marcos)\n";
    }

    return 0;
}
