# Cala Autómata (rama `incremental`; antes «La isla que se hace sola»)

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
  en esa carpeta). Una partida nueva empieza a bordo: un llaüt a vela te trae hasta el muelle (46 s, se mira con el ratón, Espacio la salta).
- Linux: `./build/Incremental/Incremental`

| Tecla | Acción |
|---|---|
| WASD | Andar (cargando vas a 3,2 m/s, también corriendo; Paso ligero y Espalda firme lo suben) |
| Shift | Correr |
| Espacio | Saltar |
| Ratón | Mirar |
| Clic izquierdo | Golpear lo que miras con la herramienta activa: talar, picar, serrar el tronco caído (con la sierra de mano en la mano). Mantenido golpea al ritmo fijo; un clic durante el golpe no se pierde |
| Clic derecho | El gesto de la herramienta («Gestos, habilidades y niveles»): tajo cargado con el hacha, palanca en la grieta con el pico, tirar de la sierra por turnos con el clic izquierdo |
| Z, X, C | Las habilidades: barrido, silbato y ojo de cantero, desde las casas F1, F2 y F3 |
| 1-9, rueda del ratón | Elegir la herramienta activa. Las herramientas que tienes (mano, hacha, sierra de mano, sierra grande a dos manos, en el orden de `tools` de hands.json) ocupan las ranuras 1, 2, 3... de la barra de abajo; cualquiera golpea cualquier material, cada una con su multiplicador (`mult` en hands.json: el hacha x4 en madera y x1,5 en piedra). La que acabas de fabricar pasa a ser la activa, y el aviso del pino dice cuántos golpes daría la mejor que tienes |
| E | Usar lo que miras: cargar el tronco caído, vender en la caja (lo que llevas, o lo primero de la lista de la caja: tablones cepillados, tablones, troncos, piedras), entregar en el solar, hacer la herramienta, echar los troncos al tobogán, dejarlos en la pila, dormir en la cama (desde el principio, en el jergón: fundido de 2 s, el resumen del día y el cobro de la noche; ya no recarga a los autómatas; el mundo no se para), comprar el mueble de un hueco de la casa, cocinar un plato en el fogón, tomar, sembrar o cosechar un bancal del huerto, subir de nivel la rueda grande de la sierra de agua ya hecha |
| F | Mirar alrededor con el visor: una onda recorre el suelo y nueve segundos de etiquetas holográficas dicen qué hay cerca. Pulsada otra vez antes de dos segundos, las etiquetas se quedan fijas y van contigo hasta que la pulses de nuevo. Solo se etiqueta lo que da un recurso o es una obra, nunca los adornos |
| Q | Comer una hortaliza del huerto (de la carga primero, después de la despensa): la del bono con menos tiempo por delante. Una más débil que el bono activo no se come |
| R | Mirando un bancal: cambiar la hortaliza que siembra E (tomate, patata, haba). Mirando un banco: rehacer una herramienta del material siguiente |
| Tab | Mejoras: pestaña Árbol (13 ramas en tres bloques, Tú, Comercio y Autómatas; cada tarjeta dice su efecto en números, su nivel, su precio o lo que le falta; clic para comprar un nivel) y pestaña Automatización (los cuatro oficios de autómatas desde la casa F1: cuántos de su tope, qué ganas en números, el precio del siguiente ×1,9; la batería y el cargador; la rueda grande de la sierra de agua) y pestaña Casa (las habitaciones con sus muebles, lo que da cada uno en números y su precio; clic para comprar) |
| Esc | Pausa (o cerrar las mejoras). La lista de teclas sale solo aquí, al pie de la pantalla; jugando, solo al conducir la vagoneta |

Son las teclas de serie: las quince de acción se cambian en Opciones, Controles, y los avisos del juego (`[E] vender`) dicen la que hay puesta.

### Menú de inicio y opciones (`Incremental/src/MenuView.*`, `Options.*`, `Controls.*`)

- **Menú de inicio**: al abrir el juego, sobre la isla de la última partida (vista en `arrival.menu` de story.json: x, y, z, giro, cabeceo; el nombre del juego
  es `arrival.title`): Continuar, Nueva partida, Partidas guardadas, Opciones y Salir. La isla está quieta mientras (solo se mueven el mar y la fauna) y no se guarda nada. «Nueva partida» usa la primera ranura
  vacía; con las tres ocupadas pregunta y aparta la que hay. `--play` va directo al juego; `--new`, `--save`, `--at`, `--intro` y las capturas tampoco lo muestran, salvo con `--menu`.
- **Pausa** (Esc): Seguir jugando, Partidas guardadas, Nueva partida, Opciones, Menú de inicio, Guardar y salir.
- Se manejan con el ratón o con las flechas e Intro; Esc vuelve; Tab pasa de página en las opciones.
- **Opciones**, las mismas desde los dos sitios, al momento y recordadas en settings.json al salir del panel:
  - *Sonido*: volumen general, efectos, ambiente e interfaz.
  - *Controles*: velocidad del ratón, eje vertical invertido y las teclas. Una tecla que ya usa otra acción se la cambian; Esc, Intro y los números no se dan.
  - *Gráficos*: calidad (baja, media, alta, ultra; «a tu gusto» si se tocan sus partes), resolución de la isla (50-100 %, la interfaz siempre nítida), suavizado
    (hasta 8x), sombras, sombras de los faroles, sombra en los rincones, rayos de sol, hierba, campo de visión (50-85°), sincronía vertical, pantalla completa y medir rendimiento.
  - *Interfaz*: tamaño, aspecto (plana con hologramas en la isla, toda en holograma o plana), retraso de los hologramas y temblor de la cámara.
- `BoundInput` traduce las teclas: el código sigue preguntando por la tecla de serie (E = usar). Un texto nuevo que nombre una tecla la escribe como `[E]`, `(E)` o `Tab`,
  o la pide con `KeyOf("use")`. Una opción nueva: campo en `Settings` (`Save.*`), fila en `Options.cpp` y aplicarla en `SettingsChanged`; test `incremental_save`.

### El bucle (economía v3: `documentation/01_diseno/incremental_isla/v3/economia-progresion-v3.md`)

Todo se paga en monedas, con una curva de compras clave (economy.json `keyCurve`): unas x2 cada una hasta el hito 1 y x1,8 a x3 después.

1. Golpea la roca junto a la caja (6 golpes a manos) y vende las piedras en la **caja del muelle**: 3 monedas cada una. Desde el primer
   minuto compras mejoras (Tab).
2. El banco de trabajo (40 monedas) corta troncos en tablones; el hacha (120) se hace en él al momento: un pino en 8 golpes en vez de 30.
3. Sube al pinar y tala: el pino da 2 troncos (5 monedas cada uno) y, si el golpe le sobra de largo, hasta 2 más. El tocón rebrota solo:
   el pino vuelve a estar en pie 60 s después de recoger sus troncos.
4. **Desde el banco de trabajo, el orden lo elige el jugador** (economy.json `goals`: `work`, `trade`, `after`, `works`). Con el banco hecho se abren el
   tobogán de troncos (350), el banco de cantero (400: la piedra en bruto, a 3, se talla con E y vale 6), el taller de autómatas (500: porteadores y canteros)
   y el de tablones (900). La casa pide un número de obras, las que sean: 2 la F1, 4 la F2, 6 la F3. La F1 abre el banco mejorado (2.500: 4 tablones por tronco y la
   sierra de mano, 5.000), el tobogán de piedra (4.000) y los leñadores; la F2, la cepilladora (15.000) y la sierra de agua (30.000).
   - *Obras* (Tab, primera pestaña): las obras abiertas con su precio y lo que dan. Un clic fija una como meta (`Game::Pin`); cualquier otra se puede pagar igual.
   - *Oficio* (`trades`): leñador, cantero o mecánico; sus ramas cuestan un 25 % menos; al mecánico, los autómatas, sus cargadores, la rueda grande, los mineros y el tren, y además todos trabajan un 20 % más rápido (`botSpeed`). No cierra nada y se cambia una vez al día.
   - `incremental_skills path wood|stone|bots|random <semilla> <datos> [saver|fast]` juega cada camino hasta el hito 1; `snap` guarda la partida ahí y `late wood|stone|bots|suggest|random` sigue hasta la F5.
   - *Después del hito 1* también se elige. La F4 pide 10 obras y la F5, 16, las que sean. Cuentan además las compras de `works` (`kind`, `target`, `after`): tras el hito 1, la caja del
     bosque, la sierra grande, el horno y sus tres obras, la rueda grande, el cargador del bosque y el alfarero; tras la F4, la tirolina, la caja de la mina, apuntalar, los picos, los mineros y
     el tren. Ninguna hace falta por sí misma (`Works.cpp`). Los autómatas antiguos y la llave no cuentan: sobreviven a la ronda.
   - Medido desde el hito 1 (3 semillas, jugador que gasta y que ahorra): F4 a los 45-51 min y F5 30-33 min después, según el camino, si es el que se
     traía. Quien llega al hito 1 sin autómatas y se pasa entonces a ellos tarda más en la F4: unos 60 min.
   - Una partida de antes que ya tenía la casa siguiente abierta la conserva abierta (`held`).
   El hito 1 (110.000 monedas; también acepta tablones, cepillados y piedra tallada, un 10 % mejor pagados que en la caja: `takes`, `pays`)
   abre el bosque, donde esperan el canal de troncos (200.000) y la sierra grande a dos manos (450.000, x10 en madera).
5. La tala en cadena (un pino que cae puede tumbar al de al lado) y el golpe a tiempo son mecánicas base, sin mejoras.
6. Suerte: golpe de fortuna (x5), pino o carga de piedra dorada (paga x10) y, en la venta, unidades que pagan x2 o x10.
7. Los autómatas por oficio (economy.json `bots`, hands.json `helpers`; reglas en `Game.cpp`, caminos en `Nav.*`): porteador (recoge
   los troncos del suelo, primero los tuyos, y los lleva al tobogán, al canal o a la pila; sin T2, lleva tablones a la caja), leñador
   (tala solo; sin porteadores carga sus troncos despacio), cantero (golpea la roca y llena el montón de la casa cuando la fase pide
   piedra; si no, la vende) y aserrador (sierra la pila en el banco). Cada uno cuesta ×1,9 el anterior, con tope 2 por oficio que el árbol
   sube hasta 6; el aserrador, tope fijo 1 (un banco, un aserrador; Hoja afilada lo hace serrar más rápido). Trabajan 120 s de batería y
   van a cargar 15 s (Carga rápida lo baja hasta 5 s) al cargador libre más cercano de su oficio: la estación (3 plazas, cola si están
   llenas) o los cargadores pequeños que se compran en la pestaña Automatización junto a la cantera (2.000, canteros), el pinar (4.000,
   porteadores y leñadores) y el bosque (150.000, tras el hito 1). Sin trabajo, esperan junto a su cargador o la estación, quietos y sin
   gastar batería, y miran cada 1,5 s si hay algo. La casa F3 da 240 s, 6 plazas y hachas ×4. Andan por los caminos y por el suelo que no
   es más empinado que ellos: nunca bajan un cantil.
8. La casa que se llena (`documentation/01_diseno/incremental_isla/v3/propuesta-casa-y-dormir.md`, opción B; hands.json `sleep` y `house`;
   reglas en `Game.cpp`): dormir cobra **la noche**, una hucha que se llena con el 10 % de todo lo que ganas (tus ventas, T2 y T3, los
   autómatas) durante los 10 min siguientes a la última vez que dormiste, y ahí se para (se ve en el HUD, bajo las monedas, con su barra). Cada
   fase abre una habitación con huecos fijos para muebles, que se compran solo con monedas mirando su hueco ([E]) o en la pestaña Casa, aparecen
   en su sitio y dan un bono permanente: el dormitorio de la F1 (la cama de paja gratis: tope 15 min; arcón 600, +2 de carga; contraventanas
   1.200, +3 pp de cuota; alfombra 2.000, +5 % al andar; completo, tope 20 min) y el taller grande de la F3 (el tablero gratis; muelles de reloj
   25.000, la carga de los autómatas en 8 s; aceitera 40.000, +10 % de velocidad; completo, +60 s de batería). Cada punto de confort suma
   0,5 pp a la cuota. La cocina de la F2 abre con el huerto (punto 9). Los postes de carga no son muebles: se compran en su zona.
9. El huerto de la vega (economia-progresion-v3.md §7.2; hands.json `garden`; reglas en `Garden.cpp`). La casa F2 abre la vega con 4 bancales: el
   primero gratis (E lo toma y lo siembra), los otros a 1.500, 2.500 y 5.000 monedas (el k-ésimo que tomas). E siembra la hortaliza elegida (R la
   cambia; la semilla es gratis); crece sola en 90 s por tres fases a la vista (brote, mata, lista) con su reloj en la etiqueta, y E cosecha 3 piezas a
   la carga (peso 1 cada una; lo que no cabe espera en el bancal). Tomate (`veg_tomato`): +30 % al andar, correr y con carga; patata (`veg_potato`):
   +30 % de carga (6 -> 8); haba (`veg_bean`): +30 % de daño; 120 s cada una. Se venden a 120 en la caja y en el puesto (240 monedas por minuto y
   bancal, ~960 con los cuatro), y dejadas en una pila pasan a la despensa (el stock, con su id: los encargos de los vecinos las pedirán; la caja
   no vende de ahí). Q come: no se apilan (la misma renueva sus 120 s; las tres suman entre sí). La cocina: E en el fogón (gratis con la F2) cocina
   una de cada hortaliza que lleves (2 distintas como mínimo): +50 % de cada una durante 300 s; la mesa (4.000) suma 10 puntos a toda la comida,
   las tinajas (7.000) pagan 180 por hortaliza y la cocina completa alarga el plato a 600 s. El **jardinero** (`gardener`, 20.000, tras la F3 y con algún
   bancal tomado) cosecha los bancales y siembra otra vez lo que elegiste en cada uno; deja en casa 6 de cada hortaliza para la cocina y vende el resto. La hidroponía
   de la F5 queda en los datos (`automation`), sin jugar todavía. Las hortalizas no crecen con el juego cerrado.

