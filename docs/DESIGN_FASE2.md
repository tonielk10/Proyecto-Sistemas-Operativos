# Diseño de Arquitectura — Fase II: Gestión de Memoria Paginada (MMU)

Este documento define las decisiones de arquitectura, contratos de concurrencia y trazas de referencia deterministas para la **Fase II** del simulador de kernel (`Proyecto-Sistemas-Operativos`), manteniendo intacta la base de Fase I (`src/`, `include/`, `tests/`).

---

## 1. Constantes fijas de arquitectura

| Parámetro | Valor fijo | Observaciones |
|---|---|---|
| Memoria física total (RAM) | `64 KB` | Espacio físico total simulado |
| Tamaño de página / marco | `8 KB` | Unidad mínima de asignación |
| Cantidad de marcos físicos | `8` (`0..7`) | `64 KB / 8 KB = 8` marcos |
| Conjunto residente fijo | `3` marcos por proceso | Máximo de marcos simultáneos por `PID` |
| Política de reemplazo inicial | `FIFO` | Configurable en caliente a `LRU` (`FIFO <-> LRU`) |

---

## 2. Desacoplamiento estricto (Principio de Responsabilidad Única)

- **`include/PCB.h` y `src/PCB.cpp` no se modifican:** El bloque de control de proceso (`PCB`, `EstadoProceso`, `tiempo_rafaga`, `tiempo_restante`, etc.) permanece exclusivamente responsable de la planificación y métricas de CPU de Fase I.
- **Módulos propios para la MMU:** Las nuevas entidades (`MarcoFisico`, `EntradaPagina`, `TablaPaginas`, `RegistroMemoria`, `GestorMemoria`) viven en sus propios headers/implementaciones y se vinculan con cada proceso **exclusivamente mediante `PID`**.
- **Política en `EstadoSimulador`:** La política de reemplazo activa (`FIFO` o `LRU`) se almacena en `EstadoSimulador` junto al resto de la configuración global del simulador y se expone en `ConfigTick` para lectura atómica por tick.

---

## 3. Aclaración de fórmula de páginas

> [!NOTE]
> **Errata del enunciado (Sección 5 vs. Sección 4.2):** La tabla de ejemplo de la Sección 5 del enunciado menciona *"8 páginas con bit de presencia en 0"*. Se adopta oficialmente la fórmula de la **Sección 4.2**:
>
> $$\text{total\_paginas} = \lceil \text{tam\_kb} / 8.0 \rceil$$

En implementación C++ se utiliza aritmética entera exacta sin punto flotante:

```cpp
int total_paginas = (tam_kb + 7) / 8;
```

Ejemplos:
- `tam_kb = 24` -> `(24 + 7) / 8 = 3` páginas (`0..2`)
- `tam_kb = 32` -> `(32 + 7) / 8 = 4` páginas (`0..3`)
- `tam_kb = 40` -> `(40 + 7) / 8 = 5` páginas (`0..4`)

---

## 4. Orden exacto dentro de cada tick en `Motor::bucle`

Sin crear un tercer hilo, el acceso a la MMU se realiza de forma **síncrona** desde `Motor::bucle` en cada tick activo:

1. **Admitir llegadas:** `llegadas_.extraer_hasta(reloj)` -> `gestor_.pasar_a_listo(pid)` (antes de reencolar al desalojado).
2. **Foto de actual y cola:** `tabla_.obtener(pid_actual, pcb)` y `cola_.listar()` -> `tabla_.obtener(pid, pcb)`.
   - Si no hay proceso actual ni listos: si `llegadas_.hay_pendientes()`, registrar `IDLE` en `gantt_`, `estado_.avanzar_reloj()` y `dormir_ms(cfg.ms_por_tick)` (**los ticks `IDLE` no consultan la MMU**); si no hay pendientes, pausar y notificar fin.
3. **Decisión de política (`RR` / `SRTF`):** `politica.elegir(...)` selecciona `elegido`.
4. **Cambio de contexto (preservando marcos):** Si `elegido != pid_actual`, el proceso saliente pasa a `READY` y vuelve a `cola_`, **conservando sus marcos asignados en `GestorMemoria`**; el entrante pasa a `RUNNING` y registra `tiempo_respuesta` si aplica.
5. **Acceso síncrono a la MMU:** Antes de decrementar `tiempo_restante`, se calcula el índice de referencia de página del tick actual:
   ```cpp
   int indice = pcb.tiempo_rafaga - pcb.tiempo_restante; // burst_inicial - burst_restante
   ```
   Se consulta `GestorMemoria` con `(pid_actual, pagina_referenciada, reloj, cfg.politica_memoria)`.
