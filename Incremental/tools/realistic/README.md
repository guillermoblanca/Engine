# El paquete del aspecto realista

`build_pack.py` hace `assets/realistic/` (unos 80 MB, sin versionar), que usa `Incremental --look=real`.

```bash
pip install numpy pillow          # y bpy, solo para las rocas escaneadas
python Incremental/tools/realistic/build_pack.py [--only textures,plants,props,mountains,scans]
```

| Fichero | Qué hace |
|---|---|
| `textures.py` | Baja de Poly Haven (CC0) las fotos de madera, corteza, piedra, cal, teja, arena, tierra y hojarasca y el cielo HDR, y las lleva al color de la paleta |
| `plants.py` | Pinos piñoneros, olivos, cipreses, lentisco, retama, lavanda, hierba seca, hiedra y hortalizas: ramas y tarjetas de hojas propias |
| `props.py` | Los modelos del juego (`assets/models/incremental`) con UV en metros, muros de piedra seca y la pérgola |
| `mountains.py` | Los macizos de caliza del fondo: relieve erosionado con su color en una textura |
| `scans.py` | Rocas escaneadas de Poly Haven (CC0), reducidas con `bpy` |
| `gltfio.py` | Leer y escribir glTF |

- Todo lo de fuera es CC0 (polyhaven.com/license): se puede usar y repartir sin atribución.
- Las descargas quedan en `assets/realistic/.cache`; se puede borrar.
- Necesita acceso a `api.polyhaven.com` y `dl.polyhaven.org`.
