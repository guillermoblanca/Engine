# Edades del material en el mapa grande (fase nómada)

Provisional aquí (2026-12-16) hasta llevarlo a `../documentation/02_tecnico/gameplay/` (el repo de documentación no estaba en el contenedor).
Código: `GB/Game/Nomads.h` (`NomadAge`, `NomadAgesFrom`, `OreRoute`, campos de `Band` y `NomadParams`), test `nomad_ages`.

## Qué se ha hecho

- **Una sola escalera.** `NomadAgesFrom(DefaultTechs())` saca las edades de `ages` de `rules/knowledge.json` (las mismas de `MaterialAges`
  en la colonia) y las enlaza con el árbol por el id de su técnica: piedra (`flint_knapping`), barro (`pottery`), cobre (`smelting`), bronce
  (`alloying`). Una edad entra si su técnica tiene escalón y sus materiales existen en `WorldMaterial`; las demás quedan fuera con su motivo
  (informe de `--nomads`, § «Edades que aún no entran»): vidrio (pide `mudbrick_building` y `charcoal_burning`, que la fase nómada no
  modela), hierro, carbón y silicio (sin escalón). Piedra y barro son las habilidades de siempre (se aprenden acampando junto al material);
  cobre y bronce se **estudian**.
- **Requisitos causales, nunca fecha.** Para estudiar una edad un pueblo tiene que (1) estar asentado, (2) saber los `requires` del árbol
  (cobre: alfarería y talla de sílex; bronce: fundición), (3) tener artesanos de sobra: `Specialists × gente ≥ SpecialistsPerAge × puesto
  en la escalera` (cobre pide 6, lo que tiene un pueblo de unos 55 que vive bien), y (4) tener el mineral a mano: cada día de estudio gasta
  `StudyOre` cargas de cada material. Son `AgeStudyDays × complejidad` días (fundición 0,6: 3 600 días, unos diez años de prueba).
- **Las cuatro vías al mineral** (`OreRoute`, contadas en «cargas» de unos 25 kg):
  - (a) **Tierra propia**: lo que hay en la tierra que trabaja el pueblo (`Band::Land`, se recalcula al asentarse, crecer o dividirse) se
    cava de primavera a otoño (`DigPerDay`), mientras el pueblo o un socio de camino lo quiera.
  - (b) **Expedición**: una vez al año, al final de la primavera, un pueblo de 15 o más que come bien manda un décimo de su gente (4-10) al
    yacimiento **que ha visto** más cercano de un material que quiere y no tiene. El radio es `ExpeditionDays` (1,5) días de camino por el
    coste real del A* (unos 21 km en llano, menos con cuestas o agua): ida y vuelta y cuatro días cavando caben en la estación seca sin
    tocar la cosecha. Un kilómetro (la regla de antes) es el campo de al lado; la mediana de las expediciones reales es 7,3 km (3,4-18,5).
    Cuesta comida (la gente come fuera de casa), tiempo y riesgo (`ExpeditionRisk` por persona-día: 338 de 1 822 expediciones en las tres
    semillas perdieron a alguien).
  - (c) **Comercio**: lo que sobra a un pueblo por encima de lo que él quiere va al socio de camino que lo quiere, pagado en comida
    (`TradeOre`, `OrePrice`). La fase nómada lleva ahora un **libro de bienes** por pueblo (`Given`/`Got`) y por camino (`NomadRoute::Goods`):
    comida, conocimiento y cada material.
  - (d) **Enseñanza**: un pueblo que sabe la edad la enseña a otro solo si este ya tiene el mineral a mano (por cualquier vía). Una lección
    (como mucho cada 180 días) da un 15 % del estudio, y el último día es siempre del propio pueblo.
- **El sitio.** `EvaluateSite` suma `MetalSite × metal` (0,04 de un total de 1) para una banda que sabe alfarería, solo en un sitio donde
  puede cultivar y sin aviso de agua ni comida: 1 si el yacimiento cae en la tierra del pueblo; si no, el que **recuerda** haber visto,
  0,5 × (1 − d/alcance). Por qué 0,04: los sitios que compara una banda difieren en unas centésimas, así que gana a uno equivalente, pero no
  a un cuarto menos de agua (0,17 × 0,25) ni a un quinto menos de comida (0,22 × 0,2). La primera versión (sin la restricción) llevó a 2-3
  bandas por semilla a asentarse donde «aún no se puede cultivar»; con ella, 0 de 7 en las tres semillas.
