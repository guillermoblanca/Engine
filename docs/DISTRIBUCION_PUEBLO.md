# GB Engine — diseño de distribuciones por tipo de pueblo

Provisional aquí, como `SIGUIENTES_PASOS.md`: su sitio es `../documentation/01_diseno/`. Base: master `1043f9a`.

**Estado (2026-12-12):** hechas las fases 0 y 1, casi toda la 2 y el primer corte de la 3, en `GB/Game/VillageLayout.h`,
`assets/data/layouts.json` y el bloque `layout` de `buildings.json`. Hay cinco gramáticas por datos: `hearth_ring`, `river_line`,
`road_line`, `lineage_clusters` y `grid_city`. Al asentarse, cada clan elige una por lo que mide de su sitio, y la vuelve a pesar al
crecer o cuando cambian sus hechos. Además: plaza, bandas por zona (también la defensa), solares cívicos, orientación, oficios que
repelen y buscan, campos al sur y hacia el agua, y calles pisadas en `Trails`. Falta: muelle, leñador y demás oficios ligados a un
recurso, la colina fortificada, el puerto y los pueblos especializados (§3b). Revisión externa del 2026-12-12: en partida solo salían
corro y río; abajo, en «Gramáticas que ocurren», lo que se cambió y lo medido. **El corro de la hoguera no es «el» pueblo**: es la
gramática del campamento. Ningún pueblo debe salir circular por defecto.

## Idea central

Las ciudades no son circulares. Un pueblo no debe salir de una plantilla, sino de una **gramática de asentamiento** elegida por el terreno, la
economía y la cultura del clan, y cada oficio debe dejar huella en el mapa: la casa del leñador junto al bosque, el pescador junto al
embarcadero, el herrero lejos de las casas. Al mirar un pueblo desde arriba se debería leer de qué vive, qué teme, qué adora y cómo creció.

Regla de oro: **la distribución es preferencia suave sobre dónde, jamás veto sobre si se construye**. Si no hay hueco en el sitio ideal, se
construye fuera. La urgencia de construcción (`PlanBuildingNeeds`) no se toca.

## Lo que ya existía (1043f9a)

- `PlaceSite` (`SettlementPlanner.cpp`) prueba candidatos en anillos desde 7 m, +3 m por anillo; con `SitePlacement::Prefer` puntúa todos
  hasta `VillageReach()` × 24 ángulos.
- Preferencias: casa familiar (trabajo del hogar + parentela − distancia), `near` (`cache_pit`/`granary`→campo, `kiln`/`potter_wheel`→arcilla),
  atracción de `zone` (solo con compañero) y ensemble (+4 − d/within).
- 55 edificios; 20 sin `zone` ni `near` (los cívicos); templo, escuela, biblioteca y ayuntamiento estaban en `craft`.
- 7 ensembles por datos, germen de «barrio». Senderos por desgaste (`Trails`). Punto de encuentro entre clanes (`Meeting::Point`).
- Campos por fertilidad (`FieldOriginFor`), sin sur ni agua.
- La IA nunca giraba edificios (yaw 0); el giro existía para el jugador (T269), pero la puerta, los puestos de trabajo, el almacén y la huella
  se calculaban sin giro en varios sitios (arreglado al empezar la fase 1).
- Roles: `woodcutter`, `miner`, `farmer`, `forager`, `crafter`, `builder`. Cazador, pescador, comerciante y chamán no son roles.
- 11 biomas; tecnologías relevantes: `palisade_building`, `timber_framing`, `masonry`, `writing`, `carpentry`, `irrigation`,
  `dugout_canoes`, `the_wheel`, `charcoal_burning`, `bronze_working`/`forging`, `ritual`/`shamanism`/`megaliths`, `storytelling`.
- El clan del jugador no se planifica solo (T388): esto es para clanes IA y, como mucho, sugerencia visual en la guía de colonia.

## 1. Gramáticas de asentamiento

Cada gramática es un campo de puntuación, no una plantilla de posiciones: dónde está el centro, qué ejes mandan, qué bandas de distancia usa cada
categoría y hacia dónde crece.

