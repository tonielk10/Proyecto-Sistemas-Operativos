/**
 * @file ComandosMemoria.cpp
 * @brief Implementacion de los comandos CLI del subsistema de gestion de memoria (Fase II):
 *        set_repl, mem, pagetable y pagefaults.
 *
 * Invariantes: RAM de 64 KB (8 marcos de 8 KB), cuota de 3 marcos/PID, sin locks anidados
 * entre EstadoSimulador, TablaProcesos y GestorMemoria, y sin division por cero.
 * Concurrencia: invocados desde Cli::procesarLinea bajo mutex_salida (Salida.h).
 * Dependencias: Comandos.h, Mensajes.h, ConstantesMemoria.h, ParserEntero.h,
 *               <iomanip>, <iostream>, <sstream>, <string>
 */

#include "../include/Comandos.h"
#include "../include/ConstantesMemoria.h"
#include "../include/Mensajes.h"
#include "../include/ParserEntero.h"
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

std::string formatear_secuencia(const std::vector<int>& secuencia) {
    std::ostringstream oss;
    oss << "[";
    for (std::size_t i = 0; i < secuencia.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        oss << secuencia[i];
    }
    oss << "]";
    return oss.str();
}

} // namespace

/**
 * @brief Cambia en caliente la politica de reemplazo de paginas (FIFO o LRU).
 *
 * Valida aridad exacta (1 argumento) y coincidencia sensible a mayusculas.
 * Mutex: adquiere internamente el mutex de EstadoSimulador al actualizar la politica;
 * la salida se imprime bajo mutex_salida adquirido por el bucle del CLI.
 *
 * @param args Vector de argumentos; debe contener exactamente "FIFO" o "LRU".
 * @param ctx Contexto compartido del CLI (accede a ctx.estado).
 */
void comando_set_repl(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (args.empty()) {
        std::cout << Mensajes::errorSintaxis("Parametros insuficientes.", Mensajes::USO_SET_REPL) << "\n";
        return;
    }
    if (args.size() > 1) {
        std::cout << Mensajes::errorSintaxis("Demasiados parametros.", Mensajes::USO_SET_REPL) << "\n";
        return;
    }

    const std::string& algoritmo = args[0];
    if (algoritmo == "FIFO") {
        ctx.estado.set_politica_reemplazo(PoliticaReemplazo::FIFO);
        std::cout << Mensajes::mensajeOk("Politica de reemplazo: FIFO") << "\n";
        return;
    }
    if (algoritmo == "LRU") {
        ctx.estado.set_politica_reemplazo(PoliticaReemplazo::LRU);
        std::cout << Mensajes::mensajeOk("Politica de reemplazo: LRU") << "\n";
        return;
    }

    std::cout << Mensajes::errorParametro("Algoritmo no reconocido. Algoritmos validos: FIFO, LRU.") << "\n";
}

/**
 * @brief Muestra el mapa fisico de los 8 marcos de RAM (64 KB) y la politica activa.
 *
 * Invariantes: 64 KB totales, 8 marcos de 8 KB y cuota residente de 3 marcos/proceso.
 * Mutex: toma snapshots independientes de EstadoSimulador y GestorMemoria::mutex_
 * sin locks anidados; imprime bajo mutex_salida del CLI.
 *
 * @param args Vector de argumentos; debe estar vacio.
 * @param ctx Contexto compartido del CLI (accede a ctx.estado y ctx.memoria).
 */
