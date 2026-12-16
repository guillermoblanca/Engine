# Siguientes pasos: de la visión a una partida completa

Plan del 2026-12-09 para completar la visión (clanes nómadas que se asientan, pueblos con roles, tecnología, hábitats, caminos y
guerras). Vive aquí de forma provisional, porque el repo `../documentation` no estaba en el contenedor donde se escribió; su sitio es
`../documentation/04_produccion/`. Al moverlo, dejar en su lugar una línea que apunte allí, como el resto de `docs/`.

El estado de cada pieza hecha está en `CLAUDE.md` («Pendiente»). Aquí va **qué falta, en qué orden, dónde se toca y cómo se da por
bueno**.

## Estado en una frase

Cada pieza de la visión existe en la simulación abstracta (`NomadWorld`, `WorldLab`, el plan del mundo). Falta llevarla al nivel
detallado: el clan completo que se juega en el editor, en 3D.

## Reglas para todos los pasos

- Un paso por cambio. Sin mezclar arquitectura con comportamiento.
- Compilar con `-DGB_WARNINGS_AS_ERRORS=ON`.
- `ctest -C Release -LE "imagen|editor" -j 8` igual a la línea base. A 2026-12-09, la línea base en Linux son 20 fallos conocidos:
  - `resources` (se cae con SegFault);
  - `sweep`, `items`, `packs`, `world_resources`, `forest`, `tribe`, `work`, `economy`, `combat`;
  - `social`, `knowledge`, `society`, `ai`, `interactives`, `river_stuck`, `exploration`, `visuals`, `tribe_roundtrip`, `rocks`.
- En un cambio visual, además, las etiquetas `imagen` y `editor`.
- Código nuevo sin ventana (headless) y sin aristas que suban de capa: `GB_Core` < `GB_WorldGen` < `GB_Sim` < `GB_Render`/Editor. Ninguna
  puerta de CPU a tipos de GPU. Comprobarlo con `gb_deps.py`.
- Actualizar la entrada de `CLAUDE.md` al terminar cada paso.
- Para ver el mundo:
  - `GBSim --biome-map --out=<dir>` y `python tools/biome_map.py <dir> --sites tools/biome_bench/shots.json` dan el mapa cenital de los
    biomas del plan.
  - `GBSim --plan-sites` da un sitio de cada bioma.
  - En el editor, `generate plan <x> <z> 7 64 600` abre uno de esos sitios.

---

## Dirección: de simulación a relato (2026-12-11)

La simulación ya tiene casi todo: nombres, parejas, hijos, rumores, reputación, crónica (`ClanJournal`, `Chronicle`, `WorldHistory`),
fases del dios (`WorldDirector`, `director.json` `stages`) y una guía (`ColonyGuide`, `tutorial.json`). Falta que el jugador la **lea como
una historia**. Estas seis líneas van por delante de los pasos 4 a 7 de abajo, que amplían sistemas. La revisión de arquitectura (paso 1)
sigue siendo lo primero. El orden es este: D0 y D1 hacen la primera hora, D5 fija los números que D3 y D4 usan, y D2 es la más larga.

### D0. Que lo que ves sea verdad

