# La isla que se hace sola (rama `incremental`)

Juego incremental en primera persona sobre GB Engine. Llegas solo a un islote mediterráneo y lo conviertes en una isla taller que trabaja sola
y crece por anillos. Es un programa propio (`Incremental`) sobre las bibliotecas del motor: no compila ni llama al modo colonia.

La especificación completa está en el repo de documentación, en `documentation/01_diseno/incremental_isla/`:

| Fichero | Qué es |
|---|---|
| `diseno-juego.md` | El GDD |
| `diseno-elementos.md` | El catálogo gráfico |
| `libro-de-arte.md` | La dirección visual |
| `plan-fases.md` | El plan por fases |
| `prompt-unico-claude.md` | El encargo |

## Compilar

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGB_WARNINGS_AS_ERRORS=ON
cmake --build build --config Release --target Incremental
```

- `Incremental` necesita la carpeta del Editor configurada (`GB_BUILD_EDITOR=ON`, el valor por defecto). Usa el objetivo `imgui` que define el
  Editor y compila dos de sus fuentes (`Editor/src/Lang.cpp` y `Editor/src/ImGuiLayer.cpp`), pero no enlaza `GBEditor`.
- `-DGB_BUILD_INCREMENTAL=OFF` lo quita del build.

## Jugar

- Windows: `build\Incremental\Release\Incremental.exe`
- Linux: `./build/Incremental/Incremental`

| Tecla | Acción |
|---|---|
| WASD | Andar |
| Shift | Correr |
| Espacio | Saltar |
| Ratón | Mirar |
| Esc | Pausa |
| Q (en pausa) | Salir |

Opciones:

| Opción | Qué hace |
|---|---|
| `--size=1600x900` | Tamaño de la ventana |
| `--lang=es\|en` | Idioma del texto |
| `--quality=low\|medium\|high` | Calidad del render |
| `--content=DIR` | Otra carpeta de datos |
| `--emerged=N` | Anillos fuera del mar, 1 a 6, para ver la plantilla |
| `--cam=x,y,z,yawGrados,pitchGrados` | Cámara fija en lugar de los ojos del jugador |
| `--element=id[,id...]` | Solo esos elementos, en fila en el centro del islote, con la cámara encuadrándolos y sin HUD (captura de validación) |
| `--view=yawGrados,pitchGrados` | Con `--element`, desde qué lado se mira (35,-16 por defecto) |
| `--time=segundos` | Las piezas móviles empiezan con ese adelanto en su ciclo (la pose de una captura) |
| `--stress=N` | N pinos y pilas de troncos más sobre el islote, para medir el rendimiento con 500 instancias |

## Capturas sin ventana (QA visual)

Son las del motor (`GB/Platform/EntryPoint.h`): `--hidden --frames=N --screenshot=fichero.png`.

```bash
build\Incremental\Release\Incremental.exe --hidden --frames=90 --screenshot=../documentation/img/incremental/f0_islote.png
build\Incremental\Release\Incremental.exe --hidden --frames=90 "--cam=40,22,40,45,-25" --screenshot=../documentation/img/incremental/f0_aerea.png
```

La carpeta de destino tiene que existir. Abre cada PNG y míralo antes de darlo por bueno.

## Dónde vive cada dato

Todo el contenido está en `assets/data/incremental/`. Para añadir una máquina o cambiar un coste se edita el JSON, sin recompilar.

| Fichero | Contenido |
|---|---|
| `island.json` | Semilla, tamaño, nivel del mar, los anillos (radio, altura, playa y la edad que los abre), el punto de salida, el suelo (arena, hierba seca y caliza) y el color del mar |
| `ages.json` | Las seis edades: recurso protagonista, meta, coste de la meta y anillo que levanta |
| `economy.json` | Curva de costes (×1,12), hitos, mejoras de velocidad, prestigio, progreso offline (8 h al 60 %), cuánto se lleva encima, metas cercanas y ritmos objetivo |
| `machines.json` | Las 14 automatizaciones: edad, capa, trabajo manual que quitan y coste |
| `stations.json` | Las estaciones manuales y sus pasos (como mucho 3; el acuñado, 4) |
| `visuals_incremental.json` | Los modelos de primitivas (caja, cilindro, blob, brizna), en el formato de `assets/data/visuals.json`, con ids `inc_*` y la paleta en RGB lineal. Una pieza móvil es un modelo propio construido alrededor de su pivote |
| `elements.json` | La paleta (hex y nombre) y los elementos: tipo, huella, altura, obstáculo y sus partes; una parte con `motion` se mueve (giro, vaivén, martillo, prensa, deslizamiento, fuelle, llama) |
| `layout.json` | Dónde está cada elemento y en qué anillo; aparece cuando su anillo ha emergido |
| `fonts/Roboto-Medium.ttf` | La fuente del HUD (Apache 2.0, de `misc/fonts` de Dear ImGui) |
| `lang/es.json` | El texto visible en español. Lo lee el mismo `Lang` que el Editor. Va en UTF-8 |

## Validación de elementos

`python -I Incremental/tools/element_sheet.py <ruta absoluta a Incremental.exe> <carpeta>` captura cada elemento solo y monta una hoja de contacto con
sus nombres (`sheet.png`). El test `incremental_data` comprueba los presupuestos por elemento (24 primitivas, 40 las máquinas y edificios grandes,
6 materiales, 20.000 triángulos), que cada color sea de la paleta, que cada máquina tenga una pieza móvil y que cada elemento esté en tierra de su anillo.

## Código

| Ruta | Qué es |
|---|---|
| `Incremental/src/IncrementalData.*` | Carga y comprobación del contenido. CPU, biblioteca `IncrementalCore` |
| `Incremental/src/Elements.*` | Elementos, partes, colocación y los movimientos de las piezas (`MotionMatrix`). CPU |
| `Incremental/src/IslandShape.*` | Los anillos como mapa de alturas, el mar como masa de agua del motor y el `Terrain` del motor. CPU |
| `Incremental/src/IncrementalApp.cpp` | La aplicación: ventana, isla, mar, elementos y sus piezas móviles, primera persona y HUD |
| `Incremental/tools/element_sheet.py` | Capturas de validación de cada elemento y hoja de contacto |
| `tests/incremental_data_test.cpp` | Comprueba el contenido, las fórmulas, la plantilla de anillos y los presupuestos de los visuales. Etiqueta `rapido` |

Para lanzar ese test solo: `ctest -C Release -R incremental_data`, o a mano `GBRenderTests incremental_data`.
