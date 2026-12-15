#!/usr/bin/env bash
# Prueba automatizada del Escenario 2 de Fase II (LRU + SRTF + prueba_mem.txt + mem/gantt/stats/pagefaults).
set -u

cd "$(dirname "$0")/.." || exit 1

BIN="/tmp/simulador_escenario2_$$"
SALIDA="/tmp/salida_escenario2_$$.txt"
trap 'rm -f "$BIN" "$SALIDA"' EXIT

g++ -std=c++17 -Wall -Wextra -pthread -O2 -I. -Iinclude src/*.cpp -o "$BIN" || {
    echo "Error de compilacion en escenario2_fase2.sh"
    exit 1
}

esp() { sleep "$1"; }
cmd() { printf '%s\n' "$1"; esp "${2:-0.05}"; }

{
    cmd "set_repl LRU" 0.05
    cmd "set_sched SRTF" 0.05
    cmd "set_speed 50" 0.05
    cmd "load workloads/prueba_mem.txt" 0.05
    cmd "start" 1.2
    cmd "mem" 0.05
    cmd "gantt" 0.05
    cmd "stats" 0.05
    cmd "pagefaults" 0.05
    cmd "exit" 0
} | "$BIN" > "$SALIDA" 2>&1
RC=$?

cat "$SALIDA"

if [ "$RC" -ne 0 ]; then
    echo "FALLO escenario2_fase2: codigo de salida $RC"
    exit 1
fi

fallo=0
verificar() {
    if ! grep -Eq -- "$1" "$SALIDA"; then
        echo "FALLO escenario2_fase2: falta '$2'"
        fallo=1
    fi
}

verificar '^(> )?\[OK\] Politica de reemplazo: LRU$' "set_repl LRU"
verificar '^(> )?\[OK\] Politica: SRTF$' "set_sched SRTF"
verificar "Se cargaron 3 proceso\\(s\\) desde 'workloads/prueba_mem\\.txt' \\(PID 1 a 3\\)\\." "load prueba_mem.txt"
verificar 'Simulacion finalizada: no quedan procesos pendientes\.' "finalizacion"
verificar 'Politica de Reemplazo: LRU' "politica LRU en mem"
verificar 'Marcos Ocupados: 0 / 8 \(0\.00%\)' "RAM liberada 0/8"
verificar '^(> )?DIAGRAMA DE GANTT \(0 - 15 ticks\):$' "gantt de 15 ticks"
verificar '^- Procesos Finalizados        : 3 / 3$' "stats 3 / 3"
verificar '^RESUMEN DE MEMORIA:$' "bloque RESUMEN DE MEMORIA"
verificar '^Total Referencias : 15$' "Total Referencias : 15"

LIBRES=$(grep -c '\[FREE\]' "$SALIDA")
if [ "$LIBRES" -ne 8 ]; then
    echo "FALLO escenario2_fase2: se esperaban 8 marcos [FREE] en mem final (encontrados: $LIBRES)"
    fallo=1
fi

if [ "$fallo" -ne 0 ]; then
    exit 1
fi

echo "OK escenario2_fase2"
exit 0
