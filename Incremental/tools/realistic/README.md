# El paquete del aspecto realista

`build_pack.py` hace `assets/realistic/` (unos 220 MB, versionado sin su `.cache`), que usa `Incremental` (es el aspecto del juego, no una opción).

```bash
pip install numpy pillow          # y bpy, solo para las rocas escaneadas
python Incremental/tools/realistic/build_pack.py [--only textures,plants,props,mountains,scans]   # (people va aparte: «Las personas»)
```

| Fichero | Qué hace |
|---|---|
| `textures.py` | Baja las fotos escaneadas con licencia CC0: de Poly Haven, corteza, piedra, cal, teja, arcilla, tierra y roca a 2K, la madera vieja, la tela y el cuero; de ambientCG, el hierro y el musgo. Las lleva al color de la paleta (`materials`, `SURFACES`, `CLOTH`, `SCANNED`). Dibuja lo que no tiene foto que sirva: el corte de un tronco y la pinocha. También el cielo HDR. Para la mina: el suelo (`mineground`) y los minerales dibujados (`minerals`: `patina`, `quartz` y `gem_*`) Los seis cielos del día están en `SKIES` (la noche es la foto del mediodía en espejo, revelada como a la luz de la luna: `moonlit`). |
| `relief.py` | La altura de cada superficie (`<nombre>_height.jpg`), sacada de su mapa de normales |
| `stretch.py` | Vuelve a poner la foto donde salía estirada (caras empinadas de rocas y musgo) |
| `plants.py` | Pinos piñoneros (los grandes, con corteza de placas propia y versión ligera para lejos), olivos, cipreses, hiedra y hortalizas: ramas y tarjetas de hojas propias |
| `flora.py` | Las matas bajas, de plantas escaneadas de Poly Haven (CC0): lentisco (`searsia_lucida`), retama (`wild_rooibos_bush` con flores de `didelta_spinosa`), esparto (`grass_medium_01` y `_02` secas), lavanda (`shrub_03`) y helechos (`fern_02`). Tres variantes de cada una, con color, relieve y brillo de foto, y su versión ligera `_far`: la misma planta con menos hojas y más anchas (`THIN`), o tres tarjetas cruzadas los helechos. Una sola: `python flora.py --only mastic` |
| `crowns.py` | Las hojas de los árboles y de la hiedra, de fotos CC0: agujas de `pine_sapling_small` y hojas de olivo de `shrub_02` (Poly Haven); hiedra `LeafSet029` y `LeafSet017`, ciprés `LeafSet019`, encina `LeafSet022` y `LeafSet024` (ambientCG). Monta ramas en 3D y las retrata de frente: color, recorte y normales (`card_*.png`, `card_*_normal.jpg`). `TONE` guarda el color medio de cada una y `DEEP`, la sombra de dentro de la copa, que así aguanta de lejos. La corteza de los pinos (`plates_*`) es la foto `pine_bark` |
| `props.py` | Los modelos del juego (`assets/models/incremental`) con UV en metros y los muros de piedra seca; la casa de piedra (F2) sale encalada entera |
| `house.py` | La casa: ruina de mampostería, tejado de teja curva, chimenea, porche enlosado con pérgola, mesa y tiestos, cañas del huerto, postes con cuerda y el suelo de las barcas |
| `mountains.py` | Los macizos de caliza del fondo: relieve erosionado con su color en una textura; filas y píxeles van por la longitud del terreno, no por su planta, para que los cortados no salgan estirados |
| `forest.py` | El pinar y la serrería: troncos con anillos, tocones (uno rebrota), plantones entre estacas, banco de carpintero, tablones, tajo con hacha, piñas y virutas |
| `mine.py` | El patio de la mina: roca con hiedra, pórtico y galería con faroles, vía, vagoneta, mineral de cobre, canal de agua en caballetes, banco, barril, cajas, cesto, herramientas y el minero de latón; también la vía, la vagoneta y los derrumbes de la cantera y los pasos, y la vagoneta vacía (`mine_wagon`) y el farol colgante (`mine_lantern`) del interior |
| `quarry.py` | La cantera: bancales tallados, sillares en pilas y sueltos, conos de grava, el bloque en labra sobre sus maderos, carretilla, canal de tablas, cajones, saco y el cantero de latón |
| `station.py` | La estación: tejado de tejas viejas sobre troncos con hiedra, cargadores con sus relojes y faroles, tarimas, taller con estanterías de cargas y banco de engranajes, noria, carro de troncos y los autómatas de cada oficio, de pie y sentados |
| `scans.py` | Rocas escaneadas de Poly Haven (CC0), reducidas con `bpy` |
| `gltfio.py` | Leer y escribir glTF |
| `vega.py` | La vega y el arroyo: bancales y sus tres hortalizas en tres fases, berzas, viñas, naranjos, alberca, acequia, caseta, espantapájaros, colmenas, cosecha, barrera, puente de piedra, juncos y helechos; la sierra de agua, su rueda y el canal de troncos |
| `bosque.py` | El bosque grande: encina vieja, pinos caídos (con su cepellón de raíces, y otro hueco y partido), pino seco, piedras con musgo, setas, ramas caídas y helechos; el campamento de leñadores (sierra a dos manos en su corte, carro de rodales, cargadero de troncos, toldo, lumbre, leña cortada, carbonera, banco), el manantial, la boca y el canal del agua de los troncos, el cargador pequeño y los peldaños del paso. `mossed` pone el musgo sobre cualquier pieza: la misma piel, hacia fuera donde lo hay y hacia dentro donde no; `skin` orienta sola una lámina |
| `faro.py` | El último mirador (losas, pretil, asiento, catalejo) y el pie del faro (enlosado, bidones, cabo, ancla) y su lente, apagada y encendida |
| `fauna.py` | Lo que vive y se mueve: gaviota (posada y en piezas para volar), delfín, lubina, mariposas, lagartija, llaüt (fondeado y con vela), boyas, tendedero con su ropa y farol colgante; y las hojas de dibujos de las partículas (`bits.png`, `spray.png`). La lubina es el pez de muestra BarramundiFish de Khronos (CC0 1.0), cortado en cuerpo y cola; lo demás está hecho aquí |
| `hands.py` | El guante del jugador, cerrado sobre el mango |
| `faroles.py` | El farol en su poste junto a los caminos y la ventana encendida de la casa; la pizarra del encargo del barco |
| `dock.py` | El muelle de la cala, con las medidas del juego |
| `pueblo.py` | El pueblo en ruinas: muros de mampostería con el encalado caído, casas, casa alta con glicinia, fragua, fuente seca, enlosado, bancos, farol, cántaros, autómatas viejos, cuervos (posado y en tres piezas para volar), el faro, las piedras con marcas de cuenta y el derrumbe del paso del bosque. Las pinturas de `murals/` son del usuario; de ellas salen `mural_0..3.png`. |
| `regreso.py` | El pueblo que vuelve: la fuente con agua, la fragua techada, el puesto del mercado y su ruina, la casa de Catalina, los farolillos y la mesa de la fiesta |
| `people.py` | Las cuatro personas de la partida compartida y las tres del pueblo, hechas con MakeHuman (cuerpo, ropa de faena, pelo, ojos; el sombrero de paja es de aquí), con el esqueleto de Mixamo |
| `clips.py` | Los gestos de oficio que no trae `packs/full` (hacha, pico, sierra, hoz, caña, martillo, farol, agacharse, sentarse, colgar, llevar carga): claves resueltas por cinemática inversa y añadidas a `people_clips.gltf` |