### Gestos, habilidades y niveles de herramienta (hands.json `tools`, `skills`; reglas en `Incremental/src/Skills.cpp`)

Todo son datos; ningún precio anterior cambia. La etiqueta de lo que miras dice qué hace el clic derecho.

- **Gestos** (`gesture` de cada herramienta): el hacha **carga** el tajo mientras se mantiene (1 s, menos con un golpe más rápido) y al soltar pega
  hasta x4; lo que sobra da troncos de más, como siempre. El pico abre una **grieta** con cuatro golpes seguidos a la misma roca o veta, y la palanca
  pega x3. Las sierras van a **vaivén**: empujar con el izquierdo y tirar con el derecho, por turnos, hasta x2; repetir botón o parar vuelve a empezar.
- **Habilidades** (`skills`; cajas a la izquierda de las herramientas, con su tecla y su espera): **barrido** (45 s: x3 a todo lo que haya delante a 5,5 m;
  si no da a nada, no se gasta), **silbato** (90 s: los autómatas andan, talan y trabajan x1,5 durante 20 s; la batería dura lo de siempre) y **ojo de
  cantero** (60 s: durante 15 s las rocas y vetas enseñan un punto débil, crítico seguro, que cambia de sitio con cada golpe).
- **Niveles** (`tiers`): con R en su banco (`tierAt`, o donde se hace), por monedas y material, de los brazos primero y del montón después. Cada uno
  multiplica el daño y el gesto y es otro modelo en la mano. Las de serie son de hierro viejo.

| | Piedra (F1) | Cobre (hito 1; el pico, F4) | Hierro (F4) | Acero (F5) |
|---|---|---|---|---|
| Daño | x1,25 | x1,6 | x2,2 (sierra grande x1,6) | x3 (sierra grande x2,4) |
| Hacha | 600 + 20 piedra | 40.000 + 20 cobre | 400.000 + 60 hierro | 1,5 M + 60 hierro + 40 hematites |
| Sierra de mano | | 60.000 + 25 cobre | 350.000 + 50 hierro | 1,2 M + 50 hierro + 30 hematites |
| Pico | | 150.000 + 40 cobre | 500.000 + 80 hierro | 1,5 M + 80 hierro + 40 hematites |
| Sierra grande | | | 600.000 + 80 hierro | 2 M + 80 hierro + 60 hematites |

- **La veta de cobre** de la cantera (nodo `copper_vein`, `after`: `hito1`) da `native_copper`, que nadie compra: solo sirve para herramientas. El hierro y
  la hematites salen de la mina; lo que se deja en una pila se guarda.
- **Ritmo**: `GBRenderTests incremental_skills pace 240 2` juega con un jugador simulado, con y sin todo esto (minutos): casa F1 27 y 26, F2 49 y 46, F3 69 y
  63, hito 1 79 y 72, F4 125 y 120, F5 151 y 150. Sirve para comparar, no como duración real: no usa el golpe a tiempo, el huerto ni la noche.
- Modelos: `tools/realistic/tools.py`. Capturas: `--state=skills`, `skills_charge`, `skills_weak`, `copper` y `tiers`; `--tool=axe:steel` pone esa herramienta
  en la mano (sin nivel, la de serie). Test `incremental_skills`.

### Los autómatas viejos (`elders.json`; reglas en `Incremental/src/Elders.cpp`)

Los que están sentados por la isla desde antes se pueden reparar (solo con el aspecto que los tiene: `"elders": true` en `look_real.json`; cada uno es un `prop` de
`story.json`). Nada de esto es obligatorio ni sube el precio de nada.

1. **Llave inglesa**: abierto el hito 1, con R en el banco de trabajo (25.000 + 6 cobre nativo). Si la herramienta de la mano se puede mejorar en ese
   momento, R hace eso primero.
2. **Pieza**: a cada uno le falta una, en el suelo junto a unas marcas de días; la pista sale al mirarlo y en la pestaña «Automatización».
3. **Reparar**: E delante de él, con su precio en los montones o en los brazos; tarda 5 s (`seconds`). Se paga al empezar, y alejarse no lo estropea. Se le encienden los
   ojos, dice una frase y, cuando el jugador se aleja, se va a su puesto. Allí E le escucha una frase más.

| | Dónde está | Pieza | Precio | Lo que da para siempre (`gift`) |
|---|---|---|---|---|
| Tomeu, el herrero | bajo el mural del pueblo | muelle real, en la plaza | 60.000 + 10 cobre | mejorar herramientas cuesta un 25 % menos de monedas |
| Biel, el leñador | en la leña del pinar | llave de cuerda, en la cantera | 120.000 + 40 tablones | los pinos rebrotan x1,6 más rápido |
| Xisca, la recadera | mirando al mar | rueda dentada, en el muelle | 200.000 + 15 cobre | carga sola el encargo del barco con lo de los montones, una pieza cada 6 s |
| Nofre, el vigía | en el banco del pueblo | lente, en la estación | 350.000 + 20 cobre | el silbato dura 40 s en vez de 20 |
| Margalida, la farera | junto al faro (tras la F4) | válvula, en la bocamina | 1,5 M + 40 hierro | sin jugar cuentan 12 h al 75 % en vez de 8 h al 60 % |

- **Ritmo** (la tercera columna de `incremental_skills pace`; hito 1 a los 72 min): Tomeu a los 82, Biel a los 106, Xisca a los 110 y Nofre a los 113. Quien los repara llega a la F4 2 min
  más tarde y a la F5 3 min antes; el simulador no cuenta lo que ahorran el encargo ni las horas sin jugar.
- Se guarda en el bloque `elders`; una partida anterior carga sin ninguno. Modelos: `tools/realistic/elders.py` (cuerpo, cabeza y brazo aparte: la cabeza mira al
  jugador). Capturas: `--state=elder_<id>` (en su puesto), `eldertell_<id>` (contando algo), `eldersit_<id>` (como se encuentra), `eldereyes_<id>`, `eldermend_<id>`, `elderpart_<id>` y
  `eldertab`. Test `incremental_elders`.

### El banco de carpintero (`carpentry.json`; reglas en `Incremental/src/Carpentry.cpp`)

Con la Casa F4 se abre el banco del cobertizo, al este de la casa. Es otra rama aparte, a mano: ningún objetivo espera por ella y no se automatiza.

- **R** elige el diseño y **E** lo empieza (paga la madera). Después cada **E** es un golpe: con la marca en lo dorado ensambla 3, y en cualquier otro sitio 1. Un golpe malo
  no estropea nada; lo empezado se queda en el banco hasta terminarlo.
- | Mueble | Cuesta | Golpes | En la caja (sin mejoras) |
  |---|---|---|---|
  | Silla | 10 cepillados | 9 | 1.200 |
  | Mesa de azulejos | 14 cepillados + 6 tejas | 12 | 3.600 |
  | Arcón | 20 cepillados + 4 cobres nativos | 15 | 5.000 |
- El mueble va a los brazos si cabe (pesan 2, 3 y 4) y si no, a casa: uno de cada se ve junto al banco. El barco puede pedir sillas y mesas, hasta 4 (`order`). Con el banco
  abierto el alfarero deja 24 tejas en casa para las mesas (`keepTiles`).
- **Ritmo** (la quinta columna de `incremental_skills pace`: además de todo lo anterior, jardinero y muebles; el simulador acierta 7 golpes de cada 10): jardinero a los 70 min, F4 a
  los 125 (128 sin ellos) y F5 a los 145 (147).
- Se guarda en el bloque `carpentry`; una partida anterior carga con el banco vacío. Modelos: `tools/realistic/fuster.py`. Capturas: `--state=joinery`, `joinery_chair`,
  `joinery_table`, `joinery_chest`, `joinery_done` y `gardener`. Test `incremental_carpentry`.

### La hoz, la caña y el farol de mano (`hands.json`, `fishing.json`; reglas en `Incremental/src/Fishing.cpp`)

Con la Casa F3 el banco de trabajo ofrece tres herramientas más. Son una rama aparte: ningún objetivo espera por ellas ni las automatiza nadie. Lo que falta de esparto para hacerlas no
se vende en la caja (`Game::ToolNeeds`).

| Herramienta | Cuesta | Qué hace |
|---|---|---|
| Hoz | 20.000 | Siega de un golpe la mata de esparto y las de al lado (`reap.tufts`); en la vega recoge todos los bancales maduros a menos de 6 m y da 1 más de cada uno |
| Farol de mano | 24.000 + 6 esparto | Alumbra la noche y la mina desde la mano izquierda, y los calamares acuden a él. **V** lo enciende y lo apaga. No ocupa ranura |
| Caña de pescar | 28.000 + 10 esparto | Pesca en la cala, en la poza del salto y, pasado el hito 1, en la del bosque |

- **Esparto**: matas repartidas por la isla (`esparto` en `layout.json`). A mano salen de una en una y despacio; rebrotan solas a los 150 s. No chocan.
- **Pescar**: mirar al agua y clic para lanzar. Cuando el corcho se hunde hay un segundo para otro clic. Después se mantiene pulsado para recoger y se suelta cuando el pez tira: si la
  barra llega al final, el sedal se parte. Solo se pierde esa captura. El clic derecho o alejarse recoge el sedal.
- **Qué pica** depende del agua y de la hora, y la etiqueta del agua lo dice con su precio: sargo siempre, dorada al alba y al ocaso, calamar de noche con el farol encendido, trucha de
  día y anguila de noche.
- Lo pescado va a los brazos y se vende en la caja. La partida guarda cuántos se han sacado de cada especie y si el farol está encendido.
- Modelos en `tools/realistic/campo.py`. Test `incremental_fishing`; con `spots x y ...` busca sitio libre para una mata. Estados de captura: `fish_wait`, `fish_bite`, `fish_fight` (con `_pool`, en la
  poza; con `_day`, farol apagado), `fish_caught_<pez>`, `lantern_hand`, `esparto`, `esparto_cut` y `esparto_bench`.

### Las bajadas: el canal y la tirolina (`rides.json`; reglas en `Incremental/src/Rides.cpp`)

Dos atajos para no repetir el camino de vuelta. Solo bajan y se va con la carga puesta; subir sigue siendo a pie. No hay menú de viaje.

- **El canal**, del bosque grande a la serrería: con el canal hecho, **E** en su boca sin troncos en los brazos monta en uno (con troncos, los echa como siempre). Empuja los
  troncos que lleve delante (`Game::PushFloating`).
- **La tirolina**, de la explanada de la mina a la cala: la torre, el mástil y el poste de abajo están en pie desde siempre; falta el cable, que se compra una vez desde que abre la mina
  (F4): 400.000 monedas y 40 de mineral de hierro. Cuenta como obra para la F5; no hace falta.
- | Bajada | Montado | A pie, el mismo viaje | Corriendo | Cargado |
  |---|---|---|---|---|
  | Bosque → serrería | 8 s | 146 m | 19 s | 35 s |
  | Mina → caja | 12 s y 18 m a pie | 158 m | 21 s | 38 s |

  (medido por `incremental_rides` con el paso sin mejoras)
- Los datos de cada una: `hang`, `eye` (cómo se va), `start`, `speed`, `gather`, `brake`, `from`, `short` y `land` (dónde se baja). Los postes se dibujan desde `rides.json` y chocan por
  `solids`. El test comprueba que el cuerpo no toca suelo, casas, pinos ni riscos en todo el trayecto y que se aterriza en sitio libre: pasarlo al mover un poste.
- Mientras se baja no se golpea ni se usan habilidades. Una partida guardada a medio camino se retoma en el sitio de llegada. Se guarda en el bloque `rides`; una partida anterior carga sin
  cable. Modelos: `tools/realistic/tirolina.py`. Capturas: `--state=zip_old`, `zip`, `zip_go:<parte>` y `ride:<parte>` (0 a 1). El simulador de ritmo no las usa.

### Las cajas de venta pequeñas (`sale.stalls` de `economy.json`; reglas en `Incremental/src/Game.cpp`)

Un puesto (`stalls`) con `cost` es una caja pequeña: se monta una vez, con **E** en sus estacas, y vende lo que se lleva encima sin volver a la cala. Cuentan como obras
para la casa, pero ninguna hace falta.

| Caja | Se abre con | Cuesta | Paga |
|---|---|---|---|
| Del bosque (`forest_box`) | el paso al bosque (`hito1`) | 30.000 y 40 tablones | el 80 % de la cala; los troncos enteros, a 30 (en la cala, 5; serrados, 45) |
| De la mina (`mine_box`), en la gran cámara | la mina (F4) y la cámara restaurada | 150.000 y 60 tablones | el 80 % de la cala |

- Bajar la carga sigue pagando más: el canal, la tirolina, el volquete de la entrada y el tren pagan entero. `pays` es la parte del precio y `prices`, lo que paga por una cosa en su lugar
  (sube con las mismas mejoras que la cala). `opened`, la frase de la historia al montarla.