- **Ya:** cualquier árbol y el sotobosque se convierten en su nodo al talar (`Felling.h`, `FarmZones::Convert`, `SceneryHost::Loose`).
- **Hecho (2026-12-16):**
  - Las rocas del paisaje se pican (`GB/Game/Quarrying.h`, el mismo camino que `Felling`): cada «Rock N» se convierte, cuando hace falta, en el
    nodo de piedra de su tamaño (los `scaleMin..scaleMax` de los nodos dibujados como roca en `nodes.json`: guijarro `loose_stones`, `rock_small`,
    `rock`, `boulder`). El jugador con `game quarry <x z> [prioridad]` o «Picar» en el radial; la IA con `economy.quarry`.
  - Test `scenery_yields`: en los siete mundos del generador del banco, cada árbol, roca y pieza de sotobosque da algo o es un adorno declarado
    (`SceneryDecorations`: el tocón). Test `quarrying`: picar una roca da piedra.
  - Piedras por tipo (2026-12-16, `GB/Game/Masonry.h`, `assets/data/stones.json`, test `stone_kinds`): cada roca del mundo es de una piedra
    (caliza, arenisca, granito, mármol, cuarzo, basalto, pizarra) según provincias geológicas (`geology` de `rocks.json`, por tipo de mundo y
    zona); se ve en su color y en el de la roca del terreno; da su bloque (más escombro `stone`) y es más dura de picar (`hardness`: golpes de
    más, menos con mejor herramienta). Un edificio recuerda la piedra con que se hizo (`Built.<objeto>`), la luce (paredes de mampostería y techos de losas solapadas de su color en lugar de barro y paja: materiales `masonry`, `wall`, `roof`) y da
    sus bonos (`stones.json`: granito defensa y conserva, basalto calor y defensa, pizarra descanso, mármol cultura y ánimo, cuarzo cultura y
    curación). `game stones`, línea `stones:` del informe, `building <id> ... [piedra]`.
  - Estilos de casas (2026-12-16): paredes y techos según el material con que se hicieron. La obra recuerda qué entró en cada parte
    (`Built.walls.<objeto>`, `Built.roof.<objeto>`, `BuiltPart`) y `styles` de `visuals.json` elige el estilo cuando un material pasa de la
    mitad de lo que pidió la parte (`StyleOf`): troncos y tejamanil, adobe y junco, mampostería y losas de su piedra, cal, ladrillo, entramado,
    pizarra, teja y chapa. Las fases de paredes y techo aceptan esos materiales (`substitutes`); el sitio solo pide los que se hacen con
    receta si el clan ya los guarda. Los techos vestidos son conos o dos aguas rectos (`Smoothed`, `RidgeShell`). `building <id> ... <pared>[/<techo>]`.
    Bajo la chapa, paredes enlucidas con ventanas de cristal (`windows` de un material de pared, `walls` de un estilo de techo).
  - Materiales refinados (2026-12-16): vidrio (`glassmaking`, horno; edad `glass` que busca arena) y chapa de hierro (`sheet_metal`, forja), la
    casa de cristal que pide los dos, y sus bonos (`fittings` de `stones.json`: luz, descanso y ánimo del vidrio; despensa seca y defensa de la chapa).
- **Falta:**
  - Que la IA elija la piedra buena para cada edificio (hoy entrega la que tiene) y la piedra de cada edificio en su ficha de la UI.
  - Estilos: que la IA prefiera un estilo (hoy solo cuando falta el material
    principal), la cúpula del horno (su parte `roof` se dibuja con la pared) y bonos de los materiales que no son piedra.
  - «Por qué un sitio es bueno»: la ficha del sitio (`SurveySite`, «Sitios» de la guía) da hoy una nota. Que dé sus razones, con un icono
    sobre el mundo en cada cosa que suma o resta: agua a 40 m, bayas conocidas, sin piedra cerca, ladera fría.
- **Hecho cuando:** picar una roca grande da piedra, y el test de lo dibujado pasa en las semillas de los biomas del banco.

### D1. Una primera hora que enseñe jugando

- **Ya:** `tutorial.json` con pasos que se cierran solos (`settled`, `fire`, `site`, `built`).
- **Falta:**
  - Que los pasos sean objetivos de supervivencia con reloj, no recorridos por la interfaz: explora, elige sitio, asiéntate, comida para
    dos días, fuego antes de la primera noche.
  - Nuevos `done`: `food_days`, `shelter`, `night_survived`.
  - Una cuenta atrás visible hasta el anochecer.
  - Una flecha sobre el mundo (`point: world`) hacia el recurso o el sitio que hace falta.
  - Textos de dos líneas como máximo. Lo de la cámara y el mapa, como pistas que salen solo si el jugador no lo ha hecho.
  - Que la primera noche sin fuego tenga consecuencia (frío y ánimo) y la crónica la cuente.
- **Hecho cuando:** un test de editor juega la primera hora siguiendo solo las flechas y llega a la primera noche con fuego y comida, y
  ningún paso pasa de dos líneas.

### D2. Personas, no maniquíes

- **Ya:** todos son el X Bot (`packs/full/X Bot.fbx`). Los genes y la edad existen (`society.json` `genes`, `childHeight`).
- **Falta:**
  - Una apariencia por persona como función pura de sus genes, su edad y su clan, en GB_Sim y sin GPU: altura, complexión, tono de piel y
    pelo, canas, encorvarse de viejo.
  - Ropa según las técnicas (`hide_working`: pieles; `weaving`: tela) y la herramienta del oficio en la mano.
  - El render tiñe y escala cada instancia del mismo modelo. Es la arista de Sim a Render permitida: datos, no tipos de GPU; comprobarlo con
    `gb_deps.py`.
  - Un retrato en la ficha de la persona.
  - Al morir, una tumba o un túmulo en el poblado, y su línea en la crónica.
