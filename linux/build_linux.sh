#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Compila la versión de Linux y la deja en build/linux/, con un .tar.gz al lado.
#
#   sh linux/build_linux.sh              con tus ROMs de rom/ (código del juego traducido: la más rápida)
#   sh linux/build_linux.sh --sin-rom    sin ROMs: no contiene nada del juego, se puede compartir
#   sh linux/build_linux.sh --paquetes   instala antes lo necesario (Ubuntu y Debian; pide tu contraseña)
#   sh linux/build_linux.sh --limpiar    borra lo compilado y empieza de cero
#
# SDL 3 va dentro del programa: para jugar solo hacen falta las bibliotecas normales de un escritorio Linux.
set -eu
cd "$(dirname "$0")/.."
RAIZ=$(pwd)
NOMBRE="X-Men vs Street Fighter"
JUEGO=xmvsf
SDL=3.4.16
SDL_SHA256=7322236cd12090c3eb40b9728be4d49c76f66ad17d04369584d4ecad5cf77c68
PAQUETES="g++ make cmake ninja-build python3 curl unzip pkg-config zlib1g-dev
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev libxfixes-dev libxkbcommon-dev
    libwayland-dev wayland-protocols libdecor-0-dev libegl-dev libgl-dev
    libpulse-dev libasound2-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev"

ROMS=1; INSTALAR=; LIMPIAR=
for opcion in "$@"; do
    case "$opcion" in
        --sin-rom) ROMS= ;;
        --paquetes) INSTALAR=1 ;;
        --limpiar) LIMPIAR=1 ;;
        *) echo "Opción desconocida: $opcion"; sed -n '5,8p' "$0"; exit 2 ;;
    esac
done
error() { echo "ERROR: $*" >&2; exit 1; }

# --- lo necesario ---
[ "$(uname -s)" = Linux ] || error "este script es para Linux (el de Mac está en mac/ y el de Windows en pc/)"
case "$RAIZ" in *" "*) error "la ruta de la carpeta tiene espacios: muévela, por ejemplo, a ~/xvsfpc" ;; esac
if [ -n "$INSTALAR" ]; then
    command -v apt-get >/dev/null 2>&1 || error "--paquetes solo sirve en Ubuntu y Debian: mira en el README lo que hay que instalar"
    sudo apt-get update
    # shellcheck disable=SC2086
    sudo apt-get install -y --no-install-recommends $PAQUETES
fi
for orden in c++ make cmake python3 curl pkg-config; do
    command -v "$orden" >/dev/null 2>&1 || error "falta $orden (en Ubuntu y Debian: sh linux/build_linux.sh --paquetes)"
