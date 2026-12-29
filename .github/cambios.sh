#!/bin/sh
# Escribe lo que CAMBIOS.md dice de una versión: sh .github/cambios.sh 1.0.0   (falla si no dice nada)
# Cada punto en una sola línea: en la descripción de un release, GitHub respeta los saltos de línea del texto.
awk -v version="$1" '
    /^## / { dentro = ($2 == version); next }
    dentro && /^ +[^- ]/ { sub(/^ +/, " "); sub(/\n$/, "", texto) }
    dentro { texto = texto $0 "\n" }
    END { gsub(/^\n+|\n+$/, "", texto); if (texto == "") exit 1; print texto }
' "$(dirname "$0")/../CAMBIOS.md"
