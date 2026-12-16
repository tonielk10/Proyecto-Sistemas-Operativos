# Simulador de kernel y gestor de procesos

Simulador de un kernel con gestor de procesos, planificador de CPU y gestor de memoria paginada (MMU), controlado desde una consola interactiva. Está escrito en C++17 con `pthreads`: un hilo atiende la consola (CLI) y otro hilo (el Motor) hace avanzar un reloj simulado tick a tick. Soporta las políticas Round Robin (`RR`) y Shortest Remaining Time First (`SRTF`), paginación en RAM de `64 KB` (`8` marcos de `8 KB`, cuota residente de `3` marcos por proceso) con políticas de reemplazo `FIFO` y `LRU`, diagrama de Gantt y métricas de CPU y memoria.

## Integrantes

Vanessa Banezca
Anabella Freites
José Quintero

## Profesor

Marcel Castro

## Requisitos

- `g++` con soporte de C++17 (o `clang++`: `make CXX=clang++`)
- `make`
- Sistema POSIX: Linux, WSL o macOS
- `valgrind` (opcional, solo para generar la evidencia de memoria y concurrencia)

## Compilación y ejecución

```bash
make            # compila la variante release en build/release/simulador
make GUI=1      # compila con interfaz grafica Dear ImGui (requiere libglfw3-dev y libgl1-mesa-dev)
make run        # compila (si hace falta) y ejecuta el simulador
make run GUI=1  # ejecuta la variante con interfaz grafica (comando 'gui' en la CLI)
make debug      # -g -O0           -> build/debug/simulador
make tsan       # ThreadSanitizer  -> build/tsan/simulador
make asan       # Address + UBSan  -> build/asan/simulador
make test       # compila y ejecuta todas las pruebas (release)
make test-tsan  # igual, con ThreadSanitizer
make clean      # borra build/
make help       # lista los targets
```

Cada variante usa su propio directorio dentro de `build/`. La compilación es incremental y funciona con `make -j`.

## Comandos

Los comandos distinguen mayúsculas de minúsculas. Una línea admite hasta 1024 caracteres y no puede contener caracteres de control.

