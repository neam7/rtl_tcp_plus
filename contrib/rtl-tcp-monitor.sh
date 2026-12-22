#!/bin/bash
# Keeps rtl_tcp (only reachable from this machine) and rtl_tcp_plus (the one the app connects to) running.
# If either one dies, both are stopped and started again after RETRY seconds.

RTL_TCP="/usr/local/bin/rtl_tcp"
RTL_TCP_PLUS="/usr/local/bin/rtl_tcp_plus"
LOG="/home/izafnat/rtl_tcp.log"
RTL_PORT=1234     # rtl_tcp, localhost only
PLUS_PORT=5555    # rtl_tcp_plus: connect DX Pocket here (Airspy tab)
RETRY=10

echo "[$(date)] Supervisor iniciado" >> "$LOG"

while true; do
    echo "[$(date)] Iniciando rtl_tcp y rtl_tcp_plus..." >> "$LOG"

    "$RTL_TCP" -a 127.0.0.1 -p "$RTL_PORT" >> "$LOG" 2>&1 &
    RTL_PID=$!
    sleep 2
    "$RTL_TCP_PLUS" -H 127.0.0.1 -P "$RTL_PORT" -p "$PLUS_PORT" >> "$LOG" 2>&1 &
    PLUS_PID=$!

    wait -n
    echo "[$(date)] Uno de los dos terminó; deteniendo ambos" >> "$LOG"
    kill "$RTL_PID" "$PLUS_PID" 2>/dev/null
    wait

    echo "[$(date)] Reiniciando en $RETRY segundos..." >> "$LOG"
    sleep "$RETRY"
done
