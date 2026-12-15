/**
 * @file ConstantesMemoria.h
 * @brief Constantes fijas de arquitectura, politicas de reemplazo y calculo de paginas de la MMU.
 *
 * Invariantes de Fase II: 64 KB de RAM total, paginas/marcos de 8 KB (8 marcos fisicos)
 * y conjunto residente fijo de hasta 3 marcos simultaneos por PID.
 * Dependencias: ninguna.
 */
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
 * @brief Calcula el numero de paginas logicas requeridas para un proceso.
 *
 * Utiliza aritmetica entera exacta equivalente a ceil(tam_kb / 8.0) sin punto flotante.
 * No adquiere mutex.
 *
 * @param tam_kb Tamano solicitado del proceso en KB.
 * @return Cantidad de paginas logicas (>= 1 si tam_kb > 0), o 0 si tam_kb <= 0.
 */
constexpr int calcular_total_paginas(int tam_kb) {
    return (tam_kb <= 0) ? 0 : (tam_kb + TAM_PAGINA_KB - 1) / TAM_PAGINA_KB;
}

/** @brief Politica de reemplazo de paginas activa en la MMU. */
enum class PoliticaReemplazo { FIFO, LRU };

/**
 * @brief Convierte una PoliticaReemplazo a su representacion textual.
 *
 * No adquiere mutex.
 *
 * @param p Politica de reemplazo a convertir.
 * @return Cadena literal "FIFO", "LRU" o "DESCONOCIDA" si el valor esta fuera de rango.
 */
inline const char* nombrePoliticaReemplazo(PoliticaReemplazo p) {
    switch (p) {
        case PoliticaReemplazo::FIFO: return "FIFO";
        case PoliticaReemplazo::LRU:  return "LRU";
    }
    return "DESCONOCIDA";
}

#endif