- **Hecho cuando:** una captura de 12 personas de un clan permite distinguir niños, viejos, parejas y oficios. Con un test `imagen`.

### D3. Un horizonte: capítulos

- **Ya:** las fases del dios (`DirectorStageDef` con metas `population`, `building`, `techs`, `no_hunger_winter`, `peace`), pero solo en
  el modo dios.
- **Falta:**
  - Capítulos del clan del jugador en datos (`chapters.json`) con los mismos tipos de meta y otros nuevos: primer invierno, primera aldea
    (asentado y N casas), primer mercado (trato con otro clan), primera escuela (institución de D5) y primera ciudad.
  - Siempre visible el siguiente capítulo y lo que le falta.
  - Al cerrar un capítulo, una tarjeta que lo cuente con nombres sacados de la crónica: quién nació, quién murió, qué se levantó.
  - La crónica agrupada por capítulos (`StoryKinds`).
- **Hecho cuando:** en una partida de GBSim larga, el registro muestra los capítulos con su día, y la tarjeta tiene una captura de UI.

### D4. Que el mundo obligue a decidir

- **Ya:** rendimientos por bioma en el resumen del plan, materiales por celda (`WorldMaterial`) y `WorldLab` con informe por bioma.
- **Falta:**
  - **Medir:** en `WorldLab` y en GBSim, supervivencia y excedente por bioma. Hoy el desierto es inviable y el templado sobra.
  - **Objetivo:** todos los biomas son viables con su forma de vida, y ninguno es cómodo sin especializarse.
  - **Palancas:**
    - Escasez de materiales por bioma: un bioma sin piedra o sin madera empuja a comerciar.
    - Comercio de materiales (paso 5.1).
    - Técnicas y edificios propios de cada bioma, que el árbol ya admite como provisiones genéricas: desierto con pozo, adobe, oasis y
      pastoreo nómada; taiga con ahumadero y reservas de invierno; templado con más competencia y gente.
- **Hecho cuando:** el informe de `WorldLab` da cada bioma dentro de una banda de supervivencia y excedente fijada aquí, medida antes y
  después.

### D5. Ritmo de generaciones

- **Ya:** nacimientos con `chance` 0,35 y `spacing` de 1 año. Se aprende por uso (`knowledge.json` `use`) y por escalones con metas de gente
  y edificios.
- **Falta:**
  - Que una técnica pida, en datos de `techs/`:
    - maestros: alguien vivo que la sepa y tenga edad para enseñarla;
    - excedente: días de comida guardada;
    - población;
    - institución: un edificio de enseñanza a partir de cierto escalón.
  - Que el saber se pierda si mueren sus maestros sin aprendices.
  - Nacimientos más espaciados y mortalidad infantil, para que una vida sea un capítulo.
  - El freno es gente y excedente, no atascarse sin un material.
- **Medir:** los años por escalón en GBSim con varias semillas. Objetivo inicial: la era 1 en 2-3 generaciones (unos 60 años), con el
  número fijado aquí cuando se mida.
- **Hecho cuando:** un test comprueba que una técnica no se aprende sin maestro ni excedente, y el informe da los años por escalón.

---

## Identidad visual (2026-12-11)

Objetivo: al mirar una captura se sabe en qué época estás, quién vive ahí y qué hace cada uno. No se cambia el estilo: se le da identidad.
Referencia: una pintura de un poblado al atardecer con cabañas de troncos alrededor de la hoguera y la piedra del saber. Cada línea se da por
buena con una captura del editor que se mira contra esa referencia.

### V1. Personas de verdad (amplía D2)

- **Ya:** todos son el X Bot (`packs/full/X Bot.fbx`) o CesiumMan. Los genes, la edad, la pareja y el oficio existen en la simulación.
- **Falta:**
  - Un `Appearance` por persona como función pura de sus genes, su edad, su sexo y su clan (GB_Sim, sin GPU): altura, complexión, tono de
    piel y de pelo, barba, canas y postura del anciano.
  - Un modelo base humano con ropa por capas, que se muestran según las técnicas: `hide_working`, pieles; `weaving`, lino.
  - La herramienta del oficio en la mano: hacha, cesta, haz de leña.
  - Niños de verdad: proporciones de niño, no un adulto escalado (hoy `childHeight` 0,55).
