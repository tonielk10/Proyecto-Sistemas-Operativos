#!/usr/bin/env bash
# Prueba automatizada del Escenario 1 de Fase II (FIFO + RR q=2 + pause a mitad + pagefaults).
set -u

cd "$(dirname "$0")/.." || exit 1

BIN="/tmp/simulador_escenario1_$$"
SALIDA="/tmp/salida_escenario1_$$.txt"
trap 'rm -f "$BIN" "$SALIDA"' EXIT

g++ -std=c++17 -Wall -Wextra -pthread -O2 -I. -Iinclude src/*.cpp -o "$BIN" || {
    echo "Error de compilacion en escenario1_fase2.sh"
    exit 1
}

esp() { sleep "$1"; }
cmd() { printf '%s\n' "$1"; esp "${2:-0.05}"; }

{
    cmd "set_sched RR 2" 0.05
    cmd "set_speed 50" 0.05
    cmd "create Proc_A 5 32 1" 0.05
    cmd "create Proc_B 3 16 2" 0.05
    cmd "pagetable 1" 0.05
    cmd "pagetable 2" 0.05
    cmd "start" 0.15
    cmd "pause" 0.15
    cmd "mem" 0.05
    cmd "pagetable 1" 0.05
    cmd "start" 0.7
    cmd "mem" 0.05
    cmd "pagefaults" 0.05
    cmd "exit" 0
} | "$BIN" > "$SALIDA" 2>&1
RC=$?

cat "$SALIDA"

if [ "$RC" -ne 0 ]; then
    echo "FALLO escenario1_fase2: codigo de salida $RC"
    exit 1
fi

fallo=0
verificar() {
    if ! grep -Eq -- "$1" "$SALIDA"; then
        echo "FALLO escenario1_fase2: falta '$2'"
        fallo=1
    fi
}

verificar '^(> )?\[OK\] Politica: RR \(quantum=2\)$' "set_sched RR 2"
verificar "^(> )?\[OK\] Proceso 'Proc_A' creado exitosamente con PID 1$" "create Proc_A"
verificar "^(> )?\[OK\] Proceso 'Proc_B' creado exitosamente con PID 2$" "create Proc_B"
verificar 'Marcos: 0/3' "pagetable inicial en 0/3"
verificar '^(> )?\[OK\] Simulacion en pausa' "pause a mitad de corrida"
verificar '\[PID [12] - Pag [0-9]+\]' "mem con marcos ocupados en pausa"
verificar 'Simulacion finalizada: no quedan procesos pendientes\.' "finalizacion"
verificar '^RESUMEN DE MEMORIA:$' "bloque RESUMEN DE MEMORIA"
verificar '^Total Referencias : 8$' "Total Referencias : 8"

# Verificar que el ultimo mapa de memoria muestra los 8 marcos [FREE] y 0 / 8 (0.00%)
ULTIMO_MEM=$(awk '/MAPA DE MEMORIA PRINCIPAL/{buf=""} {buf=buf $0 "\n"} END{printf "%s", buf}' "$SALIDA")
LIBRES=$(printf '%s\n' "$ULTIMO_MEM" | grep -c '\[FREE\]')
if [ "$LIBRES" -ne 8 ] || ! printf '%s\n' "$ULTIMO_MEM" | grep -q 'Marcos Ocupados: 0 / 8 (0.00%)'; then
    echo "FALLO escenario1_fase2: el mapa final no tiene 8 marcos [FREE] (encontrados: $LIBRES)"
    fallo=1
fi

if [ "$fallo" -ne 0 ]; then
    exit 1
fi

echo "OK escenario1_fase2"
exit 0
