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