6. **Consumir 1 tick de ráfaga:** En `tabla_.actualizar(pid_actual, ...)`, se decrementa `tiempo_restante` y se incrementa `quantum_usado`.
7. **Finalización y liberación inmediata:** Si `tiempo_restante == 0`, se marca `EstadoProceso::TERMINATED` y se calcula `tiempo_retorno = (reloj + 1) - p.tiempo_llegada`. **Inmediatamente después de soltar el mutex de `TablaProcesos`** (sin locks anidados), se invoca a `GestorMemoria` para liberar todos los marcos del `PID`.
8. **Espera de listos:** Se incrementa `tiempo_espera` de los procesos en `cola_.listar()`.
9. **Registro en Gantt y avance de reloj:** `gantt_.registrar_tick(reloj, pid_actual, nombre)` y `estado_.avanzar_reloj()`.
10. **Espera fuera de todo mutex:** `dormir_ms(cfg.ms_por_tick)` sin ningún lock tomado.

---

## 5. Convención de numeración de ticks

Internamente `EstadoSimulador::clock_ticks_` inicia en `0`. Para que la salida de usuario sea consistente con la ejecución real:
- Los reportes `pagetable` y `pagefaults` muestran **`clock_ticks + 1`**, de modo que el primer tick ejecutado corresponde a **`[Tick 1]`**.

---

## 6. Cambio en caliente `FIFO <-> LRU`

Cada `EntradaPagina` almacena ambos metadatos temporales:
- `tick_carga`: tick en que la página fue cargada al marco físico (usado por `FIFO`).
- `tick_ultimo_uso`: tick del último acceso exitoso (usado por `LRU`).

En **todo acceso** a una página (tanto **Hit** como **Fault**), se actualiza `tick_ultimo_uso = tick_actual`. De esta manera, si el usuario cambia la política en caliente (`FIFO <-> LRU`) durante la simulación, los contadores ya están consistentes y no se requieren migraciones ni reinicios.

---

## 7. Caso borde de RAM global llena

La RAM física tiene `8` marcos (`0..7`) y cada proceso puede tener hasta `3` marcos. Si existen **3 o más procesos activos simultáneamente**, puede ocurrir que los `8` marcos globales estén ocupados mientras el proceso en ejecución tiene `< 3` marcos asignados:

- **Caso A (el proceso actual tiene `>= 1` marco propio):** Se aplica reemplazo local sobre sus propios marcos según la política activa (`FIFO` por menor `tick_carga`, `LRU` por menor `tick_ultimo_uso`).
- **Caso B (el proceso actual tiene `0` marcos propios y los `8` marcos globales están ocupados por otros procesos):** Se selecciona una **víctima global determinista** entre los marcos ocupados por procesos que **no** están en ejecución en este tick (eligiendo según `FIFO` o `LRU`, y desempatando por menor índice de marco físico `0..7`). Se actualiza la `EntradaPagina` del proceso víctima a `presente = false` (`P = 0`), `marco = -1`, se registra el evento de reemplazo en `RegistroMemoria` y se asigna ese marco al proceso actual.

Esto garantiza ejecución determinista, sin `crash`, sin corrupción de tablas y respetando el límite global de `8` marcos.

---

## 8. Salida de `pagetable <PID>` en `TERMINATED`

Cuando un proceso alcanza `EstadoProceso::TERMINATED`:
- Todos sus marcos físicos han sido liberados inmediatamente en `GestorMemoria`.
- `pagetable <PID>` muestra:
  - Todas sus páginas con bit de presencia **`P = 0`** y marco **`-`**.
  - Contador de marcos asignados en **`0/3`**.
  - La **secuencia de referencias generada** conservada intacta para inspección post-mortem.

---

## 9. Disciplina de locking de `GestorMemoria`

- `GestorMemoria` posee un **único `pthread_mutex_t`**, adquirido exclusivamente mediante el guard RAII `Cerrojo` (`include/Cerrojo.h`).
- **Sin locks anidados:** `GestorMemoria` nunca adquiere ni llama métodos de `TablaProcesos`, `EstadoSimulador`, `ColaListos`, `ListaLlegadas` ni `RegistroGantt` mientras mantiene su mutex (y viceversa).
- **Snapshots por copia:** Toda consulta desde el hilo CLI (`pagetable`, `pagefaults`, estado de marcos) devuelve estructuras por copia bajo `Cerrojo`.
- **Nunca dormir con lock:** `Motor::bucle` libera cualquier lock antes de `dormir_ms(...)`.