- **Qué da la edad.** Cada edad estudiada: campos y desbroce un 8 % más (`AgeYield`) y pelea un 10 % más dura; cuenta como técnica en la
  calidad de vida. Un pueblo hijo hereda las edades, el estudio y parte de los bienes.
- **La banda del jugador** (Isis) en `auto` se asienta sola como las demás (`PlayerSettlesAuto`, por defecto sí; `--player-waits` lo
  apaga). Diagnóstico: `Think` y el «demasiado lleno» de `Walk` exigían `!b.Player` para asentarse, y en automático nadie daba la orden.
  El jugador sigue mandando: con cualquier orden (`goto`, `camp`, `explore`...) la banda no se asienta sola, y `settle` sigue funcionando.
- **Legibilidad del mapa** (`NomadMap`): los rastros se apagan con la edad (0,9 → 0,15 entre 2 y 8 años; ≤ 0,3 si la banda ya está
  asentada o muerta) y se guarda el día de cada punto (`TrailDay`; al llenarse se tira el sexto más viejo en vez de dejar de apuntar); el
  punto de campamento solo para bandas sin asentar; el anillo de cada pueblo en el color de su edad (piedra gris, barro terracota, cobre
  verde azulado, bronce oro); línea discontinua a su última expedición; lazos de alianza más tenues. En las fotos, la muestra de color de la
  edad en la esquina, la edad en el pie (`tools/village_photos.py`) y un segundo hogar de forja en un pueblo del bronce (también en 3D:
  `PlanWorldView` pone una segunda `forge`).
- **Colonia (clan completo).** Diagnóstico de por qué la meta era `hide_working` y no `smelting`: la fundición es escalón 4 y
  `MaterialAges::Frontier` solo mira hasta el escalón abierto + 1 (3), así que nunca era frontera ni meta; el cobre llegaba por recogida
  normal y ningún prospector salía (0 sucesos `prospect`: no hacía falta, el cobre ya se conocía). Arreglo causal: `MaterialAges::Led`
  da las técnicas de edad cuyos materiales ha encontrado el clan y cuyos `requires` sabe, y `ClanKnowledge::TierOpen` abre esas técnicas
  un escalón más allá del abierto. Nada por fecha ni por población. El puente `SettlersOf` lleva al clan las técnicas de edad de la banda.

## Corridas (semilla 5, 64 km, 8 bandas, 125 años, capturas cada 5 años; y semillas 7 y 11)

«Antes» es el binario de master; «después», el de esta rama. `--no-ages --player-waits` en el binario nuevo da exactamente los mismos
sucesos que master en las tres semillas (comprobado). Tiempos con 4 hilos, sin nada más corriendo:

| Semilla | Antes | Después |
|---|---|---|
| 5 | 21,4 s | 20,6 s |
| 7 | 24,9 s | 23,7 s |
| 11 | 26,8 s | 22,3 s |
| Colonia (semilla 5, 3 clanes, 7 días) | 247 s | 233 s |

### Agregados

| Corrida | Personas año 125 | Pueblos vivos | Hijas fundadas | Asentamientos años 2-5 | Guerras | Tratos (caminos) | Extintas | Cobre (pueblos) | Bronce | 1er cobre (año) | 1er bronce |
|---|---|---|---|---|---|---|---|---|---|---|---|
| legacy/n5 | 985 | 9 | 3 | 7 de 7 | 372 | 17630 | 17 | 0 | 0 | - | - |
| final/n5 | 618 | 10 | 3 | 6 de 8 | 337 | 14971 | 27 | 5 | 5 | 32 | 42 |
| legacy/n7 | 1619 | 17 | 10 | 4 de 7 | 459 | 54268 | 0 | 0 | 0 | - | - |
| final/n7 | 2045 | 18 | 12 | 6 de 8 | 462 | 51823 | 3 | 18 | 18 | 28 | 37 |
| legacy/n11 | 1622 | 15 | 9 | 6 de 7 | 400 | 50921 | 3 | 0 | 0 | - | - |
| final/n11 | 1545 | 14 | 7 | 7 de 8 | 374 | 41098 | 17 | 14 | 10 | 28 | 67 |