- La del bosque está en `layout.json`; la de la mina, en `box` de `mine.json` (`at`, `yaw`, `section`, `solid`). `StallOffered`, `BuyStall`, `StallPrice`. Se guardan en el bloque `boxes`;
  una partida anterior carga sin ellas. Modelo: `sale_box` en `tools/realistic/fuster.py`. Test `incremental_boxes` (qué las abre, qué pagan, que no pisan nada): pasarlo al moverlas.
- Capturas: `--state=box_old`, `box`, `mine_box_old` y `mine_box`. El simulador de ritmo no las usa.

### Las vueltas: el faro, las luces y la barca (`rounds.json`; reglas en `Incremental/src/Rounds.cpp`)

El prestigio del juego. Solo al final, con nada por comprar (`Game::CanLeave`), y solo si se quiere:

1. En la puerta del faro se elige encenderlo (o dejar la isla en paz: se sigue jugando, sin más). Encendido, la vuelta da sus **luces**:
   `floor(sqrt(monedas de la vuelta / perLight))`, unas cuatro; quedarse a ganar más da las siguientes.
2. De 20:30 a 5:30 (`leave`) la barca del muelle tiene la vela subida y un farol. `E` abre el panel de luces con lo que se queda y lo que empieza de
   nuevo; otra vez `E`, y se sale: los autómatas se sientan en el muelle (`arrival.leave` de `story.json`, `Arrival::Leaving`).
3. Se llega otra vez (`arrival.again`) a la isla en ruinas, con una marca más en la pared del pueblo (`mark`).

Se quedan la historia, los peces, los muebles, los autómatas viejos reparados, el pueblo reparado, el mapa andado y las luces; lo demás empieza de nuevo (`Game::NewRound`).
Cada vuelta dada sube un 25 % lo que paga la venta (`remembers`). La partida terminada queda apartada (`.before`), como con una partida nueva.

El **árbol de luces** (12 lámparas en cuatro ramas, 24 luces) se abre en la puerta del faro, en la barca o en `Tab` → «Luces». Cada lámpara se compra una
vez y vale para todas las vueltas: hacha, sierra y filo de cobre; un cantero y un leñador despiertos y sitio para otro más; rampas, sierra de agua, canal y
tirolina en pie en cuanto toca; habilidades, bancales y mina con luz. `Game::LightLamps` da lo que falte en cada tick.

Se guarda en el bloque `rounds`; una partida de antes carga igual, y si ya tenía el faro encendido puede irse. Test `incremental_rounds`; ritmo de varias
vueltas seguidas: `GBRenderTests incremental_skills rounds [vueltas] [semilla]` (medido el 2026-12-25 con tres semillas, en minutos: 204, 137, 110, 93,
83, 73; la primera es la de siempre). Capturas: `--state=lights`, `--state=boat`, `--state=leave --intro=<s>` (pasados 28 s, la nueva llegada), `--state=again` (la sexta vuelta: cinco marcas).

### El pueblo vuelve (`village.json`; reglas en `Incremental/src/Village.cpp`)

Rama opcional del prestigio: en cada vuelta se puede reparar una parte más del pueblo en ruinas. Nada la espera. Lo reparado se queda entre vueltas y cada
parte da una luz. Solo está con el aspecto que la pide (`village` de `look_real.json`) y tras abrir el camino del pueblo (`after`).

| Vuelta | Parte | Qué da |
|---|---|---|
| 2 | `fountain`, la fuente | Beber: +20 % de velocidad y carga durante 240 s |
| 3 | `forge`, la fragua | `E` mete hasta tres piezas en el fuego con un tronco; a los 8 s se golpean con la barra (zona dorada: x2). `R` cambia entre cobre y hierro |
| 4 | `market`, el mercado | Cada día pide una cosa y la paga un 75 % más |
| 5 | `neighbour`, la casa de Catalina | Un encargo corto al día, un 150 % más; con cada uno cuenta un trozo de lo que pasó (seis en total) |
| 6 | `feast`, la plaza | Con lo demás reparado: farolillos, mesa y vecinos de 19:30 a 5:00, y el cierre de la historia la primera vez que se entra |

- **Lo que se ve** sale de `look_real.json`: `needs` y `until` de `decor`, `lights` y `effects` aceptan `village:<parte>`, `village:fire` (el fuego de la
  fragua) y `village:night` (la fiesta encendida). `village.people` dice quién está, a qué horas y qué hace; son modelos de `people.json` detrás de los cuatro
  de los jugadores. La niebla del pueblo se levanta con cada parte (`VillageGloom`).
- El mercado y los encargos solo piden lo que la isla sabe hacer (`Game::CanMake`) y nunca lo mismo a la vez. Dormir muchas veces no trae más (`rest`).
- Se guarda en el bloque `village`; una partida anterior carga con el pueblo en ruinas. En multijugador, cada acción lleva su orden.
- Modelos: `tools/realistic/regreso.py` (cada uno con las medidas de su ruina) y `people.py --only person_5,person_6,person_7`. Test `incremental_village`
  (`ground` enseña los caminos del pueblo; `ground x y` da la altura). Capturas: `--state=village0` (todo por reparar) a `village5` (todo en pie), con `f` (fuego
  encendido), `h` (hierros en el yunque) o `r` (la siguiente parte, recién reparada) detrás: `village4r`.

### Varios en la misma isla (`Incremental/src/Players.*`)

Las reglas distinguen a cada jugador, y los demás tienen cuerpo. Cómo se juntan por la red: «Multijugador», debajo.

- **De cada uno** (`PlayerState`): los brazos, la herramienta en la mano, la comida que hace efecto, las habilidades y su espera, la racha, el farol y el sedal.
- **De la isla** (el resto de `Game`): monedas, montones, obras, autómatas, mina, árbol, historia y las herramientas hechas (se hace una y vale para todos).

`Game::Me()` es quien actúa. Lo que pide otro se hace dentro de un `const As them(game, jugador);`, y al acabar vuelve a ser el de antes. `Tick` corre una
vez para todos, como el anfitrión (`Host()`, el jugador 0). `Join(nombre)` devuelve su sitio (hasta cuatro; el que ya estuvo recupera el suyo) y `Leave` deja
su carga en el montón. La vagoneta la lleva uno (`Riding()`). Los invitados se guardan en el bloque `players`; una partida de antes carga igual. Lo nuevo
que sea de cada persona va en `PlayerState`, no en `Game`. Test `incremental_players`.

**Los demás se ven como personas** (`people.json`, `Incremental/src/People.*` sin GPU, `PeopleView.*`): cuatro cuerpos de MakeHuman, uno por sitio, que andan, corren, saltan, llevan
la carga en brazos o la carretilla y trabajan con su herramienta en la mano. `PersonState` es lo que hace falta saber de cada uno (sitio, giro, velocidad, qué lleva, qué hace y cuántas
veces): el paso sale de lo que recorre y del largo de sus piernas, así que los pies no patinan. `Person::Tool()` y `Load()` dicen dónde van la herramienta y la carga. Se ven sin red con
`--people=idle,walk,chop@0.36,load_walk` (y `--people-far=4`). Modelos y licencias: `tools/realistic/README.md`. Test `incremental_people`.

### Multijugador (`Orders.*`, `Coop.*`, `Net.*`, `Party.*`)

En el menú de inicio o en la pausa, «Multijugador». Una persona pulsa «Abrir mi isla» y su juego hace de servidor; le sale un código de 24 letras y números. Las demás (hasta tres) lo escriben en su
juego y van a esa isla. La isla se guarda en la partida de quien la abre; la de los invitados no se toca y les espera como la dejaron. Con
gente en la isla, el menú de pausa no la para.

**No hay ningún servidor por medio.** El código lleva la dirección de la casa por fuera y por dentro, el puerto y una clave de esa partida (cada vez que se abre es otra). Por eso:

- El router de quien abre tiene que dejar entrar. El juego se lo pide por UPnP; si no lo hace, hay que abrir a mano el puerto UDP que dice el menú (27315, o uno de los nueve siguientes si está ocupado).
- Si la compañía de internet comparte una dirección entre muchas casas (CGNAT), nadie puede entrar: que abra la isla la otra persona. El menú avisa.
- En la misma casa funciona siempre.
- Lo que se envía no va cifrado. El código lleva la dirección de internet de quien abre: se da solo a quien se quiere que venga.
- Al abrir la isla se pregunta a un servidor STUN público (Google o Cloudflare) cuál es la dirección de fuera; no se le envía nada más.
- Las dos personas necesitan la misma versión del juego: se comparan los datos (`ContentMark`).

**Por dentro.** Cada copia del juego sigue sola con las mismas reglas. Lo que hace una persona es una **orden** (`Orders.*`: `Ordered said(*this, "buyBot", { kind });` al principio de cada función de `Game`
que cambia algo por un jugador): se ve en el acto en su juego, va al anfitrión, que la comprueba, la hace y la pasa a los demás. Cada 3 s el anfitrión manda su estado (solo los bloques de la partida
que cambiaron, `ShareBlocks`), que es el que vale, y el invitado repite encima lo que el anfitrión aún no había oído. Dónde está cada uno va aparte, 20 veces por segundo, y puede perderse
(`PoseTrack` lo suaviza con 0,12 s de retraso). La línea es ENet (UDP) y el puerto lo abre miniupnpc, las dos por FetchContent con versión fija. Una acción nueva del jugador lleva su `Ordered` y su
línea en la tabla de `Orders.cpp`: el test `incremental_coop` las hace todas en dos copias y las compara, y prueba una partida de tres con retraso y pérdidas, mensajes rotos y sockets de verdad.

Para probarlo en un solo ordenador: `Incremental --host=home --name=Ana` (deja el código en el registro) y `Incremental --play --join=<código> --name=Luis`. `--friends` abre el menú.

**Juntos** (`Together`, `Game::Wait`, `Ready`, `SetSail`): la noche y la barca son de todos.
- **Dormir**: `E` en la cama es acostarse. La noche pasa cuando se han acostado todos, o a los 20 s (`sleep.wait` de `hands.json`) si alguien no puede ir; cobran la noche y ven el resumen del día todos, estén
  donde estén. La cama es de quien llega primero; los demás se echan en el suelo, al lado.
- **La barca**: quien es invitado puede subir y esperar sentado. Al subir quien abrió la isla empieza la cuenta: zarpa cuando están todos, o a los 30 s (`wait` de `rounds.json`), y se lleva a todos. El
  viaje de salida y el de llegada a la otra vuelta se hacen juntos (`seats` de la llegada en `story.json`: dónde van los demás; cada uno ve desde el asiento de siempre).
- Moverse, saltar o `E` levanta. Solo el anfitrión da la orden (`sleep`, `setSail`): la de un invitado no se hace.
- **El farol de mano** de cada uno se ve y alumbra, en la isla y en la mina; con las dos manos ocupadas va colgado de la cadera. **En el mapa** cada persona es un punto con su inicial y su color, el mismo
  del nombre sobre su cabeza; quien está en la mina sale en la boca.
- Para verlo: `--waits=bed|boat` en las dos copias (se acuesta o embarca al juntarse), `--people=lie`, `--people=aboard,aboard`, `--people=idle:lit,load:lit`.

Falta: el ritmo de la economía entre varios.

### La arcilla y el horno viejo (`clay.json`; reglas en `Incremental/src/Clay.cpp`)

Con el canal de troncos (`log_flume`) en pie se puede levantar el horno en ruinas de la vega, junto al puente (solo con el aspecto que lo tiene: `"clay": true` en
`look_real.json`). Es una rama aparte: ningún objetivo espera por ella ni sube el precio de nada.

1. **Levantarlo**: E, 200.000 + 100 piedras.
2. **Cocer**: E mete la arcilla de la barrera (de 3 a 12), E lo enciende (un tronco por cada 6) y a los 45 s hay una teja por cada arcilla. Se venden a 250.
3. **Abrirlo a tiempo**: en los 20 s que siguen salen un 25 % más. Llegar tarde no pierde nada.
4. **Lo que se hace con tejas** (R en el horno, uno detrás de otro): noria de barro (100.000 + 24 tejas: cada golpe de barrera da el doble), riego de caños (150.000 + 48:
   la huerta madura x1,5) y segunda cámara (220.000 + 72: cabe el doble).
5. **Alfarero** (pestaña «Automatización», 250.000, uno): cava, carga, enciende con leña de la poda (no gasta troncos), guarda las tejas que pide la obra siguiente y vende el
   resto. La hornada que enciende el jugador se la deja mientras es el momento de abrirla.

- **Ritmo** (la cuarta columna de `incremental_skills pace`; canal a los 84 min): horno a los 112, noria a los 115, caños a los 120 y segunda cámara a los 126. Quien lo compra
  todo llega a la F4 a los 128 min (122 sin la arcilla) y a la F5 a los 147 (igual sin ella). El simulador compra el alfarero enseguida: no mide las hornadas a mano.
- Se guarda en el bloque `clay`; una partida anterior carga con el horno en ruinas. Modelos: `tools/realistic/alfar.py`. Capturas: `--state=clay_ruin`, `clay_load`, `clay_fire`,
  `clay_ready`, `clay_works`, `clay_pit` y `claytab`. Test `incremental_clay`.
- Con más filas de las que caben a tres líneas, «Automatización» pone cada una en una línea y al pie el detalle de la señalada.

