#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Compila el juego y crea "X-Men vs Street Fighter.app" (en build/mac/).
#
#   sh mac/build_mac.sh              con tus ROMs de rom/ (código del juego traducido: la más rápida)
#   sh mac/build_mac.sh --sin-rom    sin ROMs: la app no contiene nada del juego, se puede compartir
#   sh mac/build_mac.sh --universal  para Mac Intel y Apple Silicon a la vez (sin ella, solo para este Mac)
#   sh mac/build_mac.sh --limpiar    borra lo compilado y empieza de cero
#
# Solo necesita las Command Line Tools de Apple y CMake 3.28 o posterior; no usa Homebrew.
set -eu
cd "$(dirname "$0")/.."
RAIZ=$(pwd)
APP_NOMBRE="X-Men vs Street Fighter"
SDL=3.4.16
SDL_SHA256=7322236cd12090c3eb40b9728be4d49c76f66ad17d04369584d4ecad5cf77c68
MACOS_MIN=10.15

ROMS=1; UNIVERSAL=; LIMPIAR=
for opcion in "$@"; do
    case "$opcion" in
        --sin-rom) ROMS= ;;
        --universal) UNIVERSAL=1 ;;
        --limpiar) LIMPIAR=1 ;;
        *) echo "Opción desconocida: $opcion"; sed -n '3,10p' "$0"; exit 2 ;;
    esac
done
error() { echo "ERROR: $*" >&2; exit 1; }

# --- lo necesario ---
[ "$(uname -s)" = Darwin ] || error "este script es para macOS (el de Windows está en pc/)"
case "$RAIZ" in *" "*) error "la ruta de la carpeta tiene espacios: muévela, por ejemplo, a ~/xvsfpc" ;; esac
xcode-select -p >/dev/null 2>&1 || error "faltan las Command Line Tools. Instálalas con: xcode-select --install"
command -v cmake >/dev/null 2>&1 || PATH="$PATH:/Applications/CMake.app/Contents/bin"
export PATH
command -v cmake >/dev/null 2>&1 || error "falta CMake (https://cmake.org/download/)"
version=$(cmake --version | awk 'NR == 1 {print $3}')
echo "$version" | awk -F. '{exit !($1 > 3 || ($1 == 3 && $2 >= 28))}' || error "CMake $version es antiguo: hace falta 3.28 o posterior (https://cmake.org/download/)"
command -v python3 >/dev/null 2>&1 || error "falta python3 (viene con las Command Line Tools)"
if [ -n "$ROMS" ]; then
    ls rom/*.zip rom/*.7z rom/*.key rom/xvse.03f 2>/dev/null | grep -q . || error "pon xmvsf.zip y xmvsf.key en la carpeta rom/ (o usa --sin-rom)"
fi
[ -z "$LIMPIAR" ] || rm -rf build src/build src/work

if [ -n "$UNIVERSAL" ]; then ARQ="arm64;x86_64"; TIPO=universal; else ARQ=$(uname -m); TIPO=$ARQ; fi
NUCLEOS=$(sysctl -n hw.ncpu)
DEPS="$RAIZ/build/deps"
mkdir -p "$DEPS"

# --- SDL 3, dentro del programa (se descarga y compila solo la primera vez) ---
SDL_LISTO="$DEPS/sdl-$TIPO"
if [ ! -f "$SDL_LISTO/lib/cmake/SDL3/SDL3Config.cmake" ]; then
    echo "== SDL $SDL"
    if [ ! -d "$DEPS/SDL3-$SDL/src" ]; then
        curl -fL --progress-bar -o "$DEPS/sdl.tar.gz" "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL3-$SDL.tar.gz"
        echo "$SDL_SHA256  $DEPS/sdl.tar.gz" | shasum -a 256 -c - >/dev/null || error "la descarga de SDL está dañada: vuelve a intentarlo"
        tar -xzf "$DEPS/sdl.tar.gz" -C "$DEPS"
    fi
    cmake -S "$DEPS/SDL3-$SDL" -B "$DEPS/sdl-$TIPO-build" -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON \
        -DSDL_TEST_LIBRARY=OFF -DCMAKE_INSTALL_PREFIX="$SDL_LISTO" -DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOS_MIN "-DCMAKE_OSX_ARCHITECTURES=$ARQ" \
        > "$DEPS/sdl.log" 2>&1 && cmake --build "$DEPS/sdl-$TIPO-build" --parallel "$NUCLEOS" --target install >> "$DEPS/sdl.log" 2>&1 \
        || { tail -20 "$DEPS/sdl.log"; error "no se pudo compilar SDL (arriba)"; }
fi

# --- el juego ---
echo "== El juego (tarda varios minutos la primera vez)"
CARPETA=$TIPO${ROMS:+-roms}
SIN_ROM=; [ -n "$ROMS" ] || SIN_ROM="NO_ROM=1"
AJUSTES="-DCMAKE_PREFIX_PATH=$SDL_LISTO -DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOS_MIN '-DCMAKE_OSX_ARCHITECTURES=$ARQ'"
make -C src GAME=xmvsf ROM=../rom WORK="work/$CARPETA" B="build/$CARPETA" JOBS="$NUCLEOS" CMAKE_ARGS="$AJUSTES" $SIN_ROM port

# --- la app ---
APP="$RAIZ/build/mac/$APP_NOMBRE.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/licencias"
cp "src/build/$CARPETA/xmvsf" "$APP/Contents/MacOS/"
strip -x "$APP/Contents/MacOS/xmvsf"
cp mac/Info.plist "$APP/Contents/"
ICONO=mac/icon.icns
# (con tus ROMs, el icono sale de ellas; se queda en build/, que no se sube a Git)
if [ -n "$ROMS" ]; then
    mkdir -p build/icono
    if SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "src/build/$CARPETA/xmvsf" --rom rom --headless --make-icon build/icono/juego > build/icono/icono.log 2>&1; then
        ICONO=build/icono/juego.icns
    else
        echo "Aviso: tu ROM no es la que espera el icono; se usa el general."
    fi
fi
cp "$ICONO" "$APP/Contents/Resources/icon.icns"
cp README.md LICENSE THIRD_PARTY_NOTICES.md "$APP/Contents/Resources/licencias/"
cp "$DEPS/SDL3-$SDL/LICENSE.txt" "$APP/Contents/Resources/licencias/SDL3.txt"
cp "src/build/$CARPETA/_deps/faac-src/COPYING" "$APP/Contents/Resources/licencias/FAAC.txt"
cp "src/build/$CARPETA/_deps/libarchive-src/COPYING" "$APP/Contents/Resources/licencias/libarchive.txt"
if otool -L "$APP/Contents/MacOS/xmvsf" | grep -q '/opt/homebrew\|/usr/local'; then
    error "el programa usa una biblioteca de fuera de macOS: no funcionaría en otro Mac"
fi
codesign --force --deep -s - "$APP"

if [ -n "$ROMS" ]; then
    SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "$APP/Contents/MacOS/xmvsf" --rom rom --headless --frames 300 > build/mac/prueba.log 2>&1 \
        || { tail -5 build/mac/prueba.log; error "la app se compiló pero no arranca (arriba)"; }
fi
(cd build/mac && rm -f "$APP_NOMBRE.zip" && ditto -c -k --keepParent "$APP_NOMBRE.app" "$APP_NOMBRE.zip")
echo
echo "Lista: build/mac/$APP_NOMBRE.app"
if [ -n "$ROMS" ]; then echo "Lleva código traducido de tu ROM: es para ti. Para compartir, usa --sin-rom."; fi
echo "Para abrirla: open \"build/mac/$APP_NOMBRE.app\""
