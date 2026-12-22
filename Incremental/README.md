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
| WASD | Andar (cargando vas a 3,2 m/s, también corriendo; Paso ligero y Espalda firme lo suben) |
| Shift | Correr |
| Espacio | Saltar |
| Ratón | Mirar |
| Clic izquierdo | Golpear lo que miras con la herramienta activa: talar, picar, serrar el tronco caído (con la sierra de mano en la mano). Mantenido golpea al ritmo fijo; un clic durante el golpe no se pierde |
| 1-9, rueda del ratón | Elegir la herramienta activa. Las herramientas que tienes (mano, hacha, sierra de mano, sierra mecánica, en el orden de `tools` de hands.json) ocupan las ranuras 1, 2, 3... de la barra de abajo; cualquiera golpea cualquier cosa, la mejor solo rinde más. La que acabas de fabricar pasa a ser la activa |
| E | Usar lo que miras: cargar el tronco caído, plantar una semilla en el tocón, vender en la caja (lo que llevas, o lo primero de la lista de la caja: piedras, tablones cepillados, tablones), entregar en el solar, hacer la herramienta, echar los troncos al tobogán, dejarlos en la pila |
| Tab | Mejoras: pestañas Leñador, Herramientas (Mano, Hacha, Sierra de mano, Sierra mecánica en fichas), Autómatas (tras la sierra de agua) y Suerte; cada árbol es un grafo; pasa el ratón por un nodo para ver lo que suma cada nivel (proporción y valor real) y clic para comprarlo. El árbol de una herramienta se abre al fabricarla |
| Esc | Pausa (o cerrar las mejoras) |
| Q (en pausa) | Salir |

### El bucle (pasos 2 y 3: `propuesta-bucle-monedas.md` y `v2/plan-serreria-2026-12-19.md`)

1. Sube la cuesta a los arbolitos y tala un pino: 10 golpes a manos. Cae entero y deja su tronco en el suelo, una semilla y el tocón.
2. Carga el tronco (E) y véndelo en la **caja del muelle**: 2 monedas. Con las monedas compras mejoras (Tab) desde el primer minuto.
3. El banco de trabajo se compra con 12 monedas en su solar (ninguna obra se paga con troncos). En él cortas troncos a golpes: 3 tablones
   por tronco a 2 monedas, el triple que el tronco.
4. La pequeña serrería, pieza a pieza en la terraza, en el orden en que va la madera: banco de sierra (10 tablones, 2 por golpe), tobogán de
   troncos (20: los troncos echados en su boca bajan solos a la pila), cepilladora (30: un tablón cepillado vale 4), sierra de agua (45:
   sierra sola los troncos de la pila). El tobogán alto se quitó el 22-12-2026 (no aportaba nada): tras la sierra de agua llega el hito 1. El canal
   es del bosque: llega tras el hito 1. La casa es solo la casa. Cada obra y cada herramienta dice en su aviso, y bajo la barra del objetivo, lo
   que ganas con números («Tablones: 1 tronco -> 4 tablones (antes 3): +15 monedas por tronco»), calculado de los datos.
5. El hacha (120 monedas y 15 tablones) llega tras el banco de sierra; la sierra de mano (sierra el tronco donde cae) tras el tobogán.
6. Los pinos grandes del borde alto dan 2 troncos y aguantan 25 golpes a manos. Planta las semillas en los tocones: nada rebrota solo.
7. Autómatas de madera (pestaña propia, tras la sierra de agua): leñadores, porteadores (al tobogán más cercano o a la pila) y plantadores,
   con su hacha, engranajes y cesto. Uno de cada mueve unos 17 troncos en 10 minutos sin el jugador.
8. Suerte: moneda en la corteza, golpe de fortuna (x5) y pino dorado (+25 monedas), cada uno con su porcentaje en la tarjeta.

En las zonas abiertas al principio solo se golpea madera: la arcilla y los minerales vuelven con su zona.

El hito 1 y el bosque aún no están (no hay forma de comprar un hito): con la serrería completa el bucle de esta versión acaba, y el HUD lo dice.

Opciones:

| Opción | Qué hace |
|---|---|
| `--size=1600x900` | Tamaño de la ventana |
| `--lang=es\|en` | Idioma del texto |
| `--quality=low\|medium\|high` | Calidad del render |
| `--content=DIR` | Otra carpeta de datos |
| `--cam=x,y,z,yawGrados,pitchGrados` | Cámara fija en lugar de los ojos del jugador |
| `--at=x,y,yawGrados` | El jugador empieza ahí (coordenadas y grados del plano, como el `spawn` de `island.json`) |
| `--state=felling\|sawing\|bench\|panel\|graph\|lumberjack\|tools\|sawtab\|chainsawtab\|botstab\|lucktab\|chute\|mill` | Empieza en un estado del bucle, para las capturas: pinos en todos sus estados; los bancos hechos; cada pestaña de mejoras; el tobogán con troncos; `mill`, la serrería entera con autómatas trabajando |
| `--mute` | Sin sonido |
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
| `hands.json` | El modelo de golpes (`sistema-golpes.md`): ritmo, crítico, alcance, velocidad cargando, daño de cada herramienta y dónde se hace, salud y rendimiento de cada nodo, plantar (tiempos de brote y de pino joven), cortar (tablones por tronco y por golpe en cada banco) las herramientas (mano, hacha, sierra de mano, sierra mecánica: daño, papel, dónde se hacen), serrar en el sitio y los árboles de perks (Leñador y uno por herramienta) con sus ramas, niveles, coste y crecimiento |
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
| `Incremental/src/Game.*` | Las reglas del bucle manual: golpear, caer, cargar, cortar, entregar en los solares, plantar, hacer herramientas, perks. CPU y sin azar propio (quien llama pasa las tiradas) |
| `Incremental/src/IncrementalApp.cpp` | La aplicación: ventana, isla, mar, elementos y sus piezas móviles, primera persona, el bucle (golpes, mano y herramienta, astillas, sonido) y el HUD con el panel de mejoras |
| `Incremental/tools/element_sheet.py` | Capturas de validación de cada elemento y hoja de contacto |
| `tests/incremental_data_test.cpp` | Comprueba el contenido, las fórmulas, la isla v2 (perfil, pendientes, vistas, primer viaje) y los presupuestos de los visuales. Etiqueta `rapido` |
| `tests/incremental_loop_test.cpp` | Juega el bucle por guion hasta la última obra de la serrería (recetas, sierra de agua, toboganes, autómatas y suerte incluidos): golpes por pino según la mano y los perks, la venta, los precios de los perks, los árboles por herramienta, la sierra de mano, que el hacha espera a la casa, las primeras monedas antes de 45 s y el primer perk antes de 2 min, y que la repisa con su replantado llega al cobertizo. Etiqueta `rapido` |

Para lanzar ese test solo: `ctest -C Release -R incremental_data`, o a mano `GBRenderTests incremental_data`.
