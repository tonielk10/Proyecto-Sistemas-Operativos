// Pruebas unitarias enfocadas para el comando pagefaults y su registro en Cli.
#include "../include/Cli.h"
#include "../include/Comandos.h"
#include "../include/GestorMemoria.h"
#include "../include/Mensajes.h"
#include "../include/RegistroGantt.h"
#include <cassert>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#define CHECK(cond) do { if (!(cond)) { \
    std::cerr << "FALLO linea " << __LINE__ << ": " #cond "\n"; return 1; } } while (0)

namespace {

struct Entorno {
    EstadoSimulador estado;
    TablaProcesos tabla;
    ColaListos cola;
    ListaLlegadas llegadas;
    GestorMemoria memoria;
    GestorProcesos gestor{estado, tabla, cola, llegadas, memoria};
    RegistroGantt gantt;
    ContextoCli ctx{estado, tabla, cola, llegadas, gestor, memoria, false};
    Entorno() { ctx.gantt = &gantt; }
};

std::string capturar_comando(Entorno& e, const std::vector<std::string>& args) {
    std::ostringstream buf;
    std::streambuf* viejo = std::cout.rdbuf(buf.rdbuf());
    comando_pagefaults(args, e.ctx);
    std::cout.rdbuf(viejo);
    return buf.str();
}

std::string capturar_cli(Cli& cli, const std::string& linea) {
    std::istringstream in(linea + "\n");
    std::ostringstream buf;
    std::streambuf* viejo_in = std::cin.rdbuf(in.rdbuf());
    std::streambuf* viejo_out = std::cout.rdbuf(buf.rdbuf());
    cli.ejecutar();
    std::cin.rdbuf(viejo_in);
    std::cout.rdbuf(viejo_out);

    std::string salida = buf.str();
    const std::string prefijo = "> ";
    const std::string sufijo = "> \n";
    if (salida.rfind(prefijo, 0) == 0) {
        salida.erase(0, prefijo.size());
    }
    if (salida.size() >= sufijo.size() &&
        salida.compare(salida.size() - sufijo.size(), sufijo.size(), sufijo) == 0) {
        salida.erase(salida.size() - sufijo.size());
    }
    return salida;
}

} // namespace

int main() {
    // 1. Error de sintaxis con argumentos extra (directo y via Cli)
    {
        Entorno e;
        Cli cli(e.ctx);
        const std::string esperado_error =
            "[ERROR DE SINTAXIS]: Este comando no recibe parametros.\nUso correcto: pagefaults\n";
        CHECK(capturar_comando(e, {"extra"}) == esperado_error);
        CHECK(capturar_cli(cli, "pagefaults 1") == esperado_error);
        CHECK(capturar_cli(cli, "pagefaults a b") == esperado_error);
    }

    // 2. Historial vacio: aviso claro y resumen en 0 / 0.0% sin NaN/inf
    {
        Entorno e;
        Cli cli(e.ctx);
        const std::string esperado_vacio =
            "[INFO] No hay eventos de memoria registrados.\n"
            "RESUMEN DE MEMORIA:\n"
            "Total Referencias : 0\n"
            "Page Hits         : 0 (0.0%)\n"
            "Page Faults       : 0 (0.0%)\n"
            "Total Reemplazos  : 0\n";
        CHECK(capturar_comando(e, {}) == esperado_vacio);
        CHECK(capturar_cli(cli, "pagefaults") == esperado_vacio);
    }

    // 3. Eventos cronologicos FIFO: fault asignacion, hit y reemplazo + porcentajes 1 decimal
    {
        Entorno e;
        CHECK(e.memoria.registrar_proceso(1, "P1", 32, {0, 1, 2, 0, 3}));
        for (int i = 0; i < 5; ++i) {
            CHECK(e.memoria.acceder_pagina(1, i, i, PoliticaReemplazo::FIFO));
        }

        const SnapshotHistorial snap = e.memoria.obtener_snapshot_historial();
        CHECK(snap.resumen.total_hits + snap.resumen.total_faults == snap.resumen.total_referencias);

        const std::string salida = capturar_comando(e, {});
        const std::string esperado_fifo =
            "[Tick 0] PID 1 (P1) -> Ref Pag 0 : PAGE FAULT -> Asignado Marco 0\n"
            "[Tick 1] PID 1 (P1) -> Ref Pag 1 : PAGE FAULT -> Asignado Marco 1\n"
            "[Tick 2] PID 1 (P1) -> Ref Pag 2 : PAGE FAULT -> Asignado Marco 2\n"
            "[Tick 3] PID 1 (P1) -> Ref Pag 0 : PAGE HIT -> En Marco 0\n"
            "[Tick 4] PID 1 (P1) -> Ref Pag 3 : PAGE FAULT (Cuota llena) -> REEMPLAZO FIFO: Sale Pag 0 (Marco 0), Entra Pag 3\n"
            "RESUMEN DE MEMORIA:\n"
            "Total Referencias : 5\n"
            "Page Hits         : 1 (20.0%)\n"
            "Page Faults       : 4 (80.0%)\n"
            "Total Reemplazos  : 1\n";
        CHECK(salida == esperado_fifo);
    }

    // 4. Reemplazo LRU reflejando politica LRU y victima por ultimo uso
    {
        Entorno e;
        Cli cli(e.ctx);
        CHECK(e.memoria.registrar_proceso(2, "P2", 32, {0, 1, 2, 0, 3}));
        for (int i = 0; i < 5; ++i) {
            CHECK(e.memoria.acceder_pagina(2, i, i, PoliticaReemplazo::LRU));
        }

        const SnapshotHistorial snap = e.memoria.obtener_snapshot_historial();
        CHECK(snap.resumen.total_hits + snap.resumen.total_faults == snap.resumen.total_referencias);

        const std::string salida = capturar_cli(cli, "pagefaults");
        const std::string esperado_lru =
            "[Tick 0] PID 2 (P2) -> Ref Pag 0 : PAGE FAULT -> Asignado Marco 0\n"
            "[Tick 1] PID 2 (P2) -> Ref Pag 1 : PAGE FAULT -> Asignado Marco 1\n"
            "[Tick 2] PID 2 (P2) -> Ref Pag 2 : PAGE FAULT -> Asignado Marco 2\n"
            "[Tick 3] PID 2 (P2) -> Ref Pag 0 : PAGE HIT -> En Marco 0\n"
            "[Tick 4] PID 2 (P2) -> Ref Pag 3 : PAGE FAULT (Cuota llena) -> REEMPLAZO LRU: Sale Pag 1 (Marco 1), Entra Pag 3\n"
            "RESUMEN DE MEMORIA:\n"
            "Total Referencias : 5\n"
            "Page Hits         : 1 (20.0%)\n"
            "Page Faults       : 4 (80.0%)\n"
            "Total Reemplazos  : 1\n";
        CHECK(salida == esperado_lru);
    }

    std::cout << "OK test_comando_pagefaults\n";
    return 0;
}
