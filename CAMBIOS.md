# Cambios

Al publicar una versión, su apartado se pone solo en la descripción del release.

## 1.0.1

- **El auto de Sabretooth**, cuando gana: la sombra ya es transparente, como las de los personajes, con los neumáticos enteros, y los
  brillos del parabrisas quedan lisos, sin puntos sueltos.
- **La pantalla de la frase**: la viñeta de los ganadores ya tiene su línea oscura abajo, que en el original faltaba. También pasa por
  debajo de los artes que se salen del marco.
- **El arte de Wolverine** en esa pantalla: la garra que quedaba suelta fuera de la viñeta está dentro, y las tres guardan distancias
  parecidas.

## 1.0.0

Primera versión.

## Cambios respecto a cps2recomp

Base: [cps2recomp](https://github.com/tmcleroy/cps2recomp), commit `99c83e0e88da1361a5b1d3e1e72e96bd45f5782d` (22 de
diciembre de 2026). Modificado del 22 al 29 de diciembre de 2026.

**Menús de consola** — nuevos: `port/console.*`, `runtime/console.h`, `runtime/console_letters.h`,
`games/xmvsf/src/console.cpp`. Modificados: `port/main.cpp`, `port/port.h`, `port/frontend_sdl.cpp`, `port/controls.h`,
`machine/machine.*`, `runtime/game.h`, `games/xmvsf/src/game.cpp`, `games/xmvsf/src/coins.cpp`, `port/i18n_*.h`.

**Color Edit** — `fight/colour_editor.cpp`, `fight/marvel.cpp`, `model/model.cpp`.

**Transparencias** — nuevos: `video/see_through.h`, `games/xmvsf/src/see_through.cpp`. Modificados: `video/video.*`,
`video/native_render.*`, `video/records.h`, `port/gpu_picture.cpp`.

**El auto de Sabretooth** (cuando gana) — `video/see_through.h`, `games/xmvsf/src/see_through.cpp`:

- La sombra del auto es transparente, como las de los personajes. Los neumáticos, que son del mismo negro, siguen enteros.
- Los dos brillos del parabrisas quedan lisos de borde a borde, sin puntos sueltos.
- Sin los puntitos negros que quedaban a la vista en el borde de lo que cuelga debajo del auto.

**La viñeta de los ganadores** — `games/xmvsf/src/see_through.cpp`, `games/xmvsf/src/console.cpp`, `video/records.h`, `video/video.*`,
`video/native_render.cpp`, `port/gpu_picture.cpp`:

- En la pantalla de la frase, la viñeta del centro ya tiene su línea oscura abajo, como las demás del cómic. En el original le faltaba.
- La línea va de esquina a esquina y también debajo de los artes que se salen del marco (Sabretooth, Storm, Magneto), sin pasar al
  espacio vacío. Queda detrás del globo.
- La garra de Wolverine que quedaba suelta fuera del marco ahora está dentro, y la del medio, a la misma distancia de las otras dos.
- Son correcciones fijas: no se apagan.

**VSync** — a la vista en Screen Setup y en el menú técnico (`port/console.cpp`, `port/menu.cpp`).

**Sonido de la demo** — encendido de fábrica con los menús de consola (`games/xmvsf/src/board.cpp`).

**Training** — con los menús de consola, la moneda no graba ni repite (`fight/training.cpp`).

**App sin lanzador** — nuevo: `port/standalone.*`. Modificados: `port/main.cpp`, `port/frontend_sdl.cpp`, `CMakeLists.txt`,
`build.mk` (también compila sin Ninja), `port/windows/`.

**Aviso de la primera vez** — `src/port/first_run.h`, `src/port/standalone.cpp`: dice los archivos exactos con su versión y, si no son los
correctos, qué les pasa.

**Icono de tu ROM** — `src/port/rom_icon.*`: al leer la ROM, el programa se hace el icono con los retratos del propio juego. En el
código solo está dónde leerlos (`rom_icon_recipe.h`). Al compilar con ROMs, los scripts lo ponen también en la app.

