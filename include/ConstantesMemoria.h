// ConstantesMemoria.h - Constantes de arquitectura, politicas de reemplazo y calculo de paginas de la MMU.
// Dependencias: ninguna.
#ifndef CONSTANTES_MEMORIA_H
#define CONSTANTES_MEMORIA_H

// --- Constantes fijas de arquitectura (Fase II) ---
constexpr int MEM_TOTAL_KB = 64;
constexpr int TAM_PAGINA_KB = 8;
constexpr int TOTAL_MARCOS = MEM_TOTAL_KB / TAM_PAGINA_KB;
constexpr int MAX_MARCOS_POR_PROCESO = 3;
constexpr int TAM_KB_MIN = 1;
constexpr int TAM_KB_MAX = MEM_TOTAL_KB;

/**
 * Calcula el numero de paginas logicas requeridas para un tamano en KB
 * usando aritmetica entera exacta equivalente a ceil(tam_kb / 8.0).
 * Devuelve 0 si tam_kb <= 0.
 */
constexpr int calcular_total_paginas(int tam_kb) {
    return (tam_kb <= 0) ? 0 : (tam_kb + TAM_PAGINA_KB - 1) / TAM_PAGINA_KB;
}

/** Politica de reemplazo de paginas activa en la MMU. */
enum class PoliticaReemplazo { FIFO, LRU };

/** Convierte una PoliticaReemplazo a su representacion textual ("FIFO" o "LRU"). */
inline const char* nombrePoliticaReemplazo(PoliticaReemplazo p) {
    switch (p) {
        case PoliticaReemplazo::FIFO: return "FIFO";
        case PoliticaReemplazo::LRU:  return "LRU";
    }
    return "DESCONOCIDA";
}

#endif