void comando_mem(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (!args.empty()) {
        std::cout << Mensajes::errorSintaxis("Este comando no recibe parametros.", Mensajes::USO_MEM) << "\n";
        return;
    }

    const PoliticaReemplazo politica = ctx.estado.leer_politica_reemplazo();
    const SnapshotRam ram = ctx.memoria.obtener_snapshot_ram();

    const std::string borde(50, '=');
    std::ostringstream out;
    out << borde << "\n"
        << "       MAPA DE MEMORIA PRINCIPAL (" << MEM_TOTAL_KB << " KB / "
        << TOTAL_MARCOS << " Marcos de " << TAM_PAGINA_KB << " KB)\n"
        << "       Politica de Reemplazo: " << nombrePoliticaReemplazo(politica)
        << " | Conjunto Residente: " << MAX_MARCOS_POR_PROCESO << " marcos\n"
        << borde << "\n";

    for (const MarcoFisico& marco : ram.marcos) {
        out << "Marco " << std::setw(2) << std::setfill('0') << marco.id_marco
            << std::setfill(' ') << " : ";
        if (marco.ocupado) {
            out << "[PID " << marco.pid << " - Pag " << marco.pagina_logica << "]\n";
        } else {
            out << "[FREE]\n";
        }
    }

    out << borde << "\n"
        << "Marcos Ocupados: " << ram.marcos_ocupados << " / " << TOTAL_MARCOS
        << " (" << std::fixed << std::setprecision(2) << ram.porcentaje_ocupacion() << "%)\n";

    std::cout << out.str();
}

/**
 * @brief Muestra la tabla de paginas, secuencia de referencias y estado residente de un PID.
 *
 * Valida aridad (1 argumento) y PID entero positivo en [1, 2147483647].
 * Mutex: consulta snapshots separados de GestorMemoria::mutex_, TablaProcesos y
 * EstadoSimulador sin locks anidados; imprime bajo mutex_salida del CLI.
 *
 * @param args Vector de argumentos; debe contener un unico PID entero positivo.
 * @param ctx Contexto compartido del CLI (accede a ctx.memoria, ctx.tabla y ctx.estado).
 */
void comando_pagetable(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (args.empty()) {
        std::cout << Mensajes::errorSintaxis("Parametros insuficientes.", Mensajes::USO_PAGETABLE) << "\n";
        return;
    }
    if (args.size() > 1) {
        std::cout << Mensajes::errorSintaxis("Demasiados parametros.", Mensajes::USO_PAGETABLE) << "\n";
        return;
    }

    long pid_long = 0;
    if (parsearEntero(args[0], 1, 2147483647, pid_long) != ResultadoParseo::OK) {
        std::cout << Mensajes::errorTipo("El PID debe ser un numero entero positivo.") << "\n";
        return;
    }

    const int pid = static_cast<int>(pid_long);
    TablaPaginas tp;
    if (!ctx.memoria.obtener_snapshot_tabla(pid, tp)) {
        std::cout << Mensajes::errorGeneral("PID " + std::to_string(pid) + " no existe") << "\n";
        return;
    }

    PCB pcb(0, "", 0, 0, 0);
    const std::string nombre = ctx.tabla.obtener(pid, pcb) ? pcb.nombre : tp.nombre_proceso;
    const PoliticaReemplazo politica = ctx.estado.leer_politica_reemplazo();

    const std::string borde(50, '=');
    const std::string separador(65, '-');
    std::ostringstream out;
    out << borde << "\n"
        << "TABLA DE PAGINAS - Proceso: " << nombre << " (PID: " << tp.pid << ")\n"
        << "Tamano: " << tp.tam_kb << " KB | Total Paginas: " << tp.total_paginas
        << " | Marcos: " << tp.marcos_asignados << "/" << MAX_MARCOS_POR_PROCESO << "\n"
        << "Secuencia Generada (" << tp.secuencia_referencias.size() << " ticks): "
        << formatear_secuencia(tp.secuencia_referencias) << "\n"
        << borde << "\n"
        << "Pag. Logica | Marco Fisico | Bit Presencia (P) | Info (Carga/Uso)\n"
        << separador << "\n";

    for (const EntradaPagina& entrada : tp.entradas) {
        const std::string marco_str = entrada.presente ? std::to_string(entrada.marco_fisico) : "-";
        const std::string bit_str = entrada.presente ? "1" : "0";
        std::string info = "No cargada";
        if (entrada.presente) {
            info = (politica == PoliticaReemplazo::FIFO)
                       ? ("Tick carga: " + std::to_string(entrada.tick_carga))
                       : ("Ultimo uso: " + std::to_string(entrada.tick_ultimo_uso));
        }

        out << std::left
            << std::setw(11) << entrada.pagina_logica << " | "
            << std::setw(12) << marco_str << " | "
            << std::setw(17) << bit_str << " | "
            << info << "\n";
    }

    out << borde << "\n";
    std::cout << out.str();
}