1. **Hoguera radial (`hearth_ring`)**: terreno llano sin rasgo dominante, población pequeña; la primera aldea por defecto. Plaza central con
   hoguera y piedra del saber; primer anillo de casas y casa común mirando a la plaza; segundo anillo de almacén, talleres y pozo; campos
   fuera. Mercado en el borde hacia el vecino. Crece por anillos y, pasados ~25 vivos, se estira hacia el agua o el camino.
2. **Lineal de río o camino (`river_line` / `road_line`)**: agua a < 40 m, o camino de tránsito intenso, o comercio en una dirección.
   Calle paralela al río; casas en el lado seco; talleres y almacenes en la calle; embarcadero o mercado en el centro de la línea; campos
   detrás. Crece por los extremos y con calles paralelas.
3. **Aldeas agrupadas por linajes (`lineage_clusters`)**: varios linajes con parentela densa, terreno fragmentado o fusión de bandas. 2–5
   núcleos con su hoguera, casas emparentadas y almacén chico; en el centro común, piedra del saber, casa común y templo.
4. **Colina y terrazas (`hill_fort`)**: pendiente, amenaza o cultura defensiva. Templo y almacén arriba, casas en terrazas por curvas de nivel,
   talleres y campos abajo, empalizada por la curva con una puerta; el mercado fuera de la puerta.
5. **Puerto (`harbour`)**: costa o lago grande y pesca o comercio. Muelles y almacenes en primera línea, mercado detrás, ahumaderos a
   sotavento. Crece a lo largo de la costa. Exige embarcadero (`AllowWater`): fase tardía; antes, lineal de costa.
6. **Retícula (`grid_city`)**: autoridad (población ≥ 60–100, `writing`, edificio de gobierno). Calles rectas, manzanas, plaza mayor,
   barrios por oficio, muralla. Solo para edificios nuevos: el casco viejo queda.
7. **Granjeros dispersos (`dispersed_farms`)**: agricultura dominante, suelo fértil, poca amenaza. Cada casa en su parcela con sus campos;
   en el centro, solo lo común.
8. **Variantes por bioma** (parámetros, no gramáticas): oasis (todo gira al agua), valle alpino (ladera soleada, nada en la vaguada),
   taiga y tundra (núcleo compacto: la banda de casas se estrecha), humedal y manglar (suelo seco, pasarelas como ejes), bosque tropical
   (claros por linaje).

## 2. Selección y evolución

Al asentarse, cada gramática se puntúa con factores del sitio, con pesos en `layouts.json`:

| Factor | Empuja hacia |
|---|---|
| Agua a < 40 m | lineal, puerto |
| Pendiente | colina |
| Amenaza registrada | colina, radial cerrado |
| Suelo fértil + agricultura conocida | dispersos |
| Linajes ≥ 3 con parentela densa | agrupadas |
| Comercio en una dirección | lineal de camino, mercado al borde |
| Bioma | parámetros de §1.8 |

Más un sesgo de cultura y semilla (±15 %, determinista: semilla del mundo + id del clan). Se guarda en el clan la gramática, el eje y las
anclas; es estado de planificación: si se pierde, se recalcula.

Se reevalúa en umbrales (población 15/30/60/100, `writing` o `masonry`, amenaza nueva o desaparecida, primer comercio regular) con
histéresis. La transición solo afecta a edificios nuevos: nada se mueve ni se demuele por estética. Con el jugador, su libertad manda: la
gramática solo sugiere en la guía y las anclas se recalculan desde lo construido.

## 3. Oficios y adyacencias

La casa de un oficio busca su trabajo; el taller busca su materia prima y su cliente; lo que huele, quema o hace ruido se aleja de las casas
sin alejarse del pueblo. Todo como atracción o repulsión suave. El paso nuevo: que el «trabajo del hogar» de la casa familiar sepa *dónde*
trabaja cada oficio (nodos y estación de cada miembro según su rol).

