# Evidencia de concurrencia y memoria

- Generado: 2026-12-15 18:35:02
- Commit: `aa2b9e1`
- Compilador: g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0
- Valgrind: valgrind-3.26.0
- Reportes totales: 0
- Fallos totales: 0

| Herramienta | Entrada | Resultado | Reportes | Fecha | Commit | Log |
|---|---|---|---|---|---|---|
| make test | - | OK | 0 sanitizer, 0 pruebas FALLO | 2026-12-15 18:35:02 | aa2b9e1 | `tests_normal.txt` |
| make test-tsan | - | OK | 0 sanitizer, 0 pruebas FALLO | 2026-12-15 18:35:02 | aa2b9e1 | `tests_tsan.txt` |
| Escenario 1 Fase II | escenario1_fase2.sh | OK | 0 sanitizer, 0 pruebas FALLO | 2026-12-15 18:35:02 | aa2b9e1 | `escenario1_fase2.txt` |
| Escenario 2 Fase II | escenario2_fase2.sh | OK | 0 sanitizer, 0 pruebas FALLO | 2026-12-15 18:35:02 | aa2b9e1 | `escenario2_fase2.txt` |
| TSan (simulador) | escenario1 | OK | 0 TSan | 2026-12-15 18:35:02 | aa2b9e1 | `sim_tsan_escenario1.txt` |
| ASan+UBSan (simulador) | escenario1 | OK | 0 ASan/LSan, 0 UBSan | 2026-12-15 18:35:02 | aa2b9e1 | `sim_asan_escenario1.txt` |
| TSan (simulador) | escenario2 | OK | 0 TSan | 2026-12-15 18:35:02 | aa2b9e1 | `sim_tsan_escenario2.txt` |
| ASan+UBSan (simulador) | escenario2 | OK | 0 ASan/LSan, 0 UBSan | 2026-12-15 18:35:02 | aa2b9e1 | `sim_asan_escenario2.txt` |
| TSan (simulador) | invalidos | OK | 0 TSan | 2026-12-15 18:35:02 | aa2b9e1 | `sim_tsan_invalidos.txt` |
| ASan+UBSan (simulador) | invalidos | OK | 0 ASan/LSan, 0 UBSan | 2026-12-15 18:35:02 | aa2b9e1 | `sim_asan_invalidos.txt` |
| Valgrind memcheck | escenario1 | OK | 0 errores, heap liberado: si | 2026-12-15 18:35:02 | aa2b9e1 | `valgrind_escenario1.txt` |
| Helgrind | escenario1 | OK | 0 errores | 2026-12-15 18:35:02 | aa2b9e1 | `helgrind_escenario1.txt` |
| Valgrind memcheck | escenario2 | OK | 0 errores, heap liberado: si | 2026-12-15 18:35:02 | aa2b9e1 | `valgrind_escenario2.txt` |
| Helgrind | escenario2 | OK | 0 errores | 2026-12-15 18:35:02 | aa2b9e1 | `helgrind_escenario2.txt` |

Los reportes marcados como `suppressed` por Valgrind/Helgrind no se cuentan.
