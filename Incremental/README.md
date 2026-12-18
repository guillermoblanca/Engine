# La isla que se hace sola (rama `incremental`)

Juego incremental en primera persona sobre GB Engine. Llegas solo a una cala cerrada de una isla mediterránea y la conviertes en una isla
taller que trabaja sola. La isla ya está entera desde el primer minuto y se sube: cala, cuesta en zigzag con una cueva cerrada, repisa de
arbolitos, bosque llano, zona alta y bajada a la otra costa. Los hitos se compran y su obra abre el paso siguiente (diseño de nivel v2; los
anillos están descartados). Es un programa propio (`Incremental`) sobre las bibliotecas del motor: no compila ni llama al modo colonia.

La especificación completa está en el repo de documentación, en `documentation/01_diseno/incremental_isla/`:

| Fichero | Qué es |
|---|---|
| `diseno-juego.md` | El GDD |
| `diseno-elementos.md` | El catálogo gráfico |
| `libro-de-arte.md` | La dirección visual |
| `plan-fases.md` | El plan por fases |
| `prompt-unico-claude.md` | El encargo |
| `v2/instrucciones-claude-2026-12-18-noche.md` | Las instrucciones consolidadas del 18-12, noche: mandan sobre todo lo anterior |
| `v2/diseno-nivel-isla.md` y `v2/isla-v2-*.png` | El diseño de nivel v2: la isla en subida, por zonas y cuevas, con su plano y su perfil |
| `v2/sistema-golpes.md` | El sistema de golpes y perks de mano |

