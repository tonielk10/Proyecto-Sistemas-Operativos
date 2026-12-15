// Pruebas de start, pause, help, set_sched, set_speed, pcb, gantt y stats.
// Compilar: FUENTES=$(grep -L "int main" src/*.cpp)
//   g++ -std=c++17 -Wall -Wextra -pthread -I. -Iinclude $FUENTES tests/test_comandos_control.cpp -o /tmp/test_comandos_control

#include "../include/Cli.h"
#include "../include/Comandos.h"
#include "../include/GestorMemoria.h"
#include "../include/Mensajes.h"
#include "../include/RegistroGantt.h"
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

void agregar(Entorno& e, int pid, const std::string& nombre, EstadoProceso est, int llegada, int burst,
             int restante, int prio, int espera, int retorno, int respuesta) {
    PCB p(pid, nombre, llegada, burst, prio);
    p.estado = est;
    p.tiempo_restante = restante;
    p.tiempo_espera = espera;
    p.tiempo_retorno = retorno;
    p.tiempo_respuesta = respuesta;
    e.tabla.agregar(p);
}

const std::string BORDE(50, '=');

} // namespace

int main() {
    {
        Entorno e;
        agregar(e, 1, "Proceso_A", EstadoProceso::RUNNING, 0, 5, 3, 2, 2, -1, 0);
        const std::string esperado = BORDE + "\n"
            "        CONTROL BLOCK DE PROCESO (PCB) - PID: 1\n" + BORDE + "\n"
            "Nombre del Proceso : Proceso_A\n"
            "Estado Actual      : RUNNING\n"
            "Prioridad          : 2\n"
            "Tiempo de Llegada  : 0 ticks\n"
            "Rafaga Inicial     : 5 ticks\n"
            "Rafaga Restante    : 3 ticks\n"
            "Tiempo de Espera   : 2 ticks\n"
            "Tiempo de Retorno  : N/A (En ejecucion)\n"
            "Tiempo de Respuesta: 0 ticks\n" + BORDE + "\n";
        CHECK(capturar(comandoPcb, e, {"1"}) == esperado);

        agregar(e, 2, "B", EstadoProceso::TERMINATED, 1, 2, 0, 1, 0, 2, 0);
        std::string fin = capturar(comandoPcb, e, {"2"});
        CHECK(fin.find("Tiempo de Retorno  : 2 ticks\n") != std::string::npos);
        CHECK(fin.find("Estado Actual      : TERMINATED\n") != std::string::npos);

        agregar(e, 3, "C", EstadoProceso::READY, 0, 2, 2, 3, 0, -1, -1);
        CHECK(capturar(comandoPcb, e, {"3"}).find("Tiempo de Respuesta: N/A\n") != std::string::npos);

        const std::string uso = "\nUso correcto: " + Mensajes::USO_PCB + "\n";
        CHECK(capturar(comandoPcb, e, {}) == "[ERROR DE SINTAXIS]: Parametros insuficientes." + uso);
        CHECK(capturar(comandoPcb, e, {"1", "2"}) == "[ERROR DE SINTAXIS]: Demasiados parametros." + uso);
        const std::string tipo = "[ERROR DE TIPO]: El PID debe ser un numero entero positivo.\n";
        CHECK(capturar(comandoPcb, e, {"abc"}) == tipo);
        CHECK(capturar(comandoPcb, e, {"-1"}) == tipo);
        CHECK(capturar(comandoPcb, e, {"0"}) == tipo);
        CHECK(capturar(comandoPcb, e, {"99999999999999999999"}) == tipo);
        CHECK(capturar(comandoPcb, e, {"99"}) == "[ERROR]: PID 99 no existe\n");
        std::cout << "OK pcb\n";
    }
    {
        Entorno e;
        CHECK(capturar(comandoSetSched, e, {"RR"}) == "[OK] Politica: RR (quantum=2)\n");
        ConfigTick c = e.estado.leer_config();
        CHECK(c.politica == Politica::RR && c.quantum == 2);
        CHECK(capturar(comandoSetSched, e, {"RR", "5"}) == "[OK] Politica: RR (quantum=5)\n");
        c = e.estado.leer_config();
        CHECK(c.politica == Politica::RR && c.quantum == 5);
        CHECK(capturar(comandoSetSched, e, {"SRTF"}) == "[OK] Politica: SRTF\n");
        c = e.estado.leer_config();
        CHECK(c.politica == Politica::SRTF && c.quantum == 5);
        e.estado.set_politica(Politica::RR, 4);
        CHECK(capturar(comandoSetSched, e, {"SRTF", "3"}) ==
              "[INFO] El quantum no aplica a SRTF y se ignora.\n[OK] Politica: SRTF\n");
        c = e.estado.leer_config();
        CHECK(c.politica == Politica::SRTF && c.quantum == 4);

        e.estado.set_politica(Politica::RR, 7);
        const std::vector<std::vector<std::string>> invalidos = {
            {"FIFO"}, {"rr"}, {"RR", "0"}, {"RR", "x"}, {"RR", "5", "9"}, {}, {"SRTF", "0"}, {"RR", "1001"}};
        for (const auto& args : invalidos) {
            std::string salida = capturar(comandoSetSched, e, args);
            CHECK(salida.rfind("[ERROR", 0) == 0);
            c = e.estado.leer_config();
            CHECK(c.politica == Politica::RR && c.quantum == 7);
        }
        CHECK(capturar(comandoSetSched, e, {"RR", "x"}) == "[ERROR DE TIPO]: El quantum debe ser un numero entero.\n");
        CHECK(capturar(comandoSetSched, e, {"RR", "0"}) == "[ERROR DE PARAMETRO]: El quantum debe estar entre 1 y 1000.\n");
        std::cout << "OK set_sched\n";
    }
    {
        Entorno e;
        CHECK(capturar(comandoSetSpeed, e, {"500"}) == "[OK] Velocidad: 500 ms/tick\n");
        CHECK(e.estado.leer_config().ms_por_tick == 500);
        for (const std::vector<std::string>& args : std::vector<std::vector<std::string>>{
                 {"49"}, {"5001"}, {"abc"}, {"99999999999999999999"}, {}, {"100", "200"}}) {
            CHECK(capturar(comandoSetSpeed, e, args).rfind("[ERROR", 0) == 0);
            CHECK(e.estado.leer_config().ms_por_tick == 500);
        }
        CHECK(capturar(comandoSetSpeed, e, {"abc"}) ==
              "[ERROR DE TIPO]: La velocidad debe ser un numero entero en milisegundos.\n");
        CHECK(capturar(comandoSetSpeed, e, {"49"}) ==
              "[ERROR DE PARAMETRO]: La velocidad debe estar entre 50 y 5000 ms.\n");
        std::cout << "OK set_speed\n";
    }
    {
        Entorno e;
        CHECK(e.estado.esta_pausado());
        CHECK(capturar(comandoStart, e, {}) == "[OK] Simulacion iniciada.\n");
        CHECK(!e.estado.esta_pausado());
        CHECK(capturar(comandoStart, e, {}) == "[INFO] La simulacion ya esta en ejecucion.\n");
        CHECK(capturar(comandoPause, e, {}) == "[OK] Simulacion en pausa (termina el tick actual).\n");
        CHECK(e.estado.esta_pausado());
        CHECK(capturar(comandoPause, e, {}) == "[INFO] La simulacion ya esta en pausa.\n");
        CHECK(capturar(comandoStart, e, {"x"}).rfind("[ERROR DE SINTAXIS]", 0) == 0);
        CHECK(e.estado.esta_pausado());
        e.estado.iniciar();
        CHECK(capturar(comandoPause, e, {"x"}).rfind("[ERROR DE SINTAXIS]", 0) == 0);
        CHECK(!e.estado.esta_pausado());
        std::cout << "OK start_pause\n";
    }
    {
        Entorno e;
        CHECK(capturar(comandoGantt, e, {}) == "DIAGRAMA DE GANTT (0 - 0 ticks):\n[Sin datos]\n");
        e.gantt.registrar_tick(0, 1, "Job_A");
        e.gantt.registrar_tick(1, 2, "Job_B");
        e.gantt.registrar_tick(2, 2, "Job_B");
        CHECK(capturar(comandoGantt, e, {}) ==
              "DIAGRAMA DE GANTT (0 - 3 ticks):\n[0-1s: Job_A] -> [1-3s: Job_B]\n");
        CHECK(capturar(comandoGantt, e, {"x"}).rfind("[ERROR DE SINTAXIS]", 0) == 0);
        e.ctx.gantt = nullptr;
        CHECK(capturar(comandoGantt, e, {}) == "[ERROR]: El diagrama de Gantt no esta disponible.\n");
        std::cout << "OK gantt\n";
    }
    {
        Entorno e;
        const std::string sin =
            "ESTADISTICAS DEL SISTEMA:\n"
            "- Procesos Finalizados        : 0 / 0\n"
            "- Tiempo Promedio de Espera   : 0.00 ticks\n"
            "- Tiempo Promedio de Retorno  : 0.00 ticks\n"
            "- Tiempo Promedio de Respuesta: 0.00 ticks\n"
            "- Uso de CPU                  : 0.0%\n";
        CHECK(capturar(comandoStats, e, {}) == sin);

        agregar(e, 1, "A", EstadoProceso::TERMINATED, 0, 3, 0, 1, 2, 5, 0);
        agregar(e, 2, "B", EstadoProceso::TERMINATED, 0, 3, 0, 1, 3, 7, 1);
        agregar(e, 3, "C", EstadoProceso::READY, 0, 3, 3, 1, 0, -1, -1);
        agregar(e, 4, "D", EstadoProceso::RUNNING, 0, 3, 2, 1, 0, -1, 0);
        for (int t = 0; t < 8; ++t) e.gantt.registrar_tick(t, 1, "A");
        CHECK(capturar(comandoStats, e, {}) ==
              "ESTADISTICAS DEL SISTEMA:\n"
              "- Procesos Finalizados        : 2 / 4\n"
              "- Tiempo Promedio de Espera   : 2.50 ticks\n"
              "- Tiempo Promedio de Retorno  : 6.00 ticks\n"
              "- Tiempo Promedio de Respuesta: 0.50 ticks\n"
              "- Uso de CPU                  : 100.0%\n");
        CHECK(capturar(comandoStats, e, {"x"}).rfind("[ERROR DE SINTAXIS]", 0) == 0);
        std::cout << "OK stats\n";
    }
    {
        Entorno e;
        std::string h = capturar(comandoHelp, e, {});
        CHECK(!h.empty());
        for (const std::string& uso : {Mensajes::USO_CREATE, Mensajes::USO_LOAD, Mensajes::USO_PS, Mensajes::USO_PCB,
                                       Mensajes::USO_SET_SCHED, Mensajes::USO_SET_SPEED, Mensajes::USO_SET_REPL,
                                       Mensajes::USO_MEM, Mensajes::USO_PAGETABLE, Mensajes::USO_PAGEFAULTS,
                                       Mensajes::USO_START, Mensajes::USO_PAUSE, Mensajes::USO_GANTT,
                                       Mensajes::USO_STATS, Mensajes::USO_HELP, Mensajes::USO_EXIT})
            CHECK(h.find(uso) != std::string::npos);
        CHECK(h.find("<tam_kb>") != std::string::npos);
        CHECK(!e.ctx.salir);
        CHECK(capturar(comandoHelp, e, {"x"}).rfind("[ERROR DE SINTAXIS]", 0) == 0);
        std::cout << "OK help\n";
    }
    {
        Entorno e;
        CHECK(e.estado.leer_politica_reemplazo() == PoliticaReemplazo::FIFO);

        CHECK(capturar(comando_set_repl, e, {"LRU"}) == "[OK] Politica de reemplazo: LRU\n");
        CHECK(e.estado.leer_politica_reemplazo() == PoliticaReemplazo::LRU);
        CHECK(e.estado.leer_config().politica_memoria == PoliticaReemplazo::LRU);

        CHECK(capturar(comando_set_repl, e, {"FIFO"}) == "[OK] Politica de reemplazo: FIFO\n");
        CHECK(e.estado.leer_politica_reemplazo() == PoliticaReemplazo::FIFO);
        CHECK(e.estado.leer_config().politica_memoria == PoliticaReemplazo::FIFO);

        // Aridad invalida (sin alterar estado)
        e.estado.set_politica_reemplazo(PoliticaReemplazo::LRU);
        const std::string uso = "\nUso correcto: " + Mensajes::USO_SET_REPL + "\n";
        CHECK(capturar(comando_set_repl, e, {}) == "[ERROR DE SINTAXIS]: Parametros insuficientes." + uso);
        CHECK(e.estado.leer_politica_reemplazo() == PoliticaReemplazo::LRU);
        CHECK(capturar(comando_set_repl, e, {"FIFO", "extra"}) == "[ERROR DE SINTAXIS]: Demasiados parametros." + uso);
        CHECK(e.estado.leer_politica_reemplazo() == PoliticaReemplazo::LRU);

        // Algoritmo invalido o minusculas (sin alterar estado)
        const std::string err_alg = "[ERROR DE PARAMETRO]: Algoritmo no reconocido. Algoritmos validos: FIFO, LRU.\n";
        for (const char* invalido : {"OPT", "fifo", "lru", "Fifo"}) {
            CHECK(capturar(comando_set_repl, e, {invalido}) == err_alg);
            CHECK(e.estado.leer_politica_reemplazo() == PoliticaReemplazo::LRU);
        }

        // Despacho integrado desde Cli::ejecutar()
        Cli cli(e.ctx);
        std::istringstream entrada(
            "set_repl FIFO\n"
            "set_repl LRU\n"
            "set_repl OPT\n"
            "set_repl fifo\n"
            "set_repl\n"
            "set_repl FIFO extra\n"
            "exit\n");
        std::ostringstream salida;
        std::streambuf* cin_viejo = std::cin.rdbuf(entrada.rdbuf());
        std::streambuf* cout_viejo = std::cout.rdbuf(salida.rdbuf());
        cli.ejecutar();
        std::cin.rdbuf(cin_viejo);
        std::cout.rdbuf(cout_viejo);

        const std::string out = salida.str();
        CHECK(out.find("[OK] Politica de reemplazo: FIFO\n") != std::string::npos);
        CHECK(out.find("[OK] Politica de reemplazo: LRU\n") != std::string::npos);
        CHECK(out.find(err_alg) != std::string::npos);
        CHECK(out.find("[ERROR DE SINTAXIS]: Parametros insuficientes." + uso) != std::string::npos);
        CHECK(out.find("[ERROR DE SINTAXIS]: Demasiados parametros." + uso) != std::string::npos);
        CHECK(e.estado.leer_politica_reemplazo() == PoliticaReemplazo::LRU);
        CHECK(e.ctx.salir);
        std::cout << "OK set_repl\n";
    }
    {
        // mem inicial y cambio de politica FIFO / LRU
        Entorno e;
        const std::string mem_inicial = BORDE + "\n"
            "       MAPA DE MEMORIA PRINCIPAL (64 KB / 8 Marcos de 8 KB)\n"
            "       Politica de Reemplazo: FIFO | Conjunto Residente: 3 marcos\n" + BORDE + "\n"
            "Marco 00 : [FREE]\n"
            "Marco 01 : [FREE]\n"
            "Marco 02 : [FREE]\n"
            "Marco 03 : [FREE]\n"
            "Marco 04 : [FREE]\n"
            "Marco 05 : [FREE]\n"
            "Marco 06 : [FREE]\n"
            "Marco 07 : [FREE]\n" + BORDE + "\n"
            "Marcos Ocupados: 0 / 8 (0.00%)\n";
        CHECK(capturar(comando_mem, e, {}) == mem_inicial);

        e.estado.set_politica_reemplazo(PoliticaReemplazo::LRU);
        const std::string mem_lru = capturar(comando_mem, e, {});
        CHECK(mem_lru.find("Politica de Reemplazo: LRU | Conjunto Residente: 3 marcos\n") != std::string::npos);
        CHECK(mem_lru.find("Marcos Ocupados: 0 / 8 (0.00%)\n") != std::string::npos);

        // pagetable antes de start (proceso 32 KB, burst 5)
        const int pid = e.gestor.crear_proceso("Proc_Init", 5, 2, 32);
        CHECK(pid == 1);
        const std::string pt_init = capturar(comando_pagetable, e, {"1"});
        CHECK(pt_init.find("TABLA DE PAGINAS - Proceso: Proc_Init (PID: 1)\n") != std::string::npos);
        CHECK(pt_init.find("Tamano: 32 KB | Total Paginas: 4 | Marcos: 0/3\n") != std::string::npos);
        CHECK(pt_init.find("Secuencia Generada (5 ticks): [") != std::string::npos);
        CHECK(pt_init.find("Pag. Logica | Marco Fisico | Bit Presencia (P) | Info (Carga/Uso)\n") != std::string::npos);
        CHECK(pt_init.find(std::string(65, '-') + "\n") != std::string::npos);
        CHECK(pt_init.find("0           | -            | 0                 | No cargada\n") != std::string::npos);
        CHECK(pt_init.find("1           | -            | 0                 | No cargada\n") != std::string::npos);
        CHECK(pt_init.find("2           | -            | 0                 | No cargada\n") != std::string::npos);
        CHECK(pt_init.find("3           | -            | 0                 | No cargada\n") != std::string::npos);
        CHECK(pt_init.find(BORDE + "\n") != std::string::npos);
        std::cout << "OK mem_pagetable_inicial\n";
    }
    {
        // Consistencia mem + pagetable tras accesos deterministas {0, 1, 2, 0, 3} en FIFO
        Entorno e;
        agregar(e, 1, "Proc_FIFO", EstadoProceso::RUNNING, 0, 5, 5, 2, 0, -1, 0);
        CHECK(e.memoria.registrar_proceso(1, "Proc_FIFO", 32, {0, 1, 2, 0, 3}));
        for (int i = 0; i < 5; ++i) {
            CHECK(e.memoria.acceder_pagina(1, i, i + 1, PoliticaReemplazo::FIFO));
        }

        const std::string mem_fifo = capturar(comando_mem, e, {});
        CHECK(mem_fifo.find("Marco 00 : [PID 1 - Pag 3]\n") != std::string::npos);
        CHECK(mem_fifo.find("Marco 01 : [PID 1 - Pag 1]\n") != std::string::npos);
        CHECK(mem_fifo.find("Marco 02 : [PID 1 - Pag 2]\n") != std::string::npos);
        CHECK(mem_fifo.find("Marco 03 : [FREE]\n") != std::string::npos);
        CHECK(mem_fifo.find("Marcos Ocupados: 3 / 8 (37.50%)\n") != std::string::npos);

        const std::string pt_fifo = capturar(comando_pagetable, e, {"1"});
        const std::string pt_fifo_esperado = BORDE + "\n"
            "TABLA DE PAGINAS - Proceso: Proc_FIFO (PID: 1)\n"
            "Tamano: 32 KB | Total Paginas: 4 | Marcos: 3/3\n"
            "Secuencia Generada (5 ticks): [0, 1, 2, 0, 3]\n" + BORDE + "\n"
            "Pag. Logica | Marco Fisico | Bit Presencia (P) | Info (Carga/Uso)\n" +
            std::string(65, '-') + "\n"
            "0           | -            | 0                 | No cargada\n"
            "1           | 1            | 1                 | Tick carga: 2\n"
            "2           | 2            | 1                 | Tick carga: 3\n"
            "3           | 0            | 1                 | Tick carga: 5\n" + BORDE + "\n";
        CHECK(pt_fifo == pt_fifo_esperado);
    }
    {
        // Consistencia mem + pagetable tras accesos deterministas {0, 1, 2, 0, 3} en LRU + despacho CLI + errores
        Entorno e;
        e.estado.set_politica_reemplazo(PoliticaReemplazo::LRU);
        agregar(e, 1, "Proc_LRU", EstadoProceso::RUNNING, 0, 5, 5, 2, 0, -1, 0);
        CHECK(e.memoria.registrar_proceso(1, "Proc_LRU", 32, {0, 1, 2, 0, 3}));
        for (int i = 0; i < 5; ++i) {
            CHECK(e.memoria.acceder_pagina(1, i, i + 1, PoliticaReemplazo::LRU));
        }

        const std::string mem_lru = capturar(comando_mem, e, {});
        CHECK(mem_lru.find("Politica de Reemplazo: LRU | Conjunto Residente: 3 marcos\n") != std::string::npos);
        CHECK(mem_lru.find("Marco 00 : [PID 1 - Pag 0]\n") != std::string::npos);
        CHECK(mem_lru.find("Marco 01 : [PID 1 - Pag 3]\n") != std::string::npos);
        CHECK(mem_lru.find("Marco 02 : [PID 1 - Pag 2]\n") != std::string::npos);
        CHECK(mem_lru.find("Marcos Ocupados: 3 / 8 (37.50%)\n") != std::string::npos);

        const std::string pt_lru = capturar(comando_pagetable, e, {"1"});
        const std::string pt_lru_esperado = BORDE + "\n"
            "TABLA DE PAGINAS - Proceso: Proc_LRU (PID: 1)\n"
            "Tamano: 32 KB | Total Paginas: 4 | Marcos: 3/3\n"
            "Secuencia Generada (5 ticks): [0, 1, 2, 0, 3]\n" + BORDE + "\n"
            "Pag. Logica | Marco Fisico | Bit Presencia (P) | Info (Carga/Uso)\n" +
            std::string(65, '-') + "\n"
            "0           | 0            | 1                 | Ultimo uso: 4\n"
            "1           | -            | 0                 | No cargada\n"
            "2           | 2            | 1                 | Ultimo uso: 3\n"
            "3           | 1            | 1                 | Ultimo uso: 5\n" + BORDE + "\n";
        CHECK(pt_lru == pt_lru_esperado);

        // Entradas invalidas sin crash ni corrupcion
        const std::string uso_mem = "\nUso correcto: " + Mensajes::USO_MEM + "\n";
        const std::string uso_pt = "\nUso correcto: " + Mensajes::USO_PAGETABLE + "\n";
        const std::string err_pid = "[ERROR DE TIPO]: El PID debe ser un numero entero positivo.\n";
        CHECK(capturar(comando_mem, e, {"extra"}) == "[ERROR DE SINTAXIS]: Este comando no recibe parametros." + uso_mem);
        CHECK(capturar(comando_pagetable, e, {}) == "[ERROR DE SINTAXIS]: Parametros insuficientes." + uso_pt);
        CHECK(capturar(comando_pagetable, e, {"1", "extra"}) == "[ERROR DE SINTAXIS]: Demasiados parametros." + uso_pt);
        CHECK(capturar(comando_pagetable, e, {"abc"}) == err_pid);
        CHECK(capturar(comando_pagetable, e, {"-1"}) == err_pid);
        CHECK(capturar(comando_pagetable, e, {"0"}) == err_pid);
        CHECK(capturar(comando_pagetable, e, {"999"}) == "[ERROR]: PID 999 no existe\n");
        CHECK(capturar(comando_mem, e, {}) == mem_lru);

        // Despacho integrado via Cli::ejecutar()
        Cli cli(e.ctx);
        std::istringstream entrada("mem\npagetable 1\nexit\n");
        std::ostringstream salida;
        std::streambuf* cin_viejo = std::cin.rdbuf(entrada.rdbuf());
        std::streambuf* cout_viejo = std::cout.rdbuf(salida.rdbuf());
        cli.ejecutar();
        std::cin.rdbuf(cin_viejo);
        std::cout.rdbuf(cout_viejo);

        const std::string out = salida.str();
        CHECK(out.find(mem_lru) != std::string::npos);
        CHECK(out.find(pt_lru_esperado) != std::string::npos);
        CHECK(e.ctx.salir);
        std::cout << "OK mem_pagetable_completo\n";
    }
    return 0;
}