done
version=$(cmake --version | awk 'NR == 1 {print $3}')
echo "$version" | awk -F. '{exit !($1 > 3 || ($1 == 3 && $2 >= 28))}' || error "CMake $version es antiguo: hace falta 3.28 o posterior (https://cmake.org/download/)"
if [ -n "$ROMS" ]; then
    ls rom/*.zip rom/*.7z rom/*.key rom/xvse.03f 2>/dev/null | grep -q . || error "pon xmvsf.zip y xmvsf.key en la carpeta rom/ (o usa --sin-rom)"
fi
[ -z "$LIMPIAR" ] || rm -rf build/linux build/deps src/build src/work

TIPO=linux-$(uname -m)
NUCLEOS=$(getconf _NPROCESSORS_ONLN)
DEPS="$RAIZ/build/deps"
mkdir -p "$DEPS"

# --- SDL 3, dentro del programa (se descarga y compila solo la primera vez) ---
SDL_LISTO="$DEPS/sdl-$TIPO"
if [ ! -f "$SDL_LISTO/lib/cmake/SDL3/SDL3Config.cmake" ]; then
    # (sin una de estas, SDL se compilaría igual, pero sin ventana, sin sonido o sin poder elegir la ROM)
    for modulo in x11 xext xrandr xcursor xi wayland-client xkbcommon egl alsa libpulse libudev dbus-1; do
        pkg-config --exists "$modulo" || error "falta la biblioteca de desarrollo «$modulo» (en Ubuntu y Debian: sh linux/build_linux.sh --paquetes)"
    done
    echo "== SDL $SDL"
    if [ ! -d "$DEPS/SDL3-$SDL/src" ]; then
        curl -fL --progress-bar -o "$DEPS/sdl.tar.gz" "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL3-$SDL.tar.gz"
        echo "$SDL_SHA256  $DEPS/sdl.tar.gz" | sha256sum -c - >/dev/null || error "la descarga de SDL está dañada: vuelve a intentarlo"
        tar -xzf "$DEPS/sdl.tar.gz" -C "$DEPS"
    fi
    cmake -S "$DEPS/SDL3-$SDL" -B "$DEPS/sdl-$TIPO-build" -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON \
        -DSDL_TEST_LIBRARY=OFF -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_PREFIX="$SDL_LISTO" \
        > "$DEPS/sdl.log" 2>&1 && cmake --build "$DEPS/sdl-$TIPO-build" --parallel "$NUCLEOS" --target install >> "$DEPS/sdl.log" 2>&1 \
        || { tail -20 "$DEPS/sdl.log"; error "no se pudo compilar SDL (arriba)"; }
fi

# --- el juego ---
echo "== El juego (tarda varios minutos la primera vez)"
CARPETA=$TIPO${ROMS:+-roms}
SIN_ROM=; [ -n "$ROMS" ] || SIN_ROM="NO_ROM=1"
AJUSTES="-DCMAKE_PREFIX_PATH=$SDL_LISTO '-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc'"
make -C src GAME="$JUEGO" ROM=../rom WORK="work/$CARPETA" B="build/$CARPETA" JOBS="$NUCLEOS" CMAKE_ARGS="$AJUSTES" $SIN_ROM port

# --- la carpeta del juego ---
SALIDA="$RAIZ/build/linux/$NOMBRE"
rm -rf "$SALIDA"
mkdir -p "$SALIDA/licencias"
cp "src/build/$CARPETA/$JUEGO" "$SALIDA/$NOMBRE"
strip "$SALIDA/$NOMBRE"
ICONO=linux/icon.png
# (con tus ROMs, el icono sale de ellas; se queda en build/, que no se sube a Git)
if [ -n "$ROMS" ]; then
    mkdir -p build/icono
    if SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "src/build/$CARPETA/$JUEGO" --rom rom --headless --make-icon build/icono/juego > build/icono/icono.log 2>&1; then
        ICONO=build/icono/juego.png
    else
        echo "Aviso: tu ROM no es la que espera el icono; se usa el general."
    fi
fi
cp "$ICONO" "$SALIDA/icon.png"
cp linux/acceso-directo.sh linux/LEEME.txt "$SALIDA/"
chmod +x "$SALIDA/$NOMBRE" "$SALIDA/acceso-directo.sh"
cp README.md LICENSE THIRD_PARTY_NOTICES.md "$SALIDA/licencias/"
cp "$DEPS/SDL3-$SDL/LICENSE.txt" "$SALIDA/licencias/SDL3.txt"
cp "src/build/$CARPETA/_deps/faac-src/COPYING" "$SALIDA/licencias/FAAC.txt"
cp "src/build/$CARPETA/_deps/libarchive-src/COPYING" "$SALIDA/licencias/libarchive.txt"
if ldd "$SALIDA/$NOMBRE" | grep -q 'not found\|libSDL3\|libstdc++'; then
    ldd "$SALIDA/$NOMBRE"; error "el programa usa una biblioteca que otro Linux puede no tener (arriba)"
fi

if [ -n "$ROMS" ]; then
    SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "$SALIDA/$NOMBRE" --rom rom --headless --frames 300 > build/linux/prueba.log 2>&1 \
        || { tail -5 build/linux/prueba.log; error "se compiló pero no arranca (arriba)"; }
fi
rm -f "build/linux/$NOMBRE.tar.gz"
tar -czf "build/linux/$NOMBRE.tar.gz" -C build/linux "$NOMBRE"
echo
echo "Lista: build/linux/$NOMBRE/ (y el .tar.gz al lado)"
if [ -n "$ROMS" ]; then echo "Lleva código traducido de tu ROM: es para ti. Para compartir, usa --sin-rom."; fi