| Sintaxis | Qué hace | Rangos y valores por defecto | Ejemplo |
|---|---|---|---|
| `create <nombre> <burst_time> <tam_kb> [prioridad]` | Crea un proceso, genera su tabla de páginas y lo deja listo | Nombre de 1 a 32 caracteres, sin espacios ni comas. Burst entero de 1 a 1 000 000. `tam_kb` entero de 1 a 64 KB. Prioridad 1-5 (1 = más alta), por defecto 3 | `create Proc_A 5 32 1` |
| `load <archivo>` | Carga procesos desde un archivo de trazas (todo o nada) | Ver [formato de trazas](#formato-de-load) | `load workloads/prueba_mem.txt` |
| `ps` | Lista todos los procesos con su estado | | `ps` |
| `pcb <PID>` | Muestra el bloque de control de un proceso | PID entero positivo | `pcb 1` |
| `set_sched <algoritmo> [quantum]` | Elige la política de planificación de CPU | `RR` o `SRTF`, en mayúsculas. Quantum entero 1-1000, por defecto 2 (solo aplica a `RR`; con `SRTF` se ignora) | `set_sched RR 3` |
| `set_speed <ms_por_tick>` | Duración real de cada tick | Entero de 50 a 5000 ms, por defecto 1000 | `set_speed 200` |
| `set_repl <FIFO\|LRU>` | Elige la política de reemplazo de páginas (en caliente) | `FIFO` o `LRU`, en mayúsculas. Por defecto `FIFO` | `set_repl LRU` |
| `mem` | Muestra el mapa físico de la RAM (`8` marcos de `8 KB`) | Indica política activa, `[FREE]` u ocupado `[PID X - Pag P]` y porcentaje de ocupación | `mem` |
| `pagetable <PID>` | Muestra la tabla de páginas y secuencia de referencias de un proceso | PID entero positivo | `pagetable 1` |
| `pagefaults` | Muestra el historial cronológico de hits/faults/reemplazos y el resumen de memoria | Sin argumentos | `pagefaults` |
| `start` | Inicia o reanuda la simulación | | `start` |
| `pause` | Pausa al terminar el tick actual | | `pause` |
| `gantt` | Muestra el diagrama de Gantt de lo ejecutado | | `gantt` |
| `stats` | Muestra espera, retorno y respuesta promedio y uso de CPU | | `stats` |
| `help` | Muestra la ayuda | | `help` |
| `exit` | Cierra el simulador | | `exit` |

La simulación arranca en pausa. Los errores se muestran con el prefijo `[ERROR DE SINTAXIS]`, `[ERROR DE TIPO]`, `[ERROR DE PARAMETRO]` o `[ERROR]`.

### Formato de `load`

Un proceso por línea, con cinco campos separados por comas:

```
# NOMBRE, BURST_TIME, PRIORIDAD, ARRIVAL_TIME, TAM_KB
Job_Alpha, 6, 1, 0, 40
Job_Beta, 4, 2, 1, 24
Job_Gamma, 5, 1, 2, 32
```

- Se ignoran las líneas vacías y las que empiezan por `#`; los espacios y tabs alrededor de los campos se recortan.
- `BURST_TIME` 1-1 000 000, `PRIORIDAD` 1-5, `ARRIVAL_TIME` 0-1 000 000, `TAM_KB` 1-64 (`total_paginas = ceil(TAM_KB / 8)`).
- `ARRIVAL_TIME` es **relativo al reloj actual**: la llegada real es `reloj + ARRIVAL_TIME`.
- La carga es atómica: si alguna línea es inválida se informan los errores (con su número de línea) y no se carga ningún proceso. Máximo 10 000 procesos y 10 MB por archivo.
- En [`workloads/`](workloads/) hay archivos de ejemplo, válidos e inválidos (como `workloads/prueba_mem.txt` y `workloads/workload_test.txt`); ver [`workloads/LEEME.md`](workloads/LEEME.md).

## Escenarios de Fase II (Gestión de Memoria Paginada)

Para reproducir automáticamente los dos escenarios completos de Fase II desde WSL/Linux después de compilar con `make`:

```bash
bash tests/escenario1_fase2.sh
bash tests/escenario2_fase2.sh
```

También se pueden reproducir a mano en `./build/release/simulador` escribiendo los comandos de cada escenario (la secuencia de referencias de página de cada proceso se genera de forma pseudoaleatoria al crearlo, por lo que las páginas concretas pueden variar entre corridas, manteniendo intactos totales y formato).

### Escenario 1 (Fase II): Round Robin (`quantum=2`) + `FIFO` + `pause` a mitad de corrida

Comandos: `set_sched RR 2`, `set_speed 50`, `create Proc_A 5 32 1`, `create Proc_B 3 16 2`, `pagetable 1`, `pagetable 2`, `start`, pausa a mitad (`pause`), `mem`, `pagetable 1`, reanudar (`start`), `mem`, `pagefaults`, `exit`.

Salida real observada (`docs/evidencia/escenario1_fase2.txt`):

```text
> [OK] Politica: RR (quantum=2)
> [OK] Velocidad: 50 ms/tick
> [OK] Proceso 'Proc_A' creado exitosamente con PID 1
> [OK] Proceso 'Proc_B' creado exitosamente con PID 2
> ==================================================
TABLA DE PAGINAS - Proceso: Proc_A (PID: 1)
Tamano: 32 KB | Total Paginas: 4 | Marcos: 0/3
Secuencia Generada (5 ticks): [0, 0, 3, 0, 2]
==================================================
Pag. Logica | Marco Fisico | Bit Presencia (P) | Info (Carga/Uso)
-----------------------------------------------------------------
0           | -            | 0                 | No cargada
1           | -            | 0                 | No cargada
2           | -            | 0                 | No cargada
3           | -            | 0                 | No cargada
==================================================
> ==================================================
TABLA DE PAGINAS - Proceso: Proc_B (PID: 2)
Tamano: 16 KB | Total Paginas: 2 | Marcos: 0/3
Secuencia Generada (3 ticks): [1, 1, 1]
==================================================
Pag. Logica | Marco Fisico | Bit Presencia (P) | Info (Carga/Uso)
-----------------------------------------------------------------
0           | -            | 0                 | No cargada
1           | -            | 0                 | No cargada
==================================================
> [OK] Simulacion iniciada.
> [OK] Simulacion en pausa (termina el tick actual).
> ==================================================
       MAPA DE MEMORIA PRINCIPAL (64 KB / 8 Marcos de 8 KB)
       Politica de Reemplazo: FIFO | Conjunto Residente: 3 marcos
==================================================
Marco 00 : [PID 1 - Pag 0]
Marco 01 : [PID 2 - Pag 1]
Marco 02 : [FREE]
Marco 03 : [FREE]
Marco 04 : [FREE]
Marco 05 : [FREE]
Marco 06 : [FREE]
Marco 07 : [FREE]
==================================================
Marcos Ocupados: 2 / 8 (25.00%)
> ==================================================
TABLA DE PAGINAS - Proceso: Proc_A (PID: 1)
Tamano: 32 KB | Total Paginas: 4 | Marcos: 1/3
Secuencia Generada (5 ticks): [0, 0, 3, 0, 2]
==================================================
Pag. Logica | Marco Fisico | Bit Presencia (P) | Info (Carga/Uso)
-----------------------------------------------------------------
0           | 0            | 1                 | Tick carga: 1
1           | -            | 0                 | No cargada
2           | -            | 0                 | No cargada
3           | -            | 0                 | No cargada
==================================================
> [OK] Simulacion iniciada.
> [INFO] Simulacion finalizada: no quedan procesos pendientes.
==================================================
       MAPA DE MEMORIA PRINCIPAL (64 KB / 8 Marcos de 8 KB)
       Politica de Reemplazo: FIFO | Conjunto Residente: 3 marcos
==================================================
Marco 00 : [FREE]
Marco 01 : [FREE]
Marco 02 : [FREE]
Marco 03 : [FREE]
Marco 04 : [FREE]
Marco 05 : [FREE]
Marco 06 : [FREE]
Marco 07 : [FREE]
==================================================
Marcos Ocupados: 0 / 8 (0.00%)
> [Tick 1] PID 1 (Proc_A) -> Ref Pag 0 : PAGE FAULT -> Asignado Marco 0
[Tick 2] PID 1 (Proc_A) -> Ref Pag 0 : PAGE HIT -> En Marco 0
[Tick 3] PID 2 (Proc_B) -> Ref Pag 1 : PAGE FAULT -> Asignado Marco 1
[Tick 4] PID 2 (Proc_B) -> Ref Pag 1 : PAGE HIT -> En Marco 1
[Tick 5] PID 1 (Proc_A) -> Ref Pag 3 : PAGE FAULT -> Asignado Marco 2
[Tick 6] PID 1 (Proc_A) -> Ref Pag 0 : PAGE HIT -> En Marco 0
[Tick 7] PID 2 (Proc_B) -> Ref Pag 1 : PAGE HIT -> En Marco 1
[Tick 8] PID 1 (Proc_A) -> Ref Pag 2 : PAGE FAULT -> Asignado Marco 1
RESUMEN DE MEMORIA:
Total Referencias : 8
Page Hits         : 4 (50.0%)
Page Faults       : 4 (50.0%)
Total Reemplazos  : 0
```

### Escenario 2 (Fase II): `LRU` + `SRTF` + `load workloads/prueba_mem.txt`

Comandos: `set_repl LRU`, `set_sched SRTF`, `set_speed 50`, `load workloads/prueba_mem.txt`, `start`, al terminar `mem`, `gantt`, `stats`, `pagefaults`, `exit`.

Salida real observada (`docs/evidencia/escenario2_fase2.txt`):

```text
> [OK] Politica de reemplazo: LRU
> [OK] Politica: SRTF
> [OK] Velocidad: 50 ms/tick
> [OK] Se cargaron 3 proceso(s) desde 'workloads/prueba_mem.txt' (PID 1 a 3).
[INFO] Usa 'start' para iniciar la simulacion.
> [OK] Simulacion iniciada.
> [INFO] Simulacion finalizada: no quedan procesos pendientes.
==================================================
       MAPA DE MEMORIA PRINCIPAL (64 KB / 8 Marcos de 8 KB)
       Politica de Reemplazo: LRU | Conjunto Residente: 3 marcos
==================================================
Marco 00 : [FREE]
Marco 01 : [FREE]
Marco 02 : [FREE]
Marco 03 : [FREE]
Marco 04 : [FREE]
Marco 05 : [FREE]
Marco 06 : [FREE]
Marco 07 : [FREE]
==================================================
Marcos Ocupados: 0 / 8 (0.00%)
> DIAGRAMA DE GANTT (0 - 15 ticks):
[0-1s: Job_Alpha] -> [1-5s: Job_Beta] -> [5-10s: Job_Alpha] -> [10-15s: Job_Gamma]
> ESTADISTICAS DEL SISTEMA:
- Procesos Finalizados        : 3 / 3
- Tiempo Promedio de Espera   : 4.00 ticks
- Tiempo Promedio de Retorno  : 9.00 ticks
- Tiempo Promedio de Respuesta: 2.67 ticks
- Uso de CPU                  : 100.0%
> [Tick 1] PID 1 (Job_Alpha) -> Ref Pag 3 : PAGE FAULT -> Asignado Marco 0
[Tick 2] PID 2 (Job_Beta) -> Ref Pag 1 : PAGE FAULT -> Asignado Marco 1
[Tick 3] PID 2 (Job_Beta) -> Ref Pag 0 : PAGE FAULT -> Asignado Marco 2
[Tick 4] PID 2 (Job_Beta) -> Ref Pag 0 : PAGE HIT -> En Marco 2
[Tick 5] PID 2 (Job_Beta) -> Ref Pag 2 : PAGE FAULT -> Asignado Marco 3
[Tick 6] PID 1 (Job_Alpha) -> Ref Pag 1 : PAGE FAULT -> Asignado Marco 1
[Tick 7] PID 1 (Job_Alpha) -> Ref Pag 4 : PAGE FAULT -> Asignado Marco 2
[Tick 8] PID 1 (Job_Alpha) -> Ref Pag 4 : PAGE HIT -> En Marco 2
[Tick 9] PID 1 (Job_Alpha) -> Ref Pag 0 : PAGE FAULT (Cuota llena) -> REEMPLAZO LRU: Sale Pag 3 (Marco 0), Entra Pag 0
[Tick 10] PID 1 (Job_Alpha) -> Ref Pag 0 : PAGE HIT -> En Marco 0
[Tick 11] PID 3 (Job_Gamma) -> Ref Pag 1 : PAGE FAULT -> Asignado Marco 0
[Tick 12] PID 3 (Job_Gamma) -> Ref Pag 0 : PAGE FAULT -> Asignado Marco 1
[Tick 13] PID 3 (Job_Gamma) -> Ref Pag 3 : PAGE FAULT -> Asignado Marco 2
[Tick 14] PID 3 (Job_Gamma) -> Ref Pag 2 : PAGE FAULT (Cuota llena) -> REEMPLAZO LRU: Sale Pag 1 (Marco 0), Entra Pag 2
[Tick 15] PID 3 (Job_Gamma) -> Ref Pag 1 : PAGE FAULT (Cuota llena) -> REEMPLAZO LRU: Sale Pag 0 (Marco 1), Entra Pag 1
RESUMEN DE MEMORIA:
Total Referencias : 15
Page Hits         : 3 (20.0%)
Page Faults       : 12 (80.0%)
Total Reemplazos  : 3
```

## Escenarios base de CPU (referencia de Fase I)

> Nota: Para ejecutar estos escenarios en el simulador actual, añade `<tam_kb>` (por ejemplo `16`) a cada `create` y usa archivos de 5 columnas en `load`.

### Escenario 1: Round Robin, quantum 2

Comandos: `set_sched RR 2`, `set_speed 50`, `create P1 5 16 2`, `create P2 3 16 1`, `create P3 2 16 3`, `ps`, `start`, y cuando termina (`[INFO] Simulación finalizada`), `ps`, `gantt`, `stats`, `exit`.

```
> [OK] Política: RR (quantum=2)
> [OK] Velocidad: 50 ms/tick
> [OK] Proceso 'P1' creado exitosamente con PID 1
> [OK] Proceso 'P2' creado exitosamente con PID 2
> [OK] Proceso 'P3' creado exitosamente con PID 3
> PID    NOMBRE         ESTADO       BURST RESTANTE    PRIORIDAD
------------------------------------------------------------
1      P1             READY        5s                2
2      P2             READY        3s                1
3      P3             READY        2s                3
> [OK] Simulación iniciada.
> [INFO] Simulación finalizada: no quedan procesos pendientes.
PID    NOMBRE         ESTADO       BURST RESTANTE    PRIORIDAD
------------------------------------------------------------
1      P1             TERMINATED   0s                2
2      P2             TERMINATED   0s                1
3      P3             TERMINATED   0s                3
> DIAGRAMA DE GANTT (0 - 10 ticks):
[0-2s: P1] -> [2-4s: P2] -> [4-6s: P3] -> [6-8s: P1] -> [8-9s: P2] -> [9-10s: P1]
> ESTADÍSTICAS DEL SISTEMA:
- Procesos Finalizados        : 3 / 3
- Tiempo Promedio de Espera   : 5.00 ticks
- Tiempo Promedio de Retorno  : 8.33 ticks
- Tiempo Promedio de Respuesta: 2.00 ticks
- Uso de CPU                  : 100.0%
```

El Gantt coincide con el esperado.

### Escenario 1, variante: pausa y cambio a SRTF

Igual hasta `start`; después `pause`, `ps`, `pcb 1`, `set_sched SRTF`, `start`, y al terminar `ps`, `gantt`, `stats`, `exit`. El punto exacto donde cae `pause` depende del tiempo real entre comandos; en esta ejecución la pausa cayó tras 7 ticks, con P3 terminado:

```
> [OK] Simulación iniciada.
> [OK] Simulación en pausa (termina el tick actual).
> PID    NOMBRE         ESTADO       BURST RESTANTE    PRIORIDAD
------------------------------------------------------------
1      P1             RUNNING      2s                2
2      P2             READY        1s                1
3      P3             TERMINATED   0s                3
> ==================================================
        CONTROL BLOCK DE PROCESO (PCB) - PID: 1
==================================================
Nombre del Proceso : P1
Estado Actual      : RUNNING
Prioridad          : 2
Tiempo de Llegada  : 0 ticks
Ráfaga Inicial     : 5 ticks
Ráfaga Restante    : 2 ticks
Tiempo de Espera   : 4 ticks
Tiempo de Retorno  : N/A (En ejecución)
Tiempo de Respuesta: 0 ticks
==================================================
> [OK] Política: SRTF
> [OK] Simulación iniciada.
> [INFO] Simulación finalizada: no quedan procesos pendientes.
PID    NOMBRE         ESTADO       BURST RESTANTE    PRIORIDAD
------------------------------------------------------------
1      P1             TERMINATED   0s                2
2      P2             TERMINATED   0s                1
3      P3             TERMINATED   0s                3
> DIAGRAMA DE GANTT (0 - 10 ticks):
[0-2s: P1] -> [2-4s: P2] -> [4-6s: P3] -> [6-7s: P1] -> [7-8s: P2] -> [8-10s: P1]
> ESTADÍSTICAS DEL SISTEMA:
- Procesos Finalizados        : 3 / 3
- Tiempo Promedio de Espera   : 4.67 ticks
- Tiempo Promedio de Retorno  : 8.00 ticks
- Tiempo Promedio de Respuesta: 2.00 ticks
- Uso de CPU                  : 100.0%
```

Hasta el tick 7 el Gantt es el de Round Robin; luego SRTF elige a P2 (le queda 1 tick) antes que a P1 (le quedan 2).

### Escenario 2: SRTF con llegadas

Comandos: `set_sched SRTF`, `set_speed 50`, `load workloads/workload_test.txt`, `ps`, `start`, y al terminar `ps`, `gantt`, `stats`, `exit`.

```
> [OK] Política: SRTF
> [OK] Velocidad: 50 ms/tick
> [OK] Se cargaron 3 proceso(s) desde 'workloads/workload_test.txt' (PID 1 a 3).
[INFO] Usa 'start' para iniciar la simulación.
> PID    NOMBRE         ESTADO       BURST RESTANTE    PRIORIDAD
------------------------------------------------------------
1      Job_A          NEW          4s                2
2      Job_B          NEW          2s                1
3      Job_C          NEW          1s                3
> [OK] Simulación iniciada.
> [INFO] Simulación finalizada: no quedan procesos pendientes.
PID    NOMBRE         ESTADO       BURST RESTANTE    PRIORIDAD
------------------------------------------------------------
1      Job_A          TERMINATED   0s                2
2      Job_B          TERMINATED   0s                1
3      Job_C          TERMINATED   0s                3
> DIAGRAMA DE GANTT (0 - 7 ticks):
[0-1s: Job_A] -> [1-3s: Job_B] -> [3-4s: Job_C] -> [4-7s: Job_A]
> ESTADÍSTICAS DEL SISTEMA:
- Procesos Finalizados        : 3 / 3
- Tiempo Promedio de Espera   : 1.00 ticks
- Tiempo Promedio de Retorno  : 3.33 ticks
- Tiempo Promedio de Respuesta: 0.00 ticks
- Uso de CPU                  : 100.0%
```

El Gantt coincide con el esperado. En ambos escenarios las salidas reales coinciden con las esperadas del enunciado.

## Estructura del repositorio

```
.
├── Makefile
├── include/          # headers (un módulo por header)
├── src/              # implementaciones; main.cpp es el único main del simulador
├── tests/            # test_*.cpp (cada uno con su main), entradas/ y esperado/ de la prueba de consola
├── workloads/        # trazas de ejemplo para `load`
└── scripts/          # generar_evidencia.sh
```

El bloque de control de proceso está en [`include/PCB.h`](include/PCB.h). La evidencia generada irá en `docs/evidencia/` (ver más abajo).

| Módulo | Responsabilidad |
|---|---|
| `PCB` | Datos de un proceso y validación de transiciones de estado (NEW, READY, RUNNING, TERMINATED) |
| `Cli` | Bucle de lectura, validación de la línea y despacho a la tabla de comandos |
| `Comandos` (`ComandoCreate`, `ComandoLoad`, `ComandoPs`, `ComandoExit`, `ComandosControl`, `ComandosReportes`, `ComandosMemoria`) | Un comando de la consola cada uno; `ComandosControl` agrupa start, pause, help, set_sched y set_speed; `ComandosReportes`, pcb, gantt y stats; `ComandosMemoria`, set_repl, mem, pagetable y pagefaults |
| `ConstantesMemoria` | Constantes fijas de arquitectura (`64 KB`, `8` marcos de `8 KB`, cuota `3`), cálculo entero de páginas y `PoliticaReemplazo` (`FIFO`/`LRU`) |
| `TablaPaginas` | Estructuras `MarcoFisico`, `EntradaPagina` y `TablaPaginas` desacopladas de `PCB` (vinculadas por PID) |
| `GestorMemoria` | Dueño único y thread-safe de los 8 marcos físicos, tablas de páginas por PID, generador de referencias e historial/resumen de memoria |
| `ContextoCli` | Referencias a las estructuras compartidas que reciben los comandos |
| `Mensajes` | Textos de error, ayuda y sintaxis (`USO_*`) |
| `Tokenizador`, `ParserEntero`, `ValidadorNombre` | Separar la línea, convertir enteros con rango y validar nombres |
| `Traza` | Parser puro de archivos de `load` (sin archivos ni hilos) |
| `GestorProcesos` | Crea procesos, asigna PIDs y centraliza los cambios de estado |
| `TablaProcesos` | Único lugar donde viven los PCB |
| `ColaListos` | Cola FIFO de PIDs en estado listo |
| `ListaLlegadas` | Procesos que aún no llegan, ordenados por llegada y PID |
| `EstadoSimulador` | Reloj, política, quantum, velocidad, pausa y apagado |
| `Motor` | Hilo que ejecuta los ticks y aplica la política |
| `PoliticaPlanificacion` | `RoundRobin` y `Srtf` como funciones puras de decisión |
| `RegistroGantt` | Segmentos del diagrama de Gantt |
| `Metricas` | Cálculo de espera, retorno, respuesta y uso de CPU |
| `Cerrojo`, `Salida` | Guard RAII de `pthread_mutex_t` y mutex de la salida a `std::cout` |

## Arquitectura de hilos y sincronización

Hay dos hilos: el **hilo CLI** (el principal) lee y ejecuta comandos, y el **hilo Motor** simula un tick por iteración. Se comunican únicamente a través de estructuras compartidas, cada una con su mutex (`pthread_mutex_t`, usado con el guard RAII `Cerrojo`).

- **Pausa sin busy-waiting:** `EstadoSimulador` tiene un mutex y una variable de condición; el Motor espera en `pthread_cond_wait` mientras la simulación está en pausa, dentro de un `while` para tolerar despertares espurios.
- **Nunca se duerme con un lock tomado:** el Motor duerme el tiempo de cada tick (en tramos de 20 ms, para poder apagarse rápido) sin ningún lock.
- **Sin locks anidados:** cada método de las estructuras toma un solo mutex y lo suelta al salir; el Motor coordina varias estructuras en pasos separados. Por eso no hay deadlock por orden de adquisición. La única excepción controlada es `mutex_salida`: el CLI lo mantiene mientras ejecuta un comando (puede tomar otros mutex dentro), y el Motor lo toma solo para imprimir y sin tener otro mutex.
- **Apagado:** `exit` termina el bucle del CLI; `main` llama a `Motor::detener_y_unir`, que pide el apagado, despierta al Motor y hace `pthread_join` antes de destruir los objetos.

| Dato compartido | Mutex que lo protege |
|---|---|
| Reloj, políticas (`RR`/`SRTF` y reemplazo `FIFO`/`LRU`), quantum, velocidad, pausa y apagado | mutex de `EstadoSimulador` (con su variable de condición) |
| PCB de todos los procesos | mutex de `TablaProcesos` |
| Cola de listos | mutex de `ColaListos` |
| Procesos pendientes de llegar | mutex de `ListaLlegadas` |
| Marcos físicos de RAM (`8`), tablas de páginas por PID, historial y resumen de memoria | `mutex_` de `GestorMemoria` (devuelve snapshots por copia; sin locks anidados) |
| Segmentos del Gantt | mutex de `RegistroGantt` |
| Contador de PID | mutex de `GestorProcesos` |
| Salida a `std::cout` desde ambos hilos | `mutex_salida` (`Salida.h`) |
| `pid_actual` y `quantum_usado` | ninguno: son locales del hilo Motor |

## Decisiones de diseño

- **Orden de un tick** (`Motor::bucle`): (1) pasan a la cola de listos los procesos con llegada ≤ reloj, antes de reencolar al desalojado; (2) se toma una foto del proceso actual y de la cola; (3) la política decide; (4) si cambia el proceso, el anterior vuelve a READY y entra al final de la cola conservando sus marcos en `GestorMemoria`; (5) acceso síncrono a la MMU (`GestorMemoria::acceder_pagina`) usando `reloj + 1` y la política de reemplazo activa; (6) el elegido consume un tick y, si llega a `0`, pasa a `TERMINATED` y tras soltar el lock de `TablaProcesos` libera sus marcos en `GestorMemoria::liberar_proceso`; (7) los procesos que esperan en la cola suman 1 de espera; (8) se registra el tick en el Gantt; (9) avanza el reloj; (10) se duerme `ms_por_tick`.
- **Métricas:** *WT* (espera) = ticks que el proceso pasó en la cola de listos. *TAT* (retorno) = tick de finalización − tiempo de llegada. *RT* (respuesta) = tick de la primera ejecución − tiempo de llegada. Los promedios se calculan solo sobre procesos terminados; el uso de CPU es ticks no ociosos / ticks totales del Gantt.
- **Desempates de SRTF:** menor tiempo restante; si empatan, el proceso actual; luego mayor prioridad (número menor); luego menor tiempo de llegada; por último menor PID. SRTF puede desalojar en cualquier tick.
- **Round Robin:** el proceso actual sigue mientras `quantum_usado < quantum`. Al agotarse el quantum, se elige el primero de la cola y el desalojado entra al final, detrás de los que llegaron en ese mismo tick. Si no hay nadie más en la cola, el actual continúa. Al cambiar de política se reinicia el quantum usado.
- **`ARRIVAL_TIME` en `load`:** es relativo al reloj en el momento de cargar (`reloj + ARRIVAL_TIME`), por lo que se puede cargar un archivo con la simulación ya en marcha.
- **IDLE:** si no hay proceso ejecutándose ni listo pero quedan llegadas pendientes, el tick se registra como `IDLE` en el Gantt (cuenta como CPU ociosa).
- **Pausa automática:** cuando no queda nada por ejecutar ni por llegar, el Motor pone la simulación en pausa e imprime `[INFO] Simulación finalizada: no quedan procesos pendientes.`; un nuevo `create` o `load` seguido de `start` la reanuda.
- **Carga atómica:** `load` valida el archivo completo antes de registrar procesos; ante cualquier error no se carga nada.
- **Nombres repetidos:** se permiten; la identidad de un proceso es su PID.

## Pruebas y evidencia

```bash
make test                     # 17 pruebas de tests/test_*.cpp (release) y tests/prueba_consola.sh
make test-tsan                # lo mismo con ThreadSanitizer
bash tests/escenario1_fase2.sh
bash tests/escenario2_fase2.sh
bash scripts/generar_evidencia.sh
```

`make test` ejecuta todas las pruebas sin detenerse en el primer fallo, imprime `OK <nombre>` o `FALLO <nombre>`, un resumen y termina con código distinto de 0 si alguna falló. `prueba_consola.sh` compila el simulador, ejecuta `tests/entradas/consola_basica.txt` y compara la salida con `tests/esperado/consola_basica.txt`. `scripts/generar_evidencia.sh` ejecuta `make test`, `make test-tsan`, los escenarios de Fase II, `simulador` bajo TSan y ASan+UBSan, y Valgrind (`memcheck` y `helgrind`), dejando los logs limpios y el resumen en [`docs/evidencia/RESUMEN.md`](docs/evidencia/RESUMEN.md).