### La mina por dentro (`mine.json`)
La boca de la mina se abre con su zona; `E` entra y sale. Dentro hay una galería (cobre y hierro) y, tras apuntalarla, una gran cámara (malaquita, hematites, plata y cuarzo) con pasarela.
- **Picar**: el pico golpea una veta hasta que suelta su mineral (`ores`: aguante, unidades, precio y `weight`, lo que ocupa cada una en los brazos: 2 el cobre, el hierro, la malaquita y el hematites; 3 la plata y el cuarzo). El mineral va a la carga del jugador, que lo vende como lo demás o lo echa a la vagoneta.
- **Vagoneta**: `E` sube y baja, `W`/`S` conducen. En el volcadero de la entrada (`tip`) se vacía y se vende. Lleva `wagon.capacity` por vagoneta del tren.
- **Automatización** (pestaña «Mina» de las mejoras, `works`): apuntalar, más vagonetas, mineros autómatas (cada uno en su veta; su mineral espera en la parada), mejores picos y tren
  automático (va de las paradas al volcadero y vende; si el jugador sube, conduce él).
- **Restauración** (`sections`): la mina se encuentra en ruinas y a oscuras. Cada tramo se restaura con `E` en uno de sus faroles o en la pestaña «Mina» (`cost`; `after`, la compra que espera): se encienden
  sus faroles uno a uno, desaparecen sus `ruins` y vuelven sus cosas (`section` en `props` y `fills`; `until`, lo que solo está mientras tanto). Las vetas se pican también a oscuras; un minero
  necesita luz. El jugador lleva una lámpara (`hand`) que se atenúa donde hay faroles. Una partida de antes de las ruinas carga con lo que ya alcanzaba encendido.
- **Recorridos**: `barriers` cierra pasos hasta una compra o un tramo restaurado: la galería, el paso del ramal a la cámara (que hace un bucle) y el derrumbe del fondo, con la geoda detrás (`clusters`: cristales que solo se ven).
  Los arcos (`arches`) van dentro de la boca de su túnel, con roca encima; unos calzos llegan hasta ella desde arcos y marcos, y `incremental_mine` lo comprueba.
  Plano con medidas: `python Incremental/tools/mine_plan.py <salida.png>`. Estados: `--state=mine_dark`, `mine_first`, `mine_cave`; varias cámaras de una vez: `--views=a.png:x,y,z,yaw,pitch;...`.
- **Guardado**: bloque `mine` (compras, tramos restaurados, vetas, montones y tren); quien guarda dentro vuelve dentro.
- **Forma**: `MineShape` hace la cueva de los datos (`halls`, `chamber`, `skylight`, `track`): un campo de distancias del que salen la roca que se ve, el suelo que se pisa y los obstáculos. Mover una línea lo mueve todo.
  `uppers` y `ladders` son andamios que solo se ven. La mina vive en x = 1000 del mundo y es una escena propia (`MineView`); sus mallas (unos 2,1 millones de triángulos) se hacen en otro hilo en 8-10 s.
- **Luz** (`MineLight.cpp`): las luces puntuales del motor atraviesan la roca, así que `BakeLight` calcula una vez, con las mallas, qué luces ve cada sitio (roca, vigas y
  tablas las cortan; un bit por luz) y `Relight`, al encender un tramo, qué parte de la luz de los faroles encendidos llega a cada vértice (unos 2 s en otro hilo) y la guarda en la `w` de la tangente (`Material::BakedLight`). No cuesta nada por fotograma; los objetos que se mueven (vagonetas, mineros) no la llevan ni dan sombra de farol.
  `fills` en `mine.json` son las luces sin farol. Se dibujan las 32 más cercanas (el tope del renderer); 64 como mucho en los datos.
- **Minerales** (`VeinMeshes`): con `shards` el mineral es de trozos de caras planas (`MineShard`), si no, de cantos (`MineLump`); `with` sale en una mancha aparte; `crystals` en una veta hace un racimo de
  prismas (`MineCrystal`). Fotos dibujadas por `minerals` en `textures.py` (`patina`, `quartz`, `gem_*`).
  El material lleva la capa `crystal` del motor (`GlassShaders.h`: el rayo entra en la piedra, encuentra planos rotos y velos y sale teñido por el camino recorrido; `clear` son los prismas que dejan
  ver a través) y los charcos la capa `reflection` (reflejo de lo que hay en pantalla).
- **Suelo** (`MineFloor.cpp`): el jugador pisa `Floor`; lo que se ve es `Relief` (a pocos centímetros): tierra con bultos, el balasto de la vía y los hoyos de los charcos. El agua es una lámina
  horizontal, así que su orilla la hace el relieve. Encima van unas 30 000 piedras hundidas (en tramos de 9 m, para no dibujar los que no se ven), losas, astillas, maleza y mineral caído al pie de las vetas.
  `Tint` pinta por zonas el color del suelo (mojado, polvo, hollín, arcilla). En `mine.json`: `wet` (charcos a mano), `piles` (pilas de piedra o de mineral) y `outcrops` (salientes de roca, donde pueden ir vetas).

**El tren y sus vagonetas** (`Mine.cpp`, `MineView.cpp`): las ruedas (`mine_wheels`) giran con lo recorrido, la caja se inclina al arrancar y al frenar y cabecea en las juntas, y en
cada extremo del tren cuelga un farol que alumbra por donde va (`wagon.lamp` en `mine.json`). Al frenar fuerte saltan chispas y chirría.
- **Agujas** (`points`): la palanca junto a la vía (E), o Espacio subido, manda el tren al ramal de la entrada cuando el ramal está restaurado y el tren entero está antes de ellas.
  La vía del ramal es `Way`: la principal hasta las agujas y luego `branch` (`MineShape::Line(route)`). Solo, el tren sale del ramal, vuelca y devuelve las agujas.
- **Campanas** (`bells`): E llama al tren, que viene solo y espera unos 15 s antes de volver a lo suyo. No hace falta el tren automático.
- **Fuera**: un adorno con `ride` en `look_real.json` (`way`, `back` = vacío, `wheels`) sale lleno de la galería, vuelca al final de la vía y vuelve vacío; se
  para si alguien está delante. Hasta que se abre la mina está quieto en su sitio. Es solo un adorno: no vende nada.
- Se guarda la vía (`train.route`); una partida anterior carga en la principal. Capturas: `--state=mine_branch`.

### La partida guardada (`Incremental/src/Save.*`)

- Al arrancar se continúa la partida de `%APPDATA%\GB\incremental\save.json` (en Linux, `$XDG_DATA_HOME` o `~/.local/share/GB/incremental`; si no
  hay ninguna de esas carpetas, la carpeta desde la que se lanza). Se guarda cada `autosaveSeconds` de economy.json (30 s), al construir una obra,
  al dormir, al abrir la pausa y al salir. Escribe otro hilo, así que el fotograma no espera al disco. El HUD dice «Guardado» abajo a la
  derecha un momento, o avisa en rojo si no se pudo (disco lleno).
- El fichero es JSON con `version` y un bloque por sistema (`economy`, `tools`, `tree`, `house`, `garden`, `sites`, `hitos`, `nodes`, `posts`, `ground`, `bots`,
  `chargers`, `autos`, `day`, `stats`, `player`, `offline`). Se escribe en `save.json.tmp`, se fuerza al disco (`fsync`) y se renombra encima: un corte de luz deja la partida anterior o la nueva, nunca un fichero vacío. Un bloque que falta, una clave
  desconocida o de otro tipo toman el valor de una partida nueva; un id que el contenido ya no tiene (un nodo del árbol como `cap_sawyer`, una
  herramienta, una meta, un hito, un poste, un oficio) se salta y sale en el log. Un bloque entero que esta versión no conoce
  (de una más nueva) se conserva y vuelve a escribirse.
- **Copias**: junto a la partida van `save.json.bak1` (el guardado anterior) y `.bak2` y `.bak3` (separadas 20 min o más). Un fichero que no se lee se aparta a
  `save.json.bad` y se sigue desde la copia más nueva que se lea, con un aviso en el HUD; solo si no hay ninguna se empieza de cero.
- **Tres partidas** («Partidas guardadas», en el menú de inicio y en la pausa): `save.json`, `save2.json` y `save3.json`, con su día, obras, monedas y tiempo de juego
  (`PeekSave`). Cambiar guarda antes la que se juega; una vacía es una partida nueva; se recuerda la última (`slot` de settings.json).
- **Una partida nueva no borra la anterior**: queda en `save.json.before` y la última fila de esa lista la trae de vuelta (la que se jugaba pasa a su sitio). Una de menos
  de 5 minutos no echa a la que ya estaba apartada. Capturas de la lista: `--saves --save=<f>`.
- Un sistema nuevo añade su bloque en `Save.cpp`: una función `Write<Nombre>` y otra `Read<Nombre>` (lee clave a clave con `Get`) y una línea en
  la tabla `Blocks()`. La versión solo sube si un bloque que ya existe cambia de significado.
- Progreso sin jugar (economy.json `offline`: `maxHours` 8, `rate` 0,6): los autómatas siguen ganando al 60 % de lo que ganaban mientras
  jugabas (las monedas de los autómatas, `BotEarned`, medidas en los últimos 10 min de juego y guardadas en el bloque `offline`), durante 8 h como
  mucho. Lo ganado fuera no cuenta como ingreso medido (las marcas suben con ello), así que una ausencia no infla la siguiente. Nada más se
  mueve: ni rebrotan los pinos ni avanzan las obras. Un nivel guardado por encima del tope actual del nodo se recorta al tope. Al volver, «Mientras no estabas (3 h 25 min): +N monedas de tus autómatas».
- Los ajustes van aparte, en `settings.json` de la misma carpeta: todo lo de Opciones, la última ranura (`slot`) y los valores del
  controlador (`controller`: `stepHeight`, `jumpStepHeight`, `maxSlope`, `jumpSpeed`). Los deslizadores «Trepar» de la pausa se guardan ahí al
  soltarlos y mandan sobre hands.json al empezar; su botón «Guardar en hands.json» reescribe la línea del contenido. Las claves que esta
  versión no conoce se conservan.

Opciones:

| Opción | Qué hace |
|---|---|
| `--size=1600x900` | Tamaño de la ventana |
| `--lang=es\|en` | Idioma del texto |
| `--views=f.png:x,y,z,yaw,pitch;...` | Varias capturas con cámara fija en una ejecución |
| `--quality=low\|medium\|high` | Suavizado y sombras de esta ejecución, por encima de lo recordado |
| `--play`, `--menu` | Directo a la partida, sin menú de inicio; o el menú también en una captura |
| `--options=sound\|controls\|graphics\|interface` | Con esa página de opciones abierta (con `--menu`, sobre el menú) |
| `--settings=fichero.json` | Otros ajustes; también valen para una captura |
| `--content=DIR` | Otra carpeta de datos |
| `--cam=x,y,z,yawGrados,pitchGrados` | Cámara fija en lugar de los ojos del jugador |
| `--hour=0..24` | La luz se queda quieta a esa hora, sea la que sea la de la partida. Sin ella, una captura sin ventana sale a las 18 h (la foto de referencia); en `--cam` y `--views` una sexta cifra es la hora de esa vista |
| `--day-speed=n` | Las horas pasan n veces más deprisa (para mirar el ciclo) |
| `--at=x,y,yawGrados` | El jugador empieza ahí (coordenadas y grados del plano, como el `spawn` de `island.json`) |
| `--state=felling\|sawing\|stone\|bench\|panel\|tree\|treebuy\|botstab\|bots\|charging\|posts\|sleep\|slots\|chute\|mill\|hito1\|hito1work\|forest\|flume\|house\|house1\|house2\|house3\|house_spots\|house_furn\|house_buy\|house_shed\|house_tab\|t2\|garden\|garden_harvest\|garden_buff\|kitchen\|works\|works2\|works3\|workshud\|worksnear\|workshito` | Empieza en un estado del bucle, para las capturas: `house`, la casa en ruinas (F0) con las monedas de F1; `house1`, el aviso de compra de F1; `house2`, la casa con F1 y F2; `house3`, la casa F3 como obra (todo hasta la sierra de agua hecho, con sus monedas y 120 piedras); `t2`, el tobogán de tablones con tablones bajando; pinos en todos sus estados; los bancos hechos; `tree`, el árbol de mejoras al poco de empezar; `treebuy`, más adelante, con el hito 1 abierto y mucho comprado; `botstab`, la pestaña de la automatización; `bots`, los cuatro oficios trabajando con sus colores; `charging`, el cargador lleno con cola; `posts`, el cargador del pinar comprado con porteadores y leñadores cargando; `sleep`, el resumen del día tras la cama con lo que vendiste tú, lo que se vendió solo y la noche cobrada; `house_spots`, el interior con la F1 y los huecos vacíos; `house_furn`, el dormitorio completo; `house_buy`, el hueco del arcón mirado con su precio y lo que da; `house_shed`, el taller de la F3 con sus muebles; `house_tab`, la pestaña Casa del panel (en los `house_*`, un `--cam` dado manda sobre su cámara y el log da la cota del suelo de la casa); `garden`, los cuatro bancales (uno brotado, una mata de patata, uno de habas listo y mirado con su etiqueta, uno sin tomar; con `--cam` se ven todos); `garden_harvest`, el bancal recién cosechado con los tomates en la carga; `garden_buff`, un tomate comido y un plato de patata y haba (los bonos del HUD con su cuenta atrás); `kitchen`, la cocina con la mesa y las tinajas y el fogón mirado con un tomate y una haba en la carga; el tobogán con troncos; `mill`, la serrería entera con autómatas trabajando |
| `--state=mine\|mine_chamber\|mine_deck\|mine_ride\|mine_auto\|mine_panel\|mine_gate` | La mina: la galería, la cámara, la pasarela, montado en la vagoneta, con los mineros y el tren solos, la pestaña «Mina» y la boca desde la isla. Dentro, `--cam=1000+x,altura,-y,giro,cabeceo` (x, y de `mine.json`) |
| `--state=jugo_hit\|jugo_crit\|jugo_fortune\|jugo_fall\|jugo_rock\|jugo_sell\|jugo_built\|jugo_stress\|jugo_idle` | «Un día de jugo»: a los 0,5 s, un golpe con el hacha a un pino (normal o crítico), un pino talado visto de lado (cámara fija, cae hacia la derecha), la roca de la caja rota, una venta de 3 troncos, la casa F1 construida (cámara fija); `jugo_stress` da un golpe cada 0,1 s (la mitad críticos) para medir las partículas y `jugo_idle` es el mismo sitio sin golpes. Con `--step=60` y `--frames=N` se elige el instante; con `--record=DIR --fps=30`, la secuencia |
| `--shake=0..1` | Escala del temblor de la cámara (1 por defecto; si no se da, la de settings.json) |
| `--new` | Partida nueva: no lee la guardada, y el primer guardado la aparta en `save.json.before` |
| `--save=fichero.json` | Otro fichero de partida (la ranura 1; las otras, a su lado; no se recuerda la última). Las capturas (`--hidden`, `--state`, `--element`, `--cam`, `--blockout`, `--nohud`, `--stress`) no leen ni escriben la partida ni los ajustes del jugador si no se da `--save`; con `--state`, nunca |
| `--grass=off\|low\|medium\|high\|ultra` | Calidad de la hierba 3D (media por defecto): 16, 34 o 50 briznas por m² como mucho, dibujadas hasta 22, 32 o 42 m; `ultra` es otro sistema, el césped tupido (5 000 briznas por m² de cerca, hasta 60 m; ver «El césped tupido») |
| `--sfxdump=DIR` | Escribe cada efecto de sonido en DIR como wav y saca su duración, pico y RMS |
| `--mute` | Sin sonido |
| `--telemetry[=carpeta]`, `--bench[=carpeta]` | Medir el rendimiento, jugando o con el recorrido automático («Medir el rendimiento») |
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