**Linux** — `linux/` (compilación, icono y acceso directo) y `.github/workflows/compilar.yml`.

**Icono** — `mac/icon.icns`, `pc/icon.ico`, `assets/icon/` (también el de la ventana y el menú técnico). Dibujo original en
pixel art hecho para estos ports, no sale de ningún juego; está a su tamaño real en `src/assets/icon/icon-128.png`.

**Quitado**: los demás juegos (solo quedan los datos que este necesita para compilar), el lanzador, la versión Android, el
servicio en línea, la documentación y las pruebas. Están en el proyecto original.

La versión es `2.7.0-xvsfpc.1` para que el juego en línea de cps2recomp nunca la confunda con una oficial.

## 1.2

- Color Edit: suena la música del personaje que se edita (antes, la del siguiente).
- Color Edit: al cambiar de personaje o escenario ya no asoman el "FIGHT!" ni las barras.
- Escenario Lair: ya no salen rayas en el fondo cuando el jugador 2 es Rogue (`games/xmvsf/src/console.cpp`, `RegisterLair`).

**25 de diciembre de 2026**

- **Color Edit** — cambiar de escenario no reinicia la música; el personaje cambia sin esperas ni deslizamientos: los
  siguientes se preparan por detrás (`fight/marvel.cpp`, `fight/alternative.*`, `model/model.*`, `runtime/spare.*` nuevo,
  `machine/machine.*`, `runtime/console.h`). Sin la fila RANDOM (`fight/colour_editor.cpp`).
- **EXIT** en el menú principal (`port/console.*`, `port/frontend_sdl.cpp`).
- **PRESS START BUTTON** en el título y la demo (`runtime/start_button.h` nuevo, `games/xmvsf/src/console.cpp`).
- **Escenario Lair** — el cuerpo de Apocalypse ya no sube y baja con los personajes que flotan o saltan
  (`games/xmvsf/src/console.cpp`).
- **Color Edit de Apocalypse** — solo PUNCH: no tiene segundo color, y KICK mostraba una paleta que no es suya
  (`fight/colours.h`, `fight/colour_editor.cpp`, `games/xmvsf/src/colours.cpp`).
- **Color Edit, sonidos** — solo la música y los del menú: los golpes de quien pelea sin verse ya no se oyen
  (`fight/marvel.cpp`, `runtime/console.h`, `src/console.cpp` del juego).
- **Ventana** — el título es solo el nombre del juego (`game.cfg`).

**25 de diciembre de 2026, noche** — GitHub publica las versiones en Releases (`.github/workflows/compilar.yml`, `.github/release.md`).

**26 de diciembre de 2026** — compila otra vez en Windows: dos nombres de `video/see_through.h` son palabras reservadas de sus cabeceras.

**27 de diciembre de 2026**

- **Color Edit, sin SIZE** — el personaje se ve siempre a su tamaño (`fight/colour_editor.cpp`, `port/menu.cpp`).
- **Color Edit** — sin la fila MOTION: el personaje se queda en su pose de espera. Las listas de animaciones del juego
  tienen muchas entradas rotas (`fight/colour_editor.cpp`, `port/menu.cpp`).
- **Color Edit, a la izquierda** — el panel pasa a la izquierda y el personaje se queda a la derecha, mirando hacia el panel
  (`fight/colour_editor.cpp`, `model/model.cpp`).
- **Apocalypse** — fuera de la lista de Color Edit, porque no es jugable. En el escenario Lair sigue de fondo, ahora con su
  cabeza (`games/xmvsf/src/`: `colours.cpp`, `engine.cpp`, `console.cpp`, `xmvsf.h`).
- **Transparencias** — las mallas de puntos se cierran enteras: el borde de los destellos y golpes, el polvo, las barras y las
  cajas de texto (`video/see_through.h`).
- **Magneto** — sus rayos, puntos y estelas se dejan como en el arcade: TRANSPARENCY ya no los toca.