| Oficio | Estado | Casa busca | Edificio | Cerca | Evita |
|---|---|---|---|---|---|
| Leñador | rol | borde del bosque | (falta aserradero; `workbench`/`craft_lodge`) | árboles, troncos | centro |
| Minero | rol | camino a la roca | `kiln`/`forge`/`smithy` | roca, carbón | casas |
| Granjero | rol | sus campos | `granary`/`cache_pit` | campos, agua, sur | sombra, vaguada |
| Recolector | rol | borde hacia lo silvestre | `drying_rack`/`smoking_rack` | comida, agua | — |
| Artesano | rol | barrio de talleres | `workbench`, `loom_frame`, `potter_wheel` | materia, mercado | — |
| Constructor | rol | almacén | `builders_yard` | `storage`, obra | — |
| Cazador | no es rol | borde del bosque | `hide_frame`, `smoking_rack` | fauna | centro (curtido) |
| Pescador | no es rol | agua | (falta embarcadero) | agua, almacén | — |
| Herrero | no es rol | talleres | `forge`/`smithy` | carbón, agua, mercado | casas pegadas |
| Alfarero | no es rol | arcilla | `kiln`/`potter_wheel` | arcilla, agua, leña | casas pegadas |
| Comerciante | no es rol | mercado | `trade_post` | cruce, borde hacia el vecino | fondo sin salida |
| Chamán | no es rol | lo sagrado | `totem`, `stone_circle`, `ancestor_shrine`, `spirit_grove`, `temple` | plaza o alto | talleres |
| Sanador | `healer_hut` | tranquilo | `healer_hut` | agua, hierbas, casas | humo |
| Autoridad | `chief_hall`, `town_hall` | plaza o alto | | plaza, puerta, mercado | — |
| Maestro | `school`, `library` | plaza tranquila | | `lore_stone`, templo | talleres |
| Tabernero | `tavern` | plaza, mercado | | camino | — |

La repulsión es el término más suave. Los barrios salen solos: zona + materia prima + casas que buscan su trabajo.

## 3b. Pueblos especializados

Que un pueblo minero, leñador, pesquero, granero, de cruce comercial, de templo o fortaleza **emerja**, sin elegirlo en un menú. Ya existen
la escasez geográfica, el comercio con excedente y déficit, el precio por escasez y la fisión hacia el recurso escaso. Falta la pieza madre:

1. **Demanda externa conocida → objetivos de producción.** Lo que un vecino conocido compra caro (precio por escasez, tratos recientes)
   sube el objetivo de producción de ese bien y la demanda del oficio que lo saca, en proporción a los nodos cercanos del pueblo. Con un
   **suelo de comida intocable**: la especialización nunca baja la comida guardada por debajo de lo que pide `PlanBuildingNeeds`/la
   economía. Así, el pueblo junto a la veta pone más mineros porque el vecino paga bien.
2. **Sitio que premie la ventaja**, no solo la variedad: al elegir dónde asentarse o hacia dónde se divide un pueblo, puntúa tener mucho
   de algo que otros no tienen (y un comprador al alcance), no solo tener un poco de todo.
3. **Caravanas que escalen en volumen** con la diferencia de precio y el camino gastado.
4. **Contratos entre pueblo padre e hijo** tras la fisión: el hijo junto al recurso escaso envía, el padre paga en comida o técnicas.

Se mide con el mismo informe: reparto de roles por pueblo frente a sus nodos cercanos y lo que vende, a días 3, 10 y en partidas largas.

## 4. Modelo de datos

- **`layout` por edificio** (`buildings.json`, hecho en fase 1: `band`, `face`, `plaza`). Por hacer: `anchors` (`building`, `node`,
  `water`, `field`, `plaza`, `market`, `gate`, `neighbour`, `axis`, cada una con peso y caída; `near` como azúcar de un ancla), `repel` y
  `axis` (0–1).
- **Gramáticas** (`assets/data/layouts.json`, hecho para `hearth_ring`: `plazaRadius`, `face`, `bandWeight`, `bandScale`, `bands` por zona).
  Por hacer: `pick` (pesos de §2), `centre`, `axisWeight`, `plazaRadius` como intervalo.
- **Puntuación** (fase 1: banda + centro; el resto, después):

  ```
  score = términos actuales (hogar, parentela, near, zona, ensemble)
        − wBand * fuera_de_banda / bandScale
        + Σ anclas w * caída(distancia)
        − Σ repel  w * caída(distancia)
        + wAxis * cercanía_al_eje
        − wCentre * d / reach
  ```

  Ningún término nuevo puede ganarle solo al ensemble (+4) ni convertir la preferencia en veto. `SiteFits` solo gana la plaza. Sin `friend
  class` nuevos en `Tribe`. Determinismo: candidatos y desempates fijos.

## 5. Variación