- **Hecho cuando:** en una captura de 12 personas del clan, quien conoce a Gala y a Dan los reconoce sin leer el nombre. Con un test
  `imagen` y la misma semilla.

### V2. Pueblo legible

- **Ya:**
  - Hogar, tótem y piedra del saber (`lore_stone`).
  - Patios con vallas (`yards.json`), sendas que salen de caminar (`ClanTrails`) y el almacén que dibuja lo que guarda (`StoreLayout`).
  - `LayVillage` (`NomadMap.h`), que organiza los pueblos vecinos.
- **Hecho (2026-12-11), pasos 1 y 2 en su forma mínima** (`docs/DISTRIBUCION_PUEBLO.md`, fases 0 y 1): gramática `hearth_ring` en
  `assets/data/layouts.json` (bandas por zona, plaza de 6 m, cara hacia la plaza), `GB/Game/VillageLayout.h`, `PlaceSiteTurned` da posición y
  giro, y el planificador, las casas nuevas y los almacenes mejores giran la puerta hacia el hogar. Medida: línea `layout:` de `GBSim --report`.
- **Falta:** el resto del patrón (huerto por casa, caminos de cada puerta, variantes por bioma):
  1. Un patrón de pueblo en datos (`village_patterns.json`):
     - núcleo con el hogar, la piedra del saber y una plaza libre;
     - anillo de casas con la puerta hacia la plaza;
     - huerto y leñera por casa;
     - un anillo exterior para almacén y talleres, y los campos más allá;
     - variantes por bioma: corro, calle junto al río, disperso.
  2. `LotFor(patrón, edificio, lo que hay) -> posición + giro` en GB_Sim. `PlaceSite` prueba antes las parcelas libres y el planificador
     pasa el giro a `StartSite`, que ya lo admite. La plaza entra en el suelo ocupado (`Taken`).
  3. Caminos de tierra pisada de cada puerta a la plaza, y de la plaza al agua y a los campos, marcados con `ClanTrails` al terminar cada
     edificio.
  4. Un huerto cercado por casa: un módulo `garden` del patio, con parcelas pequeñas y valla de zarzo.
  5. Arte:
     - cabaña de troncos con zócalo de piedra, tejado de paja a dos aguas y cuernos en el hastial (falta decidir si es la casa de
       `timber_framing` y de los tamaños M y L de la choza);
     - troncos-banco alrededor del hogar;
     - barriles, cajas y leña fuera de las casas.
  6. `LayVillage` usa el mismo patrón.
- **Hecho cuando:** un test `village_layout` comprueba, para N casas, que todas las puertas quedan a menos de 30 grados del centro, que la
  plaza está libre, que cada casa tiene camino y que la semilla da siempre lo mismo. Además, una captura de un pueblo de 10 casas.

### V3. Recursos que se entienden (amplía D0)

- **Ya:** los marcadores de la guía (`ColonyGuide`: capas y un icono por nodo conocido hasta 150 m) y la tala de cualquier árbol.
- **Falta:**
  - Una marca sutil en los árboles talables que se conocen: corte en la corteza o cinta, dibujada en el árbol, no como icono flotante.
  - Rocas minables con aspecto propio (veta clara) y su icono.
  - Marcadores agrupados por zona («madera x8», como en el mapa) que se hacen más pequeños con la distancia, con un tope en pantalla.
- **Hecho cuando:** en la captura de referencia hay como mucho unos 6 marcadores sobre el mundo y se distingue sin icono qué roca se puede
  picar.

### V4. Luz y atmósfera

- **Ya:** bruma con tinte de sol (`FogTint`), aire por zona, partículas de humo (`Particles.cpp`, `Smoke`) y la hora del día.
- **Falta:**
  - Humo que sube de cada hogar y de cada casa con fuego dentro, y se dobla con el viento.
  - Una niebla baja en el fondo y en los valles al amanecer y al atardecer.
  - Una toma «atardecer en el poblado» en el banco de biomas, medida contra la referencia.
