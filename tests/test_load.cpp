// Pruebas de parsearTraza y del comando load (incluye el escenario 2 de punta a punta).
// Ejecutar desde la raiz del repo (usa rutas workloads/...).
// Compilar: FUENTES=$(grep -L "int main" src/*.cpp)
//   g++ -std=c++17 -Wall -Wextra -pthread -I. -Iinclude $FUENTES tests/test_load.cpp -o /tmp/test_load
#include "../include/Comandos.h"
#include "../include/GestorMemoria.h"
#include "../include/Mensajes.h"
#include "../include/Metricas.h"
#include "../include/Motor.h"
#include "../include/RegistroGantt.h"
#include "../include/Traza.h"

#include <unistd.h>
#include <cmath>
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
    Motor motor{estado, tabla, cola, llegadas, gestor, gantt, memoria};
    Entorno() { ctx.gantt = &gantt; }
};

std::string cargar(Entorno& e, const std::vector<std::string>& args) {
    std::ostringstream buf;
    std::streambuf* viejo = std::cout.rdbuf(buf.rdbuf());
    comandoLoad(args, e.ctx);
    std::cout.rdbuf(viejo);
    return buf.str();
}

std::string crear(Entorno& e, const std::vector<std::string>& args) {
    std::ostringstream buf;
    std::streambuf* viejo = std::cout.rdbuf(buf.rdbuf());
    comandoCreate(args, e.ctx);
    std::cout.rdbuf(viejo);
    return buf.str();
}

ResultadoTraza parsear(const std::string& texto) {
    std::istringstream in(texto);
    return parsearTraza(in);
}

bool contiene(const std::string& texto, const std::string& parte) {
    return texto.find(parte) != std::string::npos;
}

// true si hay un unico error en la linea dada con ese detalle
bool unError(const ResultadoTraza& r, int linea, const std::string& detalle) {
    return r.errores.size() == 1 && r.errores[0].linea == linea && r.errores[0].detalle == detalle &&
           r.entradas.empty();
}

PCB pcb_de(Entorno& e, int pid) {
    PCB p(0, "", 0, 0, 0);
    e.tabla.obtener(pid, p);
    return p;
}

bool metricas(Entorno& e, int pid, int espera, int retorno, int respuesta) {
    PCB p = pcb_de(e, pid);
    return p.estado == EstadoProceso::TERMINATED && p.tiempo_espera == espera &&
           p.tiempo_retorno == retorno && p.tiempo_respuesta == respuesta;
}

bool correr_hasta_el_final(Entorno& e) {
    e.motor.iniciar_hilo();
    e.estado.iniciar();
    for (int i = 0; i < 5000 && !e.estado.esta_pausado(); ++i) usleep(1000);
    bool ok = e.estado.esta_pausado();
    e.motor.detener_y_unir();
    return ok;
}

} // namespace

