#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Compila la versión de Windows x64 y deja el programa y sus DLL en build/pc/. Se ejecuta en MSYS2 (UCRT64);
# pc/build_windows.bat lo hace solo.
#
#   bash pc/build_windows.sh              con tus ROMs de rom/ (código del juego traducido: la más rápida)
#   bash pc/build_windows.sh --sin-rom    sin ROMs: no contiene nada del juego, se puede compartir
#   bash pc/build_windows.sh --limpiar    borra lo compilado y empieza de cero
set -eu
cd "$(dirname "$0")/.."
RAIZ=$(pwd)
ROMS=1
error() { echo "ERROR: $*" >&2; exit 1; }
[ "${MSYSTEM:-}" = UCRT64 ] || error "abre la terminal 'MSYS2 UCRT64' (o usa pc/build_windows.bat)"
case "$RAIZ" in *" "*) error "la ruta de la carpeta tiene espacios: muévela, por ejemplo, a C:\\xvsfpc" ;; esac
for opcion in "$@"; do
    case "$opcion" in
        --sin-rom) ROMS= ;;
        --limpiar) rm -rf build/pc src/build src/work ;;
        *) echo "Opción desconocida: $opcion"; sed -n '6,8p' "$0"; exit 2 ;;
    esac
done
if [ -n "$ROMS" ]; then
    ls rom/*.zip rom/*.7z rom/*.key rom/xvse.03f 2>/dev/null | grep -q . || error "pon xmvsf.zip y xmvsf.key en la carpeta rom/ (o usa --sin-rom)"
fi

P=mingw-w64-ucrt-x86_64
pacman -S --needed --noconfirm make zip $P-gcc $P-cmake $P-ninja $P-python $P-sdl3 $P-zlib
command -v python3 >/dev/null || error "falta python3 en MSYS2"

echo "== El juego (tarda varios minutos la primera vez)"
CARPETA=windows${ROMS:+-roms}
SIN_ROM=; [ -n "$ROMS" ] || SIN_ROM="NO_ROM=1"
make -C src GAME=xmvsf ROM=../rom WORK="work/$CARPETA" B="build/$CARPETA" GENERATOR=Ninja $SIN_ROM port
# (con tus ROMs, el icono sale de ellas; se queda en build/, que no se sube a Git)
if [ -n "$ROMS" ]; then
    mkdir -p build/icono
    if SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "src/build/$CARPETA/xmvsf.exe" --rom rom --headless --make-icon build/icono/juego > build/icono/icono.log 2>&1; then
        cmake "src/build/$CARPETA" "-DROM_ICON=$(cygpath -m "$RAIZ/build/icono/juego.ico")" > /dev/null
        cmake --build "src/build/$CARPETA" --target xmvsf
    else
        echo "Aviso: tu ROM no es la que espera el icono; se usa el general."
    fi
fi

NOMBRE="X-Men vs Street Fighter"
SALIDA="$RAIZ/build/pc/$NOMBRE"
rm -rf "$SALIDA"
mkdir -p "$SALIDA/licencias"
cp "src/build/$CARPETA/xmvsf.exe" "$SALIDA/$NOMBRE.exe"
strip "$SALIDA/$NOMBRE.exe"
# (las DLL de MSYS2 que usa, y las que usan ellas; las de Windows ya están en cada PC)
ldd "$SALIDA/$NOMBRE.exe" | awk '$3 ~ /^\/ucrt64\// {print $3}' | sort -u | while read -r dll; do cp "$dll" "$SALIDA/"; done
[ -f "$SALIDA/SDL3.dll" ] || error "no se encontró SDL3.dll"
cp README.md LICENSE THIRD_PARTY_NOTICES.md "$SALIDA/licencias/"
cp "src/build/$CARPETA/_deps/faac-src/COPYING" "$SALIDA/licencias/FAAC.txt"
cp "src/build/$CARPETA/_deps/libarchive-src/COPYING" "$SALIDA/licencias/libarchive.txt"
for paquete in sdl3 zlib gcc-libs libwinpthread; do
    if [ -d "/ucrt64/share/licenses/$paquete" ]; then cp -R "/ucrt64/share/licenses/$paquete" "$SALIDA/licencias/"; fi
done
if [ -n "$ROMS" ]; then
    SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "$SALIDA/$NOMBRE.exe" --rom rom --headless --frames 300 > build/pc/prueba.log 2>&1 \
        || { tail -5 build/pc/prueba.log; error "se compiló pero no arranca (arriba)"; }
fi
(cd build/pc && rm -f "$NOMBRE.zip" && zip -qr "$NOMBRE.zip" "$NOMBRE")
echo
echo "Lista: build/pc/$NOMBRE/$NOMBRE.exe (y el .zip al lado)"
if [ -n "$ROMS" ]; then echo "Lleva código traducido de tu ROM: es para ti. Para compartir, usa --sin-rom."; fi