- **Hecho cuando:** la toma del banco sube de nota y la captura muestra el humo del hogar.

### V5. Interfaz tranquila (con D1)

- **Ya:** tutorial por pasos, minimapa con capas y barra inferior (`ColonyGuide`, tema de la era 1).
- **Falta:**
  - Tarjeta del tutorial de dos líneas, plegable.
  - El panel de recursos y el minimapa más pequeños y transparentes cuando no hay nada urgente.
  - Que ningún panel tape el centro de la pantalla.
  - Auditarlo con la skill `gb-game-ui`: capturas de todos los estados y contraste de los colores.
- **Hecho cuando:** en la captura a 1080p los paneles ocupan menos del 20 % de la pantalla y el centro queda libre.

Orden: V2 (pasos 1 a 3, sin arte nuevo) y V3 primero, porque cambian la captura con poco. V5 junto con D1. V1 es lo más largo: modelo, ropa
y rasgos. V4 a ratos.

---

## Paso 1. Arquitectura, paso 1 (`GB/Scene/`) — prioritario

**Por qué va primero.** `CLAUDE.md` pone la revisión de arquitectura por delante de toda funcionalidad nueva. Además, el paso 2 (dibujar
los trozos) toca la zona de render que esta revisión reordena.

**Qué hacer.**
- Seguir `../documentation/02_tecnico/arquitectura/ARQUITECTURA_REVISION.md` §7, paso 1, y responder antes las preguntas de su §8.
- Un corte por commit, sin cambios de comportamiento.

**Hecho cuando.**
- La arista desaparece en `gb_deps.py`.
- `ctest` queda igual que la línea base.

## Paso 2. Los trozos del suelo dibujados en el editor

**Estado (2026-12-10): hecho** salvo que los aldeanos vivan fuera del mapa jugable (los animales: manadas de los trozos cercanos,
`GB/Game/PlanFauna.h`, solo visuales) y el salto de tono entre trozos cercanos y
lejanos (las grietas las tapa un faldón de 8 m bajo el borde de cada trozo, `Terrain::SetSkirt`, `PlanWorldDesc::Skirt`; los árboles
lejanos, una banda de uno de cada ocho hasta 1 500 m) (`planworld`, `Editor/src/PlanWorldView.h`, `GB/Game/PlanWorld.h`; ver `CLAUDE.md`).

**Objetivo.** Recorrer el mundo de 64 km en 3D sin cortar mapas locales sueltos.

**Dónde.**
- `GB/World/Plan/PlanChunks.h`: `ChunkStreamer`, `BuildChunk`, `WorldChunk` y `ChunkNode`, ya hechos y solo de CPU.
- Del lado de la GPU (Editor/Render), algo como `WorldTilesGpu`.

**Qué hacer.**
1. Hacer una malla por trozo, de 512 m con una muestra cada 4 m. Unir los bordes: dos vecinos comparten las muestras del borde, así que
   basta con no recalcular las normales del borde por separado.
2. Darle al terreno de cada trozo las mismas capas de material que `PlanTerrain` (WorldGen.cpp), con su tinte de suelo y sus zonas
   (`PlanZonesAt`). Extraer de `PlanTerrain` una función de capas por muestra que usen los dos.
3. Repartir árboles y rocas por trozo, de forma determinista por clave de trozo y con el mismo criterio que el mapa local (`ForestShare`,
   kits de roca por zona). Que vivan con el trozo: se crean al cargarlo y se sueltan con él.
4. Mover los focos del streamer con la cámara y con el clan.
5. Que aldeanos y animales vivan solo en los trozos cargados. Lejos de los trozos cargados, la simulación abstracta (`NomadWorld`) se
   encarga de ellos.

**Hecho cuando.**
- Una toma aérea desde 2 km de altura no muestra costuras.
- Soltar y volver a cargar un trozo da los mismos píxeles: hay que añadir un test de imagen.
- El tiempo por trozo queda medido.

## Paso 3. Jugar en el editor el clan del poblado nómada (ida y vuelta)

**Estado (2026-12-09): hecho** (`nomads`, `Editor/src/NomadsCommand.cpp`; la partida guarda el mapa jugado con su sitio del plan,
aún no la fase nómada entera).

**Objetivo.** Elegir un poblado de la fase nómada y jugarlo en 3D. Al salir, que el mundo nómada siga con lo que pasó.