- Todo lo de fuera es CC0 (polyhaven.com/license), menos los clips de Mixamo de las personas (abajo): se puede usar y repartir sin atribución.
- Las descargas quedan en `assets/realistic/.cache`; se puede borrar.
- Necesita acceso a `api.polyhaven.com` y `dl.polyhaven.org`.

## Las personas (MakeHuman)

Se rehacen en tres pasos y en este orden (los clips van sobre el esqueleto de `person_1`):

```
python Incremental/tools/realistic/people.py
GBRenderTests incremental_people bake packs/full assets/realistic/models
python Incremental/tools/realistic/clips.py
```

De dónde sale cada cosa y con qué licencia:

- **Cuerpo, formas, esqueleto y pesos**: datos de MPFB2 (`makehumancommunity/mpfb2`, commit fijo en `people.py`), CC0.
- **Pieles, ropa, pelo, cejas, pestañas y ojos**: paquete `makehuman-data` 1.1.1 de Ubuntu (URL y sha256 en `people.py`). Los ficheros de ese paquete dicen AGPL-3, pero la sección C
  de su licencia deja usar como CC0 sus imágenes, y en septiembre de 2020 el proyecto pasó a CC0 todos los recursos incluidos (ropa y demás piezas `mhclo`, texturas y
  proxies; `LICENSE.md` del repositorio `makehuman`). Nada del programa MakeHuman, que sigue siendo AGPL, entra en el juego.
- **Clips de andar, correr, saltar, sembrar, regar...**: de Mixamo (Adobe), pasados a este esqueleto. **No son CC0**: se pueden usar dentro de un juego, no repartir como colección
  (ver `packs/README.md`). Los de `clips.py` están hechos aquí.

## Materiales

- Cada superficie son cuatro mapas en `assets/realistic/tex`: `_albedo` (color), `_normal`, `_arm` (oclusión, rugosidad y metal, un canal cada uno) y `_height`
  (altura). El motor junta los dos últimos al cargar: tres texturas en la gráfica (`GB/Renderer/SurfaceMaps.h`).
- La altura sale del mapa de normales, así que las dos cuentan lo mismo: 1 es la superficie y 0 está un 6 % de la baldosa por debajo. Lo que no llega al 0,2 %
  (hierro, tela) no lleva fichero. Al cambiar un mapa de normales, `relief.py <nombre>`.
- Una foto nueva conserva el color medio de la anterior: los tintes de los modelos se eligieron sobre él.
- `gltfio.made_of`: una pieza que se llama `iron`, `rail`, `sack`, `scarf`, `leather`... y pide la foto de la tierra toma la suya (hierro, tela o cuero).
- `stretch.py` rehace las uv de los triángulos en los que la foto sale 1,6 veces más larga en un sentido que en otro; solo en fotos sin veta. Tras rehacer un
  modelo suelto, `stretch.py <nombre>` y después `faces.py`.
- No hay nada de Megascans: su licencia no deja repartir los ficheros en un repositorio público. En un `tex` propio, un material suyo con estos cuatro nombres
  se usa sin tocar nada más.

## Caras, solapes y musgo

- `faces.py` mira cada modelo desde cuarenta direcciones: gira los triángulos que miran al revés que su normal y pone a dos caras los materiales de las piezas
  abiertas (tejas, tubos, telas), que de otro modo salen como agujeros. `build_pack.py` acaba con él; tras rehacer un modelo suelto, `faces.py --fix <nombre>`.
- `GBRenderTests incremental_look overlaps` lista qué está metido en qué (piezas sólidas y plantas puestas a mano). `spread` en `look_real.json` dice cuánto
  ocupa cada modelo de `scatter`: se aparta esa distancia de lo puesto a mano.
- El musgo (`bosque.mossed`) es una piel continua sobre las aristas, cortada por la curva donde se acaba, no por triángulos enteros.
- La planta alta de la casa (`house_upper`) y sus hastiales salen de `house.upper_floor`.
