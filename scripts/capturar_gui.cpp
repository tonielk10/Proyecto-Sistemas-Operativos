// scripts/capturar_gui.cpp - Runner auxiliar sin interaccion para capturar 3 estados reales de la GUI 1B.
#include "../include/ColaListos.h"
#include "../include/ContextoCli.h"
#include "../include/EstadoSimulador.h"
#include "../include/GestorMemoria.h"
#include "../include/GestorProcesos.h"
#include "../include/InterfazGrafica.h"
#include "../include/ListaLlegadas.h"
#include "../include/Motor.h"
#include "../include/RegistroGantt.h"
#include "../include/TablaProcesos.h"
#include "../include/Traza.h"

#include <cstdio>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

bool esperar_reloj(EstadoSimulador& estado, int objetivo, int timeout_ms = 5000) {
    int elapsed = 0;
    while (estado.leer_reloj() < objetivo && elapsed < timeout_ms) {
        usleep(10000);
        elapsed += 10;
    }
    return estado.leer_reloj() >= objetivo;
}

bool todos_terminados(const TablaProcesos& tabla) {
    auto procs = tabla.listar();
    if (procs.empty()) return false;
    for (const auto& p : procs) {
        if (p.estado != EstadoProceso::TERMINATED) return false;
    }
    return true;
}

bool ejecutar_escenario1(const std::string& ruta_ppm) {
    EstadoSimulador estado;
    TablaProcesos tabla;
    ColaListos cola;
    ListaLlegadas llegadas;
    GestorMemoria memoria;
    GestorProcesos gestor(estado, tabla, cola, llegadas, memoria);
    RegistroGantt gantt;

    estado.set_politica(Politica::RR, 2);
    estado.set_politica_reemplazo(PoliticaReemplazo::FIFO);
    estado.set_velocidad(1000);

    int pid1 = gestor.crear_proceso("Proc_A", 5, 1, 32);
    int pid2 = gestor.crear_proceso("Proc_B", 3, 2, 16);
    if (pid1 <= 0 || pid2 <= 0) return false;

    Motor motor(estado, tabla, cola, llegadas, gestor, gantt, memoria);
    motor.iniciar_hilo();

    ContextoCli ctx{estado, tabla, cola, llegadas, gestor, memoria, false, &gantt, nullptr};
    InterfazGrafica gui(ctx);
    ctx.gui = &gui;
    if (!gui.abrir()) {
        motor.detener_y_unir();
        return false;
    }

    gui.seleccionar_pid(pid1);
    for (int t = 1; t <= 3; ++t) {
        estado.solicitar_paso();
        if (!esperar_reloj(estado, t)) {
            gui.detener_y_unir();
            motor.detener_y_unir();
            return false;
        }
    }

    bool ok = gui.capturar_siguiente_frame(ruta_ppm, 6, 8000);
    gui.detener_y_unir();
    motor.detener_y_unir();
    return ok;
}

bool ejecutar_escenario2(const std::string& ruta_reemplazo, const std::string& ruta_final) {
    for (int intento = 0; intento < 15; ++intento) {
        EstadoSimulador estado;
        TablaProcesos tabla;
        ColaListos cola;
        ListaLlegadas llegadas;
        GestorMemoria memoria;
        GestorProcesos gestor(estado, tabla, cola, llegadas, memoria);
        RegistroGantt gantt;

        estado.set_politica(Politica::SRTF, 2);
        estado.set_politica_reemplazo(PoliticaReemplazo::LRU);
        estado.set_velocidad(1000);

        std::ifstream f("workloads/prueba_mem.txt");
        if (!f) return false;
        ResultadoTraza traza = parsearTraza(f);
        if (!traza.errores.empty() || traza.entradas.empty()) return false;

        for (const auto& e : traza.entradas) {
            if (gestor.registrar_llegada_futura(e.nombre, e.burst, e.prioridad, e.llegada, e.tam_kb) <= 0) {
                return false;
            }
        }

        Motor motor(estado, tabla, cola, llegadas, gestor, gantt, memoria);
        motor.iniciar_hilo();

        bool capturado_reemplazo = false;
        int pid_reemplazo = 1;
        int tick_actual = 0;

        ContextoCli ctx{estado, tabla, cola, llegadas, gestor, memoria, false, &gantt, nullptr};
        InterfazGrafica gui(ctx);
        ctx.gui = &gui;

        for (int paso = 0; paso < 60; ++paso) {
            estado.solicitar_paso();
            ++tick_actual;
            if (!esperar_reloj(estado, tick_actual)) break;

            SnapshotHistorial hist = memoria.obtener_snapshot_historial();
            SnapshotRam ram = memoria.obtener_snapshot_ram();
            if (!capturado_reemplazo && hist.resumen.total_reemplazos >= 1 && ram.marcos_ocupados > 0) {
                if (!hist.eventos.empty()) pid_reemplazo = hist.eventos.back().pid;
                if (!gui.abrir()) {
                    motor.detener_y_unir();
                    return false;
                }
                gui.seleccionar_pid(pid_reemplazo);
                capturado_reemplazo = gui.capturar_siguiente_frame(ruta_reemplazo, 6, 8000);
                if (!capturado_reemplazo) break;
            }

            if (todos_terminados(tabla) && ram.marcos_ocupados == 0) {
                break;
            }
        }

        if (!capturado_reemplazo) {
            gui.detener_y_unir();
            motor.detener_y_unir();
            continue;
        }

        bool ok_final = gui.capturar_siguiente_frame(ruta_final, 6, 8000);
        gui.detener_y_unir();
        motor.detener_y_unir();
        return ok_final;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "Uso: %s <esc1.ppm> <esc2_reemplazo.ppm> <esc2_final.ppm>\n", argv[0]);
        return 1;
    }
    if (!ejecutar_escenario1(argv[1])) {
        std::fprintf(stderr, "Error capturando escenario 1\n");
        return 2;
    }
    if (!ejecutar_escenario2(argv[2], argv[3])) {
        std::fprintf(stderr, "Error capturando escenario 2\n");
        return 3;
    }
    return 0;
}
