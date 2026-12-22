# Texturas procedurales por datos

> Provisional aquí hasta llevarlo a `../documentation/02_tecnico/render/` (el repo de documentación no estaba en el contenedor).

Una textura es una **receta**: un grafo de nodos escrito en `assets/data/textures.json` (sección `visuals.textures`), que el motor evalúa en la CPU y
convierte en un juego PBR completo: albedo, normal, oclusión, rugosidad y metal. No hay ficheros de imagen ni hay que recompilar.

- `GB/Visual/TextureGraph.h`: la receta (`TextureGraph::Parse`) y su evaluación (`Bake(tamaño, semilla)`). Solo CPU, determinista con cualquier
  número de hilos, sin costuras (los ruidos son periódicos y los filtros dan la vuelta) y a cualquier tamaño de 16 a 1024 px: una octava más
  fina que lo que cabe en la imagen se deja fuera, así que es el mismo dibujo, solo más nítido.
- `GB/Visual/TextureBaker.h`: las hace en hilos propios (no usa los de `GB::Jobs`, que son de la simulación).
- `VisualCache` (`SceneVisuals.h`): las sube y las enlaza al material (`AlbedoMap`, `NormalMap`, `MetallicRoughnessMap`, `OcclusionMap`).
- `ProcTexture`: los patrones escritos en C++. Siguen valiendo; los que tienen relieve propio (`rubble`, `tiles`, `brick`...) también dan ya su
  normal y su rugosidad en el juego. **Una receta con el nombre de un patrón lo sustituye** en todos los materiales que lo nombran.

## Una receta

```json
"moss_rock": {
  "relief": 0.04,
  "mean": [0.5, 0.52, 0.45],
  "nodes": {
    "body":   { "op": "noise", "cells": 6, "octaves": 8, "gain": 0.58 },
    "patch":  { "op": "noise", "cells": 3, "octaves": 5 },
    "moss":   { "op": "levels", "in": "patch", "from": [0.5, 0.6], "smooth": true },
    "stone":  { "op": "ramp", "in": "body", "stops": [[0.3, [0.4, 0.4, 0.38]], [0.7, [0.7, 0.69, 0.66]]] },
    "colour": { "op": "mix", "a": "stone", "b": [0.25, 0.36, 0.14], "t": "moss" }
  },
  "albedo": "colour", "height": "body", "roughness": 1.0,
  "cavity": { "strength": 1.5, "radius": 0.04 }
}
```

Un material la usa por su nombre (`"texture": "moss_rock"` en `visuals.json`). Donde se lee un nodo vale también un número o un color `[r, g, b]`.

| Clave | Qué es |
|---|---|
| `albedo` | color sRGB (obligatorio); se multiplica por el `color` del material |
| `height` | altura 0..1; de ella salen la normal y la oclusión de los huecos. Sin ella, la textura es plana |
| `relief` | del punto más bajo al más alto, como parte del lado del tile (0,04 = 4 cm en un tile de 1 m) |
| `roughness`, `metallic` | factores 0..1 sobre los del material (por defecto 1) |
| `occlusion` | se multiplica por la que sale de la altura |
| `cavity` | la oclusión de los huecos: cuántas veces más hondo se cuenta el relieve (`strength`; 1 = el real, 2-4 en un relieve muy fino) y hasta dónde tapa lo que sobresale (`radius`, parte del tile, por defecto 0,05) |
| `mean` | albedo medio (sRGB) al que se escala, para no descalibrar los colores de los materiales |
| `seed` | otra semilla para toda la receta |
| `extends` | parte de otra receta y cambia solo lo que dice (mezcla JSON; una clave a `null` se quita) |

## Nodos

`cells` son las veces que el patrón se repite en el tile: un entero o `[u, v]` (así se estira). Las distancias (`radius`, `amount`) son partes del tile.