## El aspecto de la isla

```bash
python Incremental/tools/realistic/build_pack.py          # solo para rehacer assets/realistic, que ya viene en el repo (ver su README)
build\Incremental\Release\Incremental.exe
```

El aspecto realista es el del juego, no una opción (23-12-2026; ya no hay `--look`). `look_real.json` pone el sol bajo, el cielo HDR, las fotos del suelo, el agua, la costa rota
(`IslandDesc::RaggedCoast`) y lo que se reparte por la isla; `visuals_real.json` cambia materiales (`maps`) y modelos. Si falta el paquete, sale un
error en el registro y se juega con las formas simples de los primeros días. La decoración es para la vista y sus pinos no se talan; solo chocan los
modelos de `solids` (troncos, rocas grandes, muros, máquinas, mesa), que nunca pisan un camino: `[x, z, ancho, fondo (0 = redondo), alto, base = -0.5, variante = -1]`.
`soft` nombra los que se atraviesan (arbustos, plantas, tiestos, cestos, suelos, piedras sueltas) y todo modelo colocado está en una de las dos listas (`incremental_look`);
una roca repartida por una regla que no llega a 0,6 m tampoco choca, ni las que forran un acantilado (ahí frena el suelo). `elementSolids` cambia la forma de un elemento del
juego cuyo modelo es otro aquí (el faro, la sierra de agua). `python -I Incremental/tools/collision_check.py --out <dir>` mide cada malla a la altura del cuerpo contra sus
colisiones (`bare`: se atraviesa; `wall`: pared invisible) y deja un plano de cada una. Los autómatas rodean lo mismo que para al jugador
(`IslandNav::SetSolids`: los `solids` del aspecto y los adornos fijos de `layout.json`); `incremental_loop_real` comprueba que ninguna ruta atraviesa nada. `clear`: los suelos propios (el porche, el huerto), sin hierba. `move`: lo que `layout.json` pone dentro
de una caja del plano, desplazado (la casa, sus muebles y su cama están 17 m al este y 13 m al sur, sobre la playa); `ground.terraces`: terrazas propias,
`ground.paths`: el nuevo trazado de un camino de la isla (`points`) y su anchura (`width`), y `ground.cliffs`: paredes de roca puestas a mano (`center`, `half`, `height`), también sobre
una terraza. Al cargar una partida la casa se queda donde la pone el aspecto con el que se juega.

- **Alturas** (`ground.crags`, `CragAt` en IslandShape.cpp): riscos en bancales, con pared y llano, solo donde no hay caminos, terrazas, arroyo, playas ni
  elementos. `cragFree` nombra las zonas que se recorren enteras. Suelo del juego, no decoración: se anda y se choca. El lugar `terrace` del reparto son
  sus llanos. Los tests `incremental_walk_ragged`, `incremental_data_real` e `incremental_loop_real` recorren la isla con este suelo.
- **Montañas** (`mountains.py`): tres macizos al otro lado del mar (`atSea`), solo vista.
- **Sombras en cascada y guardadas** (`GB/Renderer/ShadowCascades.h`; radios `shadowNear`, `shadowRadius` y `shadowFar` de `look_real.json`): tres mapas,
  nítido a menos de 20 m, medio hasta 60 y el de toda la isla. Lo quieto se dibuja una vez en un mapa guardado, y cada fotograma se copia y se
  dibuja encima lo que se mueve. Un mapa se rehace (uno por fotograma) si el centro se aleja un 15 % de su radio, gira el sol o se va algo que tenía.
  Las hojas solo mueven su sombra en la cascada cercana. En la mina sigue el mapa único. Con `none`, las tres cascadas se dibujan enteras.
- **Versiones ligeras** (`far`): una roca escaneada se dibuja entera hasta `from` metros y después con su `_far` (9 % de los triángulos), que es
  también la que da sombra (`RenderObject::MinDistance`, `CastsShadow`). Las matas escaneadas (`flora.py`) hacen lo mismo de 12 a 22 m, y su material lleva
  `crownNormals` (`Material::FoliageNormals`): las dos caras de una hoja guardan la normal de la copa, y la mata se sombrea como un volumen.
- **Olas** (`sea.surf`: metros de la cresta mayor; `GB/World/Water/Surf.h`): crecen donde el mar pierde fondo, rompen en espuma, suben por la arena y vuelven.
  `ShoreField` dice de cada punto a qué distancia está la orilla y si es playa (rompen) o cortado (solo suben y bajan); el sombreador lleva una copia de
  `SurfAt` (`lib/water_waves`): se cambian las dos. Las barcas y las boyas flotan sobre ellas (`Afloat`) y cada tramo de playa suena (`Sfx::Surf`).
- **La llegada** (`arrival` de `story.json`, `Incremental/src/Arrival.*`; prueba `incremental_arrival`): el rumbo del llaüt, el asiento, las frases (90 letras
  como mucho, con su español en `lang/es.json`), el título y dónde se desembarca. Solo en una partida nueva; no se guarda nada hasta desembarcar, y al hacerlo
  se cuenta el momento `arrival`. Capturas: `--intro=<segundos>`. `decks` son los suelos que se pisan sobre el terreno: las tablas del muelle y su pasarela.
- **HUD holográfico** (`HoloPlane.h`, `HoloUi.*`): cada panel se dibuja plano entre `Begin` y `End` y se cuelga en el espacio delante del ojo, girado, con sus
  capas a distinta profundidad y un poco por detrás de la cabeza al girarla; el ratón se lleva a su plano (`Unproject`). Por defecto (`HoloUi::Look::Mixed`, 2026-12-24) solo se cuelga así lo que habla de un sitio de la isla (`HoloPlane::InWorld`, lo pone
  `FacingPane`): la ficha, las etiquetas de F, el coste sobre la obra; lo que se lee de reojo va plano y quieto. En la isla: el rombo y el haz del
  objetivo, su obra como un edificio de luz (`AddGoalGhost`), las marcas y la ficha de lo que se mira. Se abre por primera vez al desembarcar (el visor que
  alguien dejó en el muelle). Colores en `Holo::`: cian la luz, ámbar lo que se busca ahora, verde lo hecho y rojo lo que falta.
- **Lo que dice el HUD** (`HudData.*`, solo lectura del juego, prueba `incremental_hud`; `HudArt.*`, sus dibujos). Sin abrir ningún menú: arriba a la
  izquierda el objetivo con una línea por recurso («16/40 monedas»: el contador ya dice lo que falta), el tiempo estimado y, debajo, qué hacer ahora y los dos pasos siguientes;
  arriba a la derecha las monedas con su ritmo (`IncomeView`: ventas tuyas y de los autómatas en los últimos 60 s; ni las compras ni el cobro de la noche
  cuentan), el día con su hora y el bote de la noche; junto a las herramientas, la carga. El coste del objetivo flota sobre su obra al apuntarla (`DrawGoalCost`), y mientras tanto no está en la esquina (`GoalAimed`).
  Una mejora que pasa a ser pagable se avisa una vez por nivel (`OfferWatch`, `DrawNotice`: siete segundos, de una en una; Tab abre el árbol con su tarjeta marcada); el
  árbol tiene «Disponibles». La energía tiene su sitio (`Energy()` en `IncrementalApp.cpp`, junto a la hora) y no se dibuja mientras no exista
  la mecánica. El minimapa (`Explored`, `IslandMap`) solo dibuja el suelo a 17 m de por donde se ha pasado y va en la partida (`map`). Iconos:
  `assets/ui/incremental/icons.png`, cortados de las láminas con `tools/ui/build_icons.py`. Capturas: `--state=hud` (objetivo a medias, con ventas), `hud_notice`
  (el aviso), `hud_ghost`, `hud_tool`, `treeonly` (solo comprables), `treefocus` (la tarjeta del aviso marcada); `--focus=20 --focus-pinned` (visor fijo); `--state-save=<f>` guarda el estado como partida para compararlo
  con otra versión. En llvmpipe un fotograma tarda segundos: `--step=2 --frames=3` para que lo que se anima llegue a verse.
  **Textos de la interfaz** (orden del usuario del 2026-12-25): palabras de videojuego de siempre, una frase corta por aviso y ningún dato dos veces (con «16/40» no se dice «te faltan 24»; con el precio
  delante, «Monedas insuficientes»). La historia, los murales y la llegada conservan su tono.
- **La mano** (`tools/realistic/hands.py`): un guante de cuero cerrado sobre el mango, con su manga; las herramientas van en `GRIP`, a lo largo de `AXIS`.
- **Agua** (`sea`): `windSea` (olas cortas), `lace` (red de espuma en lo somero) y `shoal` por playa (menos: el fondo cae antes y se ve turquesa).
  El fondo es de cantos (`ground.seabed`, 0..1: la capa `gravel`) con piedras sueltas encima (`real_pebbles`); el oleaje corto tapa el largo y la espuma son hilos a lo largo de la orilla.
- **Pinar y serrería**: `ground.litter` nombra las zonas con alfombra de pinocha (capa `litter`, `SurfaceLayerKind::MudDry`: la de bosque se pinta de lejos
  como copas); ahí casi no crece hierba. Las agujas de los pinos llevan menos alfa (`Card.save(solid)`) para que de lejos no se fundan en hojas. Las tablas toman
  la veta a lo largo (`with_uvs`), y los postes escuadrados son de madera, no de corteza (`TRUNKS`: los modelos que sí la llevan).
- **Luz del pinar**: `post.shafts` son los rayos de sol entre las copas (`PostSettings::SunShafts`, 0 = nada; una pasada de pantalla), `post.eyeKey`/`eyeMost`
  abren el ojo a la sombra (nunca por debajo de la luz del aspecto) y la mitad de abajo del cielo HDR lleva el rebote cálido del suelo (`sea_below`).
- **Sendero y bancales**: un camino de `ground.paths` puede llevar `shoulder` (metros de talud a cada lado: poco = corte a pico, donde va un muro);
  `ground.terraces` pone los bancales y `ground.open` (`[x, y, radio]`) deja vistas sin riscos ni árboles de regla. `ground.litter` acepta también elipses.
- **Caminos en su ladera** (`ground.pathBed`, `PathBedAt` en IslandShape.cpp): donde el suelo queda por debajo de un camino, la ladera sube hasta su borde
  y cae con esa pendiente (0,22), con un reborde bajo e irregular; el camino no se mueve. No sube bajo los elementos, en el arroyo, en la orilla, en
  los pasos ni contra el cortado entre dos zonas que se abren en momentos distintos (es lo que las cierra). El sitio `verge` de `scatter` es el borde
  gastado del camino: solo piedras y matas pequeñas (`incremental_look` lo comprueba).
  Los muros van a mano (`stack`), con su `solids`: el test avisa si pisan el camino o si un bancal mueve el suelo de un pino.
- **Patio de la mina** (piezas en `tools/realistic/mine.py`): la boca es `inc_cave_mouth` con la pared de roca y su hiedra, el pórtico y la galería. La galería es
  un decorado: 12 m a la vista en 3,4 m de monte (`staged`, perspectiva forzada para quien mira a 9 m), dentro de la trinchera `galeria_mina` de
  `ground.terraces`; no se anda por él (`solids` de `real_mine_rails` la cierra, y `incremental_walk_ragged` lo comprueba): en la boca, `E` lleva al interior (`mine.json`). `lights` son las luces de los
  faroles (`x`, `y` del plano, `height` sobre el mar, `intensity`, `radius`; sin sombra, 32 como mucho en la escena), `ground.trodden` elipses de tierra
  pisada sin hierba, y un `move` con `gone` quita los adornos (`prop`) del juego que las piezas del aspecto sustituyen.