## Compilar

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGB_WARNINGS_AS_ERRORS=ON
cmake --build build --config Release --target Incremental
```

- `Incremental` necesita la carpeta del Editor configurada (`GB_BUILD_EDITOR=ON`, el valor por defecto). Usa el objetivo `imgui` que define el
  Editor y compila dos de sus fuentes (`Editor/src/Lang.cpp` y `Editor/src/ImGuiLayer.cpp`), pero no enlaza `GBEditor`: el texto (`Lang`) y
  la UI viven en el Editor y se compilan desde sus fuentes.
- Enlaza las siete bibliotecas del motor (`GB::GB`) y de `GB_Sim` solo los siete objetos que usa, no los 27 del modo colonia.
- `-DGB_BUILD_INCREMENTAL=OFF` lo quita del build.

## Jugar

- Windows, en esta worktree: `C:\gb-build\wt-incremental\build\Incremental\Release\Incremental.exe` (doble clic, o desde una consola
  en esa carpeta). Sales en la arena de la cala, junto a la barca, mirando a la cuesta.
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
| `--cam=x,y,z,yawGrados,pitchGrados` | Cámara fija en lugar de los ojos del jugador |
| `--element=id[,id...]` | Solo esos elementos, en fila en el punto `showroom` de `island.json` (el bosque llano), con la cámara encuadrándolos y sin HUD (captura de validación) |
| `--view=yawGrados,pitchGrados` | Con `--element`, desde qué lado se mira (35,-16 por defecto) |
| `--time=segundos` | Las piezas móviles empiezan con ese adelanto en su ciclo (la pose de una captura) |
| `--stress=N` | N pinos y pilas de troncos más alrededor del `showroom`, para medir el rendimiento con 500 instancias |

## Capturas sin ventana (QA visual)

Son las del motor (`GB/Platform/EntryPoint.h`): `--hidden --frames=N --screenshot=fichero.png`.

```bash
build\Incremental\Release\Incremental.exe --hidden --frames=40 "--cam=2,2.2,22,0,6" --screenshot=../documentation/img/incremental/v2_desde_la_arena.png
build\Incremental\Release\Incremental.exe --hidden --frames=40 --size=900x1300 "--cam=0,180,-57.5,0,-89.9" --screenshot=cenital.png
```

La carpeta de destino tiene que existir. Abre cada PNG y míralo antes de darlo por bueno.

`--cam` va en coordenadas del mundo: X = x del plano, Z = -y del plano, y la altura en metros. El yaw 0 mira hacia +y del plano (de la cala a
la otra costa); para mirar hacia el ángulo `a` del plano (grados desde +x hacia +y), yaw = a - 90.

## Dónde vive cada dato

Todo el contenido está en `assets/data/incremental/`. Para añadir una máquina o cambiar un coste se edita el JSON, sin recompilar.

| Fichero | Contenido |
|---|---|
| `island.json` | La isla v2, en coordenadas del plano `isla-v2-cenital.png` ([x, y] en metros): la costa (polígono), las zonas (elipse, altura o pendiente, borde de acantilado, playa, qué hito las abre), los caminos con su cota por vértice (pendiente máxima 20 %), el arroyo, las bocas de cueva y los pasos de los hitos, el punto de salida, el suelo (arena, hierba seca, caliza, camino) y el color del mar |
| `ages.json` | Las seis edades: recurso protagonista, meta, coste de la meta y el hito de la edad |
| `economy.json` | Curva de costes (×1,12), los cinco hitos y sus precios (90 tablones, 300 tejas, 750 monedas, 4.000 monedas + 50 lingotes, 20.000 monedas + 30 bloques), mejoras de velocidad, prestigio, progreso offline (8 h al 60 %), cuánto se lleva encima, metas cercanas y ritmos objetivo |
| `machines.json` | Las 14 automatizaciones: edad, capa, trabajo manual que quitan y coste |
| `stations.json` | Las estaciones manuales y sus pasos (como mucho 3; el acuñado, 4) |
| `visuals_incremental.json` | Los modelos de primitivas (caja, cilindro, blob, brizna), en el formato de `assets/data/visuals.json`, con ids `inc_*` y la paleta en RGB lineal. Una pieza móvil es un modelo propio construido alrededor de su pivote |
| `elements.json` | La paleta (hex y nombre) y los elementos: tipo, huella, altura, obstáculo y sus partes; una parte con `motion` se mueve (giro, vaivén, martillo, prensa, deslizamiento, fuelle, llama) |
| `layout.json` | Dónde está cada elemento, por zona y en coordenadas del plano. Lo genera `Incremental/tools/phase1_models/build.py` desde `isla_v2.py`; las cuevas y los pasos de hito los coloca `island.json` |
| `fonts/Roboto-Medium.ttf` | La fuente del HUD (Apache 2.0, de `misc/fonts` de Dear ImGui) |
| `lang/es.json` | El texto visible en español. Lo lee el mismo `Lang` que el Editor. Va en UTF-8 |

## Validación de elementos

`python -I Incremental/tools/element_sheet.py <ruta absoluta a Incremental.exe> <carpeta>` captura cada elemento solo y monta una hoja de contacto con
sus nombres (`sheet.png`). El test `incremental_data` comprueba los presupuestos por elemento (24 primitivas, 40 las máquinas y edificios grandes,
6 materiales, 20.000 triángulos), que cada color sea de la paleta, que cada máquina tenga una pieza móvil y que cada elemento esté en tierra dentro de
su zona. De la isla comprueba, medido sobre el terreno: la pendiente de cada camino cada medio metro (máximo 20 %), que desde la arena a la altura
de los ojos se vean la cueva cerrada y copas de los arbolitos y no se vean la otra costa ni las rocas del faro, y la longitud del primer viaje
cargado (de los arbolitos al banco de trabajo). Además recorre la isla andando como el jugador (pendiente máxima 0,85 del controlador, vadeo de 0,6 m), con los derrumbes y las bocas de cueva de los hitos no comprados en medio: tras cada hito se llega a sus zonas y a ninguna otra. Las repisas se encuentran en cortados; en cada paso de hito el camino va encajonado, sin arcén, para que solo se pase por el derrumbe.

Los modelos y la colocación se generan: `python -I Incremental/tools/phase1_models/build.py assets/data/incremental wood,clay,copper,stone,iron,isla_v2`
(sobrescribe `visuals_incremental.json`, `elements.json` y `layout.json`).

## Código

| Ruta | Qué es |
|---|---|
| `Incremental/src/IncrementalData.*` | Carga y comprobación del contenido. CPU, biblioteca `IncrementalCore` |
| `Incremental/src/Elements.*` | Elementos, partes, colocación y los movimientos de las piezas (`MotionMatrix`). CPU |
| `Incremental/src/IslandShape.*` | La isla v2 como mapa de alturas (zonas en repisas y pendientes que se encuentran en acantilados, caminos tallados, el cauce del arroyo, playas y acantilados en la costa), el mar como masa de agua del motor y el `Terrain` del motor. CPU |
| `Incremental/src/IncrementalApp.cpp` | La aplicación: ventana, isla, mar, elementos y sus piezas móviles, primera persona y HUD |
| `Incremental/tools/element_sheet.py` | Capturas de validación de cada elemento y hoja de contacto |
| `tests/incremental_data_test.cpp` | Comprueba el contenido, las fórmulas, la isla v2 (perfil, pendientes, vistas, primer viaje) y los presupuestos de los visuales. Etiqueta `rapido` |

Para lanzar ese test solo: `ctest -C Release -R incremental_data`, o a mano `GBRenderTests incremental_data`.
