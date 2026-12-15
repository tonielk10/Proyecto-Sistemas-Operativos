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

} // namespace

int main() {
    probar_estado_inicial_y_division_cero();
    probar_registro_aleatorio_y_validaciones();
    probar_registro_explicito();
    probar_snapshot_tabla_independiente();
    probar_liberar_proceso();
    probar_concurrencia_tsan();
    return 0;
}
