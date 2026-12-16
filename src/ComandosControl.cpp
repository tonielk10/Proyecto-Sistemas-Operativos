// Comandos de control de la simulacion: start, pause, help, set_sched y set_speed.

#include "../include/Comandos.h"
#include "../include/InterfazGrafica.h"
#include "../include/Mensajes.h"
#include "../include/ParserEntero.h"
#include <iostream>
#include <string>

namespace {

bool sinParametros(const std::vector<std::string>& args, const std::string& uso) {
    if (args.empty()) return true;
    std::cout << Mensajes::errorSintaxis("Este comando no recibe parametros.", uso) << "\n";
    return false;
}

} // namespace

void comandoStart(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (!sinParametros(args, Mensajes::USO_START)) return;
    if (ctx.estado.esta_pausado()) {
        ctx.estado.iniciar();
        std::cout << Mensajes::mensajeOk("Simulacion iniciada.") << "\n";
    } else {
        std::cout << Mensajes::mensajeInfo("La simulacion ya esta en ejecucion.") << "\n";
    }
}

void comandoPause(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (!sinParametros(args, Mensajes::USO_PAUSE)) return;
    if (!ctx.estado.esta_pausado()) {
        ctx.estado.pausar();
        std::cout << Mensajes::mensajeOk("Simulacion en pausa (termina el tick actual).") << "\n";
    } else {
        std::cout << Mensajes::mensajeInfo("La simulacion ya esta en pausa.") << "\n";
    }
}

void comandoHelp(const std::vector<std::string>& args, ContextoCli&) {
    if (!sinParametros(args, Mensajes::USO_HELP)) return;
    using namespace Mensajes;
    std::cout << "COMANDOS DISPONIBLES (RAM: 64 KB = 8 marcos de 8 KB | Cuota: 3 marcos/proceso | Reemplazo inicial: FIFO):\n"
              << "\n" << USO_CREATE << "\n"
              << "    Crea un proceso y lo deja listo para ejecutar.\n"
              << "    tam_kb entero 1-64 (KB), prioridad 1-5 (1 = mas alta), por defecto 3. Ejemplo: create P1 5 32 2\n"
              << "\n" << USO_LOAD << "\n"
              << "    Carga procesos desde un archivo de lote (5 columnas: NOMBRE, BURST, PRIO, ARRIVAL, TAM_KB).\n"
              << "    Ejemplo: load prueba_mem.txt\n"
              << "\n" << USO_PS << "\n"
              << "    Lista todos los procesos con su estado.\n"
              << "\n" << USO_PCB << "\n"
              << "    Muestra el bloque de control de un proceso. Ejemplo: pcb 1\n"
              << "\n" << USO_SET_SCHED << "\n"
              << "    Elige la politica: RR (en mayusculas) o SRTF. Quantum entero 1-1000, por defecto 2\n"
              << "    (solo aplica a RR). Ejemplo: set_sched RR 3\n"
              << "\n" << USO_SET_SPEED << "\n"
              << "    Duracion de cada tick en milisegundos, de 50 a 5000, por defecto 1000.\n"
              << "    Ejemplo: set_speed 200\n"
              << "\n" << USO_SET_REPL << "\n"
              << "    Elige la politica de reemplazo de paginas: FIFO o LRU (en mayusculas), por defecto FIFO.\n"
              << "    Ejemplo: set_repl LRU\n"
              << "\n" << USO_MEM << "\n"
              << "    Muestra el mapa fisico de la RAM (8 marcos de 8 KB, FREE u ocupado por PID/pagina).\n"
              << "\n" << USO_PAGETABLE << "\n"
              << "    Muestra la tabla de paginas y la secuencia de referencias de un proceso. Ejemplo: pagetable 1\n"
              << "\n" << USO_PAGEFAULTS << "\n"
              << "    Muestra el historial cronologico de fallos/reemplazos de pagina y el resumen de memoria.\n"
              << "\n" << USO_START << "\n"
              << "    Inicia o reanuda la simulacion.\n"
              << "\n" << USO_PAUSE << "\n"
              << "    Pausa la simulacion al terminar el tick actual.\n"
              << "\n" << USO_GANTT << "\n"
              << "    Muestra el diagrama de Gantt de lo ejecutado hasta ahora.\n"
              << "\n" << USO_STATS << "\n"
              << "    Muestra espera, retorno y respuesta promedio, y uso de CPU.\n"
              << "\n" << USO_HELP << "\n"
              << "    Muestra esta ayuda.\n"
              << "\n" << USO_GUI << "\n"
              << "    Abre la interfaz grafica (requiere compilar con 'make GUI=1').\n"
              << "\n" << USO_EXIT << "\n"
              << "    Cierra el simulador.\n";
}

