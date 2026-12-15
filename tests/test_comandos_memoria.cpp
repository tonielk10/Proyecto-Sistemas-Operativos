// Pruebas de robustez de comandos de memoria y entrada invalida:
// set_repl, create, load, mem, pagetable y pagefaults (0 crashes, 0 cuelgues).
#include "../include/Cli.h"
#include "../include/Comandos.h"
#include "../include/GestorMemoria.h"
#include "../include/Mensajes.h"
#include "../include/RegistroGantt.h"

#include <cstdio>
#include <fstream>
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

std::string capturar(ManejadorComando f, Entorno& e, const std::vector<std::string>& args) {
    std::ostringstream buf;
    std::streambuf* viejo = std::cout.rdbuf(buf.rdbuf());
    f(args, e.ctx);
    std::cout.rdbuf(viejo);
    return buf.str();
}

bool es_error(const std::string& s) {
    return s.rfind("[ERROR", 0) == 0;
}

bool es_sintaxis(const std::string& s, const std::string& uso) {
    return s.rfind("[ERROR DE SINTAXIS]:", 0) == 0 &&
           s.find("Uso correcto: " + uso) != std::string::npos;
}

} // namespace

int main() {
    // 1. set_repl: faltantes, sobrantes, tipos/valores invalidos, 0, negativos y overflow
    {
        Entorno e;
        CHECK(es_sintaxis(capturar(comando_set_repl, e, {}), Mensajes::USO_SET_REPL));
        CHECK(es_sintaxis(capturar(comando_set_repl, e, {"FIFO", "extra"}), Mensajes::USO_SET_REPL));
        for (const char* bad : {"fifo", "lru", "OPT", "0", "-1", "123", "99999999999999999999"}) {
            const std::string out = capturar(comando_set_repl, e, {bad});
            CHECK(out.rfind("[ERROR DE PARAMETRO]:", 0) == 0);
            CHECK(e.estado.leer_politica_reemplazo() == PoliticaReemplazo::FIFO);
        }
        std::cout << "OK robustez set_repl\n";
    }

    // 2. create: faltantes, sobrantes, tipos invalidos, negativos, 0 y overflow en burst/tam_kb/prioridad
    {
        Entorno e;
        for (const std::vector<std::string>& args : std::vector<std::vector<std::string>>{
                 {}, {"P1"}, {"P1", "5"}, {"P1", "5", "16", "2", "extra"}}) {
            CHECK(es_sintaxis(capturar(comandoCreate, e, args), Mensajes::USO_CREATE));
        }

        const std::vector<std::vector<std::string>> invalidos = {
            {"", "5", "16"},
            {"A B", "5", "16"},
            {"P1", "abc", "16"},
            {"P1", "0", "16"},
            {"P1", "-5", "16"},
            {"P1", "1000001", "16"},
            {"P1", "99999999999999999999", "16"},
            {"P1", "5", "abc"},
            {"P1", "5", "0"},
            {"P1", "5", "-8"},
            {"P1", "5", "65"},
            {"P1", "5", "99999999999999999999"},
            {"P1", "5", "16", "abc"},
            {"P1", "5", "16", "0"},
            {"P1", "5", "16", "-1"},
            {"P1", "5", "16", "6"},
            {"P1", "5", "16", "99999999999999999999"}
        };
        for (const auto& args : invalidos) {
            CHECK(es_error(capturar(comandoCreate, e, args)));
        }
        CHECK(e.tabla.tamano() == 0 && e.gestor.ultimo_pid() == 0);
        TablaPaginas tp;
        CHECK(!e.memoria.obtener_snapshot_tabla(1, tp));
        std::cout << "OK robustez create\n";
    }

    // 3. load: faltantes, sobrantes, archivo inexistente, directorio y archivo invalido con limpieza
    {
        Entorno e;
        CHECK(es_sintaxis(capturar(comandoLoad, e, {}), Mensajes::USO_LOAD));
        CHECK(es_sintaxis(capturar(comandoLoad, e, {"a.txt", "b.txt"}), Mensajes::USO_LOAD));
        CHECK(capturar(comandoLoad, e, {"workloads/no_existe_robustez.txt"}).rfind("[ERROR DE PARAMETRO]:", 0) == 0);
        CHECK(capturar(comandoLoad, e, {"workloads"}).rfind("[ERROR DE PARAMETRO]:", 0) == 0);

        const std::string ruta_tmp = "build/tmp_robustez_load.txt";
        {
            std::ofstream f(ruta_tmp);
            CHECK(f.is_open());
            f << "A, abc, 1, 0, 8\n"
              << "B, 0, 1, 0, 8\n"
              << "C, -2, 1, 0, 8\n"
              << "D, 2, 0, 0, 8\n"
              << "E, 2, 1, -1, 8\n"
              << "F, 2, 1, 0, 0\n"
              << "G, 2, 1, 0, -8\n"
              << "H, 2, 1, 0, 65\n"
              << "I, 2, 1, 0, 99999999999999999999\n";
        }
        const std::string out = capturar(comandoLoad, e, {ruta_tmp});
        std::remove(ruta_tmp.c_str());
        CHECK(es_error(out));
        CHECK(out.find("no se cargo ningun proceso.") != std::string::npos);
        CHECK(e.tabla.tamano() == 0 && e.gestor.ultimo_pid() == 0);
        std::cout << "OK robustez load\n";
    }

    // 4. mem y pagefaults: argumentos sobrantes variados y vacio sin crashes
    {
        Entorno e;
        for (const std::vector<std::string>& args : std::vector<std::vector<std::string>>{
                 {"extra"}, {"0"}, {"-1"}, {"99999999999999999999"}, {"1", "2"}}) {
            CHECK(es_sintaxis(capturar(comando_mem, e, args), Mensajes::USO_MEM));
            CHECK(es_sintaxis(capturar(comando_pagefaults, e, args), Mensajes::USO_PAGEFAULTS));
        }
        CHECK(capturar(comando_mem, e, {}).find("Marcos Ocupados: 0 / 8 (0.00%)") != std::string::npos);
        const std::string pf_vacio = capturar(comando_pagefaults, e, {});
        CHECK(pf_vacio.find("Total Referencias : 0") != std::string::npos);
        CHECK(pf_vacio.find("0.0%") != std::string::npos);
        std::cout << "OK robustez mem y pagefaults\n";
    }

    // 5. pagetable: faltantes, sobrantes, tipos invalidos, negativos, 0, overflow y PIDs inexistentes
    {
        Entorno e;
        CHECK(es_sintaxis(capturar(comando_pagetable, e, {}), Mensajes::USO_PAGETABLE));
        CHECK(es_sintaxis(capturar(comando_pagetable, e, {"1", "2"}), Mensajes::USO_PAGETABLE));

        for (const char* bad : {"abc", "0", "-1", "-999", "2147483648", "99999999999999999999"}) {
            CHECK(capturar(comando_pagetable, e, {bad}).rfind("[ERROR DE TIPO]:", 0) == 0);
        }
        for (const char* pid_no : {"1", "42", "2147483647"}) {
            CHECK(capturar(comando_pagetable, e, {pid_no}) == "[ERROR]: PID " + std::string(pid_no) + " no existe\n");
        }
        std::cout << "OK robustez pagetable\n";
    }

    // 6. Rafaga integrada via Cli::ejecutar() sin crashes ni cuelgues
    {
        Entorno e;
        Cli cli(e.ctx);
        std::istringstream entrada(
            "set_repl\n"
            "set_repl OPT\n"
            "set_repl FIFO extra\n"
            "create\n"
            "create P1 0 16\n"
            "create P1 5 65\n"
            "create P1 5 16 9\n"
            "load\n"
            "load no_existe.txt\n"
            "mem extra\n"
            "pagetable\n"
            "pagetable -1\n"
            "pagetable 99999999999999999999\n"
            "pagetable 999\n"
            "pagefaults extra\n"
            "mem\n"
            "pagefaults\n"
            "exit\n");
        std::ostringstream salida;
        std::streambuf* cin_viejo = std::cin.rdbuf(entrada.rdbuf());
        std::streambuf* cout_viejo = std::cout.rdbuf(salida.rdbuf());
        cli.ejecutar();
        std::cin.rdbuf(cin_viejo);
        std::cout.rdbuf(cout_viejo);

        CHECK(e.ctx.salir);
        CHECK(e.tabla.tamano() == 0);
        CHECK(salida.str().find("[ERROR DE SINTAXIS]:") != std::string::npos);
        CHECK(salida.str().find("RESUMEN DE MEMORIA:") != std::string::npos);
        std::cout << "OK rafaga Cli sin crashes ni cuelgues\n";
    }

    return 0;
}
