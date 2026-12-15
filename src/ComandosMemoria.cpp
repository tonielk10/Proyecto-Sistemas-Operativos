// ComandosMemoria.cpp - Comandos CLI del subsistema de gestion de memoria (Fase II).
// Dependencias: Comandos.h, Mensajes.h, ConstantesMemoria.h, <iostream>, <string>

#include "../include/Comandos.h"
#include "../include/ConstantesMemoria.h"
#include "../include/Mensajes.h"
#include <iostream>
#include <string>

/**
 * Cambia la politica de reemplazo de paginas en EstadoSimulador (FIFO o LRU).
 * Valida aridad exacta (1 argumento) y coincidencia sensible a mayusculas.
 */
void comando_set_repl(const std::vector<std::string>& args, ContextoCli& ctx) {
    if (args.empty()) {
        std::cout << Mensajes::errorSintaxis("Parámetros insuficientes.", Mensajes::USO_SET_REPL) << "\n";
        return;
    }
    if (args.size() > 1) {
        std::cout << Mensajes::errorSintaxis("Demasiados parámetros.", Mensajes::USO_SET_REPL) << "\n";
        return;
    }

    const std::string& algoritmo = args[0];
    if (algoritmo == "FIFO") {
        ctx.estado.set_politica_reemplazo(PoliticaReemplazo::FIFO);
        std::cout << Mensajes::mensajeOk("Política de reemplazo: FIFO") << "\n";
        return;
    }
    if (algoritmo == "LRU") {
        ctx.estado.set_politica_reemplazo(PoliticaReemplazo::LRU);
        std::cout << Mensajes::mensajeOk("Política de reemplazo: LRU") << "\n";
        return;
    }

    std::cout << Mensajes::errorParametro("Algoritmo no reconocido. Algoritmos válidos: FIFO, LRU.") << "\n";
}