Las columnas de cobre y bronce del «antes» están vacías porque master no tenía edades, pero sí la habilidad `smelting` por la regla
vieja (cobre a menos de 1 km del campamento, aprendido acampando como la alfarería, sin mineral ni artesanos): en la semilla 11 la aprenden
Asan el día 907 (año 2,5) y otros seis en los dos meses siguientes; en la semilla 7, Belis el día 25 568 (año 70) y once más; en la
semilla 5, nadie. Era la fundición por fecha y vecindad que pedía quitar el encargo.

Columna «Extintas»: pueblos y bandas desaparecidos (incluye bandoleros que se dispersan). Cada pueblo hijo (fisión) hereda los pasos de su
madre: su fundición sale con la fecha y la vía de la madre.

### Por semilla y tribu (edad · gente · hectáreas en los años 25/50/75/100/125; fundición; bronce; distancia al cobre; expediciones (con
pérdida); mineral comprado)

#### Antes, semilla 5
| Tribu | año 25 | año 50 | año 75 | año 100 | año 125 | Fundición (día/año, ruta) | Bronce | Cobre km | Expediciones | Comprado |
|---|---|---|---|---|---|---|---|---|---|---|
| Isis | - · 43 p · 0 ha (camped) | - · 67 p · 0 ha (moving) | - · 98 p · 0 ha (moving) | - · 126 p · 0 ha (camped) | - · 148 p · 0 ha (camped) | - | - | - | - | - |
| Moren | - · 44 p · 26 ha | - · 43 p · 28 ha | - · 36 p · 21 ha | - · 68 p · 40 ha | - · 126 p · 82 ha | - | - | - | - | - |
| Karis | - · 63 p · 37 ha | - · 164 p · 96 ha | - · 144 p · 85 ha | - · 133 p · 83 ha | - · 247 p · 148 ha | - | - | - | - | - |
| Naran | - · 60 p · 0 ha | - · 48 p · 0 ha | - · 43 p · 0 ha | - · 58 p · 0 ha | - · 49 p · 0 ha | - | - | - | - | - |
| Farira | - · 38 p · 23 ha | - · 36 p · 25 ha | - · 31 p · 18 ha | - · 63 p · 37 ha | - · 118 p · 74 ha | - | - | - | - | - |
| Heleth | - · 32 p · 19 ha | - · 52 p · 31 ha | - · 65 p · 38 ha | - · 62 p · 37 ha | - · 37 p · 22 ha | - | - | - | - | - |
| Helum | - · 37 p · 21 ha | - · 53 p · 31 ha | - · 64 p · 38 ha | - · 67 p · 41 ha | - · 38 p · 23 ha | - | - | - | - | - |
| Arane | - · 25 p · 15 ha | - · 9 p · 6 ha | extinta | extinta | extinta | - | - | - | - | - |
| Heluk | - | - | - · 94 p · 58 ha | - · 48 p · 29 ha | - · 20 p · 13 ha | - | - | - | - | - |
| Isada | - | - | - · 77 p · 46 ha | - · 112 p · 66 ha | - · 165 p · 97 ha | - | - | - | - | - |
| Deluk | - | - | - | - · 68 p · 40 ha | - · 37 p · 22 ha | - | - | - | - | - |