- **Interior de la mina**: los materiales `mine_*` de `visuals_real.json` (roca, suelo, vetas, cuarzo translúcido) y los adornos `real` de `props` en `mine.json`; la hiedra, la maleza y el rizo del agua usan
  fotos del paquete que `MineView` carga aparte; el suelo es `mineground` (`mine_ground` en `textures.py`: dos fotos mezcladas por su altura) y la roca `rockface`, proyectada desde trece direcciones. Sin el paquete, los mismos nombres están en `visuals_incremental.json` con colores lisos.
- **Cantera** (piezas en `tools/realistic/quarry.py`): cuatro bancales tallados en la pared este (`real_quarry_benches`) sobre las terrazas `bancal_cantera_0..3`
  de `ground.terraces` (la pieza y las terrazas comparten medidas: `STEP`, `RISE` y `LONG` del script), sillares apilados, conos de grava, el bloque en labra
  con el cantero de latón, carretilla, canal de tablas, cajones y sacos. `ground.trodden` admite `tint` (el color de la tierra de ese parche: aquí, polvo claro).
- **Arroyo y cascada** (`ground.stream`, `StreamCut` y `StreamRiver` en `IslandShape`): cada punto es x, y, nivel del agua y medio ancho; una bajada de medio metro o más y de más
  de uno en dos es una cascada (hay tres: la del bosque, la de la sierra de agua y un escalón). El cauce se talla, sus orillas aguantan el agua (lo mide `incremental_look`) y el
  agua es el río del motor, con niebla (`WaterfallMist`), sonido y la lámina en hilos (`WaterParams::Strands`; 0 = como siempre). `scatter` tiene tres sitios más: `stream` (cauce),
  `bank` (orilla) y `pool` (al pie de una cascada), y nada de lo demás crece en el agua. Pasa bajo `puente_vega`: el camino sigue siendo tierra y `real_bridge` son sus dos caras.
- **Vega** (piezas en `tools/realistic/vega.py`): los bancales del juego (`inc_garden_bed`, `inc_crop_*`) con borde de piedra y plantas de verdad, alberca al pie del cortado con su
  caño, acequia, berzas, cañas, viñas, naranjos, caseta de aperos, colmenas, espantapájaros, cosecha en cajas; y la barrera, la sierra de agua, su rueda y el canal de troncos. Sin
  imagen de referencia: sigue el lenguaje de las demás zonas.
- **Bosque grande** (piezas en `tools/realistic/bosque.py`): al oeste del arroyo, el bosque viejo (encinas, un pino caído con sus raíces, otro hueco, helechos, piedras con musgo); en el centro, los
  pinos que se talan, con sotobosque de helechos, setas y ramas caídas en vez de lavanda; al norte, el campamento de leñadores (toldo, lumbre, tronco a medio serrar, carro de rodales y leña) y al este, la gran encina
  con su banco y la carbonera. El arroyo nace en un manantial de piedra (`real_spring`). La boca y el canal del agua (`inc_flume_mouth`, `inc_flume_run`, `inc_trestle`), el cargador pequeño (`inc_bot_post`) y los
  peldaños del paso (`inc_pass_step`) tienen aquí su pieza, con las medidas del juego. Los árboles que no se talan son de otra especie (encina) o están secos: un pino en pie del bosque siempre da troncos.
- **Pueblo en ruinas** (piezas en `tools/realistic/pueblo.py`, solo en este aspecto): plaza con la fuente seca, casas sin techo, resto de la fragua, el mural en la pared
  grande, autómatas viejos que no se pueden arrancar, cuervos y, en el acantilado, el faro apagado (`move` lo trae desde el islote; `gone` con `element` quita las casas y el olivo del
  juego). `air` da a un recuadro del plano su propio aire (menos sol, bruma, color y jirones de niebla, sobre la luz de la hora) y la mezcla en `edge` metros: el resto de la isla no cambia. `crows` posa los
  cuervos (levantan el vuelo a 6,5 m). `gates` cambia qué hito abre unas zonas: aquí la bajada al pueblo se abre con el hito 1, sin coste ni recompensa.
- **Historia oculta** (`story` nombra `story.json`; código en `src/Story.*`): `props` son cosas del sitio (sin `model`, un punto al que se mira; con `from`, aparece tras ese momento; con `turned`, gira
  entonces) y `beats` los momentos: `look` (mirar algo a menos de `reach` m), `enter` (entrar en un recuadro), `section` (tramo de la mina restaurado) o `when` (`firstBot`, `chargers`, `end`), con
  `after` (otro antes) y `away` (solo con el jugador lejos). Cada momento pasa una vez y como mucho dice una frase, traducida en `lang/es.json`. No da ni quita nada: solo se guarda qué se ha contado (`Game::Told`,
  bloque `story` de la partida; una partida vieja carga igual). `end` es «no queda nada que comprar» (el faro y las vueltas: «Las vueltas»); `forget`, los momentos que se cuentan de nuevo en cada vuelta, y `mark`, una marca de la pared del pueblo. Test `incremental_story`. Para verlo: `--state=ruins`.
- **Último mirador y faro** (piezas en `tools/realistic/faro.py` y la torre en `pueblo.py`, solo en este aspecto): la escalera del monte sigue por el borde del mar hasta la terraza del faro
  (`ground.paths.escalera_mirador`, menos del 20 % de pendiente) y se abre con la mina (`gates`, `hito5` -> `house4`), sin coste ni recompensa. `move` acepta `turn` (grados de giro).
  El **final** es una elección en la puerta del faro (`choice` de `story.json`), disponible cuando no queda nada que comprar (`done`): `E` lo enciende (`lit`: la lente, dos haces que giran,
  y los autómatas viejos que bajan a mirar el mar cuando el jugador se aleja) y `R` deja la isla en paz (`peace`: el mar se calma y los cuervos vuelven al balcón). Ninguna da ni quita nada y se
  puede cambiar de idea. La luz y el mar los mueve `src/LighthouseView.*` con los datos de `lamp` (`look_real.json`). Para verlo: `--state=faro`, `faro_lit` y `faro_peace`.
- **Lo que vive y se mueve** (`life` en `look_real.json`, `src/LifeView.*`, piezas en `tools/realistic/fauna.py`; solo en este aspecto y solo para mirar: nada se
  guarda ni da recursos). `gulls` (bandadas, con `low`, la altura que nunca bajan; las posadas van en `crows` con `"gull": true` y alzan el vuelo al acercarse), `fish`
  (`bass` o `dolphin`, entre `bottom` y `top`), `butterflies`, `lizards` (toman el sol y corren a `hide`), `sails` (barcas a la vela en una elipse) y `effects`:
  hojas, polen y luciérnagas por caja (`box`), espuma en las rocas, humo y abejas por punto (`at`), con `needs`/`until` (metas) y `reach` (de lejos no se
  calculan). Una pieza de `decor` con `motion` se mueve: `bob` es lo que flota (`amplitude` en metros, `lean` en grados). Las astillas, cortezas, esquirlas y hojas
  de talar y picar llevan dibujo (`JuiceFx::Dress`). `incremental_look` comprueba que ninguna gaviota atraviesa el suelo, que los peces no tocan fondo y que las
  barcas tienen agua bajo la quilla.
- **Estación de autómatas** (piezas en `tools/realistic/station.py`): `inc_bot_station` conserva el suelo (0,2 m), las tarimas (0,4 m), los postes y los cargadores
  donde los tienen `hands.json` y `colliders.json`; el taller (`real_station_shop`), la noria, los cajones y el carro son adornos. Los cuatro autómatas van en latón, con
  el casco y el pañuelo del color de su oficio. `seated` (en `look_real.json`): oficio -> modelo sentado que se dibuja mientras carga en una tarima de la
  estación; la clave vacía es el dormido que ocupa cada tarima hasta que se compra un autómata para ella. `spin` en `decor`: vueltas por minuto sobre su eje z (la
  noria). `keep` en una terraza: radio al que el talud de los caminos (`pathBed`) no sube. Una captura con autómatas pide `--step=60` (sin él, el juego corre a tiempo real).
- **Finales de camino**: con `raggedCoast`, la tierra pisada sigue un poco más allá del final de cada camino y se deshace, y sus bordes no van a regla (`TroddenAt`).
- **Pinos lejanos**: `real_needles_far` sube `alphaMipScale` (0,24) para que las agujas no pierdan cobertura en los mips y la copa no desaparezca desde unos 90 m.
- **Nada flota**: `seat` dice cuánto suelo pide cada modelo y cuánto puede hundirse (una copia que pediría más no se pone); `stack` baja un muro por
  hiladas hasta el suelo; `tilt` en una regla tumba la pieza sobre la pendiente (piedras del fondo, rocas de los acantilados), y la lista `tilt` del aspecto,
  elementos de la isla (la barca). `incremental_look` falla si algo cuelga más de 20 cm.

### El día y la noche (`Incremental/src/Day.*`)

Un día dura 24 minutos de juego: mañana 6, mediodía 5, tarde 6, anochecer 2 y noche 5 (`day` de `hands.json`: `clock` en segundos y hora, la hora
de una partida nueva, `start`, y a la que se despierta quien duerme, `wake`). La hora está en la partida guardada; una partida de antes empieza a la
de una nueva. De momento solo cambia la luz: no frena nada, y se duerme cuando se quiera.

La luz sale de `day` en `look_real.json`: el arco del sol y el de la luna, seis cielos fotografiados que se funden uno en otro (`skies`: entra entre `in` y
`full`) y los momentos (`keys`: luz del cielo, tinte, sol, luna, estrellas, bruma, mar y color). Reglas que comprueba `incremental_day`:

- A las 18 h es, cifra por cifra, el aspecto de la foto de referencia (`sun`, `sky`, `fog`... del mismo fichero).
- Cada foto gira para que su claridad (`glow`) quede bajo el sol de verdad, o bajo la luna: no hay dos soles, y las nubes avanzan. El disco del sol, la luna y las
  estrellas los dibuja el sombreador (`Environment::Bodies`, `EnvNext`, `lib/sky`); las estrellas salen solo donde la foto no tiene nubes.
- El sol y la luna se relevan cuando ninguno de los dos alumbra, y nunca hay más que uno dando sombra. Las sombras guardadas siguen al sol en pasos
  de 0,0015 rad (`ScenePerformance::ShadowTurn`), una cascada por fotograma y las lejanas en pasos más largos.
- El humo, el polvo y la niebla no reciben luz: `Scene::ParticleLight` los oscurece con la hora.
- `level` es la luz media del cielo sea cual sea la foto; `eyeMost`, lo que se abre el ojo. La noche es azul y se juega sin farol.

El pueblo en ruinas (`air`) tiene la misma hora que lo demás: su bruma y su color van encima, como factores.

- **Luz rebotada** (`GB::LightFieldDay`): se calcula para las horas de `day.bounce` con los mismos rayos (nueve soles cuestan la mitad más que uno) y se mezcla
  entre las dos más cercanas; el cielo va aparte, así que de noche rebota la luna. En la textura entra un piso por fotograma, solo cuando el sol se ha movido.
- **Niebla**: lo lejano se funde con el cielo que tiene detrás, como ya hacía el mar, y la bruma de un sitio (`air.fog`) acaba a los 70 m
  (`Environment::HazeDensity`, `HazeReach`): los montes de detrás del pueblo no se borran.
- **Faroles** (`lights`): se encienden uno tras otro al anochecer y se apagan al amanecer (`day.lamps`). Uno puede arder siempre (`always`), antes que
  los demás (`early`), solo de una hora a otra (`hours`), cuando algo está construido (`needs`) o apagarse si alguien se acerca (`shy`: la luz de la casa
  vacía del pueblo). El cristal de los modelos de `lanterns` brilla lo que arde la luz que tienen a menos de un metro. Postes de los caminos y ventana de la
  casa: `tools/realistic/faroles.py`.
- **Lo que vive**: `hours` en un efecto (polen y abejas de día, luciérnagas de noche), `gullHours` (las gaviotas se van al mar y vuelven), `smallHours`
  (mariposas y lagartijas). Pájaros de día y grillos de noche.
- **Mina**: por la claraboya y la boca entra el sol o la luna de la hora (`day` en `fills` de `mine.json`, `MineView::Daylight`).

Al comparar capturas con `--views`, poner las horas de más a menos luz: el ojo tarda en cerrarse y una vista de día detrás de una de noche sale quemada.

### Lo que se hace a cada hora

`hours.json`, reglas en `src/Hours.cpp`, test `incremental_hours`. Son regalos pequeños: nada espera por ellos.

- **Faroles de los caminos**: desde las 19:18 se encienden con E y arden hasta el amanecer. Cada uno encendido al dormir suma un 0,5 % a la parte de lo
  ganado que paga la noche (los 14, un 7 %). El **farolero** (tras la casa F2, 3 500 monedas, uno solo) los enciende por su cuenta en unos cinco minutos y
  medio de los ocho que dura la noche. Un poste en cuesta se enciende desde el punto del camino más cercano (`HoursState::Stand`).
- **Encargo del barco**: en la pizarra junto al muelle, de 7 a 20 h, desde que hay banco de trabajo. Pide unas tres cargas tuyas de algo que ya sabes hacer,
  distinto del día anterior. Cada pieza paga como en la caja y el encargo completo, otro tanto. Coge primero lo de los brazos y luego lo guardado que no
  necesite la obra. Entre dos barcos pasan 15 minutos de juego por lo menos: dormir no los adelanta.