El terreno manda primero; sesgo de cultura y semilla acotado; linajes; historia (nada se mueve, el pueblo acumula capas); orden de llegada.
Nunca azar sin semilla en la colocación.

## 6. Fases

- **Fase 0 — Medir** (hecha): `GBSim --report` da por clan la línea `layout:` (`MeasureLayout`): edificios en su banda, error de orientación
  respecto a la plaza, edificios en la plaza y, por zona, distancia mediana y dispersión angular, con un índice de legibilidad solo para
  comparar versiones. `GBSim --layout=<f.csv>` guarda cada edificio de cada clan (zona, posición, distancia y rumbo desde el centro,
  giro, error de cara, banda, si está fuera del pueblo). Los edificios más allá de la banda más ancha (un campamento anterior) se cuentan
  aparte («elsewhere»). Falta: campos al sur.
- **Fase 1 — Semántica básica** (hecha): zonas a los cívicos (`homes`, `civic`, `sacred`, `store`, `market`, `defense`; templo, escuela,
  biblioteca y ayuntamiento fuera de `craft`), `layout` con `band`, `face` y `plaza`, `Prefer` siempre activo, plaza reservada con hogar,
  piedra del saber y tótem en su borde, orientación hacia la plaza (yaw en pasos de 15°; también la casa de un hogar sin casa, la casa
  mejor y el almacén mejor, con `LayoutPlacement`, que guardan su propia preferencia de sitio). Test `village_layout`. Las bandas solo pesan
  en el planificador general: la casa de un hogar sigue prefiriendo cerca de su trabajo (fase 3).
- **Fase 2 — Ejes y tres gramáticas** (en curso, 2026-12-12): hecho `VillagePlan` (el clan usa `hearth_ring` hasta asentarse; al asentarse
  puntúa cada gramática por agua, pendiente, amenaza (muertos en peleas), fertilidad si cultiva, linajes con parentela densa y vecino
  cercano, con un gusto propio de ±15 % por clan, y la reevalúa a 15/30/60/100 personas o con la primera amenaza, con histéresis 0,1);
  formas `line` (`river_line` a lo largo de la orilla, `road_line` hacia el vecino: bandas contadas desde la calle, puertas a la calle,
  `LayoutPull` estira el pueblo a lo largo de ella) y `clusters` (`lineage_clusters`: un ancla por linaje alrededor de un núcleo común,
  la casa de cada hogar junto a la de su linaje). `GBSim --report` da la línea `village:`; `GBSim --layout-demo --out=f.csv` y
  `tools/village_layout_png.py f.csv out.png --river` dibujan las gramáticas en un mismo sitio. Falta de la fase: estado de gramática por clan, `river_line` y `lineage_clusters`, anclas de terreno, mercado hacia el
  vecino. Hechos aparte (abajo): campos con sur y agua, y las calles sembradas en `Trails`.
- **Pueblos más naturales y primera retícula** (2026-12-12): cada gramática lleva `jitter` (metros que se mueve cada sitio probado) y `skew`
  (probabilidad de girar un edificio 15° respecto a su calle o su centro), ambos fijados por la posición (`SitePlacement::Jitter/Skew`: la
  misma escena da el mismo pueblo); `river_line` sigue la orilla (`follow: "shore"`, la calle a `streetOffset` m del agua, medida por
  `MarchToWater`), no una recta. Adelanto de la fase 5: forma `grid` (`grid_city`: manzanas de `block` m con el eje hacia el vecino
  redondeado a 15°, cada edificio con su borde a `setback` m de su calle; `LayoutSnap` lleva cada sitio probado a su parcela) y
  `requires` (técnicas, todas, y edificios, uno en pie: `GrammarAllowed`); la retícula pide `writing` y una casa del consejo o del jefe.
  `GBSim --layout-demo [--town]` (36 o 96 edificios) dibuja las cinco formas; la calle de la orilla y la cuadrícula salen en el PNG.
- **Campos al sol y junto al agua** (2026-12-12, de la fase 2): `FieldOriginFor` pesa las 8 direcciones alrededor del campamento por la
  fertilidad media (como antes, si hay suelo) más `fieldSouth` x lo que mira al sur (+z: el norte del mundo, -z, es frío) y `fieldWater` x lo
  que mira al agua (`WaterDir` del marco), en `layouts.json` (0,1 y 0,08; la dirección pedida conserva su ventaja de 0,05). Línea `fields:` de
  `GBSim --report` (cuántos al sur del campamento y hacia el agua).