#### Después, semilla 5
| Tribu | año 25 | año 50 | año 75 | año 100 | año 125 | Fundición (día/año, ruta) | Bronce | Cobre km | Expediciones | Comprado |
|---|---|---|---|---|---|---|---|---|---|---|
| Isis | clay · 26 p · 16 ha | clay · 26 p · 15 ha | clay · 25 p · 16 ha | clay · 14 p · 8 ha | clay · 5 p · 3 ha | - | - | 14.9 | 0 (0) | cobre 8 |
| Moren | clay · 43 p · 25 ha | clay · 49 p · 30 ha | bronze · 63 p · 37 ha | bronze · 111 p · 65 ha | bronze · 31 p · 18 ha | 21776 (año 60), teaching, ore by own land | 23236 (año 64), teaching, ore by trade | 2.4 | 58 (17) | cobre 3, estaño 312 |
| Karis | clay · 51 p · 30 ha | bronze · 114 p · 68 ha | bronze · 211 p · 126 ha | bronze · 256 p · 156 ha | bronze · 59 p · 37 ha | 11881 (año 33), trade | 15350 (año 42), own land | 5.6 | 96 (13) | cobre 1575 |
| Naran | clay · 54 p · 0 ha | bronze · 42 p · 0 ha | bronze · 41 p · 0 ha | bronze · 52 p · 0 ha | bronze · 52 p · 0 ha | 11570 (año 32), trade | 17031 (año 47), teaching, ore by trade | 3.4 | 81 (12) | cobre 59, estaño 209 |
| Farira | clay · 36 p · 23 ha | clay · 51 p · 31 ha | clay · 86 p · 51 ha | clay · 180 p · 106 ha | clay · 100 p · 65 ha | - | - | 12.5 | 0 (0) | - |
| Heleth | clay · 35 p · 22 ha | clay · 47 p · 28 ha | clay · 94 p · 56 ha | clay · 169 p · 99 ha | clay · 149 p · 96 ha | - | - | 14.3 | 0 (0) | - |
| Helum | clay · 42 p · 25 ha | clay · 39 p · 25 ha | copper · 48 p · 28 ha | bronze · 88 p · 51 ha | bronze · 33 p · 19 ha | 25061 (año 69), teaching, ore by own land | 29331 (año 80), teaching, ore by trade | 1.9 | 41 (6) | estaño 193 |
| Arane | clay · 17 p · 10 ha | clay · 5 p · 3 ha | extinta | extinta | extinta | - | - | 5.1 | 2 (0) | - |
| Isum | - | - | - | - | clay · 85 p · 66 ha | - | - | 18.9 | 0 (0) | - |
| Kenel | - | - | - | - | clay · 82 p · 50 ha | - | - | 12.4 | 0 (0) | - |
| Borum | - | - | - | - | bronze · 24 p · 15 ha | 11881 (año 33), trade | 15350 (año 42), own land | 4.4 | 6 (1) | cobre 44 |

#### Antes, semilla 7
| Tribu | año 25 | año 50 | año 75 | año 100 | año 125 | Fundición (día/año, ruta) | Bronce | Cobre km | Expediciones | Comprado |
|---|---|---|---|---|---|---|---|---|---|---|
| Galia | - · 43 p · 0 ha (camped) | - · 73 p · 0 ha (camped) | - · 116 p · 0 ha (camped) | - · 151 p · 0 ha (moving) | - · 181 p · 0 ha (camped) | - | - | - | - | - |
| Talan | - · 45 p · 26 ha | - · 70 p · 41 ha | - · 61 p · 37 ha | - · 24 p · 16 ha | - · 16 p · 10 ha | - | - | - | - | - |
| Isira | - · 32 p · 18 ha | - · 49 p · 29 ha | - · 44 p · 27 ha | - · 23 p · 14 ha | - · 9 p · 6 ha | - | - | - | - | - |
| Iron | - · 34 p · 20 ha | - · 54 p · 33 ha | - · 60 p · 37 ha | - · 77 p · 48 ha | - · 83 p · 52 ha | - | - | - | - | - |
| Galel | - · 30 p · 18 ha | - · 50 p · 29 ha | - · 57 p · 34 ha | - · 83 p · 51 ha | - · 89 p · 54 ha | - | - | - | - | - |
| Karar | - · 64 p · 37 ha | - · 168 p · 98 ha | - · 174 p · 103 ha | - · 145 p · 121 ha | - · 175 p · 105 ha | - | - | - | - | - |
| Corane | - · 64 p · 37 ha | - · 168 p · 98 ha | - · 156 p · 92 ha | - · 175 p · 104 ha | - · 161 p · 97 ha | - | - | - | - | - |
| Fareth | - · 63 p · 37 ha | - · 166 p · 98 ha | - · 149 p · 87 ha | - · 120 p · 72 ha | - · 117 p · 72 ha | - | - | - | - | - |
| Isane | - | - | - · 122 p · 73 ha | - · 105 p · 63 ha | - · 76 p · 46 ha | - | - | - | - | - |
| Asuk | - | - | - · 123 p · 74 ha | - · 119 p · 75 ha | - · 99 p · 61 ha | - | - | - | - | - |
| Duneth | - | - | - · 146 p · 86 ha | - · 192 p · 115 ha | - · 152 p · 92 ha | - | - | - | - | - |
| Sareth | - | - | - · 82 p · 50 ha | - · 78 p · 47 ha | - · 84 p · 50 ha | - | - | - | - | - |
| Belis | - | - | - · 81 p · 49 ha | - · 47 p · 30 ha | - · 36 p · 22 ha | - | - | - | - | - |
| Narane | - | - | - · 76 p · 47 ha | - · 27 p · 16 ha | - · 17 p · 10 ha | - | - | - | - | - |
| Kenia | - | - | - | - · 89 p · 54 ha | - · 87 p · 52 ha | - | - | - | - | - |
| Iseth | - | - | - | - · 78 p · 23 ha | - · 74 p · 49 ha | - | - | - | - | - |
| Farost | - | - | - | - | - · 103 p · 62 ha | - | - | - | - | - |
| Loren | - | - | - | - | - · 60 p · 37 ha | - | - | - | - | - |

