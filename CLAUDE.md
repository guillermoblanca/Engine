# GB Engine – guía para agentes

- C++20, CMake. Objetivo: Windows y Linux. Namespace `GB`, macros `GB_*`.
- Build y tests: ver README. Antes de commitear: configurar con `-DGB_WARNINGS_AS_ERRORS=ON`, compilar y pasar `ctest`.
- Tests (T51): tres ejecutables comunes (`GBSimTests`, `GBRenderTests`, `GBGLTests`); uno a mano con `GBSimTests <nombre> [args]`
  (p. ej. `GBSimTests ai main`). Etiquetas: `rapido`, `lento`, `imagen`, `gl`, `sim`, `editor`.
  - Rápido (~13 s): `ctest -C Release -L rapido -j 8`
  - Sin editor (~4 min): `ctest -C Release -LE editor -j 8`
  - Editor: `ctest -C Release -L editor -j 4`
  - Cambio no visual: `ctest -C Release -LE "imagen|editor" -j 8` (sin capturas ni golden)
  - Test nuevo: `gb_test(<nombre> <fuente>.cpp POOL GBSimTests LINK GB::Sim LABELS rapido)` y la función `int GBTest_<fichero>(int, char**)`.
- Usar `#include "GB/..."` con `/` (nunca `\`).
- Rutas con acentos: la carpeta del repo puede tener una (`C:/Users/...Sánchez/`). En Windows los `std::string` de rutas van en la página ANSI,
  no en UTF-8: una biblioteca C que pide UTF-8 no abre el fichero (ufbx: ahora `ModelFbx.cpp` lee los bytes con `std::ifstream`), y nlohmann
  lanza al escribir esa cadena (`SaveGame.cpp` pasa a UTF-8 lo que no lo es). Guardar rutas relativas al repo (`packs/full/X Bot.fbx`).
- No versionar binarios ni salidas de build (ver `.gitignore`). Dependencias vía FetchContent con versión fija.
- Todo código nuevo del motor debe poder ejecutarse headless (sin ventana) para tests y QA visual por capturas.
- El motor son cuatro bibliotecas estáticas por capas (`GB_Core`, `GB_Sim`, `GB_Render`, `GB_Platform`) y `GB`, un objetivo INTERFACE que las enlaza todas (paso 7, T24); no usar `__declspec(dllexport)`. Un ejecutable o test sin ventana enlaza el objetivo más bajo que le basta (`GBSim` y los tests de CPU: `GB::Sim`, sin GL ni GLFW).
- **La documentación vive fuera del motor**, en `../documentation` (repo git propio, desde el 2026-11-08): GDD en `00_gdd/`, diseño en `01_diseno/`,
  docs técnicos en `02_tecnico/`, arte en `03_arte/` (enlaza `../art-book`), producción, QA y estado de los subsistemas en `04_produccion/`. Un
  comentario del código que cite `docs/X.md` se refiere a ese fichero allí (búscalo por nombre). `docs/` solo tiene un README que apunta allí.

## Edificios y tecnologías (contenido por datos)

- Los datos de la era 1 están partidos (T347, manifiesto `assets/data/era1.pack.json`): objetos en `items/*.json`, nodos en `nodes.json`, recetas en
  `recipes/*.json`, cultivos en `crops.json`, edificios en `buildings.json`, técnicas en `techs/tree.json` (con escalón) y `techs/later.json`, y reglas en
  `rules/*.json`. El test `content_dump` comprueba que el contenido cargado no cambia al mover datos de fichero.
- Un edificio nuevo se escribe en **dos sitios**: `assets/data/buildings.json`, con la tecnología que lo abre en `techs/tree.json` (`buildings`), y su modelo
  por fases en `assets/data/visuals.json` (`buildings.<id>`; el test de visuales pide uno por cada id de `DefaultBuildings()`, presupuesto 20 000
  triángulos). Ya no hay copias en C++: `DefaultBuildings()` y `DefaultTechs()` devuelven lo publicado (`Shipped()`, Buildings.cpp y Techs.cpp).
- Varias tecnologías que nombran un edificio son un **O**, no un Y (`Tribe::ClanKnowsBuilding`: basta con saber una). Para exigir dos sin tecnología nueva,
  que una lo abra y que sus fases pidan un intermedio de la otra (la atalaya pide estacas de `palisade_building`): el planificador solo cuenta como pagable
  lo que da una receta conocida. Cada técnica lleva su escalón (`tier`, ARBOL_TECNICO §11) y debe abrir algo que se use.
- Los efectos son solo provisiones genéricas (`shelter`, `rest`, `warmth`, `station`, `store`, `storeCap`, `keep`, `defense`, `healing`, `culture`, `aura`,
  `supersedes`); nada de código por edificio. `defense` se suma entre edificios; `keep` cuenta el menor de los que están en pie (> 0).
- Objetos y recetas no tienen copia en C++, pero uno nuevo arrastra reachability, montones y props: evitarlos si un intermedio existente sirve.
- **Conjuntos** (`assets/data/ensembles.json`, `GB/Game/Ensembles.h`): edificios que, en pie a menos de `within` m del primero (su ancla), dan bonos
  genéricos extra (`warmth`, `culture`, `rest`, `healing`, `defense`, `storeCap`, `keep`, `mood`, `build`). Cada conjunto cuenta una vez por clan; el
  planificador pide la pieza que falta y la coloca cerca. Un edificio nuevo puede entrar en un hueco (`slots`) de un conjunto sin código; el test
  `ensembles` comprueba que cada id nombrado existe. Nombre en español en `names.ensemble` de `assets/ui/lang/es.json`.
- **Mejoras en el sitio** (`GB/Game/BuildingUpgrades.h`): un edificio que nombra a otro en `supersedes` y hace todo lo que hacía (`UpgradeCovers`:
  misma estación, almacén y oficio, ningún efecto menor) se levanta encima del viejo, que sigue sirviendo hasta que el nuevo está en pie. Casas y
  almacenes de comida siguen con lo suyo. Hoy: empalizada → muralla de piedra (`megaliths`), banco → taller, puesto de pesca → embarcadero, fragua
  → herrería. El jugador: `game upgrade [<edificio>]` y el botón «Mejorar a…» de la ficha. Test `building_upgrades`.
- **El pueblo crece con su gente**: pasadas 8 personas, el alcance sube 2 m por persona (`reach.perPerson`, hasta 80 m) y las bandas de casas,
  oficios, almacenes y campos se alejan 0,8 m por persona (`layouts.growth`, hasta 30 m; la muralla sale con el borde, el núcleo no se mueve). Las mejoras son una necesidad más del planificador (`BuildingNeed::Upgrade`, urgencia 0,5; 1,8 la muralla si hubo asaltos).
  Línea `territory:` y `upgrades:` de `GBSim --report`; `GBSim --layout-at=4,10` guarda el plano en esos días.
- **Barrios** (`growth.quarters` en `layouts.json`, `LayoutQuarter`): con 4 casas familiares, las nuevas abren un barrio a 12 m del borde de la banda de casas,
  lejos del agua, y lo llenan (4 casas en 9 m, mirando a su centro) antes de abrir otro. Solo puntúa; no en retícula ni linajes.
- **Recién llegados** (`GB/Game/Newcomers.h`, `newcomers` en `rules/society.json`): un pueblo asentado que vive bien (calidad, días de comida, cama
  para todos) atrae cada 2 días, con probabilidad, una pareja o alguien solo que se empareja con sus jóvenes; cada pareja nueva pide su casa.
  Línea `newcomers:` del informe; test `newcomers`. Las camas libres de una casa se prestan en todos los clanes, no solo en el del jugador.
- Al añadir o cambiar edificios, actualizar `../documentation/01_diseno/PROGRESION.md` (§3 tabla y árbol, §4 tabla y recuento) y el recuento de `../documentation/02_tecnico/gameplay/ASENTAMIENTOS.md`.

## Piezas visuales (`visuals.json`)

- Los visuales se cargan en tiempo de ejecución: se pueden iterar con el Editor Release ya compilado, sin recompilar.
- `cylinder` crece desde su base (`size` = diámetro abajo, alto, diámetro arriba; arriba 0 = cono); `box` y `blob` van centrados.
- Rotación en grados, orden Ry·Rx·Rz (yaw, pitch, roll). Con roll 90 un cilindro se tumba hacia −x desde su `pos`.
- Copias: `row` va a lo largo de X centrado; `stack` sube; `ring` empieza en el ángulo 0 y con `face` la X local de cada copia mira hacia fuera y la Z es la
  tangente (así `pos`/`rot` se dan en ese marco: un anillo de `radius` 0 sirve para repetir una pieza girada). El `rot` de la pieza **no** gira la fila.
- Una piedra (`masonry: kind`) nombra su pared y su techo (`wall`, `roof`): lo que tiene `masonry` `wash` (barro) o `roof` (paja) se dibuja con ellos en un edificio de esa piedra.
- Estilos de casas (`styles` de `visuals.json`, `StyleOf` en VisualDefs): las paredes (`wash`) y el techo (`roof`) toman el material del estilo
  cuyo objeto pasa de `share` (0,5) de lo que pidió esa parte (`Built.walls.<objeto>`, `Built.roof.<objeto>`; la parte sale de `part` de la fase).
  Con `ofKind`, la pared o el techo de la piedra de ese tipo. Prueba: `building <id> 99 1 x z <Nombre> <pared>[/<techo>]` (p. ej. `fired_brick/fired_brick`).
  Un techo puede traer sus paredes (`walls` del estilo: la chapa pone `wall_glazed` si las paredes no tienen estilo propio). Un material de pared
  con `windows` (`glass`, `frame`, `count`, `size`, `at`, `turn`) lleva ventanas: marco con cruz y cristal donde un rayo desde el centro encuentra
  la pared entera (`VisualCache::Windows`; ni en la puerta ni en una esquina). En la choza los postes van cada 36°: ventanas en 18° + 72°·i.
- La textura `clay` es naranja de por sí: para barro neutro, compensar con un color azulado (material `daub`). La textura `stone` hace que el barro parezca mampostería.

## Renders de validación

- Desde `Engine/`: `build/Editor/Release/Editor.exe --hidden --quality=medium "--exec=generate temperate 5 0 0; time 10; building <id> phases -12 10; camera 0 22 40 <x> ground+0.5 10; wait 4; screenshot ../documentation/img/edificios/<id>_phases.png; quit"`.
- `generate ... 0 0` no quita los árboles (vienen del paquete de bosques). En la semilla 5, la fila en z=10 desde x=-12 está despejada; el lago está en +z (≈ z 60).
- `camera <yaw> <pitch> <distancia> x y z`: yaw 0 = cámara en +z mirando a −z. Subir el pitch (≈22) saca de cuadro el arbusto cercano a la cámara.
- Varias obras del mismo edificio en una escena necesitan nombre propio (`building <id> 99 1 x z <Nombre>`); sin él, la segunda sustituye a la primera.
- `screenshot` acepta rutas con `..` pero no crea carpetas: la de destino (en `../documentation/img/...`) tiene que existir.
- Abrir cada PNG y mirarlo antes de darlo por bueno.

## Banco de biomas (calidad visual)

- `tools/biome_bench.py` renderiza una vista fija por bioma (mundo, semilla, hora y cámara en `tools/biome_bench/shots.json`) y la mide contra su
  pintura de referencia (`tests/biome_refs/<bioma>.jpg`) en CIELAB: luminosidad, contraste, croma, tono, paleta y tercios. Puntos 0-100.
- `python tools/biome_bench.py --editor build/Editor/Release/Editor.exe --out <dir> [--compare <dir_anterior>/bench.json] [--only desert,taiga]`; deja
  `bench.jpg` (render | referencia con los números), `bench.md` y `bench.json`. Mirar `bench.jpg`: una cámara que sale del mapa o choca con un árbol
  baja la nota sin que el bioma sea peor.
- Sin equivalente en el generador aún (`missing` en shots.json): selva, bambú, glaciar, volcán, manglar y otoño.

## Interfaz del juego

- Skill del proyecto `gb-game-ui` (`D:/__game_engine__/.claude/skills/gb-game-ui/`): diseño y auditoría de la UI del modo `play` (HUD, paneles,
  barra de acciones, noticias, selección, bocadillos) con el estilo de era 1 (piel, pergamino, ocre, sacado de `assets/ui/icons.png`). Captura
  todos los estados sin ventana con `scripts/capturas_hud.txt` + `shot_ui`, mide el contraste de los tokens con `scripts/ui_colors.py`, y su
  auditoría base del 2026-11-06 está en `references/auditoria_2026-11-06.md`.
- La UI de juego se pinta con su tema solo mientras dibuja (push/pop); el editor conserva el suyo. Los botones solo encolan `game <acción>`, y el
  texto de `game status` lo leen los tests (`Editor/tests/play.txt`): cambiar cómo se dibuja, no ese texto.
- El modo clan (`play`) dibuja solo el juego a pantalla completa (`DrawGameScreen`; el dock del editor queda vivo y oculto, consola en `game console`).
  En el modo libre, `observer` (botón «Clans») muestra cada clan con el mismo estilo (`ObserverView.cpp`). Tema en `Editor/src/GameTheme.h`.
- La UI del juego y del observador está en español: todo texto visible pasa por `Lang` (`Editor/src/Lang.h`, `assets/ui/lang/es.json`, solo Latin-1;
  `lang en|es`, `lang missing`, `lang check`). Las órdenes, sus respuestas, los registros y `game status` siguen en inglés, porque los leen los tests.

## Revisión de arquitectura

- **Prioridad: los arreglos de arquitectura van antes que las funcionalidades nuevas.** El plan está en `../documentation/02_tecnico/arquitectura/ARQUITECTURA_REVISION.md` §7 (mapa
  interactivo en `../documentation/02_tecnico/arquitectura/mapa.html`). Se hace en su orden, del paso 1 (`GB/Scene/`) en adelante, un corte por cambio, sin mezclar cambios
  de comportamiento. Cada corte verifica: la arista desaparece en `gb_deps.py`, compila con `-DGB_WARNINGS_AS_ERRORS=ON` y `ctest -C Release` queda
  igual que la línea base.
- Mientras el plan no esté terminado, el código nuevo **no empeora el grafo**: no añade aristas que suban de capa ni puertas de CPU a tipos de GPU
  (`Mesh`, `Texture`, `Renderer`...), ni entra en un ciclo. Comprobarlo con `gb_deps.py` antes de dar el trabajo por bueno, y si es inevitable, decirlo.
- **`Tribe`: ningún `friend class` nuevo** (2026-11-22, T10). Ya hay 19. Una pieza nueva va en clase propia y llega a la tribu por la
  fachada pública o, desde el corte K4, por `TribeContext`. Plan y orden de los cortes: `../documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md` §0.
- Una funcionalidad que choca con un paso pendiente (por ejemplo, otro backend de render antes del paso 5, o tocar `Terrain`/`Model` con GPU dentro)
  espera a ese paso o lo hace primero.
- Skill del proyecto `gb-architecture-review` (`D:/__game_engine__/.claude/skills/gb-architecture-review/`): mide el grafo de includes por
  módulo con `scripts/gb_deps.py` (ciclos y qué corte libera cada módulo, puertas de CPU a tipos de GPU, cabeceras centrales, pins de CMake),
  verifica cada hallazgo en el código y propone cortes con plan. `--cut FROM:TO` simula un corte antes de hacerlo. La medición de referencia
  del 2026-11-03 está en su `references/cortes.md`.

## Aspecto realista del juego incremental

- Es el aspecto del juego, no una opción (2026-12-23, orden del usuario; ya no hay `--look`; sin el paquete se juega con las formas simples): `look_real.json` y `visuals_real.json` en `assets/data/incremental/`, código en
  `Incremental/src/Look.*`. Necesita el paquete `assets/realistic/`, versionado desde el 2026-12-23 por orden del usuario (excepción a «no versionar binarios»; sin su `.cache`): lo rehace `python Incremental/tools/realistic/build_pack.py`; subir solo los ficheros que cambian y solo al acabar una zona, que cada versión se queda en el historial. Del motor usa `maps` de un material de `visuals.json` (fotos por material, también en piezas glTF con UV en metros) y
  `TerrainLayerTextures::LookSet::Photo` (`SetPhotoLayers`). `WaterParams::WindSea`/`Lace` (0 = el agua de siempre). Riscos en bancales
  (`ground.crags`, `CragAt`) solo donde no se usa el suelo. Todo modelo
  de `decor` o `scatter` va en `solids` (choca: cajas y círculos; el test comprueba que ninguna pisa un camino) o en `soft` (se atraviesa: arbustos, plantas y cosas
  pequeñas nunca chocan, orden del usuario del 2026-12-24); `elementSolids` para los elementos del juego con otro modelo; se mide con `Incremental/tools/collision_check.py` y `clear` quita la hierba
  bajo un suelo propio. La casa está movida solo en este aspecto (`move`, con su terraza en `ground.terraces`, los caminos de `ground.paths` y los
  acantilados de `ground.cliffs`): la partida guardada no lleva su sitio (`Save.cpp`; copias, tres partidas y la apartada por una nueva: README «La partida guardada»; la escribe otro hilo, `WriteSave`), y `incremental_walk_ragged` comprueba que se entra a pie. La casa (ruina, tejado, porche) sale de `house.py`; un modelo de `visuals.json` sin piezas (`parts: []`) anula todo el fichero. Tests `incremental_look`, `incremental_walk_ragged`, `incremental_data_real` e
  `incremental_loop_real` (con ese suelo). Los caminos de `ground.paths` llevan `width`; ninguna pieza flota: `seat` (suelo que pide un modelo),
  `stack` (muros por hiladas) y `tilt`, que comprueba `incremental_look`; `ground.seabed` pone cantos en el fondo del mar y `ground.litter`, pinocha en las zonas
  de pinos (piezas del pinar y la serrería en `tools/realistic/forest.py`); `post.shafts` (`PostSettings::SunShafts`), rayos de sol, y `ground.open`, vistas sin riscos. `ground.pathBed` sube la ladera hasta los caminos (no son terraplenes; nunca contra el cortado de una zona cerrada) y `verge` en `scatter` es su borde. Reglas de `scatter` nuevas, al
  final (su orden es su semilla). Tocar `WaterShaders.h` pide regenerar `tests/golden/shaders` (`GB_UPDATE_GOLDEN=1 GBRenderTests shader_assembly`). La mina (`tools/realistic/mine.py`): galería en perspectiva
  forzada que nadie pisa (el interior de verdad es `mine.json`, `Incremental/src/Mine*`, escena propia en x = 1000: vetas, vagoneta, mineros y tren; empieza en ruinas y a oscuras y se restaura por tramos, `sections`; plano con `tools/mine_plan.py`; agujas al ramal, campanas que llaman al tren y vagoneta de fuera, `points`, `bells` y `ride`; cristales con la capa `crystal` del motor; README «La mina por dentro», test `incremental_mine`), `lights` (faroles), `ground.trodden` (tierra pisada, con `tint`) y `move` con `gone` (quita adornos del juego). La cantera (`tools/realistic/quarry.py`): bancales tallados sobre
  las terrazas `bancal_cantera_*`, con las mismas medidas que el script. La estación (`station.py`): `seated` (autómatas sentados al cargar y dormidos hasta
  que se compran), `spin` en `decor` (noria) y `keep` en una terraza (el talud de los caminos no sube). La vega, el arroyo y la
  cascada (`tools/realistic/vega.py`): `ground.stream` (puntos x, y, nivel, medio ancho; una bajada de medio metro o más y de más de uno en dos es una cascada) pone
  agua de verdad en el cauce con el río del motor (`StreamRiver`, `StreamSide`; el agua cae en hilos con `WaterParams::Strands`), sitios `stream`, `bank` y `pool`
  en `scatter`; nada de tierra seca crece dentro. El camino de la vega sigue siendo tierra: el puente son dos caras de piedra a sus lados. El bosque grande
  (`tools/realistic/bosque.py`): `mossed` pone musgo sobre cualquier malla y `skin` orienta una lámina sola (`mine.sheet` se descarta de espaldas si la rejilla va al revés);
  los árboles de adorno dentro del bosque son encinas o secos, para que todo pino en pie se pueda talar. El pueblo en ruinas
  (`tools/realistic/pueblo.py`, claves `air`, `crows`, `gates` y `story` de `look_real.json`): su aire es solo suyo, sobre la luz de la hora (`LookAir`, `RuinsView`), y la historia oculta va en `story.json` (`Incremental/src/Story.*`, `Game::Told`,
  test `incremental_story`): cada momento una vez, una frase como mucho, y nunca da recursos ni cambia el juego. El faro (`tools/realistic/faro.py`,
  `lamp`, `Incremental/src/LighthouseView.*`): la elección final (`choice` de `story.json`: encenderlo o dejar la isla en paz) sale cuando no queda nada que comprar, y encenderlo
  abre el prestigio: las vueltas (`rounds.json`, `Rounds.*`, README «Las vueltas», test `incremental_rounds`; ritmo de varias seguidas: `GBRenderTests incremental_skills rounds`): luces por gastar, barca de noche y otra llegada. Lo que se compre una vez y deba quedarse entre vueltas se añade a `Game::NewRound`. Cooperativo por internet con código de acceso (orden del usuario del 2026-12-25; se llama «Multijugador»): lo de cada persona va en `PlayerState` (`Players.h`, `Game::Me()`, `As`) y lo demás es de la isla; README «Varios en la misma isla», test `incremental_players`. Los demás jugadores son personas de MakeHuman (`people.json`, `People.*`, `PeopleView.*`, `--people=...`, test `incremental_people`; se rehacen en orden con `people.py`, el modo `bake` del test y `clips.py`: README de `tools/realistic`). La red (README «Multijugador», test `incremental_coop`): uno abre su isla y los demás van con el código, sin servidor por medio; toda acción nueva del jugador lleva su `Ordered` y su línea en `Orders.cpp`, `Coop.*` lleva el estado, `Net.*` los sockets (ENet, UPnP) y `Party.*` lo junta para la aplicación. Dormir y la barca son de todos (`Together`, `Game::Wait`: se espera a los demás y el anfitrión da la orden). Falta: ritmo entre varios. El mirador y el faro se abren con la mina (`gates`). Lo que vive y se mueve (`tools/realistic/fauna.py`, clave `life`, `Incremental/src/LifeView.*`): gaviotas,
  peces, delfines, mariposas, lagartijas, barcas y partículas, solo para mirar; `motion` en `decor` (`bob` = flota). Olas (`sea.surf`, `GB/World/Water/Surf.h`: `SurfAt` tiene copia en `lib/water_waves`, se cambian las dos),
  llegada en barca de una partida nueva (`arrival` de `story.json`, `Incremental/src/Arrival.*`, `--intro=<s>`, test `incremental_arrival`; `decks` = suelo del muelle), HUD
  holográfico en 3D (`HoloPlane.h`, `HoloUi.*`: todo panel nuevo va entre `m_Holo.Begin` y `End`, colores `Holo::`; `F` explora, dos veces lo fija; textos de la interfaz cortos, con palabras de videojuego y sin repetir un dato: «16/40» sin «te faltan 24»; la historia conserva su tono; por defecto los paneles van planos y solo lo que señala un sitio, `HoloPlane::InWorld`, en 3D; lo que dice sale de `HudData.*`, solo lectura y con el test `incremental_hud`; iconos en `assets/ui/incremental`, README «Lo que dice el HUD») guante (`tools/realistic/hands.py`) y muelle (`dock.py`, con las medidas de `inc_dock_long`). `m_Scene.Env.Time` mueve mar, cascada y viento. Rendimiento (`GB::ScenePerformance`, README «Rendimiento», `--savings`, `--perf`): oclusión por el suelo en CPU
  (`Occlusion.h`), sombras solo de lo que se ve, en tres cascadas guardadas entre fotogramas (`ShadowCascades.h`, `Environment::ShadowFar`; `lib/shadow_cascades`), versiones ligeras medidas (`MeshLod.h`) y lotes; test `render_savings`. Texturas en BC7/BC5 (`TextureCompression.h`, `TextureUse`; apagadas con llvmpipe; caché en `textures/` junto a la partida; test `texture_compression`). Luz rebotada y cielo tapado (`LightField.h`, `Scene::Field`, `bounce` en `look_real.json`, `--nobounce`; test `light_field`): se rehace en segundo plano al construir o talar. Muchas luces a la vez y faroles con sombra (`LampCells.h`, `LampShadows.h`, `lib/lamps`, `lib/lamp_shadow`; `shadow` y `lift` en `lights` de `look_real.json`, `RenderObject::LampShadow`, `--nolamps`; tests `lamp_cells` y `gl_lamps`). Materiales (README de `tools/realistic`, «Materiales»): color, normales, oclusión/rugosidad/metal y altura (`relief.py`), que da fondo a las superficies de cerca (`SurfaceMaps.h`, `Scene::ReliefReach`, `--relief=<m>`); solo fotos CC0 (Megascans no puede ir en un repo público). Apagado por defecto en el motor. Día y noche de 24 minutos (`Day.*`, `day` en `hands.json` y en `look_real.json`, README «El día y la noche», `--hour`, `--day-speed`; test
  `incremental_day`: a las 18 h es la foto de referencia; toda luz nueva que dependa de la hora sale de `keys`). La luz rebotada sigue al sol (`LightFieldDay`, `day.bounce`); faroles, ventana, fauna, sonido y claraboya de la mina tienen hora (`lights`: `always`, `early`, `hours`, `needs`, `shy`; `lanterns`; `hours` en `life`; postes en `tools/realistic/faroles.py`); la niebla se funde con el cielo de detrás y la del pueblo acaba a 70 m (`HazeReach`). En `--views`, las horas de más a menos luz. Mecánicas por hora (`hours.json`, `Hours.*`, test `incremental_hours`, README «Lo que se hace a cada hora»): faroles de los caminos que se encienden con E o con el farolero (oficio `lamplighter`) y suman a lo que paga la noche, y el encargo diario del barco en la pizarra del muelle; sus sitios salen de `byHand` en `look_real.json`. Con ventana oculta la hora es fija (18 h) salvo `--day-speed` o los estados `lanterns`, `lamplighter` y `order`. Menú de inicio, pausa y opciones de sonido, controles y gráficos (`MenuView.*`, `Options.*`, `Controls.*`, README «Menú de inicio y opciones»; teclas movibles: un texto
  que nombra una tecla la escribe `[E]`, `(E)` o `Tab`, o usa `KeyOf`; el nombre del juego está en `arrival.title` de `story.json`). Gestos del clic derecho, habilidades (Z, X, C) y niveles de herramienta (piedra, cobre, hierro, acero) por datos en `hands.json` (`gesture`, `skills`, `tiers`; `Skills.cpp`, `tools/realistic/tools.py`, README «Gestos, habilidades y niveles», test `incremental_skills`; su modo `pace` mide el ritmo de las compras: pasarlo al tocar la economía). Los autómatas viejos de la historia se reparan (`elders.json`, `Elders.*`, clave `elders` de `look_real.json`, modelos en `tools/realistic/elders.py`, README «Los autómatas viejos», test `incremental_elders`): cada uno da una sola virtud y es opcional. La arcilla de la vega (`clay.json`, `Clay.*`, clave `clay` de `look_real.json`, modelos en `tools/realistic/alfar.py`, README «La arcilla y el horno viejo», test `incremental_clay`): horno, tejas, tres obras y el alfarero; rama opcional tras el canal. El jardinero (`garden.gardener` de `hands.json`, `Garden.cpp`) y el banco de carpintero de la F4 (`carpentry.json`, `Carpentry.*`, muebles en `tools/realistic/fuster.py`, README «El banco de carpintero», test `incremental_carpentry`): rama opcional, a mano. Las bajadas (`rides.json`, `Rides.*`, modelos en `tools/realistic/tirolina.py`, README «Las bajadas», test `incremental_rides`): montado en un tronco por el canal y la tirolina de la mina a la cala; solo bajan, con la carga; al mover un poste o poner algo alto bajo el cable, pasar el test. La hoz, la caña y el farol de mano (roles `reap`, `fish` y `light` de `hands.json`, `fishing.json`, `Fishing.*`, modelos en `tools/realistic/campo.py`, README «La hoz, la caña y el farol de mano», test `incremental_fishing`; `spots x y` busca sitio a una mata de esparto): rama opcional desde la F3, a mano; el farol no ocupa ranura. Las cajas de venta pequeñas del bosque y de la cámara de la mina (`stalls` con `cost` en `economy.json`, `box` de `mine.json`, `Game::BuyStall`, README «Las cajas de venta pequeñas», test `incremental_boxes`): se montan una vez y pagan el 80 % de la cala. El pueblo vuelve (`village.json`, `Village.*`, clave `village` de `look_real.json`, modelos en `tools/realistic/regreso.py`, README «El pueblo vuelve», test `incremental_village`): una parte más en cada vuelta desde la segunda (fuente, fragua, mercado, casa de Catalina, plaza en fiesta); opcional, se queda entre vueltas; `needs`/`until` de `decor`, `lights` y `effects` aceptan `village:<parte>`. Césped tupido (`GB/World/Lawn.h`, `LawnGpu`, `Scene::Lawns`, `--grass=ultra`, README «El césped tupido»): briznas que saca la GPU, sin lista; las ráfagas de `lib/gusts` son para los árboles también. Matas bajas escaneadas (`tools/realistic/flora.py`, materiales `flora_*`, `crownNormals`; versión `_far` con menos hojas y más anchas: una tarjeta plana toma otro color con el sol bajo). Aire iluminado (`AirVolume.*`, `Scene::Air`, clave `mist` de `look_real.json`, `--nomist`, README «El aire iluminado», test `gl_air`): niebla en celdas con sombras del sol y de los faroles, y las partículas toman su luz. Hojas de árboles y hiedra de fotos (`tools/realistic/crowns.py`). Telemetría (`Telemetry.*`, `bench.json`, opción «Medir rendimiento», `--telemetry`, recorrido `--bench`, informe `Incremental/tools/telemetry.py`, README «Medir el rendimiento», test `incremental_telemetry`): lo que pueda dar un tirón lleva su `m_Telemetry.Event`, y una fase nueva de la GPU, su marca en `Renderer::TimerMark`; los ficheros nunca llevan datos personales. Falta: viento de los árboles con las ráfagas de la hierba y medir FPS
  en una GPU de verdad (el usuario tiene una GTX 2060; menos de 4 M de triángulos por fotograma en la cala con las sombras guardadas, al principio 16,8).

## Pendiente

- **Dirección: de simulación a relato** (2026-12-11): `docs/SIGUIENTES_PASOS.md` § «Dirección», líneas D0-D5 (lo que ves es verdad, primera hora que
  enseña jugando, personas distinguibles, capítulos, biomas que obligan a decidir, ritmo de generaciones). Van antes de los pasos 4-7.
- **Identidad visual** (2026-12-11): `docs/SIGUIENTES_PASOS.md` § «Identidad visual», V1-V5 (personas, pueblo legible con patrón de casas
  hacia la plaza, recursos, luz, interfaz tranquila).
- **Distribución del pueblo** (2026-12-11, `docs/DISTRIBUCION_PUEBLO.md`, provisional ahí): gramáticas de asentamiento por datos
  (`assets/data/layouts.json`, `GB/Game/VillageLayout.h`). Hecho: fase 0 (línea `layout:` por clan en `GBSim --report`: en banda, error de
  cara, plaza, legibilidad 0-100) y fase 1 (`hearth_ring`: zona de cada edificio en `buildings.json` con `homes`, `civic`, `sacred`, `market`;
  bloque `layout` opcional con `band`, `face`, `plaza`; plaza de 6 m reservada en `SiteFits` salvo hogar, piedra del saber y tótem; bandas
  como preferencia en `Prefer`; `PlaceSiteTurned` gira cada edificio hacia el hogar, también casas y almacenes mejores con `LayoutPlacement`).
  `GBSim --layout=<f.csv>` guarda distancia, rumbo y giro de cada edificio por zona. `hearth_ring` es solo la primera gramática: no hacer
  pueblos circulares por defecto. Regla: la distribución decide dónde, nunca si se construye. La puerta, la huella y los puestos ya respetan el giro (`SiteFrontTurned`). Test
  `village_layout`. Fase 2 en curso (2026-12-12): `VillagePlan` elige al asentarse entre `hearth_ring`, `river_line`, `road_line` y
  `lineage_clusters` por hechos medidos del sitio, con gusto por clan e histéresis (línea `village:` de `--report`); vista: `GBSim --layout-demo [--town]`
  + `tools/village_layout_png.py`. Pueblos naturales (`jitter`, `skew`, calle que sigue la orilla) y primera retícula (`grid_city`: `requires`
  `writing` y casa del consejo o del jefe; `LayoutSnap` pone cada edificio en su parcela). Fase 3, primer corte: `layout.repel` (lo que huele o quema guarda metros de
  las casas) y `layout.seek` (junto a qué edificio o `zone:<zona>` quiere estar), `LayoutTradeScore`, talleres como trabajo de la casa del
  hogar, línea `trades:` del informe. Campos al sur y hacia el agua (`fieldSouth`, `fieldWater` en `layouts.json`) y calles y plaza pisadas en `Trails` (`streetWear`, `LayoutStreetPoints`, línea `streets:`). Gramáticas que ocurren en partida (clanes conocidos y comercio en `TribeOutside::Known`, `VillageFactsMoved`, gusto por clan y mundo; 20 semillas: corro 19, río 14, camino 10, linajes 6), solares cívicos (`civicLots`, `layout.lot`; desde el primer día: un sitio con otro edificio encima pasa el solar al siguiente libre, `CivicLotsOf`), banda `defense`, plaza que cede y `VillagePlan` guardado (`village`; la fixture `tests/data/saves/tribe_k0.json` hay que regenerarla en Windows). Oficios por su recurso (2026-12-12): `works`/`worksAt` de un edificio (puesto de pesca, embarcadero, cabaña del leñador, parque de troncos, zona `work`) lo pide el planificador cuando el clan ha traído `worksAt` de esos objetos (`EconomyState::Brought`, por casa en `BroughtBy`; uno más por cada 4 veces, hasta uno por cada 15 vivos); su `storeCap` solo guarda sus objetos y es el primer destino de ellos (`ClanStores::Destination`); `layout.seek` acepta `node:<tipo>`, `item:<objeto>`, `forest` y `water` (`LayoutFrame::ResourceGap`), y la casa de una familia que trae sobre todo un objeto nace junto a su lugar de trabajo (`Tribe::HouseholdWork`). Línea `works:` del informe. Fortín en el cerro (`hill_fort`, corro apretado con la empalizada en el borde) y puerto (`harbour`, calle a 14 m de la orilla con almacenes, mercado y oficios delante y casas detrás) por dos hechos nuevos del sitio (`VillageSiteFacts::Rise`: el centro sobre el suelo a 40-70 m; `Open`: agua que sigue 50 m o más desde su orilla, lago o mar y no río; pesos `rise` y `open`); la zona `work` tiene banda en cada gramática. Demo de las siete formas: `GBSim --layout-demo` + `tools/village_layout_png.py --river`. Especialización por comercio (paso 4, 2026-12-15): cada clan lleva un libro de comercio (`TradeLedger` en `EconomyState`, guardado: `trade`) que escribe `ClanWorld::UpdateLedgers` cada `trade.demandEvery` s (`rules/diplomacy.json`): lo que sus socios no tienen y él sabe recoger (los `exportGoods` mejores: más si el socio no sabe dónde recogerlo y si el clan ya lo trae mucho) se recoge además de su existencia, si tiene `exportFedDays` días de comida (`Export`, memoria `demandMemory`, tope `exportMost`; `TradeTarget` lo suma en la recogida y en el reparto de oficios); un bien que llega `contractDeals` veces es un contrato (caravanas de hasta `1 + caravan` veces `maxUnits` y encuentros más frecuentes) y, si no es comida ni lo piden sus obras, el clan deja `rely` de su objetivo a la importación (`Relied`); si deja de llegar `lapse` s y le falta, lo recoge él mismo (`SelfSupply`) y lo pide antes a los otros clanes. Dar comida nunca deja sus días de comida (lo que come antes de que se estropee, `FoodStock::DaysWithout`) por debajo de `foodFloorDays` (`StoreView::Keep`): solo sale la que se pudriría sin comer o la que sobra del suelo. Con socio comercial, un sitio rico en un bien que no se come puntúa más (`migration.tradeRich`); con un contrato el puesto de comercio se pide antes. Línea `economy:` del informe y `tools/village_layout_png.py --economy=<informe>` (qué sale, qué entra, qué produce para fuera y de qué depende, sobre cada pueblo). Barrido templado semillas 1-8, 8 días, 3 clanes (antes→después): muertes 0=0, vivos 202→198 (nacimientos), técnicas 183→185, trueques 221→259, regalos 168→249, casas 73→71, talleres 71→67; 18 de 32 clanes mandan fuera su bien de exportación y 24 dependen de una importación. La semilla 7 empeora un clan que no llega a conocer a los otros (no comercia). Falta: sanador tranquilo, que la forma del pueblo (no solo sus oficios y el mercado) cuente su economía, y una captura cenital. En Linux con GCC 13, `-DGB_WARNINGS_AS_ERRORS=ON` ya fallaba en
  master (`IsTool` sin usar en TribeEconomy.cpp, `-Wdangling-reference` en Workshops.cpp).
- **Edades del material** (2026-12-15, `GB/Game/MaterialAges.h`, test `material_ages`): `ages` de `rules/knowledge.json` (piedra/sílex, barro,
  cobre, bronce/estaño, hierro, carbón, silicio/arena; cada una con sus `materials` y sus `techs`). No son eras (T181: nada espera por ellas): el
  clan está en la última edad de la que sabe una técnica. Su **frontera** son los materiales de las edades que no ha alcanzado, hasta la siguiente,
  que no ha encontrado (`UseLearning::Have`) y cuya técnica tiene el escalón abierto o el siguiente. Con lo básico cubierto y nada que le falte
  ahora, cada `expeditions.prospect` s (`exploration.json`, 600; 0 = nunca) manda **prospectores** a buscar el primero (`Expedition::Prospect`,
  guardado; va cualquiera, nadie tiene que saber recogerlo aún; suceso `prospect`). Al encontrarlo, la técnica de esa edad va primera entre
  los objetivos (`MaterialAges::Goal` en `Tribe::UpdateGoals`, antes de `UseLearning::NextStep`). Línea `age:` de `GBSim --report`. Falta:
  orden `game ages` y la edad en la UI del árbol (`TechTreeView`), y medirlo en una partida larga (qué día cambia cada clan de edad).
- **Rocas que se pican** (2026-12-16, D0, `GB/Game/Quarrying.h`, tests `quarrying` y `scenery_yields`): cualquier roca del mundo («Rock N») se
  convierte, cuando hace falta, en el nodo de piedra de su tamaño y de su tipo (ver «Piedras por tipo») (`Quarrying::RockDef`: entre los nodos de `nodes.json` con `spawn.prop` `rock` y
  sin `stack`, el de `scaleMin..scaleMax` que contiene el tamaño de la roca, su muro / 0,75; guijarro `loose_stones` a mano, `rock_small`, `rock`,
  `boulder`). `FarmZones::SceneryDef` lo usa también al despejar un campo. El jugador: `game quarry <x z> [prioridad]` o «Picar» en el radial
  sobre una roca (`PickSceneryTree` acepta rocas); la IA: `economy.quarry` (`reach`, `want`, `batch`, `every`; con lo que pide el nodo, un pico,
  si su plan pide piedra o conoce menos de `want` nodos de piedra junto al campamento). `UndergrowthNodeOf`/`UndergrowthPartOf` y
  `SceneryDecorations` (el tocón) en `GB/Game/Scenery.h`, compartidos por el editor y el test.
- **Piedras por tipo** (2026-12-16, D0, `GB/Game/Masonry.h`, `assets/data/stones.json`, test `stone_kinds`): `geology` de `rocks.json` reparte
  provincias de piedra por tipo de mundo y zona (`RockGeology::Pick`, celdas de `cell` m; el primer tipo de cada kit es su receta propia); cada
  receta con `stone` lleva su piedra y `GeneratedWorld::RockStoneIds` la de cada roca (y `SceneryProp::Stone`); la capa de roca del terreno toma el
  tinte de su provincia. Nodos `rock_<piedra>`/`boulder_<piedra>` (`spawn.stone`, `Quarrying::RockDef` los prefiere) con su bloque
  (`granite`, `marble`, `quartz`, `basalt`, `slate`) más escombro `stone`; `hardness` de un nodo (0-10): golpes de más por recogida, menos con
  la potencia de la herramienta. Cada fase con piedra acepta los cinco tipos (`substitutes`); la obra recuerda lo entregado (`Built.<objeto>`)
  y `ClanMasonry` (por `TribeContext`) suma los bonos de `stones.json` según la parte de piedra de su tipo: defensa, conserva y `storeCap`
  de almacenes, calor y descanso bajo su techo, cultura cerca, curación junto al cuarzo, ánimo. Aspecto: materiales `masonry` en
  `visuals.json` (`base` se cambia por el `kind` de la piedra; `wash`, el barro de paredes, suelos y cúpulas, y `roof`, la paja, se dibujan con
  el `wall` y el `roof` de esa piedra: mampostería `rubble` (`rubble_veined` el mármol) y losas solapadas `slabs` con musgo, de su color; un suelo (primitiva de menos de 25 cm de alto) sigue de tierra; en las piezas glTF, con coordenadas proyectadas en
  hiladas, `VisualCache::Projected`; las obras de otra piedra no se instancian).
  `game stones`, línea `stones:` de `GBSim --report`, `building <id> [fase] [progreso] [x z] [nombre] [piedra]`. **Estilos de casas** (ocho, por
  el material de paredes y techo: ver «Piezas visuales»; techos vestidos rectos con `Smoothed`/`RidgeShell` en SceneVisuals; texturas `rubble`,
  `slabs`, `shingles`, `logs`, `plaster`, `tiles`, `half_timber`, `corrugated`; `SiteDemand` pide un sustituto con receta solo si el clan lo guarda,
  `RecipeBook::Makes`). Ventanas y cristal bajo la chapa (`windows` de `wall_glazed`). **Materiales refinados** (2026-12-16):
  `glass` (vidrio: arena, cal y carbón en el horno; técnica `glassmaking`, escalón 4, y edad `glass` de `ages`, que manda prospectores a por arena) e
  `iron_sheet` (chapa: lingote de hierro y carbón en la forja; `sheet_metal`, en `later.json`, abre la casa de cristal `glass_house`, cuyas paredes
  piden vidrio y su techo chapa). `fittings` de `stones.json` (`Fitting`, `FittingsOfBuilding`, `Combined` en Masonry.h): lo que un edificio tomó
  de cada material refinado da sus bonos genéricos (vidrio: descanso, compañía, curación, ánimo; chapa: calor, conserva, `storeCap`, defensa) con
  los de su piedra. Un estilo tiene su propio `share` (vidrio 0,15: un poco de vidrio pone ventanas); los techos aceptan chapa en lugar de hierro
  en lingotes. Falta: ver en una partida larga que la IA llega a hacer vidrio y chapa. Falta de los estilos: que la IA prefiera un estilo y la cúpula del horno. Falta: que la IA elija la
  piedra, la piedra en la ficha del edificio (UI), regenerar en Windows los hashes de `rocks` y las imágenes golden con rocas.
- **Desierto sin comida** (2026-12-12): ningún mapa de desierto (semillas 5-12) tiene un nodo de comida (`GBSim --count-nodes --biome=desert`): los clanes viven
  de las bayas secas iniciales. Arreglado: el cobijo común (D102) solo cuando es el techo más barato por cama que falta (`PlanBuildingNeeds`), la hierba de
  duna se arranca (PullFiber vale para todo nodo que lo nombra), cimientos de la casa familiar con ramas y `migration.afterNoFood` (1200 s). Falta: comida
  del desierto por datos (palmera datilera y oasis, fruto de cactus, caza de la fauna del desierto) o que el clan migre fuera del mapa hacia el agua.
- **Orden de los siguientes pasos** (2026-12-09): `docs/SIGUIENTES_PASOS.md` (qué falta para completar la visión, en qué orden, dónde se toca
  y cómo se da por bueno). Provisional ahí hasta llevarlo a `../documentation/04_produccion/`.
- **Atalaya (`watchtower`) y despensa de tinajas (`jar_store`)** (2026-11-03, ../documentation/01_diseno/PROGRESION.md §4.1): datos, C++ y visuales escritos y renders en
  `../documentation/img/edificios/`. Compila en Release y `ctest -C Release` pasa salvo los fallos ya conocidos (`editor_*`, `golden_images hills_grass_trees`).
  Falta: compilar con `-DGB_WARNINGS_AS_ERRORS=ON` y la Debug, y ver en una partida larga (o QA de simulación) que el planificador los levanta.
- `settlement_test` comprueba el número exacto de edificios (`file.size() == 61`): subirlo al añadir uno.
- Vasijas como objeto (contenedor del almacén) hechas en el horno: hoy las tinajas de la despensa son ladrillo cocido y arcilla.
- Huecos del árbol sin edificio: `fishing`, `trapping`, `butchery`, `shamanism`, `storytelling` (../documentation/01_diseno/PROGRESION.md §6.8). Corral (sin animales de cría) y pozo de piedra.
- **Obras en el terreno** (`GB/Game/Earthworks.h`, pestaña «Obras» de la colonia en `Editor/src/ColonyWorks.cpp`, `game works ...`, test `earthworks`):
  nivelar, desbrozar y repoblar los hacen los aldeanos. Falta: una roca o árbol que el clan no sabe quitar deja sus parcelas esperando (la obra no
  acaba), el relleno no gasta tierra, y documentarlo en `../documentation` (el repo de documentación no estaba en el contenedor).
- **Fauna por hábitat** (`GB/World/Habitat.h`: `HabitatDef`, `HabitatAccepts`, `HabitatProbe`; `GeneratedWorld::Probe()`): cobertura (`Biome`),
  zona climática (`ClimateZone`), agua y pendiente. Animales de la ecología: `"habitat"` de cada especie (las de taiga, tundra, estepa, desierto y
  humedal en `assets/data/fauna.json`; el lobo es además depredador de combate; `dune_grass` es la planta de las dunas). Aves y peces del mundo:
  `BirdHabitat`/`FishHabitat` en código (buitres en estepa y desierto, garzas junto al agua, truchas en el agua dulce de taiga y tundra). En el
  editor: `ecology habitat [especie] [x z]`, `ecology where`, `visuals creatures`, `fish vultures|herons|trout`. Falta: llevar a
  `../documentation/02_tecnico/gameplay/FAUNA.md` el borrador de la sesión del 2026-12-08 (el repo de documentación no estaba en el contenedor).
- **Conjuntos de edificios** (2026-12-08): hechos en código, datos, UI (hoja del poblado y descripción de cada edificio) y test `ensembles`. Falta:
  documentarlos en `../documentation/01_diseno/PROGRESION.md` (el repo de documentación no estaba en el contenedor), medir en GBSim/laboratorio cuántos
  conjuntos completa un clan en una partida larga y ajustar los bonos.
- **Biomas con más contraste** (2026-12-08): el desierto (mundo y zona del continente) es un mar de arena (`TerrainNoise::DuneField`, parámetros de erg
  del nodo `dunes`): dos trenes de dunas cruzados, ergs entre llanos de grava (reg) y mesetas con paredes de roca. `Terrain::SetGroundTint` tiñe cada
  capa por lugar (`GroundTintOf` en WorldGen.cpp: arena de crema a óxido, reg pardo, verde/oro/rojizo por zona del continente) y las rocas del
  continente usan el kit de su zona. Falta: regenerar en Windows los hashes del desierto del generador 4 en `tests/rocks_test_hashes.inl`
  (`GBSimTests rocks --print`; en Linux no coinciden; también los alpinos: el generador 4 alpino tiene ahora cordillera), revisar las imágenes golden en
  Windows. Pase de luz y color (2026-12-08): bruma con tinte de sol (`FogTint`), cielo y sol más cálidos, contraste en potencia alrededor del gris
  medio (el pivote lineal en 0,5 recortaba los verdes oscuros a lima puro), follaje y hierba oliva, roca de granito gris. El alpino del generador 4
  tiene una cordillera de crestas hacia el borde (`MapSize`), riscos, estratos, desprendimientos y nieve por pendiente y orientación (`Aspect` de
  `snow_accumulate`). Sotobosque (matorral, troncos caídos, tocones) hecho; sabana con acacias (porte de frondosa `Style` 4, pasada propia en la estepa); el humedal con charcas y niebla baja verdosa por zona (`WorldInstance::ApplyLocalAir`, solo editor). País de cañones al este del desierto (`CanyonFrom` del nodo `dunes`, mesas en cinco estratos con taludes), ondulaciones asimétricas, juncos en las orillas del humedal, islas de costa irregular, mar turquesa, y aire por zona (taiga, tundra, desierto, estepa). Banco: media 57,2. La sabana (estepa caliente, `ClimateSample::Temperature` sobre 0,55-0,75) tiene el cielo entero dorado y la paja cálida (banco: 64,6 la del plan, 56,6 la del generador). Falta: árboles de pantano, río en el cañón.
- **Forma de los biomas** (2026-12-08): el banco mide también la forma (`forma`: máscara de cielo, altura y dentado del horizonte, orientación y
  reparto de bordes, masas en 32x24); media 51,3 (color 59,6). Fondo lejano (`GB/World/Backdrop.h`, `WorldInstance::BuildBackdropLand`, test
  `backdrop`): fuera del mapa, cordilleras dentadas (alpino, taiga), colinas (templado, humedal; peladas en la tundra), mesas en estratos (desierto,
  estepa), islotes hasta el horizonte (isla, archipiélago) y, al este del desierto, la meseta con la garganta (`TerrainNoise::CanyonGorge`,
  la misma en el mapa y fuera, río pintado al fondo). Acantilados marinos (`CliffHeight` de `island_shape`), taiga de piceas altas, humedal con
  árboles de pantano grandes y más charcas. Ningún árbol en agua u orilla (filtro final en WorldGen). Los buitres solo se separan de otros buitres.
  Falta: agua de verdad en la garganta, musgo colgante, arcos y farallones en la costa, isla y archipiélago con encuadres más parecidos.
- **Mundos grandes y laboratorio de tribus** (2026-12-08, primer hito del generador v5; revisión de arquitectura de esa fecha en la conversación,
  sin llevar aún a `../documentation/02_tecnico/`): `GB/World/Plan/` (GB_WorldGen) hace el plan de un mundo de 32 a 256 km en una rejilla de
  256 m (`BuildWorldPlan`: continentes, cordilleras, temperatura por latitud y altura, lluvia del viento con sombra orográfica y alisios, drenaje
  con `ComputeDrainage`, ríos y lagos por cuenca, biomas ecológicos del catálogo `assets/data/world/biomes.json`) y su resumen por regiones de 4 km
  (`WorldSummary`/`BuildRegionSummary`, función pura de plan + clave: rendimientos por estación, agua y coste de viaje). `GB/Game/WorldLab.h`
  (GB_Sim) simula cientos de tribus abstractas sobre una rejilla de 1 km (forrajeo, reservas, nacimientos y muertes, migración, fisión, luchas
  y tratos) y da un informe por bioma: `GBSim --world-lab --seed=7 --world-km=256 --tribes=300 --years=150 --out=<dir>` (unos 15 s; mapas PPM, que
  `tools/world_lab_png.py` pasa a PNG). Tests `world_plan` y `world_lab`. Falta: objetivos de área por bioma en el plan (la selva y el manglar
  salen muy pequeños), especies y comunidades en datos (hoy los rendimientos van por bioma), región a 8 m y chunks, tecnología y edificios en
  la simulación abstracta, y documentarlo en `../documentation`.
- **Fase nómada y puente de niveles** (2026-12-08, H1 y H2 del plan de la visión: clanes nómadas que se asientan): `GB/Core/Jobs.h` (pool de
  hilos de GB_Core, `ParallelFor` determinista: cada índice escribe solo lo suyo y lo compartido se reconcilia después en orden; el resumen
  regional y la fase nómada lo usan). El plan tiene suelo: `Fertility` y `Materials` por celda (`WorldMaterial`: arcilla, sílex, piedra, sal,
  junco, arena, cobre, estaño, hierro, carbón, grano silvestre; cada uno nombra su objeto y su nodo de la era 1). `GB/Game/Nomads.h`
  (`NomadWorld`): 6-8 bandas en un mundo de 64 km, día a día en dos fases (piensan en paralelo, actúan en orden), órdenes del jugador
  (`auto|goto|explore|camp|forage|settle`, `ParseBandOrder`), caminos A* alrededor del agua, niebla por banda, campamentos e invernada,
  técnicas aprendidas acampando junto a cada material (`BandSkill` -> ids del árbol), `EvaluateSite` con avisos (`SiteWarning`: asentarse
  libre con aviso) y campos con cosecha. `GB/Game/NomadMap.h`: mapa 2D de estrategia sin ventana. `GB/Game/SettleBridge.h`: el sitio se
  vuelve un mapa local del generador existente (`LocalWorldFor`), los nodos siguen al suelo (`NodesForGround`), la banda es la semilla del
  clan (`SettlersOf`) y `NomadWorld::SetDetailed/SyncDetailed` guardan un solo estado entre niveles. `GBSim --nomads --seed=7 --years=3
  --out=<dir> [--orders=fichero]` deja informe, sucesos, mapas y `handoff.txt` con la línea `GBSim --from-plan=x,z --plan-seed --plan-km
  --members --know` que juega el clan completo. Tests `nomads` y `settle_bridge`. Falta: el mapa local por zona climática (tundra, sabana y
  taiga salen como templado con menos o más bosque), llevar el estado del clan completo de vuelta en la misma partida (editor), el mapa de
  estrategia en el editor, y documentarlo en `../documentation`.
- **Vivienda por tipos y mendigos** (2026-12-08, H3): `GB/Game/Housing.h`. Un edificio con camas lleva `"housing"`: `family` (por defecto: hogar
  de una familia, como antes), `common` (camas de cualquiera; la taberna) o `barracks` (adultos sin pareja ni hijos; `Tribe::Unattached`). Una vez
  que el clan tiene un edificio con camas, quien duerme fuera (`SleepSpot` cae en `CampSpot`) es sin techo; a los 2 días, mendigo; a los 10, vive en
  las afueras (`HousingLedger`, registro del clan y `--report`: `housing:`). Solo estado: aún no cambia lo que hacen. Falta: un barracón y una casa
  común en los datos (con visuales), que los mendigos pidan y los de las afueras levanten su choza, porteadores como rol propio y salida de
  producción guardada en cada edificio (hoy el almacén del clan y `ClanStores`).
  Paso 4 (2026-12-09): `barracks` (barracón, `timber_framing`) y `common_house` (casa común, `storytelling`; no confundir con `commons`, el
  lugar del gremio), con modelos hechos de las piezas de la casa larga y de la choza; el planificador pide la casa común cuando hay gente sin
  techo (`SettlementFacts::Unhoused`) y el barracón con cuatro o más adultos sin pareja ni hijos y camas cortas (`Unattached`); un mendigo o
  uno de las afueras con hambre pide y el clan le da comida del almacén (`UpdateHousing`, en el registro). Falta: porteadores como rol
  (toca el reparto de oficios) y la producción guardada en cada edificio.
- **Linajes de fauna y grano por hábitat** (2026-12-08, H4): `"lineages"` en `assets/data/world/biomes.json` (`LineageDef`: caza, pesca y grano
  silvestre con sus biomas). El plan forma una población de cada linaje por región de población (Voronoi de `populationScale`), moldeada por su
  clima (más grande y grasa en el frío, más pequeña en lo seco; el grano según su clima ideal) y por azar (`WorldPlan::Populations`, `Life`,
  `PopulationName`: «uro grande de estepa»). La caza y la pesca del resumen llevan su `Nutrition`; el grano (`GrainQuality`) multiplica las
  cosechas de las bandas asentadas. El informe de `--nomads` lista la fauna y el grano de cada poblado. Falta: que el mapa local cree esos
  animales con su tamaño (hoy usa las especies de `fauna.json`) y llevar las variedades de grano a los cultivos del clan completo.
- **Pueblos: relaciones, caminos y bandoleros** (2026-12-08, H5, `NomadWorld`): relación por pareja (-1..1, `Relation`, `Allied`, `AtWar`) que
  sube al tratar (las bandas que se cruzan, y los poblados cada `TradeEvery` días por su camino: comida del rico al pobre y técnicas a medias)
  y baja con peleas (el hambriento ataca), rivalidad por tierra solapada y riñas; aliados desde 0,6, guerra desde -0,6 (incursiones hasta que
  se cansan y hacen las paces). Poblados en paz a menos de `RouteRange` abren un camino (A*, `Routes`, `RoadAt`) que abarata el paso y se
  gasta con el uso. Un poblado con hambre 60 días pierde gente que se echa al monte (`Band::Bandit`, banda propia): asaltan y se dispersan a
  los 2 años. Mapa (caminos, lazos verdes y rojos, bandoleros) e informe (§ «Pueblos»). Falta: llevarlo al clan completo y al editor, comercio
  de materiales (no solo comida) y que el jugador elija aliarse o pelear.
  Paso 5 (2026-12-09): el jugador decide (`NomadWorld::Propose`; `nomads ally|peace|war <banda>` y botones en «Nomads»; test `nomads`).
- **Trozos del suelo y streaming** (2026-12-09, H6): `GB/World/Plan/PlanChunks.h` (GB_WorldGen, solo CPU). El plan baja al suelo en trozos de
  512 m (una muestra cada 4 m): relieve bicúbico del plan más detalle por pendiente, ríos con meandros y cauce según su caudal (`Flow`), lagos a su
  nivel (`WorldPlan::WaterLevel`, nuevo), mar, biomas del plan mezclados por manchas y yacimientos de los materiales de cada celda
  (`ChunkNode`, id estable). Cada muestra es función pura de su posición: dos vecinos hechos por separado comparten el borde y un trozo soltado se
  rehace igual. `ChunkStreamer` construye en paralelo (Jobs) lo cercano a sus focos y suelta lo lejano (histéresis y tope); las obras
  (`ChunkEdit`) se guardan para siempre y `Stitch` da un `Heightmap`. `GBSim --nomads --chunks[=m]` lo mueve con la banda del jugador y los
  poblados (unos 12 ms por trozo, unos 160 KB cada uno) y deja `ground.ppm` y `ground_village.ppm` (`RenderChunkGround`); test `world_chunks`.
  Falta: dibujar los trozos en el editor (mallas por trozo como `WorldTilesGpu`), árboles y rocas por trozo, y que los aldeanos y animales
  vivan solo en los trozos cargados.
- **Mapa local sobre el suelo del plan** (2026-12-09): `BuildPlanLocalGround` (PlanChunks.h) corta del plan el suelo de un mapa local (las
  mismas muestras que los trozos, centrado en el sitio): cada lago un `LakeBody` con máscara, el mar uno (`Sea`), cada río del plan una
  polilínea por su cauce (`RiverWarp` invertido por Newton), biomas locales, arboledas según la madera del bioma, sequedad y humedad.
  `WorldDesc::Ground` lo pasa al generador (`PlanTerrain` en WorldGen.cpp: sin grafo ni erosión, capas de material desde los biomas locales).
  `UsePlanGround` (SettleBridge.h) lo usa: `GBSim --from-plan` juega el clan en el suelo real (`--generic-ground` vuelve al de antes) y el
  editor carga un sitio con `generate plan <x> <z> [semilla] [km] [tamaño]`. Los cauces son ahora curvas Catmull-Rom entre centros de celda y
  los lagos acaban en un ribazo, no en un arco. **Sigue lo afinado de los biomas**: cada bioma del catálogo nombra su zona climática
  (`"zone"` en biomes.json, `WorldPlan::BiomeZones`); `PlanZonesAt` mezcla las zonas entre celdas y el mapa local es un `Continent` con los
  campos de zona, temperatura y variante (`HasClimate`): sus árboles, rocas, tinte de suelo y hierba, aire y fondo lejano por zona salen solos.
  El relieve por zona del nodo `zone_relief` es ahora una función (`ZoneReliefAt`, ClimateNode.h) que también usan los trozos (estepa
  gastada, montículos de taiga, crestas y afloramientos de tundra, dunas). Los árboles salen según el bosque real del mapa (`ForestShare`).
  Límite del bosque por altura en los trozos (frondosa a conífera de 1 100 a 1 500 m, prado sin árboles de 1 500 a 1 850 m). Un mundo
  pequeño seca su interior y moja sus llanos como uno grande (`ScalePlanShapes`: `InlandDecay` y `RiverArea`; la humedad lee el caudal
  relativo a `RiverArea`); el desierto del catálogo es cálido (desde 8 grados; los secos fríos son estepa).
  Banco: tomas `plan_*` en `tools/biome_bench/shots.json` (`--shots <fichero>` prueba sitios y cámaras candidatos) (`world: "plan"`, sitios de `GBSim --plan-sites`), para comparar cada bioma del
  plan con el del generador. Mapa cenital de los biomas con máscara y leyenda: `GBSim --biome-map --out=<dir> [--plan-km=64] [--mpp=32]`
  y `python tools/biome_map.py <dir> --sites tools/biome_bench/shots.json`. Falta: selva y humedal sin sitio claro en el plan de 64 km,
  guardar `Ground` en las partidas (hoy se rehace desde el plan y el sitio) y que el editor juegue el clan del poblado de la fase nómada.
- **Fotos de los pueblos y crecimiento en siglos** (2026-12-09): `GBSim --nomads --years=100 --photos=5,100 --out=<dir>` hace una foto cenital de
  cada poblado (`RenderVillage` en `GB/Game/NomadMap.h`: suelo de los trozos, una choza por familia, granero, campos por sus hectáreas sin
  cruzar agua, caminos por su desgaste, empalizada si ha peleado, árboles del bioma talados alrededor según gente y años) y
  `python tools/village_photos.py <dir>` las pone lado a lado (`photos/pueblos.png`, `pueblo_<id>.png`). Para que un pueblo crezca en un
  siglo: campos de 0,6 ha por persona, granero de 400 días que se pudre menos (`GranaryDecay`), incursiones menos mortales y **fisión**
  (`FissionAt` 90: un tercio funda una aldea hija a menos de 9 km; parentesco 0,7). Semilla 7: de 8 bandas de 25 a 27 poblados y ~1 400
  personas en 100 años (unos 25 s). Nombres de banda únicos. Falta: el banco visual en 3D (editor) de esas mismas fotos.
- **De nómada a sedentario** (2026-12-09, `Tribe::SurveySite`/`SettleAt`, `MigrationRules::Rooted`, pestaña «Hogar» del modo colonia en
  `Editor/src/ColonySettle.cpp`, `game settle [x z] | here <x z>`): el jugador elige dónde se asienta el clan mirando lo que el clan sabe del sitio
  (solo informativo); un clan asentado no se muda; la IA se asienta sola con `rooted` edificios en pie, y el clan de `GBSim --from-plan`
  empieza asentado (la banda ya eligió el sitio en la fase nómada). Agricultura: `farming.frostMargin`,
  `harvestRush` y `workers` (`economy.json`). Falta: verlo en una partida y documentarlo en `../documentation` (EXPLORACION.md, AGRICULTURA.md).
- **Árboles como datos y como madera** (2026-12-09, «árboles que son nodos de recurso»): `assets/data/trees.json` (`GB/World/TreeLibrary.h`,
  como `rocks.json`): especies con nombre (`oak`, `spruce`, `acacia`...: arquetipo, porte, copa, zonas, biomas, `warmth` y su `node`; las coníferas no pasan de 0,66, unos
  16 grados al año: ninguna en la selva, que comparte la zona templada) y los kits de recetas de
  cada tipo de mundo, que `WorldGen` lee por índice (tamaños fijos: desert 3, common 7, temperate 3, sea 3, continent 16; la biblioteca de serie es el
  código de antes, bit a bit). `GeneratedWorld::TreeSpeciesIds` nombra cada receta y `SceneryProp::Species` la lleva a los clanes. Un nodo dibujado
  como árbol toma la especie del árbol del mundo más cercano (`ResourceGround::TreeVariantAt`). Cada especie tiene su nodo en `nodes.json`
  (`oak_tree`, `spruce_tree`, `palm_tree`, `dead_tree`...: madera y ramas propias; sin `spawn` por bioma: salen de los árboles del
  mundo, y `UnplacedNodes` los cuenta). **Cualquier árbol del mundo se tala** (`GB/Game/Felling.h`): se convierte en el nodo de su especie solo
  cuando hace falta (`FarmZones::Convert`, T343 generalizado): el jugador con `game fell <x z> [prioridad]` o «Talar» en el radial sobre un árbol,
  y la IA con `economy.forestry` (`reach`, `want`, `batch`, `every`: si conoce menos de `want` árboles junto al campamento, convierte los más
  cercanos). **Productos por especie** (`"yield"` de cada especie): un nodo propio al pie del árbol, hecho con él y recogido a mano sin
  talarlo: `tree_acorns` (roble: harina de bellota y semilla), `tree_nuts` (haya), `tree_coconuts` (cocotero) y `tree_fungus` (pantano):
  comida; `tree_resin` (coníferas, abedul, acacia): piragua y rollo; `tree_bast` (tilo) y `palm_fronds` (palmeras): fibra; `dead_wood`
  (árbol seco): ramas sin hacha. Modelos en `visuals.json`. La IA convierte el árbol que da lo que su plan pide (`ProductionPlan::Raw`) o
  comida cuando le quedan menos de `forestry.foodDays` días; el jugador, «Recoger» en el radial o `game fell <x z> [prioridad] yield`.
  **El sotobosque también da madera** (2026-12-11): `SceneryHost::Loose` lista el sotobosque (`GeneratedWorld::Undergrowth`) y
  `SceneryProp::Node` dice en qué nodo se convierte: un tronco caído en `fallen_trunk` (troncos, con hacha) y un arbusto o retoño en `young_tree`
  (ramas a mano); los tocones siguen de adorno. Solo la tala lo pide (`Felling::TreeAt`, `Supply`: la IA lo usa como los árboles), así que no
  estorba a campos ni obras. En el editor (`EditorApp::SceneScenery`) la pieza convertida se oculta (`WorldInstance::HideUndergrowth`, y tras
  cargar por los nombres `scenery fallen trunk N`/`scenery young tree N`); radial «Coger el tronco»/«Coger las ramas» sobre el suelo;
  `visuals undergrowth near <x z>`; test de editor `editor_undergrowth`. Láminas: `python tools/tree_refs.py` (orden del editor `visuals trees list <fichero> | <x z variante>`) y `tools/biome_bench.py`, en
  `referencias/` (sin versionar). Tests `tree_library` y `felling`. Falta: estacionalidad de los productos (bellotas en otoño) y verlo en
  una partida larga. **Los árboles talados no vuelven** (T419, 2026-12-16, ARRANQUE_NOMADA §D3.6): ya no hay rebrote de madera (`regenSeconds` 0
  en todos los árboles; `young_tree` repone 1 rama cada 300 s). Claves nuevas de `nodes.json`: `onEmpty` (`"remove"`, o `{becomes, gives}`) y
  `growsInto` (`{node, seconds}`), que aplica `ResourceSystem::Turn` (lo llaman `SimRun::Frame` y `EditorApp::StepWorld`): un árbol vacío pasa
  a `stump` (1 de madera con hacha, se va al vaciarse) y da `tree_seed` x2 a quien lo taló (`dead_tree`, nada). Con `arboriculture` (escalón 2,
  solo `plant_care`) la obra `game works forest` planta un `young_tree` por plantón o un `seedling` por semilla, del morral o del almacén
  (`Earthworks::Planting`; sin ninguno, «waits: …» en `game works`, `Earthworks::Waits`). Solo lo plantado crece (atributo `Grow`, guardado con
  el nodo, a `SeasonClock::GrowthRate`): brote → árbol joven → árbol de la especie del sitio, 9600 s cada paso. `Felling::Supply` no cuenta
  tocones. Órdenes `resources grow <s>` y `resources turned`; test de editor `Editor/tests/t419_trees.txt`.
- **Cada nodo en su clima** (2026-12-09): el `spawn` de `nodes.json` lleva `"climates"` (zonas climáticas donde puede salir; la dominante
  del sitio) y `"warmth": [mín, máx]` (0 frío .. 1 caliente), aparte de los biomas. `ResourceGroundOf` da `Climate` y `Warmth`: un continente
  o un sitio del plan por sus campos de zona y temperatura; un mundo de un clima por su tipo (desierto: desert 0,85; isla y archipiélago:
  temperate 0,75; alpino: temperate 0,35; templado 0,5). `ClimateFits` se mira al repartir por bioma, en las zonas de recurso, en los
  parches de `bosques.json` y en la parcela del campamento (`PatchNodesFor`). Lo tropical (cocotero, coral, tomate y pimiento silvestres)
  pide calor >= 0,6-0,68; bellotas, cereal, zanahoria, nogal y colmena, templado (y estepa); nada de bayas, hierbas ni setas en el desierto.
  Los árboles del generador en un mundo de zonas no quedan fuera de las `zones` de su especie (filtro final en WorldGen; antes un 2-4 % en
  los bordes). Test `node_climate` (imprime el calor de cada zona de cada mundo).
- **El mundo del plan en 3D en el editor** (2026-12-09, paso 2 de `docs/SIGUIENTES_PASOS.md`): `GB/Game/PlanWorld.h` (GB_Sim) hace de cada
  trozo del plan (512 m) un mundo del generador sobre el suelo del plan (`LocalWorldFor` + `UsePlanGround` centrados en el trozo; dos vecinos
  comparten el borde, test `plan_world`); `PlaySiteAt` da un mapa jugable de trozos enteros. `Editor/src/PlanWorldView.h` los carga en hilos
  alrededor de la cámara (cercanos hasta 1,1 km con árboles y rocas; lejanos de 33 muestras sin árboles hasta 4,5 km), sube uno por
  fotograma (~3 ms) y los dibuja alrededor del mapa jugable (el `WorldInstance` de siempre, sin fondo lejano ni horizonte de mar:
  `NoSurroundings`), con un mar a 0 m bajo todos. Órdenes: `planworld open [semilla] [km] [x z] [trozos]`, `play <x z>`, `start [miembros]
  [clanes]` (clanes y jugador, `play here`), `go <x z>`, `map`, `status`, `reach`, `ring <m> [muestras]`, `far <m>`, `close`; ventana
  «Plan map» (clic: la cámara allí; «Play at»). Test de editor `editor_plan_world` (`Editor/tests/plan_world.txt`). Para que quepan cientos
  de terrenos: las texturas de capas se comparten entre `TerrainGpu`, `Terrain::SetSurfaceMapLimit` (512 cercanos, 64 lejanos; antes 2048
  por trozo: 11 GB y pantalla negra), `MeshDetail` 0,3/0 y las rocas con la semilla del plan (se hacen 18, no una por trozo); cada trozo
  suelta su `GeneratedWorld` al subirse. Bordes: normales de un lado en el borde (`Heightmap::GetNormal`, `GetSmoothNormal`, mapas de
  superficie) y tinte por altitud con rango fijo en los mapas del plan (`SetSurfaceAltitudeRange`). Los ruidos visuales del suelo (tinte,
  manchas, moteado, la roca) leen donde está el mapa en el plan con una semilla común (`WorldDesc::NoiseOrigin`/`NoiseSeed`,
  `Terrain::SetNoiseOrigin`, puestos por `UsePlanGround`); los árboles se aclaran (uno de cada tres) de 380 a 700 m y uno de cada ocho, más grandes, hasta 1 500 m (también los del mapa
  jugable: `WorldInstance::TreeReach/ThinReach/SparseReach`; `planworld reach <todos> [tercio] [octavo]`); más allá pinta el suelo. Partida guardada: `world.plan`
  (`WorldDesc::PlanSeed`, `PlanKm`, el sitio en `NoiseOrigin`); al cargar, `RestorePlanGround` rehace el suelo y `ReopenPlanView` los trozos
  (tests de editor `editor_plan_world` y `editor_plan_world_load`, este en un editor recién abierto). Cada trozo lleva un faldón de 8 m bajo su borde
  (`Terrain::SetSkirt`): no hay rendija junto a un trozo del otro detalle. Fuera del mapa jugable, cada trozo cercano tiene manadas de
  las especies de pasto de la ecología donde está su hábitat (`GB/Game/PlanFauna.h`: `PlanHerdsFor`, y `PlanHerdAnimal` da el sitio de cada
  animal como función pura del tiempo; nada se guarda), dibujadas hasta 260 m con el cuerpo de la ecología (`planworld herds [n]`; test
  `plan_fauna`). Solo visuales: nadie las caza. Los otros poblados de la fase nómada cerca del mapa jugado (a menos de 6 km) se
  ven en sus trozos: `LayVillage` (NomadMap.h, la misma disposición que su foto de `RenderVillage`: chozas en un caserío alargado, un
  mosaico de campos en bloques de franjas sobre una rejilla torcida con lindes de hierba, caminos de tierra, granero, hogar, horno, empalizada
  por el contorno de las chozas con puertas en los caminos, no en círculo) y su gente por la hora (`VillagerAt`: de día a los campos y al
  granero, de noche en casa), hasta 1,5 km y 320 m (`PlanWorldView::SetVillages`, `EditorApp::SyncPlanVillages`, `planworld villages [n]`;
  test de editor `editor_nomads_villages`). Los edificios son los modelos de la era 1 de `visuals.json` (`hut`, `granary`, `hearth`, `kiln`,
  `forge`, `palisade` por tramos, secaderos junto a algunas chozas; refugios de piel en la tundra y alguna casa larga en la taiga), los campos
  usan los materiales de los cultivos según la estación (`planworld season <día>`), y los trozos que tocan se rehacen con el claro en prado,
  sin bosque en los campos y con tierra pisada en patios y caminos (`PlanVillageGround`, `ApplyVillageGround` en PlanWorld.h; capa `Path`).
  Poblado de prueba en cualquier sitio: `planworld village <x z> [gente] [años] [ha] [peleó] [alfarería]` (campos por clima:
  `VillageFieldsFor`; en el desierto solo junto al agua); fotos por bioma en `referencias/pueblos_biomas/`. Solo visuales.
  Los caminos entre poblados (`MarkRoads`, de `NomadWorld::Routes`) son tierra pisada en el suelo de los trozos y del mapa jugado. Al jugar
  un poblado (`nomads play`) su mapa se hace con su claro, campos, patios y caminos (`EditorApp::m_PlayVillageGround`, `UsePlanGround(...,
  village)`: el claro cuenta antes del presupuesto de árboles y `PlanLocalGround::Cleared` quita los árboles sueltos), el campamento del clan
  queda en su centro y sus campos más cercanos son campos del clan (`Tribe::MarkField`: tierra labrada y plantas de los cultivos). Lo que del
  poblado jugado cae fuera del mapa se dibuja en los trozos. Falta: guardar ese suelo en la partida (al cargar se rehace sin el poblado). `camera ... ground+<m>` fuera del mapa lee el suelo de los trozos. Falta: un salto de
  tono suave en el borde de los trozos (la capa de suelo de bosque, por trozo), los caminos entre poblados en 3D, y que los aldeanos del
  mapa jugado salgan de él.
- **La fase nómada jugable en el editor** (2026-12-09, paso 3 de `docs/SIGUIENTES_PASOS.md`): `nomads open [semilla] [km] [bandas]`
  (plan, resumen y `NomadWorld`; ventana «Nomads» con el mapa de estrategia, la lista de bandas, días y «Play»; clic en el mapa: tu banda
  va allí), `nomads days <n>`, `nomads order <banda> <orden>` (`ParseBandOrder`), `nomads play [banda] [trozos]` (se asienta si no lo está,
  `SetDetailed`, su poblado como mapa de trozos del plan con los trozos alrededor, el clan de `SettlersOf`: miembros, técnicas aprendidas,
  comida y asentado; `StartPlanGame`), `nomads back` (`SyncDetailed`: gente según los miembros vivos, días de comida, hectáreas de campos; la
  banda vuelve a lo abstracto), `status`, `close` (`Editor/src/NomadsCommand.cpp`, `NomadSession.h`). Test de editor `editor_nomads_play`.
  Los poblados vecinos se ven en 3D (arriba). Falta: guardar la fase nómada en la partida (hoy solo el mapa jugado), y que los otros poblados cercanos sean clanes jugables o con los que tratar en el mapa local.
- **Costas del plan** (2026-12-09, calidad de los biomas sobre el camino del plan, para construir el mundo por trozos): en `ChunkGroundAt`
  (PlanChunks.cpp), función pura del punto (los trozos casan; `ChunkDesc::Coasts`, por defecto sí): cerca del mar la altura del plan se lee
  en un punto desplazado (bahías y cabos de unos 200 m, calas de unos 60 m); en un tercio de la costa (ruido de 650 m) acantilados de 14-50 m
  con la pared en tres escalones desiguales los primeros 18 m (estratos) y meseta detrás que baja según la distancia al mar del plan; agua
  honda al pie y farallones irregulares con talud de rocas; en las calas, playa de unos 35 m (el mapa local pone arena en lo bajo a menos de
  40 m del mar). La distancia a la orilla es altura/pendiente comprobada mirando cuesta abajo (un peso continuo: un interruptor levantaba
  paredes tierra adentro). Coste: unos 9 ms más por trozo de costa con un hilo. Vista para trabajar la forma sin el editor:
  `GBSim --plan-view=x,z [--view-size=1600] [--view-mpp=2] [--no-coasts] --out=f.ppm`; sitios de costa: `GBSim --plan-sites` (líneas
  `coast`). Banco: tomas `plan_rocky_coast` y `plan_island`. Falta: encuadres de esas tomas como las pinturas, arcos (no caben en un mapa
  de alturas: piezas), el material de roca (color cálido por bioma, sin estiramiento en las paredes), y llevar al plan lo demás de la lista
  (masas de bosque y claros, especies de cactus, baobab y matorral de tundra, ríos trenzados, luz).
- **Poblados que crecen en su sitio** (2026-12-10): en la fase nómada cada poblado tiene una regla de crecimiento (`VillageGrowth`: `auto`,
  `grow`, `split`, `hold`; `NomadWorld::SetGrowth`, `nomads rules <banda> <regla>` y botones en «Nomads»). Cada año (`NomadWorld::Grow`,
  antes de `Fission`) calcula su calidad de vida (`Band::Quality`: comida del año, frío, paz y técnicas) y sus especialistas (`Specialists`:
  hasta la mitad de la gente en un poblado grande que vive bien; suben la cosecha y el aprendizaje), y si necesita tierra, vive bien y no
  pisa a otro, ensancha la tierra que trabaja (`Band::Radius`, `VillageRadius`, hasta `GrowMost` veces `SettledRadius`). La buena vida
  retiene a la gente: se divide pasado `FissionAt x (1 + StayBonus x calidad)` (`split`: en `FissionAt`). En el clan completo el radio del
  poblado asentado (`Tribe::VillageReach`) crece hasta `migration.growRadius` veces el de partida en `growDays` días, según su comida y techo.
  Calidad de vida del clan completo (`Tribe::QualityOfLife`: ánimo, comida guardada y techo): quien vive peor y está triste se muda a un
  clan conocido que vive mejor (`diplomacy.moving`: `every`, `gap`, `maxMood`, `chance`; `ClanWorld::Movings`, test `clans`) y un clan que
  vive bien reparte más manos a fabricar, construir y cultivar (`work.roles.specialise`, `PlanRoles`). Falta: verlo en una partida larga.
- **Guía de la colonia** (2026-12-11, `Editor/src/ColonyGuide.cpp`/`.h`, test de editor `editor_colony_guide`): mapa abajo a la izquierda
  (terreno por bioma con sombreado, niebla de lo no explorado según `Atlas.Seen`, la gente del clan con una línea hasta su destino de
  `RouteLog`, los campamentos, la cámara; clic: la cámara allí; clic derecho: `colony settle`; con M, o `colony map big`, se abre en grande en el centro para planificar: se arrastra, la rueda acerca y la cámara no se mueve; M o Esc lo cierra), capas de los recursos que el clan **conoce**
  (su `ClanMemory`: madera, comida, piedra, fibra, agua, lo demás) en el mapa y como iconos sobre el mundo cerca de la cámara, y «Sitios»:
  dónde conviene asentarse (la misma cuenta que `ClanExplore::SiteScore`, en rejilla sobre lo explorado; los tres mejores se comprueban con
  `SurveySite`; la niebla y la rejilla cuentan también lo que un miembro vio y aún no contó, `Atlas.Pending`, como UNI-3b). Tutorial por pasos en `assets/ui/tutorial.json` (textos en inglés, traducción en `es.json`; cada paso acaba solo con su
  `done`); una partida nueva del menú lo abre. Órdenes: `colony map ...` y `colony tutorial ...`. Piedra: los cimientos de los primeros edificios
  (refugio, almacén, banco, choza, fosa, bastidor, cobertizo...) aceptan madera o ramas en lugar de piedra (`substitutes`; nunca un material que
  la misma fase ya pide: `ReadSite` sumaría la entrega dos veces). Falta: llevarlo a `../documentation` (PROGRESION.md §3-4 por los sustitutos).
- Los edificios no son obstáculos de navegación; la empalizada con puerta espera a que la navegación sepa de puertas.
- **Arquitectura (prioritario, ver «Revisión de arquitectura»)**: revisión del 2026-11-03 en `../documentation/02_tecnico/arquitectura/ARQUITECTURA_REVISION.md` (dos ciclos de módulos,
  datos con recursos de GPU, `GB` enlaza glad/glfw PUBLIC; plan por pasos y la vía para backends Vulkan/D3D). Sin código aún: empezar por el paso 1
  (`GB/Scene/`) y responder las preguntas de §8.
- **IA de las tribus**: los fallos medidos F1–F7 y su estado (2026-11-12) están en `../documentation/04_produccion/qa/QA_SIMULACION.md`
  («Fallos medidos de la IA de los clanes»). F1, F6 y F7 hechos; F3 programada sin medir (T3); F2 a medias; F4 y F5 sin medir (D2).
- **Murallas en spline con puertas por clan y área reclamada**: diseño en `../documentation/01_diseno/MURALLAS.md` (decidido: trazado por IA y a mano; el área da defensa
  solo dentro, robo agravado, suelo de territorio y subáreas por uso; las puertas abren al clan y a los aliados y cierran en incursión). Sin código:
  empezar por la fase M1 (§12).
