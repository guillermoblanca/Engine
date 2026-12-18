# La isla que se hace sola

Juego incremental en primera persona sobre GB Engine (rama `incremental/isla`). Llegas solo a un islote mediterráneo, lo haces todo a mano y
después lo automatizas; cada edad cerrada hace emerger un anillo de tierra nueva. Diseño: GDD, catálogo gráfico, libro de arte y plan por fases
(documentos de Guille del 2026-12-18; aún fuera del repo).

Es un **ejecutable propio** (`Incremental`), no un modo del Editor: no compila ni llama nada de la colonia (clanes, oficios, diplomacia, mapa
nómada). Toma del motor `GB_WorldGen` (mapa de alturas), `GB_Render` (terreno, agua, sombras, posproceso) y `GB_Platform` (ventana y bucle), y
del Editor solo dos ficheros sin colonia dentro: `Lang.cpp` (textos) e `ImGuiLayer.cpp` (Dear ImGui para el HUD).

## Compilar y jugar

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGB_WARNINGS_AS_ERRORS=ON
cmake --build build --config Release --target Incremental
./build/Incremental/Incremental              # Linux
build\Incremental\Release\Incremental.exe    # Windows
```

Controles (fase 0): clic para capturar el ratón y mirar, Esc lo suelta; WASD andar, Shift correr, Espacio saltar. El mar no ahoga: pasada la
orilla vadeas despacio y la corriente te devuelve a la cala.

Opciones: `--size=1600x900`, `--quality=low|medium|high`, `--lang=es|en`, `--data=<carpeta>` (por defecto `assets/data/incremental`).

## Sin ventana (QA por capturas)

Como el Editor, acepta `--hidden` y un guion `--exec` (las órdenes y sus respuestas en inglés):

```bash
xvfb-run -a ./build/Incremental/Incremental --hidden --size=1280x720 \
  "--exec=goto 0 14; look 0 -8; wait 20; screenshot islote.png; status; quit"
```

| Orden | Qué hace |
|---|---|
| `goto <x> <z>` | pone al jugador allí, sobre el suelo |
| `look <yaw> <pitch>` | grados; yaw 0 mira hacia −z |
| `camera <x> <y> <z> <tx> <ty> <tz>` | cámara libre (vista aérea); `walk` vuelve al cuerpo |
| `rings <abiertos> [emerge 0..1]` | rehace la isla con esos anillos abiertos (y el siguiente emergiendo) |
| `hud on\|off` | el HUD |
| `wait <fotogramas>` | espera |
| `screenshot <f.png>` | guarda el fotograma (la carpeta debe existir) |
| `status` | `status: rings=… ring=… pos=… wading=… goal=… frame_ms=…` |
| `quit` | sale |

## Dónde vive cada dato

Todo en `assets/data/incremental/`; ajustar un número no exige recompilar.

| Fichero | Contenido |
|---|---|
| `island.json` | semilla, mapa, los seis anillos (radio y edad que los abre), perfil de playa, meseta, cerro y fondo marino, aparición del jugador, mar |
| `ages.json` | las seis edades: recurso protagonista, producto, obra-meta, anillo que abre y su edad del material del motor (`rules/knowledge.json`) |
| `economy.json` | curva de costes (×1,12), hitos, mejoras de velocidad, prestigio, progreso sin conexión y metas cercanas |
| `player.json` | el cuerpo en primera persona: altura de ojos, velocidades, salto, campo de visión, sensibilidad |
| `lang/es.json` | textos visibles (formato de `Editor/src/Lang.h`, solo Latin-1) |

## Código

| Fichero | Qué es |
|---|---|
| `src/IslandData.*` | lee los datos y da la altura de la isla como función pura de (x, z, anillos abiertos, emergencia) |
| `src/FirstPerson.*` | el cuerpo: mirar, andar, correr, saltar, vadear; puro (lo prueban los tests) |
| `src/IncrementalApp.cpp` | el programa: terreno, mar, cielo de mediodía, HUD y órdenes `--exec` |
| `tests/incremental_island_test.cpp` | `GBSimTests incremental_island` (etiqueta `rapido`) |

`GBIncrementalCore` (datos y reglas) solo enlaza `GB::WorldGen`: se prueba sin ventana ni GL.