#### Después, semilla 7
| Tribu | año 25 | año 50 | año 75 | año 100 | año 125 | Fundición (día/año, ruta) | Bronce | Cobre km | Expediciones | Comprado |
|---|---|---|---|---|---|---|---|---|---|---|
| Galia | clay · 18 p · 11 ha | clay · 8 p · 5 ha | extinta | extinta | extinta | - | - | 1.8 | 0 (0) | - |
| Talan | clay · 33 p · 20 ha | copper · 55 p · 32 ha | copper · 111 p · 65 ha | bronze · 169 p · 100 ha | bronze · 126 p · 76 ha | 18025 (año 49), teaching, ore by expedition | 31951 (año 88), teaching, ore by trade | 5.6 | 78 (19) | cobre 759, estaño 129 |
| Isira | clay · 22 p · 13 ha | clay · 18 p · 10 ha | clay · 4 p · 3 ha | extinta | extinta | - | - | 3.7 | 0 (0) | cobre 8 |
| Iron | clay · 23 p · 14 ha | clay · 30 p · 18 ha | clay · 42 p · 25 ha | bronze · 65 p · 38 ha | bronze · 59 p · 36 ha | 32658 (año 89), teaching, ore by trade | 34916 (año 96), teaching, ore by own land | 3.9 | 35 (4) | cobre 197, estaño 14 |
| Galel | clay · 31 p · 18 ha | copper · 62 p · 37 ha | copper · 116 p · 68 ha | bronze · 189 p · 111 ha | bronze · 190 p · 112 ha | 15571 (año 43), teaching, ore by trade | 31951 (año 88), teaching, ore by trade | 8.5 | 82 (9) | cobre 925, estaño 61 |
| Karar | clay · 49 p · 29 ha | bronze · 97 p · 57 ha | bronze · 187 p · 112 ha | bronze · 202 p · 120 ha | bronze · 165 p · 98 ha | 11551 (año 32), teaching, ore by trade | 14431 (año 40), teaching, ore by trade | 5.1 | 99 (17) | cobre 1115, estaño 1932 |
| Corane | clay · 62 p · 36 ha | bronze · 150 p · 88 ha | bronze · 155 p · 91 ha | bronze · 194 p · 115 ha | bronze · 169 p · 100 ha | 10256 (año 28), trade | 13680 (año 37), trade | 4.1 | 106 (20) | cobre 1315, estaño 2162 |
| Fareth | clay · 42 p · 24 ha | bronze · 110 p · 64 ha | bronze · 172 p · 102 ha | bronze · 136 p · 81 ha | bronze · 102 p · 63 ha | 11161 (año 31), teaching, ore by own land | 14221 (año 39), teaching, ore by own land | 2.5 | 0 (0) | cobre 15, estaño 1 |
| Asuk | - | - | bronze · 114 p · 67 ha | bronze · 157 p · 93 ha | bronze · 269 p · 161 ha | 10256 (año 28), trade | 13680 (año 37), trade | 5.4 | 64 (22) | cobre 1029, estaño 1587 |
| Duneth | - | - | bronze · 91 p · 55 ha | bronze · 127 p · 81 ha | bronze · 103 p · 63 ha | 11161 (año 31), teaching, ore by own land | 14221 (año 39), teaching, ore by own land | 7.3 | 56 (9) | cobre 480, estaño 927 |
| Sareth | - | - | bronze · 78 p · 48 ha | bronze · 48 p · 31 ha | bronze · 23 p · 14 ha | 10256 (año 28), trade | 13680 (año 37), trade | 7.2 | 53 (8) | cobre 193, estaño 3 |
| Belis | - | - | - | bronze · 50 p · 31 ha | bronze · 42 p · 26 ha | 11551 (año 32), teaching, ore by trade | 14431 (año 40), teaching, ore by trade | 2.0 | 43 (5) | estaño 312 |
| Narane | - | - | - | bronze · 68 p · 45 ha | bronze · 54 p · 33 ha | 11161 (año 31), teaching, ore by own land | 14221 (año 39), teaching, ore by own land | 9.0 | 40 (4) | cobre 136, estaño 390 |
| Kenia | - | - | - | bronze · 98 p · 57 ha | bronze · 47 p · 28 ha | 15571 (año 43), teaching, ore by trade | 31951 (año 88), teaching, ore by trade | 2.3 | 0 (0) | estaño 322 |
| Iseth | - | - | - | bronze · 97 p · 57 ha | bronze · 176 p · 105 ha | 18025 (año 49), teaching, ore by expedition | 31951 (año 88), teaching, ore by trade | 9.5 | 30 (6) | cobre 273, estaño 553 |
| Farost | - | - | - | bronze · 86 p · 50 ha | bronze · 51 p · 30 ha | 10256 (año 28), trade | 13680 (año 37), trade | 3.5 | 26 (4) | cobre 87, estaño 248 |
| Loren | - | - | - | - | bronze · 129 p · 77 ha | 11551 (año 32), teaching, ore by trade | 14431 (año 40), teaching, ore by trade | 13.1 | 23 (4) | cobre 127, estaño 335 |
| Sarane | - | - | - | - | bronze · 124 p · 74 ha | 10256 (año 28), trade | 13680 (año 37), trade | 7.7 | 21 (6) | cobre 149 |
| Naroro | - | - | - | - | bronze · 138 p · 83 ha | 15571 (año 43), teaching, ore by trade | 31951 (año 88), teaching, ore by trade | 6.8 | 20 (8) | cobre 140 |
| Nerost | - | - | - | - | bronze · 77 p · 46 ha | 15571 (año 43), teaching, ore by trade | 31951 (año 88), teaching, ore by trade | 8.3 | 8 (3) | cobre 42 |