/**
 * @brief Muestra el historial cronologico de accesos a pagina (hits, faults y reemplazos)
 *        y el bloque RESUMEN DE MEMORIA.
 *
 * Invariantes: Page Hits + Page Faults == Total Referencias y porcentajes a 1 decimal
 * sin division por cero cuando Total Referencias == 0.
 * Mutex: obtiene SnapshotHistorial bajo GestorMemoria::mutex_ (sin locks anidados)
 * e imprime bajo mutex_salida del CLI.
 *
 * @param args Vector de argumentos; debe estar vacio.
 * @param ctx Contexto compartido del CLI (accede a ctx.memoria).
 */
void comando_pagefaults(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (!args.empty()) {
        std::cout << Mensajes::errorSintaxis("Este comando no recibe parametros.", Mensajes::USO_PAGEFAULTS)
                  << "\n";
        return;
    }

    const SnapshotHistorial historial = ctx.memoria.obtener_snapshot_historial();
    std::ostringstream out;

    if (historial.eventos.empty()) {
        out << Mensajes::mensajeInfo("No hay eventos de memoria registrados.") << "\n";
    } else {
        for (const EventoMemoria& ev : historial.eventos) {
            out << "[Tick " << ev.tick << "] PID " << ev.pid << " (" << ev.nombre_proceso
                << ") -> Ref Pag " << ev.pagina_solicitada << " : ";

            switch (ev.tipo) {
                case TipoEventoMemoria::PAGE_HIT:
                    out << "PAGE HIT -> En Marco " << ev.marco_asignado;
                    break;
                case TipoEventoMemoria::PAGE_FAULT_ASIGNACION:
                    out << "PAGE FAULT -> Asignado Marco " << ev.marco_asignado;
                    break;
                case TipoEventoMemoria::PAGE_FAULT_REEMPLAZO:
                    out << "PAGE FAULT (Cuota llena) -> REEMPLAZO "
                        << nombrePoliticaReemplazo(ev.politica_usada)
                        << ": Sale Pag " << ev.pagina_victima
                        << " (Marco " << ev.marco_asignado << "), Entra Pag "
                        << ev.pagina_solicitada;
                    break;
                case TipoEventoMemoria::PAGE_FAULT_REEMPLAZO_GLOBAL:
                    // shortcut: reutiliza formato de reemplazo aclarando RAM llena si un futuro modo global emite este tipo
                    out << "PAGE FAULT (RAM llena) -> REEMPLAZO "
                        << nombrePoliticaReemplazo(ev.politica_usada)
                        << ": Sale Pag " << ev.pagina_victima
                        << " (Marco " << ev.marco_asignado << "), Entra Pag "
                        << ev.pagina_solicitada;
                    break;
                case TipoEventoMemoria::PAGE_FAULT_SIN_MARCO:
                    out << "PAGE FAULT -> Sin marco disponible";
                    break;
            }
            out << "\n";
        }
    }

    const ResumenMemoria& r = historial.resumen;
    out << "RESUMEN DE MEMORIA:\n"
        << std::left << std::fixed << std::setprecision(1)
        << std::setw(18) << "Total Referencias" << ": " << r.total_referencias << "\n"
        << std::setw(18) << "Page Hits" << ": " << r.total_hits
        << " (" << r.porcentaje_hits() << "%)\n"
        << std::setw(18) << "Page Faults" << ": " << r.total_faults
        << " (" << r.porcentaje_faults() << "%)\n"
        << std::setw(18) << "Total Reemplazos" << ": " << r.total_reemplazos << "\n";

    std::cout << out.str();
}