---

## 10. Trazas de referencia deterministas (calculadas a mano)

Convención de columnas:
- **Tick:** `clock_ticks + 1` (`1..N`).
- **Ref:** Página referenciada.
- **Resultado:** `Hit` o `Fault`.
- **Marco:** Marco físico asignado (`M0`, `M1`, `M2`).
- **Víctima:** Página expulsada (o `-` si no hubo reemplazo).
- **Marcos `[M0, M1, M2]`:** Contenido de los 3 marcos residentes del proceso al finalizar el tick.

### Traza 1: Proceso de `32 KB` (4 páginas `0..3`), `3` marcos, 5 ticks
**Secuencia de referencias:** `[0, 1, 2, 0, 3]`

#### Traza 1A — Política `FIFO`
| Tick | Ref | Resultado | Marco | Víctima | Marcos `[M0, M1, M2]` |
|---:|---:|---|---|---|---|
| 1 | 0 | Fault | M0 | - | `[0, -, -]` |
| 2 | 1 | Fault | M1 | - | `[0, 1, -]` |
| 3 | 2 | Fault | M2 | - | `[0, 1, 2]` |
| 4 | 0 | Hit | M0 | - | `[0, 1, 2]` |
| 5 | 3 | Fault | M0 | Pág 0 | `[3, 1, 2]` |

- **Totales FIFO (Traza 1):** `1` Hit, `4` Faults, `1` Reemplazo. (En T5 se expulsa Pág 0 por ser la más antigua en carga: `tick_carga = 1`).

#### Traza 1B — Política `LRU`
| Tick | Ref | Resultado | Marco | Víctima | Marcos `[M0, M1, M2]` |
|---:|---:|---|---|---|---|
| 1 | 0 | Fault | M0 | - | `[0, -, -]` |
| 2 | 1 | Fault | M1 | - | `[0, 1, -]` |
| 3 | 2 | Fault | M2 | - | `[0, 1, 2]` |
| 4 | 0 | Hit | M0 | - | `[0, 1, 2]` |
| 5 | 3 | Fault | M1 | Pág 1 | `[0, 3, 2]` |

- **Totales LRU (Traza 1):** `1` Hit, `4` Faults, `1` Reemplazo. (En T4 Pág 0 actualiza `tick_ultimo_uso = 4`; en T5 la menos recientemente usada es Pág 1 con `tick_ultimo_uso = 2`).

---

### Traza 2: Proceso de `40 KB` (5 páginas `0..4`), `3` marcos, 6 ticks
**Secuencia de referencias:** `[0, 1, 2, 0, 3, 4]`

#### Traza 2A — Política `FIFO`
| Tick | Ref | Resultado | Marco | Víctima | Marcos `[M0, M1, M2]` |
|---:|---:|---|---|---|---|
| 1 | 0 | Fault | M0 | - | `[0, -, -]` |
| 2 | 1 | Fault | M1 | - | `[0, 1, -]` |
| 3 | 2 | Fault | M2 | - | `[0, 1, 2]` |
| 4 | 0 | Hit | M0 | - | `[0, 1, 2]` |
| 5 | 3 | Fault | M0 | Pág 0 | `[3, 1, 2]` |
| 6 | 4 | Fault | M1 | Pág 1 | `[3, 4, 2]` |

- **Totales FIFO (Traza 2):** `1` Hit, `5` Faults, `2` Reemplazos. Estado final: `{3, 4, 2}`.

#### Traza 2B — Política `LRU`
| Tick | Ref | Resultado | Marco | Víctima | Marcos `[M0, M1, M2]` |
|---:|---:|---|---|---|---|
| 1 | 0 | Fault | M0 | - | `[0, -, -]` |
| 2 | 1 | Fault | M1 | - | `[0, 1, -]` |
| 3 | 2 | Fault | M2 | - | `[0, 1, 2]` |
| 4 | 0 | Hit | M0 | - | `[0, 1, 2]` |
| 5 | 3 | Fault | M1 | Pág 1 | `[0, 3, 2]` |
| 6 | 4 | Fault | M2 | Pág 2 | `[0, 3, 4]` |

- **Totales LRU (Traza 2):** `1` Hit, `5` Faults, `2` Reemplazos. Estado final: `{0, 3, 4}`.