**Dónde.**
- `GB/Game/SettleBridge.h`: `LocalWorldFor`, `UsePlanGround`, `SettlersOf`, `NodesForGround`.
- `NomadWorld::SetDetailed` y `SyncDetailed`.
- `GBSim --from-plan`, que ya juega el clan sin ventana: copiar su secuencia.

**Qué hacer.**
1. Añadir una orden del editor, por ejemplo `nomads open <seed> <km>` y `nomads play <band>`, que cargue el mundo nómada y abra el poblado
   con `UsePlanGround`, como `GBSim --from-plan`.
2. Guardar `WorldDesc::Ground` en la partida, o bien el plan (semilla, tamaño), el sitio y las obras. Así una partida guardada se reabre
   igual sin depender de rehacerlo.
3. Al salir, `SyncDetailed`: miembros, comida, técnicas y edificios de vuelta a la banda.
4. Mostrar el mapa de estrategia (`RenderNomadMap`) en un panel del editor, con las órdenes de banda (`ParseBandOrder`) como botones.

**Hecho cuando.**
- Hay un test `editor` que abre un poblado, juega unos días, vuelve y comprueba que la banda cambió.
- Una partida guardada y cargada da el mismo suelo.

## Paso 3b. Edades del material entre los dos niveles

**Estado (2026-12-16): la fase nómada, hecha** (`docs/EDADES_NOMADAS.md`, test `nomad_ages`): misma escalera que `MaterialAges`, cobre y
bronce estudiados con mineral y artesanos, mineral por tierra, expedición, comercio y enseñanza, sitio con memoria de yacimientos, la banda
del jugador en automático se asienta, mapa y fotos con la edad. En la colonia, la técnica de una edad cuyo material se encontró queda
abierta un escalón más allá (`MaterialAges::Led`).

**Falta.**
1. Expediciones de mineral y comercio de mineral en el clan completo (hoy solo recogida y prospectores).
2. `nomads back` y `SettlersOf`: llevar también el mineral guardado y el libro de bienes, no solo las técnicas.
3. `game ages` y la edad en `TechTreeView`; poblados del bronce en 3D con algo más que una segunda forja.

**Hecho cuando.** Un clan jugado desde un poblado del cobre sigue mandando expediciones a su yacimiento, y al volver al mapa grande su
mineral y su comercio siguen donde estaban.

## Paso 4. Vivienda y roles con comportamiento real

**Estado (2026-12-09): a medias.** Hecho: barracón y casa común en los datos, el planificador los pide por su necesidad y los mendigos
reciben comida. Falta: porteadores como rol propio y la producción guardada en cada edificio.

**Objetivo.** Que los mendigos y la gente de las afueras hagan algo y que haya porteadores.

**Dónde.**
- `GB/Game/Housing.h` (`HousingLedger`).
- `Tribe::Unattached`.
- `assets/data/buildings.json` y `assets/data/visuals.json`.

**Qué hacer.**
1. Datos: un barracón (`"housing": "barracks"`) y una casa común (`"housing": "common"`), con su técnica en `techs/tree.json` y su modelo
   por fases. Seguir la regla de los dos sitios y subir el recuento de `settlement_test`.
2. Los mendigos piden comida en el almacén o al vecino. Los de las afueras levantan su choza fuera del poblado.
3. Porteadores como rol propio, y la producción guardada en cada edificio en vez de solo en el almacén del clan (`ClanStores`).

**Hecho cuando.**
- En una partida larga de GBSim, el registro `housing:` muestra mendigos que acaban con techo y chozas en las afueras.
- Existe un test de rol de porteador.

## Paso 5. Diplomacia y comercio en el clan completo

**Estado (2026-12-09): a medias.** Hecho: el jugador propone alianza, pide la paz o declara la guerra en la fase nómada
(`NomadWorld::Propose`, `nomads ally|peace|war`). Falta: comercio de materiales, llevarlo al clan completo, caminos como obra y murallas.

**Objetivo.** Lo que `NomadWorld` ya simula, en el nivel detallado y en manos del jugador.

**Dónde.** `NomadWorld`: `Relation`, `Allied`, `AtWar`, `Routes`, `RoadAt` y `Band::Bandit`.