- El sitio de los faroles y de la pizarra es el de sus modelos en `look_real.json` (`byHand`); sin el paquete realista no hay ninguno de los dos.
- Estados de captura: `--state=lanterns`, `lamplighter` y `order` (usan la hora de la partida, no `--hour`).

Falta: que se vea zarpar y volver el barco, escenas de la historia de noche, lo que deja la marea y el rocío en el huerto.

### El aire iluminado: niebla, rayos y polvo (`Engine/src/GB/Renderer/AirVolume.*`, `Scene::Air`)

- La vista se parte en celdas (160 x 90 x 64, más finas cerca, hasta `reach` metros). Cada fotograma, cada celda recoge cuánta niebla tiene y la luz que le llega: el sol a través
  de sus sombras en cascada, los faroles a través de las suyas y el cielo. Sumadas a lo largo de la mirada dan la niebla. Por eso un tronco o un agujero en un techo corta rayos de verdad, se mire
  desde donde se mire. Las celdas guardan la mayor parte del fotograma anterior: bastan dos muestras de sombra por celda.
- Las partículas mezcladas (humo, polvo, rocío) leen las mismas celdas: brillan dentro de un rayo y se apagan en la sombra. `dust` son motas que flotan alrededor del ojo; las coloca la GPU, sin lista.
- Datos: `mist` en `look_real.json` (`density`, `high`, `depth`, `patches`, `forward`, `sun`, `sunReach` = metros en que el sol pierde fuerza para que el campo abierto no quede blanco,
  `lamps`, `sky`, `dust`, y `places`: el bosque grande y el pinar tienen más), `mist` en las horas de `day.keys` (más al amanecer) y `MineView::SetMist` en la mina, donde el haz del tragaluz sale solo.
- Va con la opción «Rayos de sol y niebla»; `--nomist` lo quita para comparar. En el motor está apagado por defecto (`Density` 0). Sin compute ni texturas 3D: las celdas son una imagen de
  8 x 8 capas. Test `gl_air`. Falta medir su coste en una GPU de verdad.

### El césped tupido (`--grass=ultra`, «Hierba: ultra» en Gráficos; `Engine/src/GB/World/Lawn.*`)

Otra hierba, no más de la misma: 5 000 briznas por m² junto a la cámara (la de «alta» son 50), de 3 a 4 mm de ancho y curvadas. Ninguna se guarda: la GPU
saca cada una de su número y de su mancha de 2 m, así que solo cuesta lo que se dibuja (`LawnField::Pick` elige las manchas que se ven y cuántas briznas
lleva cada una).

- **De lejos**: pasados 2,5 m quedan menos y más anchas, y crecen o encogen una a una, sin saltos; nada más allá de 60 m.
- **Forma**: matas de ~11 cm que comparten largo, inclinación y verde; brizna doblada por el centro, con nervio y vetas mientras son mayores que un píxel.
- **Luz**: el sol a través de la hoja, el brillo de su cera, y sombra propia: menos sol cuanto más hondo, en manchas del tamaño de los huecos. Recibe las
  sombras de todo, los faroles y la luz rebotada; ella no da sombra a lo demás.
- **Viento**: ráfagas que cruzan la isla (`lib/gusts`, para que los árboles puedan usar las mismas).
- **Dónde y cómo**: `MakeIslandLawnParams` (IslandGrass.cpp): el prado sin suelos, caminos, roca, mar ni arroyo; verde oliva, con paja donde está seco.
  `floor` de un elemento (`elements.json`: x, z, ancho, fondo) es la parte de su huella que tiene suelo, y la hierba llega hasta ella (la casa).
- **Coste**: detrás de la casa, 2,7 M de triángulos en 14 llamadas (la «alta», 0,24 M en 28). Los FPS, sin medir en una GPU de verdad.

## Rendimiento

Lo que no se ve no se dibuja (`GB::ScenePerformance`, `GB/Renderer/Scene.h`; apagado por defecto en el motor, el juego lo enciende entero en
`SetSavings`). La opción `--savings=tight,occlusion,lods,shadows,textures` elige partes y `--savings=none` dibuja como antes; con `--views` y `--perf` se comparan
llamadas, triángulos y CPU de cada vista (`--view-frames=60`: lo que se para tarda 30 fotogramas en guardarse en las sombras).

- **Oclusión** (`GB/Renderer/Occlusion.h`): cada fotograma se dibuja en la CPU un mapa de profundidad de 240 × 136 del suelo de la isla, siempre un
  poco por debajo del de verdad, y lo que queda entero detrás (objetos, hierba, losetas del mar) no se envía. Sin lecturas de la GPU: nada aparece un
  fotograma tarde.
- **Luz rebotada** (`GB/Renderer/LightField.h`, `lib/light_field`): al cargar se calcula en la CPU, con rayos por la escena partida en cubos de 0,75 m,
  cuánto cielo ve cada sitio y qué luz le llega de lo que ilumina el sol cerca: puntos cada 1,25 m a cuatro alturas. En la GPU son unas pocas
  lecturas de textura. Al construir algo o caer un árbol se rehace en un hilo aparte y se pasa a la nueva en 2 s. Se ajusta con `bounce` en
  `look_real.json` (`sky` 0-1: cuánto oscurece lo que tapa el cielo; `light`: cuánto pesa el rebote). `--nobounce` la quita, para comparar. El
  color del suelo es uno medio para toda la isla. La mina no la usa. Test `light_field`.
- **Faroles** (`GB/Renderer/LampCells.h`, `LampShadows.h`, `lib/lamps`, `lib/lamp_shadow`): hasta 256 luces a la vez. La vista se parte en 16 x 9 x 24 celdas y cada píxel
  solo mira las luces de la suya. Las 8 más cercanas que lo piden (`"shadow": true` en `lights` de `look_real.json`; `PointLight::CastsShadow` en el motor) proyectan
  sombra: seis caras de 384 texeles cada una, que solo se redibujan si algo se mueve dentro y la cámara ve lo que alumbran; lo quieto se guarda aparte. Una luz con
  `lift` en lugar de `height` se mide desde el suelo. La hierba también recibe su luz. En la mina, la vagoneta y los mineros dan sombra; su piedra suelta no
  (`RenderObject::LampShadow`), que son decenas de miles de triángulos, y de los dos faroles del tren solo la da el más cercano. En el pueblo, tres faroles más: en el
  banco del autómata sentado, a los pies del caído y en la fragua. `--nolamps` quita las sombras y la luz en la hierba, para comparar. Tests `lamp_cells` y `gl_lamps`.
- **Sombras**: en el mapa de sombras solo entra lo que puede echar la suya sobre algo que se ve (se sigue la sombra hasta que se mete en el suelo).
- **Versiones ligeras** (`GB/Renderer/MeshLod.h`, con meshoptimizer): se usan cuando su diferencia es de menos de 0,3 píxeles, o 0,4 texeles en las
  sombras. Cada una se mide contra la malla entera: lo que dice el simplificador no basta (se comía las láminas de dos caras sin avisar).
- **Lotes**: las matrices de todas las copias suben de una vez por pasada (`InstanceBatches.h`), y lo opaco va de cerca a lejos con el terreno al final.
- **Relieve de las superficies** (`Scene::ReliefReach`, 16 m aquí y 0 en el motor; `LookInto` en `ObjectShaders.h`): el rayo de la vista se mete en la altura
  del material (juntas, grietas, corteza, musgo), que además se da sombra del sol, y se funde con la distancia. La altura va en el canal libre de la textura de
  oclusión, rugosidad y metal: ni una textura más. El suelo repite su foto unas cuatro veces más fina a menos de 24 m (`Look::Fine`, `lib/terrain_layers`).
  En opciones, «Relieve de las superficies» (apagado en calidad baja); `--relief=<m>` para comparar (0 = nada).
- **Texturas comprimidas** (`GB/Renderer/TextureCompression.h`, con bc7enc): el color va en BC7 y los relieves en BC5 (x e y; el shader saca z), a un byte
  por texel: 155 MB en lugar de 621. Una textura se comprime solo si se crea con `TextureUse::Picture` o `Normals` y mide 128 o más por lado; la capa de relieve del
  suelo sigue entera (sus cuatro canales no se comprimen bien juntos). El primer arranque las comprime (unos 10 s con 4 núcleos) y las guarda en
  `textures/`, junto a la partida (hasta 768 MB; se puede borrar). Con el render por software (llvmpipe) va apagado: leer BC7 sin GPU es muy lento;
  `--savings=...,textures` lo enciende igualmente. Test `texture_compression`.
- **Mar**: la malla grande va en losetas de 48 celdas y solo se dibujan las que se ven.
- Lo quieto (`StaticObjects`) no vuelve a calcular sus límites en cada fotograma. Quien cambie un objeto fijo tiene que cambiar `StaticStamp`.

Una captura que compare «antes y después» necesita las mismas vistas en el mismo orden: el mar y la exposición siguen el tiempo de la partida.

### Medir el rendimiento (`Incremental/src/Telemetry.*`, `Incremental/tools/telemetry.py`)

El juego puede escribir lo que cuesta cada fotograma mientras se juega, y un script lo lee y dice dónde se va el tiempo. Dos maneras:

- **Jugando**: Opciones, Gráficos, «Medir rendimiento» (se recuerda), o `--telemetry[=carpeta]`. Abajo a la izquierda sale lo del último segundo. `F9` marca un sitio
  que va mal: lo apunta y guarda una captura junto a los datos.
- **El recorrido** (`--bench[=carpeta]`): una ventana de 1600 x 900 (`--size=1920x1080` para otra) pasa sola por las vistas de `bench.json`, primero con la calidad alta y
  luego con una cosa cambiada cada vez (sin niebla, sin sombra de faroles, menos suavizado...), y se cierra. Sirve para saber cuánto cuesta cada efecto y para comparar antes y
  después de un cambio. No lee ni toca la partida ni los ajustes. Sin sincronía vertical; mejor sin otros programas y con el portátil enchufado. `--bench-only=base,sin_niebla,cala` elige
  variantes y vistas; `--bench-seconds=<n>`, lo que se mide de cada una (1,2 s).

Cada sesión es una carpeta en `%APPDATA%/GB/incremental/telemetry/<fecha y hora>` (Linux: `~/.local/share/GB/incremental/telemetry`; con `_tour` si es el recorrido):

| Fichero | Qué lleva |
|---|---|
| `session.json` | Tarjeta, controlador, procesador, memoria, ventana, ajustes y opciones de arranque |
| `frames.csv` | Una línea por fotograma: ms en total, de CPU, de espera y de GPU (hasta 80 MB) |
| `seconds.csv` | Una línea por segundo y sitio: FPS, percentiles y la media de todo (cada fase de la GPU, cada parte de la CPU, llamadas, triángulos, luces, memoria, hora y posición) |
| `slow.csv` | Los tirones: el fotograma entero, lo que era normal justo antes y lo que pasó en él (guardar, rehacer la luz, otra hierba...) |
| `events.csv`, `log.txt` | Lo que pasó y los avisos del motor |

```bash
python Incremental/tools/telemetry.py                       # la última sesión: por pantalla y en informe.md
python Incremental/tools/telemetry.py --zip                 # y además un .zip para enviarla
python Incremental/tools/telemetry.py <ahora> --compare <antes>
```

El informe dice quién manda (GPU, CPU o la pantalla), el reparto por fases con lo que baja cada una, los sitios y horas peores, los tirones por causa, la memoria, lo que cuesta cada efecto (recorrido) y
por dónde empezar. Los datos no llevan nombre de usuario ni del equipo: la carpeta personal sale como `~`. Las capturas de `F9` sí enseñan la pantalla del juego.

- Cuesta casi nada: los números ya los tiene el motor, y otro hilo escribe los ficheros una vez por segundo. Los tiempos de GPU llegan unos fotogramas tarde y se apuntan en el
  suyo (`GpuTimes::GpuFrame`, `Renderer::GpuTimesRead`). La memoria de la tarjeta solo la dicen NVIDIA y AMD.
- Con sincronía vertical la tarjeta baja su frecuencia si le sobra tiempo y sus ms parecen más altos: para comparar costes, el recorrido.
- Algo nuevo que pueda dar un tirón: `m_Telemetry.Event("nombre")` donde ocurre, y su texto en `CAUSES` de `telemetry.py`. Una columna nueva: `GB_TELEMETRY_STATS` y rellenarla en
  `RecordFrame`. Una fase nueva de la GPU: una marca en `Renderer::TimerMark`. Test `incremental_telemetry`.

## Dónde vive cada dato

Todo el contenido está en `assets/data/incremental/`. Para añadir una máquina o cambiar un coste se edita el JSON, sin recompilar.

