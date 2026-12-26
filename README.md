# X-Men vs. Street Fighter PC

Port no oficial para **Mac**, **Windows** y **Linux** de *X-Men vs. Street Fighter* de arcade (Capcom, 1996, placa CPS-2), con menús
de consola. Es una versión modificada de **[cps2recomp](https://github.com/tmcleroy/cps2recomp), de Tommy McLeroy**: todo
el trabajo de recompilar el juego y hacerlo funcionar en un PC es suyo y de quienes colaboran en ese proyecto
([créditos](#créditos)).

**Este proyecto no incluye el juego.** Necesitas tu propia copia de la ROM y no se ofrece ayuda para conseguirla.

**[Descargar para Mac, Windows o Linux](https://github.com/enmanueleperezart/xvsfpc-port/releases/latest)**, sin compilar nada. Ahí mismo dice qué archivos pide y cómo se abre.

## Qué añade esta versión

- **Menús de consola** al estilo de los ports de Dreamcast, con la letra y los sonidos del propio juego: Arcade, Versus,
  Training, Color Edit y Option. El primer START mete la moneda y muestra el título; el segundo abre el menú.
- **Pausa** con menú propio dentro de la pelea.
- **Color Edit**: edita los colores de cada personaje y guárdalos; se usan en las peleas.
- **Transparencias reales** en las sombras y en lo que el juego dibujaba con mallas de puntos.
- **Una sola app**, sin lanzador: la primera vez pide la ROM y la recuerda.

El resto de funciones de cps2recomp (entrenamiento avanzado, guardado de partidas, pantalla ancha, filtros...) sigue en
el menú técnico, con la tecla **Esc**.

## Lo que necesitas

| Archivo | Qué es |
| --- | --- |
| `xmvsf.zip` | El juego, versión **Europe 961004** |
| `xmvsf.key` | Su clave de 20 bytes (puede venir ya dentro del zip) |

## Las carpetas

```
mac/    crea la app de Mac        (build_mac.sh, icono, Info.plist)
pc/     crea la versión Windows   (build_windows.bat, build_windows.sh, icono)
linux/  crea la versión Linux     (build_linux.sh, icono, acceso directo)
rom/    aquí van tus ROMs para compilar (nunca se suben a Git)
src/    el código
build/  el resultado (aparece al compilar)
```

Pon la carpeta en una ruta **sin espacios**, como `~/xvsfpc` o `C:\xvsfpc`.

## Versión Mac

Necesitas macOS 10.15 o posterior, las Command Line Tools de Apple (`xcode-select --install`) y
[CMake](https://cmake.org/download/) 3.28 o posterior. No hace falta Homebrew: SDL se descarga y se compila solo.

```sh
cd ~/xvsfpc
cp ~/Downloads/xmvsf.zip ~/Downloads/xmvsf.key rom/
sh mac/build_mac.sh
open "build/mac/X-Men vs Street Fighter.app"
```

Puedes arrastrar la app a Aplicaciones. La primera vez que se abre pide los dos archivos de la ROM: elígelos a la vez.

| Opción | Para qué |
| --- | --- |
| `--sin-rom` | Compila sin usar tus ROMs. La app no contiene nada del juego: es la que se puede compartir |
| `--universal` | Una app para Mac Intel y Apple Silicon a la vez |
| `--limpiar` | Borra lo compilado y empieza de cero |

La app no está firmada por un desarrollador registrado. En otro Mac, la primera vez hay que permitirla en Ajustes del
Sistema → Privacidad y seguridad → **Abrir igualmente** (o con clic derecho → Abrir en versiones antiguas de macOS).

## Versión Windows

Necesitas Windows 10 u 11 de 64 bits y [MSYS2](https://www.msys2.org) instalado en `C:\msys64`.

1. Copia `xmvsf.zip` y `xmvsf.key` en `rom\`.
2. Haz doble clic en `pc\build_windows.bat`. Instala el compilador la primera vez y luego crea el juego.
3. El resultado queda en `build\pc\X-Men vs Street Fighter\`, con un `.zip` al lado. Guarda juntos el `.exe` y sus `.dll`.

Para la versión que se puede compartir, desde una consola: `pc\build_windows.bat --sin-rom`.

## Versión Linux

Para PC de 64 bits con un escritorio normal (X11 o Wayland). En Ubuntu 24.04, Debian 13 o posteriores, `--paquetes` instala lo
necesario:

```sh
cd ~/xvsfpc
cp ~/Downloads/xmvsf.zip ~/Downloads/xmvsf.key rom/
sh linux/build_linux.sh --paquetes
"build/linux/X-Men vs Street Fighter/X-Men vs Street Fighter"
```

En otras distribuciones instala antes un compilador de C++, CMake 3.28 o posterior, Python 3, curl, pkg-config y las
bibliotecas de desarrollo de zlib, X11, Wayland, EGL, ALSA, PulseAudio, udev y D-Bus. SDL se descarga y se compila solo.

`--sin-rom` y `--limpiar` funcionan como en Mac. La carpeta trae `acceso-directo.sh`, que pone el juego en el menú de
aplicaciones. La versión que compila GitHub funciona en distribuciones con glibc 2.39 o posterior.

## Compilar en GitHub

Con el proyecto en GitHub: pestaña **Actions** → **Compilar** → **Run workflow**. GitHub compila las tres versiones con
`--sin-rom` y las deja como descargas al final de esa página. No necesita las ROMs.

Si además escribes un número en **Versión**, como `1.0.0`, las publica en **Releases** cuando las tres hayan salido bien. El texto que
las acompaña está en `.github/release.md`.

## Controles

| | Teclado (jugador 1) | Mando (tipo Xbox) |
| --- | --- | --- |
| Mover | Flechas | Cruceta o stick |
| Puños débil, medio y fuerte | A, S, D | X, Y, RB |
| Patadas débil, media y fuerte | Z, X, C | A, B, RT |
| START | 1 | Start |
| Moneda (no hace falta) | 5 | Back |
| Menú técnico | Esc o F1 | Clic del stick izquierdo |

Se cambian en Option → Button Config. El jugador 2 no tiene teclas hasta que se le asignan ahí. En los menús, patada
media vuelve atrás. En la pelea, START pausa y **puño débil + START** hace la burla.

## El icono

El proyecto trae un icono propio. Cuando el juego lee tu ROM, se hace otro con los retratos del propio juego:

- **Si compilas con tus ROMs**, la app, el `.exe` o la carpeta de Linux ya salen con él.
- **En la versión sin ROMs**, cambia el de la ventana y el del Dock o la barra de tareas mientras juegas, y en Linux también el
  del menú de aplicaciones. El archivo de la app conserva el general.

Ese icono lleva dibujos del juego: no lo compartas.

## Dónde se guarda todo

Ajustes, colores editados, partidas y la copia de tus ROMs:

- **Mac:** `~/Library/Application Support/X-Men vs Street Fighter PC/`
- **Windows:** `%APPDATA%\X-Men vs Street Fighter PC\`
- **Linux:** `~/.local/share/X-Men vs Street Fighter PC/`

Para llevarlo en un USB, crea un archivo vacío `portable.txt` junto a la app: todo irá a una carpeta `user` a su lado.

## Al compartir

- La versión normal lleva dentro código traducido de tu ROM: **es para uso propio**. Comparte solo la de `--sin-rom`.
- No compartas las ROMs, la clave ni la carpeta `src/work/`. El `.gitignore` ya las excluye de Git.
- La licencia GPL-3.0 obliga a acompañar el programa con su código fuente (o un enlace a él) y a conservar estos créditos.

## Créditos

**cps2recomp — [Tommy McLeroy (tmcleroy)](https://github.com/tmcleroy) y sus colaboradores**
([proyecto](https://github.com/tmcleroy/cps2recomp), [colaboradores](https://github.com/tmcleroy/cps2recomp/graphs/contributors)).
Son los autores de la recompilación en la que se basa este port: el traductor del código del juego a C++, la máquina CPS-2
que lo ejecuta, el port de *X-Men vs. Street Fighter*, el modo entrenamiento, el visor de modelos y el editor de colores
original. Si te gusta, apoya el proyecto original.

Ese trabajo se apoya a su vez en:

- **MAME**: el cifrado de CPS-2, descifrado por **Andreas Naive** y **Nicola Salmoria** (con Paul Leaman y Charles
  MacDonald), y los datos del hardware de sus drivers.
- **superctr** y **Valley Bell**: el modelo del chip de sonido QSound.
- **jotego** ([jtcores](https://github.com/jotego/jtcores)) y **Loïc "WydD" Petit**: los tiempos reales de la placa.
- **SDL 3** (Sam Lantinga), **libarchive**, **FAAC**, **Switchres**, **ymfm** (Aaron Giles), **LZMA SDK** (Igor Pavlov),
  **stb** (Sean Barrett), **dr_libs** (David Reid), **minih264/minimp4** (Lieff) y el resto de
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

**Esta versión**: enmanueleperezart (idea, diseño y pruebas), con código escrito con ayuda de [Claude](https://claude.ai), de Anthropic.
[CAMBIOS.md](CAMBIOS.md) detalla lo que se ha modificado.

**El juego original** es de Capcom, con personajes de Marvel.

## Licencia

[GPL-3.0](LICENSE), la misma de cps2recomp. Los autores de los proyectos anteriores no han revisado ni respaldan esta
versión: sus fallos no son culpa suya. **No informes a cps2recomp de errores de esta versión** sin comprobar antes que
también ocurren en la original.

Proyecto de aficionados sin relación con Capcom ni Marvel. *Street Fighter* es una marca de Capcom Co., Ltd.; *X-Men* y sus
personajes son marcas de Marvel Characters, Inc.