void comandoGui(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (!sinParametros(args, Mensajes::USO_GUI)) return;
#ifndef HABILITAR_GUI
    (void)ctx;
    std::cout << Mensajes::mensajeInfo("Interfaz grafica no habilitada. Compila con 'make GUI=1'.") << "\n";
#else
    if (!ctx.gui) {
        std::cout << Mensajes::errorGeneral("La interfaz grafica no esta inicializada.") << "\n";
        return;
    }
    if (ctx.gui->esta_abierta()) {
        std::cout << Mensajes::mensajeInfo("La ventana grafica ya esta abierta.") << "\n";
        return;
    }
    if (ctx.gui->abrir()) {
        std::cout << Mensajes::mensajeOk("Ventana grafica abierta.") << "\n";
    } else {
        std::cout << Mensajes::errorGeneral("No se pudo abrir la ventana grafica.") << "\n";
    }
#endif
}

void comandoSetSched(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (args.empty()) {
        std::cout << Mensajes::errorSintaxis("Parametros insuficientes.", Mensajes::USO_SET_SCHED) << "\n";
        return;
    }
    if (args.size() > 2) {
        std::cout << Mensajes::errorSintaxis("Demasiados parametros.", Mensajes::USO_SET_SCHED) << "\n";
        return;
    }
    const std::string& algoritmo = args[0];
    if (algoritmo != "RR" && algoritmo != "SRTF") {
        std::cout << Mensajes::errorParametro("Algoritmo no reconocido. Algoritmos validos: RR, SRTF.") << "\n";
        return;
    }
    long q = 2;
    bool hay_quantum = args.size() == 2;
    if (hay_quantum) {
        ResultadoParseo r = parsearEntero(args[1], 1, 1000, q);
        if (r == ResultadoParseo::NO_ENTERO) {
            std::cout << Mensajes::errorTipo("El quantum debe ser un numero entero.") << "\n";
            return;
        }
        if (r == ResultadoParseo::FUERA_DE_RANGO) {
            std::cout << Mensajes::errorParametro("El quantum debe estar entre 1 y 1000.") << "\n";
            return;
        }
    }
    if (algoritmo == "RR") {
        ctx.estado.set_politica(Politica::RR, static_cast<int>(q));
        std::cout << Mensajes::mensajeOk("Politica: RR (quantum=" + std::to_string(q) + ")") << "\n";
    } else {
        if (hay_quantum) std::cout << Mensajes::mensajeInfo("El quantum no aplica a SRTF y se ignora.") << "\n";
        ctx.estado.set_politica(Politica::SRTF, ctx.estado.leer_config().quantum);
        std::cout << Mensajes::mensajeOk("Politica: SRTF") << "\n";
    }
}

void comandoSetSpeed(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (args.empty()) {
        std::cout << Mensajes::errorSintaxis("Parametros insuficientes.", Mensajes::USO_SET_SPEED) << "\n";
        return;
    }
    if (args.size() > 1) {
        std::cout << Mensajes::errorSintaxis("Demasiados parametros.", Mensajes::USO_SET_SPEED) << "\n";
        return;
    }
    long ms = 0;
    ResultadoParseo r = parsearEntero(args[0], 50, 5000, ms);
    if (r == ResultadoParseo::NO_ENTERO) {
        std::cout << Mensajes::errorTipo("La velocidad debe ser un numero entero en milisegundos.") << "\n";
        return;
    }
    if (r == ResultadoParseo::FUERA_DE_RANGO) {
        std::cout << Mensajes::errorParametro("La velocidad debe estar entre 50 y 5000 ms.") << "\n";
        return;
    }
    ctx.estado.set_velocidad(static_cast<int>(ms));
    std::cout << Mensajes::mensajeOk("Velocidad: " + std::to_string(ms) + " ms/tick") << "\n";
}