- **Calles como caminos** (2026-12-12, de la fase 2): la plaza y las calles del pueblo quedan pisadas en la rejilla de senderos del clan
  (`Trails`): cada vez que se desgastan (`decaySeconds`), `ClanTrails::Step` pone cada punto de `LayoutStreetPoints` (el disco de la plaza;
  en `line`, el eje o la calle de la orilla hasta donde llegan los edificios, nunca más de media `axisLength`; en `grid`, las líneas de la
  retícula dentro de lo construido) en al menos `streetWear` pasos (`trails.json`, 18: el escalón `worn`) con `TrailState::Lay`, si se puede
  pisar y no es agua. Andar por encima solo lo gasta más; la calle no baja de ahí. Así el suelo, la hierba y la navegación (más rápida por
  lo pisado) ven el trazado del pueblo aunque nadie haya andado aún por él. Línea `streets:` de `GBSim --report` (puntos de calle pisados y
  celdas pisadas en total). Medido (mismas semillas, binario con `streetWear` 18 frente a 0; ojo: `GBSim` no lee `trails.json`, sus
  tribus usan `TrailRules` por defecto, solo el editor carga la sección): a día 2, con calles casi todos los puntos pisados (plaza 29/29,
  calle del río 41-46 de 42-48) frente a 12-26 de 29 y 17-20 de 42-48 sin ellas; a día 10, plaza 28-29/29 frente a 23-29 y la calle del
  río 54-57/57 frente a 31-35/57 (andar solo gasta el tramo central). La gente viva es la misma en las tres semillas.
- **Gramáticas que ocurren** (2026-12-12, tras la revisión externa: en 18 aldeas de partida solo salían corro y río). Causas: el vecino
  solo se veía por los campos de otro clan (al asentarse valía 0), la gramática solo se volvía a pesar en 15/30/60/100 personas, el techo
  de `road_line` quedaba por debajo del corro con histéresis, y el gusto se sembraba con el nombre («Clan 1» repetía sesgo en todos los
  mundos). Cambios: `TribeOutside::Known` (Clans.cpp) da a cada clan los campamentos de los clanes que ha conocido y los intercambios con
  cada uno; hecho nuevo `Trade` (`VillageTradeFactor`, lleno en `kTradesFull` = 10) con su peso `trade`; `VillageFactsMoved` vuelve a pesar
  la gramática cuando el vecino, el comercio o los linajes se mueven `kFactsMoved` (0,25), el agua el doble, o cambia lo que el clan puede
  cumplir (la escritura y una casa del consejo abren la retícula en el acto); el gusto se siembra con el clan y la semilla del mundo
  (`Config.Society.Seed`); `road_line` pesa vecino 0,3 y comercio 0,3 (techo 0,6 frente al 0,5 del corro: decide el gusto);
  `LineagesFactor` cuenta desde el segundo linaje (lleno con 5); `lineage_clusters` base 0,15 y linajes 0,8. Medido en 20 semillas
  (templado, alpino, desierto, isla; 3 clanes de 6, 10 días): de 49 aldeas asentadas, corro 19, río 14, camino 10, linajes 6, retícula 0
  (nadie aprende escritura en 10 días; la prueba de la retícula está en el test). 27 aldeas no cambian de gramática, 28 una vez y 2 dos.
- **Solares cívicos y banda de defensa** (2026-12-12): cada gramática guarda `civicLots` solares de `lotSize` m junto a la plaza
  (`CivicLotsOf`: corro y linajes del lado contrario al agua, calle a los dos lados de la plaza o solo del de tierra, retícula en las cuatro
  manzanas del cruce). Un edificio con `layout.lot` (casa del consejo, casa del jefe, casa común, casa de los relatos, templo, biblioteca)
  gana hasta +1,5 por uno libre; los demás pagan hasta −1,5 por pisarlo (`LayoutLotScore`: preferencia, nunca veto). La línea `layout:`
  dice quién ocupa cada solar. Banda `defense` en cada gramática, pasada la de las casas (corro 26-44 m, calles 14-30 m del eje,
  linajes 28-46 m, retícula 70-120 m): en las 20 semillas la defensa queda a una mediana de 27 m del centro frente a 11 m de las casas.
  En esas partidas los solares los ocupan 20 veces edificios de solar y 27 veces otros: sobre todo lo que se levantó antes de asentarse
  (refugios, secaderos). Falta reservar el solar también en el campamento o retirar lo que estorba cuando llega el cívico.
