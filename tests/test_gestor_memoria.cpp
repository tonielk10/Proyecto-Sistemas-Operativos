// test_gestor_memoria.cpp - Pruebas unitarias y de concurrencia para GestorMemoria (Issue #48).
#include <cassert>
#include <cmath>
#include <pthread.h>
#include <vector>

#include "GestorMemoria.h"

namespace {

void probar_estado_inicial_y_division_cero() {
    GestorMemoria gm;

    SnapshotRam ram = gm.obtener_snapshot_ram();
    assert(ram.marcos_ocupados == 0);
    assert(ram.porcentaje_ocupacion() == 0.0);
    for (int i = 0; i < TOTAL_MARCOS; ++i) {
        const MarcoFisico& m = ram.marcos[static_cast<std::size_t>(i)];
        assert(m.id_marco == i);
        assert(!m.ocupado);
        assert(m.pid == -1);
        assert(m.pagina_logica == -1);
    }

    SnapshotHistorial hist = gm.obtener_snapshot_historial();
    assert(hist.eventos.empty());
    assert(hist.resumen.total_referencias == 0);
    assert(hist.resumen.total_hits == 0);
    assert(hist.resumen.total_faults == 0);
    assert(hist.resumen.total_reemplazos == 0);
    assert(hist.resumen.porcentaje_hits() == 0.0);
    assert(hist.resumen.porcentaje_faults() == 0.0);
}

void probar_registro_aleatorio_y_validaciones() {
    GestorMemoria gm(42U);

    // 32 KB -> 4 paginas (0..3), burst = 5
    assert(gm.registrar_proceso(1, "p1", 5, 32));
    TablaPaginas t1;
    assert(gm.obtener_snapshot_tabla(1, t1));
    assert(t1.pid == 1);
    assert(t1.nombre_proceso == "p1");
    assert(t1.tam_kb == 32);
    assert(t1.total_paginas == 4);
    assert(t1.marcos_asignados == 0);
    assert(t1.entradas.size() == 4);
    for (int i = 0; i < 4; ++i) {
        assert(t1.entradas[static_cast<std::size_t>(i)].pagina_logica == i);
        assert(!t1.entradas[static_cast<std::size_t>(i)].presente);
        assert(t1.entradas[static_cast<std::size_t>(i)].marco_fisico == -1);
    }
    assert(t1.secuencia_referencias.size() == 5);
    for (int ref : t1.secuencia_referencias) {
        assert(ref >= 0 && ref <= 3);
    }

    // 8 KB -> 1 pagina (0), burst = 4
    assert(gm.registrar_proceso(2, "p2", 4, 8));
    TablaPaginas t2;
    assert(gm.obtener_snapshot_tabla(2, t2));
    assert(t2.total_paginas == 1);
    assert(t2.secuencia_referencias.size() == 4);
    for (int ref : t2.secuencia_referencias) {
        assert(ref == 0);
    }

    // Rechazos: pid <= 0, burst <= 0, tam_kb <= 0, tam_kb > TAM_KB_MAX, PID duplicado
    assert(!gm.registrar_proceso(0, "bad_pid", 3, 16));
    assert(!gm.registrar_proceso(-5, "bad_pid", 3, 16));
    assert(!gm.registrar_proceso(3, "bad_burst", 0, 16));
    assert(!gm.registrar_proceso(3, "bad_burst", -2, 16));
    assert(!gm.registrar_proceso(3, "bad_tam", 3, 0));
    assert(!gm.registrar_proceso(3, "bad_tam", 3, -8));
    assert(!gm.registrar_proceso(3, "bad_tam_max", 3, TAM_KB_MAX + 1));
    assert(!gm.registrar_proceso(1, "dup_pid", 3, 16));
}

void probar_registro_explicito() {
    GestorMemoria gm;

    const std::vector<int> seq_valida = {0, 1, 2, 0, 3};
    assert(gm.registrar_proceso(10, "det", 32, seq_valida));

    TablaPaginas t10;
    assert(gm.obtener_snapshot_tabla(10, t10));
    assert(t10.secuencia_referencias == seq_valida);

    // Rechazos: vacia, pagina >= total_paginas (4 para 32 KB), pagina negativa, PID duplicado
    assert(!gm.registrar_proceso(11, "vacia", 32, std::vector<int>{}));
    assert(!gm.registrar_proceso(11, "fuera_rango", 32, std::vector<int>{0, 4}));
    assert(!gm.registrar_proceso(11, "negativa", 32, std::vector<int>{0, -1}));
    assert(!gm.registrar_proceso(10, "dup", 32, std::vector<int>{0, 1}));
}

void probar_snapshot_tabla_independiente() {
    GestorMemoria gm;
    assert(gm.registrar_proceso(20, "orig", 24, std::vector<int>{0, 1, 2}));

    TablaPaginas copia;
    assert(gm.obtener_snapshot_tabla(20, copia));
    copia.entradas[0].presente = true;
    copia.entradas[0].marco_fisico = 5;
    copia.marcos_asignados = 1;
    copia.secuencia_referencias.push_back(99);

    TablaPaginas verificacion;
    assert(gm.obtener_snapshot_tabla(20, verificacion));
    assert(!verificacion.entradas[0].presente);
    assert(verificacion.entradas[0].marco_fisico == -1);
    assert(verificacion.marcos_asignados == 0);
    assert(verificacion.secuencia_referencias.size() == 3);

    TablaPaginas no_existe;
    assert(!gm.obtener_snapshot_tabla(999, no_existe));
}

void probar_liberar_proceso() {
    GestorMemoria gm;
    const std::vector<int> seq1 = {0, 1, 2, 0, 3};
    const std::vector<int> seq2 = {0, 1, 0};

    assert(gm.registrar_proceso(30, "p30", 32, seq1));
    assert(gm.registrar_proceso(31, "p31", 16, seq2));

    gm.liberar_proceso(30);

    TablaPaginas t30;
    assert(gm.obtener_snapshot_tabla(30, t30));
    assert(t30.marcos_asignados == 0);
    assert(t30.secuencia_referencias == seq1);
    for (const EntradaPagina& e : t30.entradas) {
        assert(!e.presente);
        assert(e.marco_fisico == -1);
    }

    // No afecta a otro PID registrado
    TablaPaginas t31;
    assert(gm.obtener_snapshot_tabla(31, t31));
    assert(t31.secuencia_referencias == seq2);

    // No crashea con PID inexistente
    gm.liberar_proceso(9999);
}

struct ArgsHilo {
    GestorMemoria* gm;
    int id_hilo;
};

void* trabajador_concurrencia(void* arg) {
    auto* args = static_cast<ArgsHilo*>(arg);
    const int base_pid = (args->id_hilo + 1) * 100;

    for (int i = 0; i < 25; ++i) {
        const int pid = base_pid + i;
        args->gm->registrar_proceso(pid, "worker", 4, 24);
        TablaPaginas out;
        args->gm->obtener_snapshot_tabla(pid, out);
        (void)args->gm->obtener_snapshot_ram();
        (void)args->gm->obtener_snapshot_historial();
        args->gm->liberar_proceso(pid);
    }
    return nullptr;
}

void probar_concurrencia_tsan() {
    GestorMemoria gm(123U);
    constexpr int NUM_HILOS = 4;
    pthread_t hilos[NUM_HILOS];
    ArgsHilo args[NUM_HILOS] = {
        {&gm, 0},
        {&gm, 1},
        {&gm, 2},
        {&gm, 3}
    };

    for (int i = 0; i < NUM_HILOS; ++i) {
        assert(pthread_create(&hilos[i], nullptr, trabajador_concurrencia, &args[i]) == 0);
    }
    for (int i = 0; i < NUM_HILOS; ++i) {
        assert(pthread_join(hilos[i], nullptr) == 0);
    }

    SnapshotRam ram = gm.obtener_snapshot_ram();
    assert(ram.marcos_ocupados == 0);
}

void probar_acceso_entradas_invalidas_sin_mutacion() {
    GestorMemoria gm;
    assert(gm.registrar_proceso(1, "p1", 32, std::vector<int>{0, 1, 2}));

    EventoMemoria ev_sentinel;
    ev_sentinel.tick = 999;
    ev_sentinel.pid = 888;
    ev_sentinel.pagina_solicitada = 77;
    ev_sentinel.marco_asignado = 66;
    ev_sentinel.pagina_victima = 55;

    // PID inexistente
    assert(!gm.acceder_pagina(999, 0, 1, PoliticaReemplazo::FIFO, &ev_sentinel));
    // indice_ref negativo y >= size()
    assert(!gm.acceder_pagina(1, -1, 1, PoliticaReemplazo::FIFO, &ev_sentinel));
    assert(!gm.acceder_pagina(1, 3, 1, PoliticaReemplazo::LRU, &ev_sentinel));

    // evento_out no debe haberse modificado
    assert(ev_sentinel.tick == 999);
    assert(ev_sentinel.pid == 888);
    assert(ev_sentinel.pagina_solicitada == 77);
    assert(ev_sentinel.marco_asignado == 66);
    assert(ev_sentinel.pagina_victima == 55);

    // Estado interno intacto
    SnapshotRam ram = gm.obtener_snapshot_ram();
    assert(ram.marcos_ocupados == 0);
    SnapshotHistorial hist = gm.obtener_snapshot_historial();
    assert(hist.eventos.empty());
    assert(hist.resumen.total_referencias == 0);
    assert(hist.resumen.total_hits == 0);
    assert(hist.resumen.total_faults == 0);
    assert(hist.resumen.total_reemplazos == 0);

    TablaPaginas t1;
    assert(gm.obtener_snapshot_tabla(1, t1));
    assert(t1.marcos_asignados == 0);
    for (const EntradaPagina& e : t1.entradas) {
        assert(!e.presente);
        assert(e.marco_fisico == -1);
    }
}

void verificar_secuencia_cinco_pasos(PoliticaReemplazo pol_inicial,
                                     PoliticaReemplazo pol_tick5,
                                     int victima_esperada,
                                     int marco_esperado) {
    GestorMemoria gm;
    assert(gm.registrar_proceso(1, "seq", 32, std::vector<int>{0, 1, 2, 0, 3}));

    EventoMemoria ev;
    for (int i = 0; i < 3; ++i) {
        assert(gm.acceder_pagina(1, i, i + 1, pol_inicial, &ev));
        assert(ev.tipo == TipoEventoMemoria::PAGE_FAULT_ASIGNACION);
        assert(ev.tick == i + 1);
        assert(ev.pid == 1);
        assert(ev.nombre_proceso == "seq");
        assert(ev.pagina_solicitada == i);
        assert(ev.marco_asignado == i);
        assert(ev.pagina_victima == -1);
        assert(ev.politica_usada == pol_inicial);
    }

    // Tick 4: acceso a pagina 0 -> PAGE_HIT en marco 0
    assert(gm.acceder_pagina(1, 3, 4, pol_inicial, &ev));
    assert(ev.tipo == TipoEventoMemoria::PAGE_HIT);
    assert(ev.tick == 4);
    assert(ev.pagina_solicitada == 0);
    assert(ev.marco_asignado == 0);
    assert(ev.pagina_victima == -1);

    // Tick 5: pagina 3 -> PAGE_FAULT_REEMPLAZO local
    assert(gm.acceder_pagina(1, 4, 5, pol_tick5, &ev));
    assert(ev.tipo == TipoEventoMemoria::PAGE_FAULT_REEMPLAZO);
    assert(ev.tick == 5);
    assert(ev.pagina_solicitada == 3);
    assert(ev.pagina_victima == victima_esperada);
    assert(ev.marco_asignado == marco_esperado);
    assert(ev.politica_usada == pol_tick5);

    SnapshotHistorial hist = gm.obtener_snapshot_historial();
    assert(hist.eventos.size() == 5);
    assert(hist.resumen.total_referencias == 5);
    assert(hist.resumen.total_hits == 1);
    assert(hist.resumen.total_faults == 4);
    assert(hist.resumen.total_reemplazos == 1);

    TablaPaginas t1;
    assert(gm.obtener_snapshot_tabla(1, t1));
    assert(t1.marcos_asignados == MAX_MARCOS_POR_PROCESO);
    assert(!t1.entradas[static_cast<std::size_t>(victima_esperada)].presente);
    assert(t1.entradas[static_cast<std::size_t>(victima_esperada)].marco_fisico == -1);
    assert(t1.entradas[3].presente);
    assert(t1.entradas[3].marco_fisico == marco_esperado);
    assert(t1.entradas[3].tick_carga == 5);
    assert(t1.entradas[3].tick_ultimo_uso == 5);
}

void probar_fifo_lru_y_cambio_en_caliente() {
    // FIFO: victima pagina 0 (tick_carga = 1) en marco 0
    verificar_secuencia_cinco_pasos(PoliticaReemplazo::FIFO, PoliticaReemplazo::FIFO, 0, 0);
    // LRU: victima pagina 1 (tick_ultimo_uso = 2) en marco 1
    verificar_secuencia_cinco_pasos(PoliticaReemplazo::LRU, PoliticaReemplazo::LRU, 1, 1);
    // Cambio en caliente FIFO -> LRU tras Hit en tick 4: debe expulsar pagina 1 en marco 1
    verificar_secuencia_cinco_pasos(PoliticaReemplazo::FIFO, PoliticaReemplazo::LRU, 1, 1);
}

void probar_aislamiento_multiprogramado() {
    GestorMemoria gm;
    assert(gm.registrar_proceso(1, "p1", 32, std::vector<int>{0, 1, 2, 3}));
    assert(gm.registrar_proceso(2, "p2", 32, std::vector<int>{0, 1, 2, 3}));

    EventoMemoria ev;
    int tick = 1;
    for (int idx = 0; idx < 4; ++idx) {
        assert(gm.acceder_pagina(1, idx, tick++, PoliticaReemplazo::FIFO, &ev));
        assert(gm.acceder_pagina(2, idx, tick++, PoliticaReemplazo::LRU, &ev));
    }

    TablaPaginas t1;
    TablaPaginas t2;
    assert(gm.obtener_snapshot_tabla(1, t1));
    assert(gm.obtener_snapshot_tabla(2, t2));
    assert(t1.marcos_asignados == MAX_MARCOS_POR_PROCESO);
    assert(t2.marcos_asignados == MAX_MARCOS_POR_PROCESO);

    SnapshotRam ram = gm.obtener_snapshot_ram();
    assert(ram.marcos_ocupados == 6);
    int conteo_p1 = 0;
    int conteo_p2 = 0;
    for (const MarcoFisico& m : ram.marcos) {
        if (m.ocupado && m.pid == 1) {
            ++conteo_p1;
        } else if (m.ocupado && m.pid == 2) {
            ++conteo_p2;
        }
    }
    assert(conteo_p1 == 3);
    assert(conteo_p2 == 3);
    // P1 tomo marcos pares (0,2,4) y P2 marcos impares (1,3,5) sin invadirse
    assert(t1.entradas[3].presente && t1.entradas[3].marco_fisico == 0);
    assert(t2.entradas[3].presente && t2.entradas[3].marco_fisico == 1);
}

void probar_ram_llena_local_y_sin_marco() {
    GestorMemoria gm;
    assert(gm.registrar_proceso(1, "p1", 24, std::vector<int>{0, 1, 2}));
    assert(gm.registrar_proceso(2, "p2", 24, std::vector<int>{0, 1, 2}));
    assert(gm.registrar_proceso(3, "p3", 24, std::vector<int>{0, 1, 2}));
    assert(gm.registrar_proceso(4, "p4", 16, std::vector<int>{0}));

    int tick = 1;
    for (int i = 0; i < 3; ++i) {
        assert(gm.acceder_pagina(1, i, tick++, PoliticaReemplazo::FIFO));
    }
    for (int i = 0; i < 3; ++i) {
        assert(gm.acceder_pagina(2, i, tick++, PoliticaReemplazo::FIFO));
    }
    // P3 ocupa los ultimos 2 marcos (6 y 7) -> RAM 8/8 llena
    assert(gm.acceder_pagina(3, 0, tick++, PoliticaReemplazo::FIFO));
    assert(gm.acceder_pagina(3, 1, tick++, PoliticaReemplazo::FIFO));

    SnapshotRam ram_llena = gm.obtener_snapshot_ram();
    assert(ram_llena.marcos_ocupados == TOTAL_MARCOS);

    // Caso marcos_asignados > 0 (P3 tiene 2 marcos < 3, pero RAM esta 8/8): reemplazo local
    EventoMemoria ev;
    assert(gm.acceder_pagina(3, 2, tick++, PoliticaReemplazo::FIFO, &ev));
    assert(ev.tipo == TipoEventoMemoria::PAGE_FAULT_REEMPLAZO);
    assert(ev.pagina_victima == 0);
    assert(ev.marco_asignado == 6);

    // Marcos de P1 (0..2) y P2 (3..5) intactos
    SnapshotRam ram_post_reemplazo = gm.obtener_snapshot_ram();
    assert(ram_post_reemplazo.marcos_ocupados == TOTAL_MARCOS);
    for (int i = 0; i < 3; ++i) {
        assert(ram_post_reemplazo.marcos[static_cast<std::size_t>(i)].pid == 1);
        assert(ram_post_reemplazo.marcos[static_cast<std::size_t>(i + 3)].pid == 2);
    }

    // Caso marcos_asignados == 0 (P4 sin marcos con RAM 8/8): PAGE_FAULT_SIN_MARCO
    const SnapshotHistorial hist_antes = gm.obtener_snapshot_historial();
    assert(gm.acceder_pagina(4, 0, tick++, PoliticaReemplazo::LRU, &ev));
    assert(ev.tipo == TipoEventoMemoria::PAGE_FAULT_SIN_MARCO);
    assert(ev.marco_asignado == -1);
    assert(ev.pagina_victima == -1);
    assert(ev.pagina_solicitada == 0);

    const SnapshotHistorial hist_despues = gm.obtener_snapshot_historial();
    assert(hist_despues.resumen.total_referencias == hist_antes.resumen.total_referencias + 1);
    assert(hist_despues.resumen.total_faults == hist_antes.resumen.total_faults + 1);
    assert(hist_despues.resumen.total_reemplazos == hist_antes.resumen.total_reemplazos);

    TablaPaginas t4;
    assert(gm.obtener_snapshot_tabla(4, t4));
    assert(t4.marcos_asignados == 0);
    assert(!t4.entradas[0].presente);

    // Ningun marco de los otros PIDs fue corrompido
    SnapshotRam ram_final = gm.obtener_snapshot_ram();
    for (int i = 0; i < TOTAL_MARCOS; ++i) {
        assert(ram_final.marcos[static_cast<std::size_t>(i)].ocupado);
        assert(ram_final.marcos[static_cast<std::size_t>(i)].pid != 4);
    }
}

void* trabajador_acceder_pagina(void* arg) {
    auto* args = static_cast<ArgsHilo*>(arg);
    const int base_pid = (args->id_hilo + 1) * 1000;
    const std::vector<int> seq = {0, 1, 2, 0, 3, 2, 1, 3};

    for (int i = 0; i < 10; ++i) {
        const int pid = base_pid + i;
        assert(args->gm->registrar_proceso(pid, "mmu_worker", 32, seq));
        for (int idx = 0; idx < static_cast<int>(seq.size()); ++idx) {
            const PoliticaReemplazo pol =
                ((idx % 2) == 0) ? PoliticaReemplazo::FIFO : PoliticaReemplazo::LRU;
            EventoMemoria ev;
            (void)args->gm->acceder_pagina(pid, idx, (i * 10) + idx + 1, pol, &ev);
        }
        TablaPaginas out;
        (void)args->gm->obtener_snapshot_tabla(pid, out);
        (void)args->gm->obtener_snapshot_ram();
        (void)args->gm->obtener_snapshot_historial();
        args->gm->liberar_proceso(pid);
    }
    return nullptr;
}

void probar_concurrencia_acceder_pagina_tsan() {
    GestorMemoria gm(456U);
    constexpr int NUM_HILOS = 4;
    pthread_t hilos[NUM_HILOS];
    ArgsHilo args[NUM_HILOS] = {
        {&gm, 0},
        {&gm, 1},
        {&gm, 2},
        {&gm, 3}
    };

    for (int i = 0; i < NUM_HILOS; ++i) {
        assert(pthread_create(&hilos[i], nullptr, trabajador_acceder_pagina, &args[i]) == 0);
    }
    for (int i = 0; i < NUM_HILOS; ++i) {
        assert(pthread_join(hilos[i], nullptr) == 0);
    }

    SnapshotRam ram = gm.obtener_snapshot_ram();
    assert(ram.marcos_ocupados == 0);
    SnapshotHistorial hist = gm.obtener_snapshot_historial();
    assert(hist.resumen.total_referencias == 4 * 10 * 8);
}

} // namespace

int main() {
    probar_estado_inicial_y_division_cero();
    probar_registro_aleatorio_y_validaciones();
    probar_registro_explicito();
    probar_snapshot_tabla_independiente();
    probar_liberar_proceso();
    probar_concurrencia_tsan();
    probar_acceso_entradas_invalidas_sin_mutacion();
    probar_fifo_lru_y_cambio_en_caliente();
    probar_aislamiento_multiprogramado();
    probar_ram_llena_local_y_sin_marco();
    probar_concurrencia_acceder_pagina_tsan();
    return 0;
}
