# Registro Ético y de Trazabilidad de IA

Este archivo documenta el uso de herramientas de IA durante el desarrollo del proyecto, registrando las decisiones técnicas y validaciones realizadas por el equipo.

---

## Fase II — Gestión de Memoria Paginada (MMU)

### Entrada 1 — Arranque de Fase II: limpieza, diseño de MMU y trazas de referencia (Issue #46)
- **Fecha:** 2026-12-13
- **Herramienta:** Antigravity (Neon / Hydrogen)
- **Rol:** Revisión de contratos de Fase I, limpieza de binarios `.exe` versionados, redacción de arquitectura MMU (`docs/DESIGN_FASE2.md`) y verificación de compilación/pruebas en WSL.
- **Prompt principal:** Preparar la rama `feature/46-arranque-fase2` desde `main`, eliminar ejecutables `.exe` versionados actualizando `.gitignore`, documentar las decisiones de arquitectura de la MMU (constantes, SRP, fórmula de páginas, orden por tick en `Motor::bucle`, cambio en caliente `FIFO <-> LRU`, RAM global llena, locking con `Cerrojo` y dos trazas de referencia FIFO/LRU) y validar el estado base en WSL (`make`, `make tsan`, `make asan`, `make test`).
- **Decisión/Corrección del equipo:**
  - Se mantuvo `include/PCB.h` y `src/PCB.cpp` intactos, desacoplando la MMU por `PID`.
  - Se fijó la fórmula oficial `(tam_kb + 7) / 8` frente a la errata de la Sección 5 del enunciado.
  - Se verificó manualmente la aritmética de las dos trazas de referencia (`[0, 1, 2, 0, 3]` y `[0, 1, 2, 0, 3, 4]`) para FIFO y LRU.
- **Validación:** Compilación limpia en WSL (`make`, `make tsan`, `make asan`) y ejecución de `make test` (12 pruebas unitarias C++ en verde; fallo conocido de Fase I en `tests/prueba_consola.sh` por codificación UTF-16 en `tests/esperado/consola_basica.txt`).