#### Antes, semilla 11
| Tribu | año 25 | año 50 | año 75 | año 100 | año 125 | Fundición (día/año, ruta) | Bronce | Cobre km | Expediciones | Comprado |
|---|---|---|---|---|---|---|---|---|---|---|
| Iris | - · 41 p · 0 ha (camped) | - · 71 p · 0 ha (camped) | - · 107 p · 0 ha (camped) | - · 125 p · 0 ha (camped) | - · 143 p · 0 ha (moving) | - | - | - | - | - |
| Asan | - · 22 p · 13 ha | - · 25 p · 16 ha | - · 26 p · 15 ha | - · 34 p · 20 ha | - · 47 p · 27 ha | - | - | - | - | - |
| Moria | - · 51 p · 30 ha | - · 130 p · 77 ha | - · 158 p · 96 ha | - · 166 p · 98 ha | - · 176 p · 107 ha | - | - | - | - | - |
| Deloro | - · 55 p · 32 ha | - · 144 p · 84 ha | - · 181 p · 113 ha | - · 171 p · 104 ha | - · 109 p · 67 ha | - | - | - | - | - |
| Morost | - · 60 p · 35 ha | - · 154 p · 91 ha | - · 187 p · 114 ha | - · 121 p · 77 ha | - · 72 p · 42 ha | - | - | - | - | - |
| Helan | - · 60 p · 35 ha | - · 153 p · 90 ha | - · 138 p · 84 ha | - · 172 p · 103 ha | - · 166 p · 98 ha | - | - | - | - | - |
| Mororo | - · 21 p · 14 ha | - · 24 p · 14 ha | - · 22 p · 13 ha | - · 23 p · 13 ha | - · 23 p · 14 ha | - | - | - | - | - |
| Kenel | - · 63 p · 37 ha | - · 166 p · 98 ha | - · 148 p · 89 ha | - · 157 p · 96 ha | - · 155 p · 92 ha | - | - | - | - | - |
| Farar | - | - | - · 124 p · 75 ha | - · 144 p · 86 ha | - · 143 p · 93 ha | - | - | - | - | - |
| Oris | - | - | - · 129 p · 76 ha | - · 180 p · 108 ha | - · 159 p · 95 ha | - | - | - | - | - |
| Corur | - | - | - · 76 p · 50 ha | - · 12 p · 8 ha | extinta | - | - | - | - | - |
| Galira | - | - | - · 98 p · 61 ha | - · 79 p · 47 ha | - · 71 p · 42 ha | - | - | - | - | - |
| Dunon | - | - | - · 70 p · 43 ha | - · 70 p · 42 ha | - · 71 p · 44 ha | - | - | - | - | - |
| Ason | - | - | - · 79 p · 47 ha | - · 118 p · 71 ha | - · 106 p · 64 ha | - | - | - | - | - |
| Boreth | - | - | - · 81 p · 47 ha | - · 48 p · 29 ha | - · 25 p · 15 ha | - | - | - | - | - |
| Karen | - | - | - | - · 78 p · 47 ha | - · 73 p · 44 ha | - | - | - | - | - |
| Heluk | - | - | - | - | - · 83 p · 51 ha | - | - | - | - | - |