| Fichero | Contenido |
|---|---|
| `island.json` | La isla v2, en coordenadas del plano `isla-v2-cenital.png` ([x, y] en metros): la costa (polígono), las zonas (elipse, altura o pendiente, borde de acantilado, playa, qué hito las abre), los caminos con su cota por vértice (pendiente máxima 20 %), el arroyo, las bocas de cueva y los pasos de los hitos, el punto de salida, el suelo (arena, hierba seca, caliza, camino) y el color del mar |
| `ages.json` | Las seis edades: recurso protagonista, meta, coste de la meta y el hito de la edad |
| `economy.json` | Curva de costes (×1,12), los cinco hitos y sus precios (90 tablones, 300 tejas, 750 monedas, 4.000 monedas + 50 lingotes, 20.000 monedas + 30 bloques), mejoras de velocidad, progreso offline (8 h al 60 %), cuánto se lleva encima, metas cercanas y ritmos objetivo |
| `rounds.json` | Las vueltas: cuántas monedas valen una luz, a qué horas espera la barca y el árbol de luces |
| `village.json` | El pueblo que vuelve: la vuelta y el coste de cada parte, la fuente, la fragua, lo que piden el mercado y Catalina, y la fiesta |
| `machines.json` | Las 14 automatizaciones: edad, capa, trabajo manual que quitan y coste |
| `stations.json` | Las estaciones manuales y sus pasos (como mucho 3; el acuñado, 4) |
| `hands.json` | El modelo de golpes (`sistema-golpes.md`): ritmo, crítico, alcance, velocidad cargando, daño de cada herramienta y dónde se hace, salud y rendimiento de cada nodo, plantar (tiempos de brote y de pino joven), cortar (tablones por tronco y por golpe en cada banco) las herramientas (mano, hacha, sierra de mano, sierra mecánica: daño, papel, dónde se hacen), serrar en el sitio y los árboles de perks (Leñador y uno por herramienta) con sus ramas, niveles, coste y crecimiento |
| `visuals_incremental.json` | Los modelos de primitivas (caja, cilindro, blob, brizna), en el formato de `assets/data/visuals.json`, con ids `inc_*` y la paleta en RGB lineal. Una pieza móvil es un modelo propio construido alrededor de su pivote |
| `elements.json` | La paleta (hex y nombre) y los elementos: tipo, huella, altura, obstáculo y sus partes; una parte con `motion` se mueve (giro, vaivén, martillo, prensa, deslizamiento, fuelle, llama) |
| `colliders.json` | Con qué choca el jugador: por elemento, su forma aproximada en su marco (cajas `box` y círculos `circle` con su altura `y`, giradas con su `yaw`; `like` copia las de otro). Un elemento que no sale ahí choca como un círculo de su `obstacle` (nodos) o una caja de su huella (el resto con obstáculo). El jugador solo choca con lo que le toca el cuerpo, de los pies más el escalón (0,4 m) a la cabeza (1,8 m): pasa por debajo de un tobogán alto y por encima de un suelo. No lo sobrescribe `build.py` |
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

El test `incremental_walk` anda con el controlador del juego (el del motor con `PlayerBody`, de `Colliders.h`) y las colisiones del juego, con todo construido y
todos los hitos abiertos: recorre cada camino de island.json en los dos sentidos hasta el final, empuja contra 12 cantiles de las terrazas (andando, corriendo,
saltando y en diagonal) sin subir ninguno ni temblar, choca con las paredes de la casa, la estación, el puesto de la serrería y los caballetes de T2 sin
atravesarlos, entra por la puerta de la casa hasta la cama, sale de una esquina y pasa por debajo de T2 donde cruza un camino. Comprueba también que cada fase
de la casa sustituye la colisión de la anterior y que cada forma de colliders.json cabe en la huella de su elemento. Con nada comprado, empuja desde el
lado abierto de cada paso y de la boca de la mina (por el camino y a su lado, andando, corriendo y saltando, hacia el centro de la zona cerrada y en diagonal
hacia cada punta del derrumbe): ninguna entrada. Cada paso lleva a los dos lados del derrumbe un pretil (`pretil_paso_*` de `isla_v3.py`, 3 m sobre el
camino, de 1,9 a 6,5 m de su eje; en el de la costa este, hasta el borde del acantilado y 7 m). Con todo abierto, los mismos empujones pasan y los
caminos de los autómatas (`Nav`) cruzan cada paso.

El controlador del jugador (reglas de suelo estable, `CharacterConfig::StepHeight` del motor): sube un escalón de 0,4 m como mucho sobre el último suelo
pisable, y solo pisa suelo de pendiente 0,85 (40°) o menos (los caminos llevan un 20 % como mucho); una pared más empinada no se sube ni andando ni a
saltos (el salto tampoco pasa de un escalón), se desliza a lo largo de ella, y cualquier cantil se baja (y se cae si baja más de 0,6 m). Se mueve a pasos
de 15 cm, así que correr no atraviesa una pared fina.

Los modelos y la colocación se generan: `python -I Incremental/tools/phase1_models/build.py assets/data/incremental wood,clay,copper,stone,iron,isla_v2,isla_v3,bots,house_furniture,furniture`
(sobrescribe `visuals_incremental.json`, `elements.json` y `layout.json`).

## Código

| Ruta | Qué es |
|---|---|
| `Incremental/src/IncrementalData.*` | Carga y comprobación del contenido. CPU, biblioteca `IncrementalCore` |
| `Incremental/src/Elements.*` | Elementos, partes, colocación y los movimientos de las piezas (`MotionMatrix`). CPU |
| `Incremental/src/IslandShape.*` | El suelo (22-12): el prado repartido entre paja (Dry) y manchas verdes oliva (Grass) por `MeadowGreen` (manchas de ~26 y ~9 m, y las orillas del arroyo), dibujado con el juego de aspectos `CrispMeadow` del motor (`TerrainLayerTextures`: briznas nítidas en vez de ruido borroso, baldosas rotas). La isla v2 como mapa de alturas (zonas en repisas y pendientes que se encuentran en acantilados, caminos tallados, el cauce del arroyo, playas y acantilados en la costa), el mar como masa de agua del motor y el `Terrain` del motor. CPU |
| `Incremental/src/IslandGrass.*` | La hierba 3D (22-12): un `GrassField` del motor para toda la isla sobre el prado (capas Dry y Grass), sin briznas en caminos, arena, roca, cantiles, mar, cauce del arroyo ni en la huella de los elementos (un árbol, solo junto al tronco; el parche de tierra y el empedrado, un círculo); teñida por `MeadowGreen` como el suelo; se aparta junto al jugador (`Scene::GrassPush`). CPU |
| `Engine/src/GB/World/Lawn.*`, `Renderer/LawnGpu.*`, `LawnRenderer.*`, `ShaderLib/LawnShaders.h` | El césped tupido de la calidad `ultra` (`MakeIslandLawnParams`) |
| `Incremental/src/Game.*` | Las reglas del bucle: golpear, caer, cargar, cortar, entregar en los solares, plantar, hacer herramientas, perks, los autómatas por oficio con su batería y el cargador, dormir. CPU y sin azar propio (quien llama pasa las tiradas) |
| `Incremental/src/Garden.cpp` | Las reglas del huerto y de la comida (métodos de `Game`): bancales, siembra, crecimiento, cosecha a la carga, el precio con las tinajas, comer y cocinar, los bonos por stat. CPU |
| `Incremental/src/Skills.cpp` | Los niveles de las herramientas, el gesto de cada una y las habilidades (métodos de `Game`). CPU; test `incremental_skills` |
| `Incremental/src/Mine.cpp` | Las reglas de la mina (métodos de `Game`): vetas, montones, tren, volcadero, mineros, compras. CPU |
| `Incremental/src/MineData.*`, `MineShape.*`, `MineFloor.cpp`, `MineLight.cpp`, `MineParts.h` | Los datos de `mine.json` y la forma de la mina: hueco, suelo, vía, obstáculos y mallas. CPU, sin GL; test `incremental_mine` |
| `Incremental/src/MineView.*` | La escena de la mina: luces de faroles, rayo del lucernario, vagonetas, montones y mineros |
| `Incremental/src/Colliders.*` | Las colisiones del jugador: carga colliders.json, pone cada elemento con su forma, su giro y su escala, sigue el bucle como lo dibuja el juego (la fase de la casa que está en pie, la ruina hasta F1, el puesto abierto, los toboganes con sus caballetes, el derrumbe hasta que se abre su paso) y da el cuerpo del jugador (`PlayerBody`). CPU; lo comparten el juego y el test `incremental_walk` |
| `Incremental/src/Save.*` | La partida guardada (bloques por sistema, escritura atómica, `.bad`), el progreso sin jugar y los ajustes (settings.json). CPU; lo comparten el juego y el test `incremental_save` |
| `Incremental/src/Nav.*` | Los caminos de los autómatas: un grafo de los caminos de island.json y de una rejilla de 3 m del suelo transitable (pendiente ≤ la de los caminos), con las puertas de las zonas cerradas |
| `Incremental/src/Look.*` | El aspecto de la isla: lee `look_real.json` y reparte la decoración (`PlaceDecor`). CPU; test `incremental_look` |
| `Incremental/src/Arrival.*` | La llegada en barca de una partida nueva: rumbo, frases, negro. CPU; test `incremental_arrival` |
| `Incremental/src/HoloPlane.h`, `HoloUi.*` | El HUD como hologramas en 3D: el plano de cada panel (CPU, con su prueba) y su dibujo |
| `Incremental/src/HudData.*`, `HudArt.*` | Lo que el HUD dice del juego (CPU: objetivo y faltante, ritmo, avisos, carga, terreno visto) y sus iconos y minimapa |
| `Incremental/src/IncrementalApp.cpp` | La aplicación: ventana, isla, mar, elementos y sus piezas móviles, primera persona, el bucle (golpes, mano y herramienta, astillas, sonido) y el HUD con el panel de mejoras. «Un día de jugo» (22-12): el golpe se resuelve al clic y su respuesta llega en el impacto del swing (anticipación, golpe, parón de 45-70 ms solo visual: el ritmo y la ventana del golpe a tiempo no se congelan); temblor de cámara por trauma; el pino o la roca se sacuden; números de daño en el mundo (crítico naranja con «!», fortuna/dorado en oro); el pino cae en `fallSeconds` (se inclina, acelera, rebota, polvo y acículas, luego los troncos); contador de monedas que rueda y «+1» por pieza en la carga; pulso y estandarte al construir |
| `Incremental/src/JuiceFx.*` | Las partículas del jugo sobre `GB::ParticleSystem`: astillas, corteza, acículas, polvo, esquirlas, chispas del crítico, monedas y motas de obra, con la paleta de elements.json |
| `Incremental/src/Sfx.*` | Los efectos de sonido sintetizados en código (sin ficheros ni licencias): golpe de madera y de piedra, crítico, fortuna, crujido y golpe del pino, roca rota, monedas, compra, obra, pieza a la carga, tic y clic. CPU, en `IncrementalCore`; el test `incremental_loop` los mide |
| `Incremental/tools/element_sheet.py` | Capturas de validación de cada elemento y hoja de contacto |
| `tests/incremental_data_test.cpp` | Comprueba el contenido, las fórmulas, la isla v2 (perfil, pendientes, vistas, primer viaje) y los presupuestos de los visuales. Etiqueta `rapido` |
| `tests/incremental_loop_test.cpp` | Las reglas deterministas sobre partidas nuevas: golpes por material y herramienta, el árbol, la suerte, el rebrote, toboganes, recetas, la casa y sus fases, los oficios de autómatas (precios, topes, puertas, batería y cola del cargador, el porteador primero con tus troncos, el leñador solo, los canteros en la casa), sus caminos (ningún tramo más empinado que el camino más empinado: no cruzan cantiles), la rueda de la sierra de agua y dormir. Ya no juega la partida con un bot frente al modelo (el director, 22-12). Etiqueta `rapido` |
| `Incremental/src/Rides.*` | Las bajadas: el canal montado en un tronco y la tirolina. CPU; test `incremental_rides` |
| `Incremental/src/Village.*` | El pueblo que vuelve: qué se repara en cada vuelta, la fuente, la fragua, el mercado, los encargos y la fiesta. CPU; test `incremental_village` |
| `Incremental/src/Carpentry.*` | El banco de carpintero: diseños, golpes y muebles. CPU; test `incremental_carpentry` (también el jardinero de `Garden.cpp`) |
| `Incremental/src/Fishing.*` | La caña (aguas, peces por hora, picada y pelea) y el farol de mano. CPU; test `incremental_fishing` (también la hoz de `Game.cpp` y `Garden.cpp`) |
| `Incremental/src/Clay.*` | La arcilla: el horno, su carga y su fuego, lo que se hace con tejas y el alfarero. CPU; test `incremental_clay` |
| `Incremental/src/Elders.*` | Los autómatas viejos: la llave inglesa, las piezas, repararlos y lo que da cada uno. CPU; test `incremental_elders` |
| `tests/incremental_elders_test.cpp` | Llave, pieza y precio, cada virtud, el encargo que se carga solo, y guardar y cargar (también una partida de antes). Etiqueta `rapido` |
| `tests/incremental_skills_test.cpp` | Niveles, gestos, habilidades y la veta de cobre: qué los abre, qué cuestan, qué hacen, y guardar y cargar. `pace [minutos] [semillas]`: el ritmo de las compras. Etiqueta `rapido` |
| `tests/incremental_mine_test.cpp` | La mina: se anda de la boca a la cámara y a la pasarela, la vía no corta la roca, vetas y faroles en su sitio, picar, conducir, volcar y vender, los mineros y el tren solos, guardar y cargar, y las mallas. Etiqueta `rapido` |
| `tests/incremental_save_test.cpp` | La partida guardada: juega un trozo por reglas (obras, árbol, herramientas, pinos, autómatas de los cuatro oficios trabajando y cargando, un poste, piezas en los toboganes, una noche), guarda, carga en un juego nuevo y compara campo a campo; los dos siguen 2 min y tienen que seguir iguales. Además: bloque desconocido y bloque que falta, valor de otro tipo, ids huérfanos, fichero corrupto (`.bad`), escritura atómica, progreso sin jugar y ajustes. Etiqueta `rapido` |

Para lanzar ese test solo: `ctest -C Release -R incremental_data`, o a mano `GBRenderTests incremental_data`.