**Qué hacer.**
1. Comerciar con materiales además de comida: los materiales del plan (`WorldMaterial`) y los objetos de la era 1.
2. Dar al jugador la decisión de aliarse, pedir la paz o declarar la guerra, como órdenes y botones con su texto en `Lang`.
3. Llevar al clan completo las incursiones, los bandoleros y los caminos (un camino como obra en el terreno).
4. Murallas con puertas: `../documentation/01_diseno/MURALLAS.md`, fase M1. Antes, la navegación tiene que tratar los edificios como
   obstáculos y saber de puertas.

## Paso 6. Hábitats completos

1. El mapa local crea los animales de las poblaciones del plan (`WorldPlan::Populations`), con su tamaño y su grasa, en vez de las especies
   genéricas de `fauna.json`.
2. Las variedades de grano (`GrainQuality`) pasan a los cultivos del clan completo.
3. Especies y comunidades en datos, en vez de rendimientos por bioma.
4. Tecnología y edificios en la simulación abstracta (`WorldLab`).
5. Edificios para los huecos del árbol:
   - pesca, trampeo, carnicería, chamanismo y relatos;
   - el corral y el pozo de piedra;
   - las vasijas del horno.

## Paso 7. Pulido visual de los biomas del plan

**Estado (2026-12-10): en curso.** Hecho: límite del bosque por altura (alpino sin frondosas), área por bioma en mundos pequeños
(`ScalePlanShapes` escala `InlandDecay` y `RiverArea`; desierto cálido del 2 al 6 % a 64 km, humedal del 1 al 2 %), sitios del banco
nuevos y `biome_bench.py --shots` para probar candidatos. Banco del plan: color 54,1, forma 50,3 (tomas de taiga e isla con
nuevo encuadre; sin coníferas en la selva: `warmth` de cada especie en `trees.json`). Queda una línea tenue de tono en la rejilla de trozos
(no es entre cercano y lejano: entre trozos cercanos; no sale de `ForestAmount` ni del estilo del terreno). Vista aérea: el bosque se aclara
hasta 1 500 m (uno de cada ocho árboles) sin la raya donde acababan y sin hueco sobre el mapa jugable (cuesta un 30 % de CPU en el
editor sin ventana: el mapa jugable recorre sus árboles como entidades).

Medir con el banco antes y después: `tools/biome_bench.py --only plan_<bioma> --compare ...`.

- **Alpino:** salen frondosas a casi 2 000 m. La altura (`Temperature`, la cota de nieve) debe pesar más que la zona en
  `PlanZonesAt` o en el reparto de árboles.
- **Tundra:** el sitio del banco linda con la taiga y saca piceas altas. Hay que mover el sitio o estrechar la mezcla de zonas.
- **Sabana del plan:** sigue por debajo de la del generador.
- **Área por bioma en el plan:** humedal 0,6 %, manglar 0,1 % y desierto ausente a 64 km (ver `tools/biome_map.py`). Hacen falta
  objetivos de área en `BuildWorldPlan`, y la selva necesita su propia zona climática.
- **Vistas aéreas:** la distancia de dibujado de los árboles deja pelada la parte lejana del mapa.
- **Detalles:**
  - agua de verdad en la garganta;
  - musgo colgante;
  - arcos y farallones en la costa;
  - cielo dorado en la sabana.
- **En Windows:** regenerar los hashes de `rocks` (`GBSimTests rocks --print`) y revisar las imágenes golden.

## Paso 8. Calidad y documentación

- **IA de los clanes:** F2 a medias; F3, F4 y F5 sin medir (`QA_SIMULACION.md`).
- **En partida larga:**
  - comprobar que el planificador levanta la atalaya y la despensa;
  - medir cuántos conjuntos completa un clan y ajustar sus bonos.
- **Obras en el terreno:**
  - una roca o un árbol que el clan no sabe quitar deja la obra sin acabar;
  - el relleno no gasta tierra.
- **Documentación en `../documentation`** de todo lo hecho del 2026-12-08 al 2026-12-09:
  - plan del mundo y laboratorio;
  - fase nómada y puente de niveles;
  - vivienda, linajes, pueblos, trozos y mapa local del plan;
  - fauna y conjuntos;
  - este mismo archivo.

---

Con los pasos 2 y 3 hechos, la visión se puede jugar de principio a fin: elegir una banda, explorar, asentarse, jugar el poblado en 3D y
volver al mapa. Los pasos 4 a 7 amplían lo que ya funciona.