- **La plaza cede** (2026-12-12): `PlaceSiteTurned` vuelve a probar sin plaza si fuera de ella no cabe nada (la regla «preferencia, nunca
  veto»). **El plan del pueblo se guarda** con la tribu (sección `village`: gramática, eje, anclas, hechos de la última elección).
- **Fase 3 — Oficios que dejan huella** (2026-12-12, primer corte): el bloque `layout` de cada edificio admite `repel` (metros que guarda de
  las casas, y las casas de él: horno 10, fragua 10, herrería 12, curtido 12, ahumadero 8, fábrica 20, central 25, imprenta 4) y `seek`
  (edificios o zonas `zone:<zona>` junto a los que quiere estar: el horno junto al torno y el almacén, el torno junto al horno, el curtido junto
  al ahumadero, el molino junto al granero, el horno de pan junto al molino, la herrería junto al almacén y el mercado, el puesto de trueque
  junto al almacén, la taberna junto al puesto, la escuela junto a la biblioteca y la piedra del saber). `LayoutTradeScore` los pesa contra los
  edificios del pueblo (`LayoutFrame::Around`, que llena `Tribe::VillageFrame`): como mucho −2 por humo (raíz: fuerte hasta el borde de su alcance) y +0,8 por vecino buscado, nunca más
  que un conjunto (+4) ni un veto. La casa de un hogar cuenta como trabajo también los talleres donde trabajan sus artesanos (`HouseholdWork`,
  cada estación como un nodo de 40 unidades). Medida: línea `trades:` de `GBSim --report` (casas al alcance del humo, talleres con lo que
  buscan a mano y su hueco medio, y el viaje medio de cada casa a su trabajo, `Tribe::HouseholdCommute`). Lo que huele tiene además su
  banda por fuera de la de las casas (`LayoutBandOf`: desde el borde de las casas, al menos `kRepelBand` = 8 m de hondo). Medido a día 10
  (A/B con y sin `repel`/`seek` en los datos, mismo binario): los edificios no bajan, el viaje al trabajo igual (±2 m), los talleres tienen
  lo que buscan a mano (4 de cada 5); el humo baja en templado (1 de 11 casas frente a 2 de 13, semilla 6) pero no en alpino (6 de 12 frente a
  5 de 11): el horno es pieza del barrio de artesanos (`craft_quarter`, +4 junto al banco de trabajo, que está entre las casas), y un
  conjunto gana por diseño. Arreglo (mismo día): la franja de los talleres sale por fuera de la de las casas en cada gramática
  (corro 18-34 m, calles 10-24 m del eje, linajes 20-36 m), así que el barrio de artesanos nace en el borde y su horno con él: alpino
  semilla 5, 1 casa de 11 con humo (antes 6 de 12); templado semilla 6, 2 de 14; semilla 5, 1 de 10. Falta: el sanador que evita el humo
  (repulsión también a edificios tranquilos), la casa del leñador junto al bosque y la del pescador junto al agua (oficios que hoy no son rol).
- **Fase 4 — Resto de gramáticas**: `hill_fort`, `dispersed_farms`, parámetros de bioma, empalizada perimetral con puertas, embarcadero.
- **Fase 5 — Ciudad y retícula**.
- **Fase 6 — Pueblos especializados** (§3b): demanda externa a objetivos con suelo de comida, sitio por ventaja, caravanas, contratos.

Riesgos: atascar la construcción por estética (vigilar edificios a día 3), tests con conteos exactos, rendimiento de puntuar todos los
candidatos, patios con giro, senderos que inflan el alcance.

## 7. Qué no tocar

La urgencia de construcción, los sustitutos de piedra y la recogida fuera del alcance, `SiteFits` como red de seguridad, los ensembles, la
libertad del jugador, el determinismo y las normas del proyecto (datos, `Lang` en Latin-1, órdenes en inglés, ningún `friend class` nuevo).
