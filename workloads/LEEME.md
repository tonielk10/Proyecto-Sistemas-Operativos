# Trazas de prueba

Uso: `load workloads/<archivo>`. `ARRIVAL_TIME` es relativo al reloj actual.

Formato por línea (5 columnas): `NOMBRE, BURST_TIME, PRIORIDAD, ARRIVAL_TIME, TAM_KB` (`TAM_KB` entero entre 1 y 64).

| Archivo | Qué prueba | Resultado esperado |
|---|---|---|
| `workload_test.txt` | Traza del enunciado (5 columnas) | Carga 3 procesos (PID 1 a 3), llegadas 0, 1 y 3 |
| `con_comentarios.txt` | Comentarios, líneas vacías, espacios y tabs | Igual que `workload_test.txt` |
| `prueba_mem.txt` | Carga de memoria Fase II (40, 24 y 32 KB) | Carga 3 procesos con 5, 3 y 4 páginas respectivamente |
| `invalido_1.txt` | Burst negativo, prioridad 9, solo 3 campos | Errores en línea 2 (BURST_TIME), 3 (PRIORIDAD) y 4 (campos); no se carga nada |
| `invalido_2.txt` | Texto en campo numérico, nombre con espacios | Errores en línea 2 (BURST_TIME) y 3 (nombre inválido); no se carga nada |
| `invalido_mem_1.txt` | Mezcla línea válida de 5 columnas y línea de 4 columnas | Error en línea 3 (5 campos esperados); no se carga nada |
| `invalido_mem_2.txt` | Errores de `TAM_KB` (`0`, `-8`, `abc`) | Errores en líneas 3, 4 y 5; no se carga nada |
| `vacio.txt` | Archivo de 0 bytes | Aviso "no contiene procesos" |
| `solo_comentarios.txt` | Solo comentarios y líneas vacías | Aviso "no contiene procesos" |
| `hueco_idle.txt` | Un proceso que llega en el tick 3 | Gantt con `[0-3s: IDLE]` antes del proceso |