#### Después, semilla 11
| Tribu | año 25 | año 50 | año 75 | año 100 | año 125 | Fundición (día/año, ruta) | Bronce | Cobre km | Expediciones | Comprado |
|---|---|---|---|---|---|---|---|---|---|---|
| Iris | clay · 33 p · 19 ha | clay · 48 p · 28 ha | copper · 50 p · 29 ha | bronze · 96 p · 57 ha | bronze · 213 p · 125 ha | 27251 (año 75), teaching, ore by own land | 30901 (año 85), teaching, ore by trade | 2.3 | 0 (0) | cobre 6, estaño 18 |
| Asan | clay · 49 p · 29 ha | copper · 100 p · 59 ha | copper · 127 p · 75 ha | copper · 149 p · 88 ha | bronze · 120 p · 71 ha | 12301 (año 34), trade | 36961 (año 101), teaching, ore by trade | 7.8 | 100 (15) | cobre 1312, estaño 481 |
| Moria | clay · 51 p · 30 ha | copper · 99 p · 58 ha | copper · 196 p · 115 ha | copper · 187 p · 110 ha | bronze · 172 p · 102 ha | 12290 (año 34), trade | 37636 (año 103), teaching, ore by trade | 8.2 | 100 (24) | cobre 1498, estaño 554 |
| Deloro | clay · 58 p · 34 ha | copper · 151 p · 88 ha | copper · 164 p · 96 ha | copper · 84 p · 52 ha | copper · 11 p · 7 ha | 12481 (año 34), teaching, ore by trade | - | 5.3 | 32 (4) | cobre 747 |
| Morost | clay · 61 p · 0 ha | copper · 74 p · 0 ha | copper · 86 p · 0 ha | copper · 111 p · 0 ha | bronze · 64 p · 0 ha | 10344 (año 28), trade | 38566 (año 106), teaching, ore by trade | 10.8 | 101 (22) | cobre 474, estaño 230 |
| Helan | clay · 39 p · 23 ha | copper · 52 p · 31 ha | bronze · 121 p · 71 ha | bronze · 142 p · 84 ha | bronze · 175 p · 104 ha | 17396 (año 48), teaching, ore by own land | 24400 (año 67), expedition | 3.1 | 74 (11) | estaño 381 |
| Mororo | clay · 35 p · 21 ha | copper · 88 p · 51 ha | copper · 131 p · 77 ha | bronze · 168 p · 103 ha | bronze · 130 p · 77 ha | 12317 (año 34), teaching, ore by trade | 29731 (año 81), teaching, ore by trade | 3.8 | 91 (16) | cobre 828, estaño 121 |
| Kenel | clay · 28 p · 16 ha | clay · 18 p · 11 ha | clay · 9 p · 5 ha | extinta | extinta | - | - | 2.5 | 0 (0) | - |
| Galira | - | - | copper · 74 p · 44 ha | copper · 54 p · 34 ha | copper · 14 p · 9 ha | 12481 (año 34), teaching, ore by trade | - | 8.6 | 64 (19) | cobre 251, estaño 8 |
| Karen | - | - | - | copper · 101 p · 60 ha | copper · 135 p · 80 ha | 12290 (año 34), trade | - | 6.6 | 46 (9) | cobre 260 |
| Coren | - | - | - | copper · 75 p · 47 ha | bronze · 71 p · 43 ha | 12301 (año 34), trade | 37081 (año 102), teaching, ore by trade | 4.4 | 33 (6) | cobre 181, estaño 246 |
| Loran | - | - | - | bronze · 74 p · 45 ha | bronze · 50 p · 29 ha | 12317 (año 34), teaching, ore by trade | 29731 (año 81), teaching, ore by trade | 7.3 | 33 (5) | cobre 143, estaño 168 |
| Helane | - | - | - | bronze · 92 p · 54 ha | bronze · 164 p · 97 ha | 17396 (año 48), teaching, ore by own land | 24400 (año 67), expedition | 5.3 | 32 (2) | cobre 274, estaño 58 |
| Kenar | - | - | - | copper · 101 p · 59 ha | copper · 109 p · 64 ha | 12290 (año 34), trade | - | 9.3 | 31 (3) | cobre 204, estaño 17 |
| Urar | - | - | - | - | bronze · 117 p · 72 ha | 12290 (año 34), trade | 37636 (año 103), teaching, ore by trade | 11.7 | 17 (5) | cobre 114 |