| `op` | Lee | Parámetros |
|---|---|---|
| `noise` | | `cells`, `octaves` 1-10, `gain`, `kind`: `perlin`, `value`, `ridged` (crestas), `billow` |
| `cells` | | Voronoi: `cells`, `jitter`, `out`: `distance`, `edge` (0 en el borde), `id` (al azar por celda), `facet` (cara inclinada) |
| `bricks` | | `cells` [columnas, filas], `gap`, `round`, `offset`, `vary` (largos distintos), `jitter`, `out`: `edge`, `id`, `along`, `across` |
| `spots` | | discos: `cells`, `chance`, `radius` [mín, máx] en celdas, `out`: `dome`, `id` |
| `wave` | `phase` | `cells` [u, v] (con las dos, en diagonal), `amount` (vueltas que mete la fase), `offset`, `shape`: `sine`, `triangle`, `saw` |
| `gradient` | | `axis`: `u`, `v` (no casa en el borde: solo dentro de algo que ya lo corte) |
| `pattern` | | un patrón de `ProcTexture`: `pattern`, `out`: `albedo`, `height`, `roughness` |
| `warp` | `in`, `u`, `v` | `amount`: desplaza `in` según `u` y `v` (0,5 = nada) |
| `blur`, `highpass` | `in` | `radius`; `highpass`: `gain` (lo que sobresale > 0,5, lo hundido < 0,5: polvo y desgaste) |
| `levels` | `in` | `from` [a, b] → `to` [c, d], `smooth`, `gamma` |
| `ramp` | `in` | `stops`: [[x, valor o [r, g, b]], ...] |
| `mix`, `add`, `subtract`, `multiply`, `min`, `max` | `a`, `b` (`t` en `mix`) | un valor con un color da un color |

Nodos con las mismas `cells` y `seed` y distinto `out` (de `cells`, `bricks` y `spots`) son **las mismas** celdas: `edge` para la altura e `id` para el tono.
Los demás ruidos dependen del nombre del nodo: añadir uno no cambia el resto. Una clave, operación o nodo desconocidos, un bucle o un valor fuera de
rango se rechazan diciendo cuál es, y no cambian nada.

## Trucos que funcionan

- Grietas: `cells` `edge` → `warp` con dos ruidos → `levels` de `[0, 0.04]` a `[1, 0]`, y multiplicado por un ruido suave para que no salgan en todas partes.
- Color por la forma: `highpass` de la altura oscurece los huecos y aclara los cantos.
- Escalones (pizarra): `x - saw(x · N) / (N · k)`, con `wave` `saw` y `phase` = `x`.
- Un `mean` claro (más de 0,8) no deja sitio al contraste: el dibujo lo ponen el relieve y la oclusión.

## Lo que sale del relieve (`GB/Visual/TextureRelief.h`)

- **Oclusión** (`HeightOcclusion`): la parte del cielo que ve cada punto, por los horizontes en 16 direcciones alrededor (la integral de GTAO, Jimenez et
  al. 2016). Una superficie lisa o una cuesta pareja quedan en 1: solo oscurece lo que se levanta por encima del punto. Los patrones de C++ con relieve
  (`rubble`, `tiles`, `brick`...) también la llevan.
- **Relieve a distancia** (`SurfaceMips`): los niveles pequeños (mipmaps) del mapa de superficie se hacen en la CPU. El relieve que se pierde al promediar las
  normales pasa a la rugosidad (Toksvig 2004: cuanto más corta la normal media, más ancho el brillo), para que de lejos no brille como si fuera liso. Cuenta
  con un material de rugosidad 0,85, porque el mapa no sabe cuál lo usa.
- **Octavas**: cada una lleva su rejilla desplazada una parte de celda. Un ruido de gradiente vale 0 en las esquinas de su rejilla; sin
  desplazar, todas las octavas se anulaban en los mismos puntos.

## Tamaño y cuándo se hacen

`quality`: `minimum` 64 px, `low` 256, `medium` y `high` 512, `ultra` 1024. Con ventana, la primera vez que un material aparece se hace a 64 px en el
momento y la buena llega de los hilos (una por fotograma); el puntero de la textura no cambia, solo lo que contiene. Sin ventana (capturas y tests) se
hacen enteras en el momento, para que la imagen no dependa de los hilos.

## Ver y retocar

- `GBRenderTests texture_graph --out <dir> [tamaño] [ids...]`: lámina de cada textura (albedo, normal, oclusión y rugosidad, iluminada) sin ventana ni GL.
- En el editor: `textures list`, `textures reload` (relee `textures.json` y rehace lo que se ve), `textures export <id> <carpeta> [tamaño]` (PNG de
  cada mapa), `textures size <px>`, `textures status`, `textures relief <0..2>`.
- Tests: `ctest -R "texture_graph|texture_cache"` (el segundo, los mapas en la GPU y la llegada en segundo plano; pide OpenGL 4.5).