int main() {
    {
        ResultadoTraza r = parsear("Job_A, 4, 2, 0, 16\nJob_B, 2, 1, 1, 8\nJob_C, 1, 3, 3, 8\n");
        CHECK(r.errores.empty() && r.entradas.size() == 3);
        CHECK(r.entradas[0].nombre == "Job_A" && r.entradas[0].burst == 4 && r.entradas[0].prioridad == 2 &&
              r.entradas[0].llegada == 0 && r.entradas[0].tam_kb == 16);
        CHECK(r.entradas[2].nombre == "Job_C" && r.entradas[2].burst == 1 && r.entradas[2].prioridad == 3 &&
              r.entradas[2].llegada == 3 && r.entradas[2].tam_kb == 8);
        std::cout << "OK parsearTraza tres lineas validas\n";
    }
    {
        ResultadoTraza r = parsear("# c\n\n   \n  # c2\n  A \t,\t 1 , 2 ,\t0 ,\t16\n\t\n B,2,3,4,8\n");
        CHECK(r.errores.empty() && r.entradas.size() == 2);
        CHECK(r.entradas[0].nombre == "A" && r.entradas[0].burst == 1 && r.entradas[0].tam_kb == 16 &&
              r.entradas[1].llegada == 4 && r.entradas[1].tam_kb == 8);
        std::cout << "OK parsearTraza comentarios, vacias, espacios y tabs\n";
    }
    {
        ResultadoTraza r = parsear("A,1,1,0,8\r\nB,2,2,1,16\r\n");
        CHECK(r.errores.empty() && r.entradas.size() == 2 && r.entradas[1].nombre == "B" &&
              r.entradas[1].llegada == 1 && r.entradas[1].tam_kb == 16);
        ResultadoTraza b = parsear("\xEF\xBB\xBF" "A,1,1,0,8\nB,2,2,1,16");
        CHECK(b.errores.empty() && b.entradas.size() == 2 && b.entradas[0].nombre == "A" &&
              b.entradas[0].tam_kb == 8);
        CHECK(b.entradas[1].nombre == "B" && b.entradas[1].tam_kb == 16);  // sin salto final
        std::cout << "OK parsearTraza CRLF, BOM y sin salto final\n";
    }
    {
        CHECK(unError(parsear("A,1,1\n"), 1,
                      "Se esperaban 5 campos (NOMBRE, BURST_TIME, PRIORIDAD, ARRIVAL_TIME, TAM_KB) y hay 3."));
        CHECK(unError(parsear("A,1,1,0\n"), 1,
                      "Se esperaban 5 campos (NOMBRE, BURST_TIME, PRIORIDAD, ARRIVAL_TIME, TAM_KB) y hay 4."));
        CHECK(unError(parsear("A,1,1,0,8,9\n"), 1,
                      "Se esperaban 5 campos (NOMBRE, BURST_TIME, PRIORIDAD, ARRIVAL_TIME, TAM_KB) y hay 6."));
        CHECK(unError(parsear("a,,b\n"), 1,
                      "Se esperaban 5 campos (NOMBRE, BURST_TIME, PRIORIDAD, ARRIVAL_TIME, TAM_KB) y hay 3."));
        CHECK(unError(parsear("A,,1,0,8\n"), 1, "BURST_TIME debe ser un numero entero."));
        std::cout << "OK parsearTraza cantidad de campos\n";
    }
    {
        const std::string nom = "Nombre invalido (1 a 32 caracteres, sin espacios, comas ni caracteres de control).";
        CHECK(unError(parsear("Mal Nombre,1,1,0,8\n"), 1, nom));
        CHECK(unError(parsear(",1,1,0,8\n"), 1, nom));
        CHECK(unError(parsear(std::string(33, 'x') + ",1,1,0,8\n"), 1, nom));
        CHECK(unError(parsear("A,uno,1,0,8\n"), 1, "BURST_TIME debe ser un numero entero."));
        CHECK(unError(parsear("A,0,1,0,8\n"), 1, "BURST_TIME debe estar entre 1 y 1000000."));
        CHECK(unError(parsear("A,-3,1,0,8\n"), 1, "BURST_TIME debe estar entre 1 y 1000000."));
        CHECK(unError(parsear("A,1,x,0,8\n"), 1, "PRIORIDAD debe ser un numero entero."));
        CHECK(unError(parsear("A,1,9,0,8\n"), 1, "PRIORIDAD debe estar entre 1 y 5."));
        CHECK(unError(parsear("A,1,1,z,8\n"), 1, "ARRIVAL_TIME debe ser un numero entero."));
        CHECK(unError(parsear("A,1,1,-1,8\n"), 1, "ARRIVAL_TIME debe estar entre 0 y 1000000."));
        CHECK(unError(parsear("A,1,1,1000001,8\n"), 1, "ARRIVAL_TIME debe estar entre 0 y 1000000."));
        CHECK(unError(parsear("A,1,1,0,abc\n"), 1, "TAM_KB debe ser un numero entero."));
        CHECK(unError(parsear("A,1,1,0,0\n"), 1, "TAM_KB debe estar entre 1 y 64."));
        CHECK(unError(parsear("A,1,1,0,-8\n"), 1, "TAM_KB debe estar entre 1 y 64."));
        CHECK(unError(parsear("A,1,1,0,65\n"), 1, "TAM_KB debe estar entre 1 y 64."));
        // solo el primer error de la linea
        CHECK(unError(parsear("A,x,9,z,0\n"), 1, "BURST_TIME debe ser un numero entero."));
        std::cout << "OK parsearTraza cada tipo de error\n";
    }
    {
        ResultadoTraza r = parsear("# cabecera\nA,1,1,0,8\nB,x,1,0,8\n\nC,1,1,0,8\nD,1,7,0,8\nE,1\n");
        CHECK(r.entradas.size() == 2);
        CHECK(r.errores.size() == 3);
        CHECK(r.errores[0].linea == 3 && r.errores[1].linea == 6 && r.errores[2].linea == 7);
        std::cout << "OK parsearTraza numeros de linea\n";
    }
    {
        CHECK(parsear("").entradas.empty() && parsear("").errores.empty());
        ResultadoTraza c = parsear("# a\n\n  # b\n");
        CHECK(c.entradas.empty() && c.errores.empty());
        std::cout << "OK parsearTraza vacio y solo comentarios\n";
    }
    {
        CHECK(unError(parsear(std::string(2000, 'a') + "\n"), 1, "Linea demasiado larga (maximo 1024 caracteres)."));
        CHECK(unError(parsear("A\x01" "B,1,1,0,8\n"), 1, "La linea contiene caracteres no validos."));
        CHECK(unError(parsear("A\x7f,1,1,0,8\n"), 1, "La linea contiene caracteres no validos."));
        std::cout << "OK parsearTraza linea larga y bytes de control\n";
    }
    {
        std::string texto;
        for (std::size_t i = 0; i < TRAZA_MAX_PROCESOS + 1; ++i) texto += "P,1,1,0,8\n";
        ResultadoTraza r = parsear(texto);
        CHECK(r.errores.size() == 1);
        CHECK(r.errores[0].linea == 10001);
        CHECK(r.errores[0].detalle == "Se supero el maximo de 10000 procesos por archivo.");
        ResultadoTraza ok = parsear(texto.substr(0, texto.size() - 10));  // exactamente 10000
        CHECK(ok.errores.empty() && ok.entradas.size() == 10000);
        std::cout << "OK parsearTraza maximo de procesos\n";
    }

    // comandoLoad con los archivos de workloads/
    const char* validos[] = {"workloads/workload_test.txt", "workloads/con_comentarios.txt"};
    for (const char* ruta : validos) {
        Entorno e;
        std::string out = cargar(e, {ruta});
        CHECK(contiene(out, "[OK] Se cargaron 3 proceso(s) desde '" + std::string(ruta) + "' (PID 1 a 3)."));
        CHECK(contiene(out, "[INFO] Usa 'start' para iniciar la simulacion."));
        CHECK(e.tabla.tamano() == 3 && e.llegadas.tamano() == 3 && e.cola.vacia());
        const int esperadas[] = {0, 1, 3};
        const char* nombres[] = {"Job_A", "Job_B", "Job_C"};
        for (int i = 0; i < 3; ++i) {
            PCB p = pcb_de(e, i + 1);
            CHECK(p.estado == EstadoProceso::NEW && p.tiempo_llegada == esperadas[i] && p.nombre == nombres[i]);
        }
        Entorno f;
        for (int i = 0; i < 5; ++i) f.estado.avanzar_reloj();
        cargar(f, {ruta});
        CHECK(pcb_de(f, 1).tiempo_llegada == 5 && pcb_de(f, 2).tiempo_llegada == 6 && pcb_de(f, 3).tiempo_llegada == 8);
        CHECK(f.llegadas.tamano() == 3 && f.cola.vacia());
        std::cout << "OK comandoLoad " << ruta << "\n";
    }
    {
        Entorno e;
        std::string out = cargar(e, {"workloads/invalido_1.txt"});
        CHECK(contiene(out, "[ERROR]: Linea 2: BURST_TIME debe estar entre 1 y 1000000."));
        CHECK(contiene(out, "[ERROR]: Linea 3: PRIORIDAD debe estar entre 1 y 5."));
        CHECK(contiene(out, "[ERROR]: Linea 4: Se esperaban 5 campos"));
        CHECK(contiene(out, "tiene 3 linea(s) invalida(s): no se cargo ningun proceso."));
        CHECK(e.tabla.tamano() == 0 && e.llegadas.tamano() == 0 && e.cola.vacia());
        std::string out2 = cargar(e, {"workloads/invalido_2.txt"});
        CHECK(contiene(out2, "[ERROR]: Linea 2: BURST_TIME debe ser un numero entero."));
        CHECK(contiene(out2, "[ERROR]: Linea 3: Nombre invalido"));
        CHECK(contiene(out2, "tiene 2 linea(s) invalida(s)"));
        CHECK(e.tabla.tamano() == 0 && e.llegadas.tamano() == 0);
        std::cout << "OK comandoLoad archivos invalidos (atomico)\n";
    }
    {
        Entorno e;
        CHECK(contiene(cargar(e, {"workloads/no_existe.txt"}),
                       "[ERROR DE PARAMETRO]: El archivo 'workloads/no_existe.txt' no existe."));
        CHECK(contiene(cargar(e, {"workloads"}), "[ERROR DE PARAMETRO]: 'workloads' no es un archivo regular."));
        CHECK(contiene(cargar(e, {"workloads/vacio.txt"}),
                       "[INFO] El archivo 'workloads/vacio.txt' no contiene procesos."));
        CHECK(contiene(cargar(e, {"workloads/solo_comentarios.txt"}),
                       "[INFO] El archivo 'workloads/solo_comentarios.txt' no contiene procesos."));
        std::string sin = cargar(e, {});
        CHECK(contiene(sin, "[ERROR DE SINTAXIS]: Parametros insuficientes.") && contiene(sin, "load <archivo>"));
        CHECK(contiene(cargar(e, {"a", "b"}), "[ERROR DE SINTAXIS]: Demasiados parametros."));
        CHECK(e.tabla.tamano() == 0 && e.llegadas.tamano() == 0);
        std::cout << "OK comandoLoad errores de ruta y argumentos\n";
    }
    {
        std::string ruta = "/tmp/traza_enorme_test_load.txt";
        {
            std::ofstream f(ruta);
            if (!f.is_open()) {
                ruta = "traza_enorme_test_load.txt";
                f.open(ruta);
            }
            CHECK(f.is_open());
            for (int i = 0; i < 10001; ++i) f << "P" << i << ",1,1,0,8\n";
        }
        Entorno e;
        std::string out = cargar(e, {ruta});
        CHECK(contiene(out, "Se supero el maximo de 10000 procesos por archivo."));
        CHECK(contiene(out, "no se cargo ningun proceso."));
        CHECK(e.tabla.tamano() == 0 && e.llegadas.tamano() == 0);
        std::remove(ruta.c_str());
        std::cout << "OK comandoLoad archivo con mas del maximo\n";
    }
    {
        Entorno e;
        std::string out = cargar(e, {"workloads/prueba_mem.txt"});
        CHECK(contiene(out, "[OK] Se cargaron 3 proceso(s) desde 'workloads/prueba_mem.txt' (PID 1 a 3)."));
        CHECK(e.tabla.tamano() == 3 && e.llegadas.tamano() == 3 && e.cola.vacia());

        struct EsperadoMem {
            int pid;
            const char* nombre;
            int tam_kb;
            int paginas;
            std::size_t refs;
        };
        const EsperadoMem esp[] = {
            {1, "Job_Alpha", 40, 5, 6},
            {2, "Job_Beta",  24, 3, 4},
            {3, "Job_Gamma", 32, 4, 5},
        };
        for (const EsperadoMem& item : esp) {
            PCB p = pcb_de(e, item.pid);
            CHECK(p.nombre == item.nombre && p.estado == EstadoProceso::NEW);
            TablaPaginas tp;
            CHECK(e.memoria.obtener_snapshot_tabla(item.pid, tp));
            CHECK(tp.nombre_proceso == item.nombre);
            CHECK(tp.tam_kb == item.tam_kb);
            CHECK(tp.total_paginas == item.paginas);
            CHECK(tp.entradas.size() == static_cast<std::size_t>(item.paginas));
            CHECK(tp.secuencia_referencias.size() == item.refs);
        }
        std::cout << "OK comandoLoad prueba_mem.txt y memoria previa a start\n";
    }
    {
        Entorno e;
        std::string out1 = cargar(e, {"workloads/invalido_mem_1.txt"});
        CHECK(contiene(out1, "[ERROR]: Linea 3: Se esperaban 5 campos (NOMBRE, BURST_TIME, PRIORIDAD, ARRIVAL_TIME, TAM_KB) y hay 4."));
        CHECK(contiene(out1, "tiene 1 linea(s) invalida(s): no se cargo ningun proceso."));
        CHECK(e.tabla.tamano() == 0 && e.llegadas.tamano() == 0 && e.cola.vacia());
        TablaPaginas tp;
        CHECK(!e.memoria.obtener_snapshot_tabla(1, tp));

        std::string out2 = cargar(e, {"workloads/invalido_mem_2.txt"});
        CHECK(contiene(out2, "[ERROR]: Linea 3: TAM_KB debe estar entre 1 y 64."));
        CHECK(contiene(out2, "[ERROR]: Linea 4: TAM_KB debe estar entre 1 y 64."));
        CHECK(contiene(out2, "[ERROR]: Linea 5: TAM_KB debe ser un numero entero."));
        CHECK(contiene(out2, "tiene 3 linea(s) invalida(s): no se cargo ningun proceso."));
        CHECK(e.tabla.tamano() == 0 && e.llegadas.tamano() == 0 && e.cola.vacia());
        CHECK(!e.memoria.obtener_snapshot_tabla(1, tp));
        std::cout << "OK comandoLoad invalido_mem_1 y invalido_mem_2 atomicos\n";
    }
    {
        Entorno e;
        std::string outA = crear(e, {"Proc_A", "5", "32", "1"});
        CHECK(contiene(outA, "[OK] Proceso 'Proc_A' creado exitosamente con PID 1"));
        PCB pA = pcb_de(e, 1);
        CHECK(pA.nombre == "Proc_A" && pA.tiempo_rafaga == 5 && pA.prioridad == 1 && pA.estado == EstadoProceso::READY);
        TablaPaginas tpA;
        CHECK(e.memoria.obtener_snapshot_tabla(1, tpA));
        CHECK(tpA.tam_kb == 32 && tpA.total_paginas == 4 && tpA.secuencia_referencias.size() == 5);

        std::string outB = crear(e, {"Proc_B", "3", "16"});
        CHECK(contiene(outB, "[OK] Proceso 'Proc_B' creado exitosamente con PID 2"));
        PCB pB = pcb_de(e, 2);
        CHECK(pB.nombre == "Proc_B" && pB.tiempo_rafaga == 3 && pB.prioridad == 3 && pB.estado == EstadoProceso::READY);
        TablaPaginas tpB;
        CHECK(e.memoria.obtener_snapshot_tabla(2, tpB));
        CHECK(tpB.tam_kb == 16 && tpB.total_paginas == 2 && tpB.secuencia_referencias.size() == 3);

        Entorno r;
        CHECK(contiene(crear(r, {"Proc_A", "5"}), "[ERROR DE SINTAXIS]:"));
        CHECK(contiene(crear(r, {"Proc_A", "5"}), Mensajes::USO_CREATE));
        CHECK(contiene(crear(r, {"Proc_A", "5", "0"}), "[ERROR DE PARAMETRO]:"));
        CHECK(contiene(crear(r, {"Proc_A", "5", "-8"}), "[ERROR DE PARAMETRO]:"));
        CHECK(contiene(crear(r, {"Proc_A", "5", "abc"}), "[ERROR DE TIPO]:"));
        CHECK(contiene(crear(r, {"Proc_A", "5", "65"}), "[ERROR DE PARAMETRO]:"));
        CHECK(contiene(crear(r, {"Proc_A", "5", "32", "1", "extra"}), "[ERROR DE SINTAXIS]:"));
        CHECK(r.tabla.tamano() == 0 && r.cola.vacia() && r.gestor.ultimo_pid() == 0);
        TablaPaginas tpR;
        CHECK(!r.memoria.obtener_snapshot_tabla(1, tpR));
        std::cout << "OK comandoCreate con tam_kb y rechazos limpios\n";
    }
    {
        Entorno e;
        e.estado.set_velocidad(0);
        e.estado.set_politica(Politica::SRTF, 2);
        cargar(e, {"workloads/workload_test.txt"});
        CHECK(correr_hasta_el_final(e));
        std::vector<SegmentoGantt> g = e.gantt.segmentos();
        CHECK(formatearGantt(g) ==
              "DIAGRAMA DE GANTT (0 - 7 ticks):\n"
              "[0-1s: Job_A] -> [1-3s: Job_B] -> [3-4s: Job_C] -> [4-7s: Job_A]");
        CHECK(metricas(e, 1, 3, 7, 0));
        CHECK(metricas(e, 2, 0, 2, 0));
        CHECK(metricas(e, 3, 0, 1, 0));
        std::cout << "OK escenario 2 de punta a punta\n";
    }
    {
        Entorno e;
        e.estado.set_velocidad(0);
        e.estado.set_politica(Politica::RR, 2);
        cargar(e, {"workloads/hueco_idle.txt"});
        CHECK(correr_hasta_el_final(e));
        std::vector<SegmentoGantt> g = e.gantt.segmentos();
        CHECK(formatearGantt(g) == "DIAGRAMA DE GANTT (0 - 5 ticks):\n[0-3s: IDLE] -> [3-5s: X]");
        ResumenMetricas r = calcularResumen(e.tabla.listar(), g);
        CHECK(std::fabs(r.uso_cpu - 40.0) < 0.005);
        std::cout << "OK IDLE con hueco_idle.txt\n";
    }
    return 0;
}