### Lectura

- **No todas llegan, ni a la vez.** Semilla 5: cobre del año 32 (Naran, por comercio) al 69 (Helum, enseñado); Isis, Farira y Heleth siguen
  en el barro a los 125 años (a 12-15 km del cobre, sin camino con quien lo vende). Semilla 7: del año 28 (Corane, comercio) al 89 (Iron);
  Galia e Isira se extinguen en el barro. Semilla 11: del 28 al 75; Deloro y otros se quedan en el cobre sin estaño.
- **Las cuatro vías aparecen**: tierra propia (Fareth s7, Helan s11), expedición (Talan s7: «teaching, ore by expedition»; Helan s11 llega al
  bronce por expedición), comercio (Corane s7, Karis s5) y enseñanza con mineral de cualquiera de ellas.
- **Las historias siguen**: guerras (337/462/374 frente a 372/459/400), bandoleros de Naran (s5), fisiones (3/12/7), la crisis de Karis en
  el año 117 de la semilla 5 (tras fundar Borum se queda con menos tierra, pasa hambre y sus bandoleros asaltan Moren decenas de veces;
  la población de la semilla 5 baja de 985 a 618 sobre todo por eso y por Isis, asentada entre Heleth y Farira, que la asaltan).
- **La banda del jugador se asienta** en las tres semillas (días 730, 732, 730). Galia (s7) acaba extinta, asaltada por Talan; Iris (s11)
  acaba siendo un pueblo del bronce de 213 personas. Asentarse antes cambia las historias de los vecinos (en s5 Isis ocupa el sitio que
  antes tomaba Karis, que se va más lejos): es consecuencia esperada de que la banda deje de vagar 125 años.

## Colonia: resultado (semilla 5, 3 clanes, 16 días)

- Escalón 3 abierto el día 9 en los tres clanes. El clan 1 **descubre la fundición el día 10** «experimentando con los materiales del
  lingote de cobre» (tenía mineral de cobre recogido y la meta por `Led`); el clan 2 la aprende del clan 1 el día 15 (`clan_teach`); el
  clan 3 la tiene como meta (`goals: smelting`, «age: clay; reaches for smelting») y recibe su primera lección el día 16. Los clanes 1 y 2
  pasan a la edad del cobre y su meta siguiente es `alloying` (estaño encontrado).
- Prospectores: 0 sucesos `prospect`, porque el cobre ya estaba en la memoria del clan (recogido desde el día 1). La prospección es para un
  material **no encontrado**; aquí no hacía falta.

## Qué cambia a la vista y qué falta para la colonia 3D

- En el mapa grande: anillo de color de la edad en cada pueblo, línea a la última expedición, rastros viejos apagados, caminos y campos
  visibles a los 125 años; en las fotos y en los poblados 3D (`PlanWorldView`): la edad en el pie y un segundo hogar de forja en el bronce.
- Falta para la colonia 3D: las expediciones y el comercio de mineral no existen en el clan completo (solo la recogida y la prospección de
  `MaterialAges`); el bronce se ve solo como una forja más (sin herramientas ni casas distintas en los poblados del plan); la edad no está en
  la UI del árbol (`TechTreeView`) ni hay `game ages`; `nomads back` lleva las técnicas aprendidas, pero no el mineral ni el libro de bienes.
