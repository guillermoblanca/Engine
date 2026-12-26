#!/usr/bin/env python3
"""Lee lo que mide el juego (Opciones > Gráficos > «Medir rendimiento», --telemetry o --bench) y escribe un informe.

    python Incremental/tools/telemetry.py                      la última sesión de este ordenador
    python Incremental/tools/telemetry.py <carpeta> [...]      esas sesiones
    python Incremental/tools/telemetry.py <nueva> --compare <antes>
    ... --zip                                                  y deja la sesión en un .zip, para enviarla

El informe se escribe por pantalla y en <carpeta>/informe.md. Solo usa la biblioteca de Python.
"""
import argparse, collections, csv, json, math, os, statistics, sys, zipfile

GPU = {  # columna -> nombre, qué la baja
    'gpu_sun_shadow': ('sombras del sol', 'opción «Sombras»; menos cascadas redibujadas por fotograma o menos objetos que den sombra lejos'),
    'gpu_lamp_shadow': ('sombras de faroles', 'opción «Sombras de los faroles»; menos faroles con sombra a la vez'),
    'gpu_air_fill': ('niebla: celdas', 'opción «Rayos de sol y niebla»; menos celdas o menos alcance en AirVolume'),
    'gpu_air': ('niebla: mezcla', 'opción «Rayos de sol y niebla»; aplicarla a media resolución'),
    'gpu_sky': ('cielo', 'el sombreador del cielo'),
    'gpu_plain': ('objetos', 'píxeles: «Resolución de la isla», «Bordes suaves», «Relieve de las superficies»; triángulos: versiones ligeras (MeshLod)'),
    'gpu_foliage': ('hojas y plantas', 'láminas unas sobre otras: menos hojas y más anchas de lejos (versiones _far), menos matas; «Bordes suaves»'),
    'gpu_ground': ('suelo', 'su mezcla de capas por píxel: «Resolución de la isla», «Relieve de las superficies»; menos lecturas de textura lejos (terrain_layers)'),
    'gpu_crystal': ('cristales', 'el sombreador del cristal (lib/glass)'),
    'gpu_grass': ('hierba', 'opción «Hierba»; menos alcance o densidad'),
    'gpu_water': ('agua', 'el sombreador del mar y su malla'),
    'gpu_translucent': ('transparentes', 'menos copias de la escena para la refracción'),
    'gpu_particles': ('partículas', 'menos partículas grandes cerca de la cámara'),
    'gpu_resolve': ('resolver el MSAA', 'opción «Bordes suaves»'),
    'gpu_shafts': ('rayos de pantalla', 'opción «Rayos de sol y niebla»'),
    'gpu_bloom': ('resplandor', 'menos niveles'),
    'gpu_ssao': ('sombra en los rincones', 'opción «Sombra en los rincones»; a media resolución'),
    'gpu_composite': ('composición final', 'exposición y tono'),
    'gpu_interface': ('interfaz', 'los paneles holográficos'),
}
CPU = {
    'cpu_update': ('reglas del juego', 'lo que hace OnUpdate: jugador, autómatas, fauna'),
    'cpu_prepare': ('preparar la escena', 'UpdateSceneObjects, la hora, la fauna y las ruinas'),
    'cpu_render': ('enviar a la GPU', 'menos llamadas de dibujo: más lotes, menos objetos sueltos'),
    'cpu_interface': ('interfaz', 'los paneles y su texto'),
    'cpu_events': ('ventana y teclado', ''),
}
CAUSES = {'save': 'guardar la partida', 'light_field': 'luz rebotada nueva', 'light_field_begins': 'empieza a rehacer la luz rebotada', 'grass': 'plantar la hierba otra vez',
          'renderer': 'otro renderizador (cambio de gráficos)', 'settings': 'cambio de opciones', 'textures': 'comprimir texturas', 'mark': 'marca F9 (captura)', 'place': 'entrar en otra zona',
          'paused': 'pausa', 'panel': 'panel abierto', 'shadows': 'redibujar sombras del sol', 'gpu': 'la GPU tardó más', 'driver': 'enviar a la GPU (¿el controlador compila o sube algo?)',
          'update': 'las reglas del juego', 'interface': 'la interfaz', 'prepare': 'preparar la escena', 'swap': 'espera a la pantalla o a la GPU', 'other': 'sin causa clara (otro programa, el sistema)'}


def number(text):
    try: return float(text)
    except (TypeError, ValueError): return math.nan


def rows(path):
    if not os.path.exists(path): return []
    with open(path, encoding='utf-8', errors='replace', newline='') as f:
        # (a game that broke may leave the last line cut)
        return [r for r in csv.DictReader(f) if None not in r and None not in r.values()]


def mean(data, column, weight='frames'):
    total = parts = 0.0
    for r in data:
        v, w = number(r.get(column)), number(r.get(weight, 1)) if weight else 1.0
        if math.isfinite(v) and math.isfinite(w): total += v * w; parts += w
    return total / parts if parts else math.nan


def share(values, part):
    values = sorted(v for v in values if math.isfinite(v))
    return values[min(int(part * len(values)), len(values) - 1)] if values else math.nan


def f(v, digits=1): return '—' if not math.isfinite(v) else f'{v:.{digits}f}'.replace('.', ',')


def table(head, body):
    return ['| ' + ' | '.join(head) + ' |', '|' + '|'.join('---' if i == 0 else '---:' for i in range(len(head))) + '|'] + ['| ' + ' | '.join(str(c) for c in r) + ' |' for r in body] + ['']


class Session:
    def __init__(self, folder):
        self.folder = folder
        with open(os.path.join(folder, 'session.json'), encoding='utf-8', errors='replace') as s: self.about = json.load(s)
        self.seconds = rows(os.path.join(folder, 'seconds.csv'))
        self.frames = rows(os.path.join(folder, 'frames.csv'))
        self.slow = rows(os.path.join(folder, 'slow.csv'))
        self.events = rows(os.path.join(folder, 'events.csv'))
        self.tour = self.about.get('kind') == 'tour'
        # (of a tour, the picture as the game brings it: the changed ones have their own table)
        self.play = [r for r in self.seconds if (r['variant'].startswith('base') if self.tour else r['place'] not in ('menu', 'arrival'))] or self.seconds

    def gpu(self, data=None): return mean(data if data is not None else self.play, 'gpu') + (lambda v: v if math.isfinite(v) else 0.0)(mean(data if data is not None else self.play, 'gpu_interface'))


def limit(r):
    """Qué manda en ese segundo: gpu, cpu, pantalla (sobra tiempo) o reparto."""
    frame, gpu, swap = number(r['frame']), number(r['gpu']), number(r['swap'])
    if not frame > 0: return 'reparto'
    work = frame - (swap if math.isfinite(swap) else 0.0)
    if math.isfinite(gpu) and gpu >= 0.85 * frame: return 'gpu'
    if work >= 0.85 * frame: return 'cpu'
    return 'pantalla' if max(gpu if math.isfinite(gpu) else 0.0, work) < 0.8 * frame else 'reparto'


def causes(r):
    named = [c for c in r['causes'].split('+') if c and c not in ('place', 'paused', 'panel')]
    if named: return named[0]
    usual, frame = number(r['usual']), number(r['frame'])
    over = frame - usual
    if number(r['cascades_redrawn']) > 0 and number(r['cpu_shadow']) + (number(r['gpu_sun_shadow']) if math.isfinite(number(r['gpu_sun_shadow'])) else 0) > 0.3 * over: return 'shadows'
    if number(r['gpu']) > usual + 0.6 * over: return 'gpu'
    parts = {'driver': number(r['cpu_render']), 'update': number(r['cpu_update']), 'interface': number(r['cpu_interface']), 'prepare': number(r['cpu_prepare']), 'swap': number(r['swap'])}
    name, most = max(parts.items(), key=lambda kv: kv[1] if math.isfinite(kv[1]) else -1)
    return name if most > 0.5 * over else 'other'


def parts(data, names):
    found = [(mean(data, c), c) for c in names]
    return sorted([p for p in found if math.isfinite(p[0])], reverse=True)


def about(s):
    a, st = s.about, s.about.get('settings', {})
    out = [f"- **{a.get('gpu')}** ({a.get('driver')}), {a.get('vram_mb') or '?'} MB; {a.get('cpu')}, {a.get('threads')} hilos, {a.get('ram_mb')} MB; {a.get('system')}",
           f"- Ventana {a['window'][0]}×{a['window'][1]}, pantalla {a.get('screen_hz') or '?'} Hz; calidad «{st.get('picture')}»: " +
           ', '.join(f'{k} {v}' for k, v in st.items() if k in ('renderScale', 'samples', 'shadowSize', 'grass', 'vsync', 'sunShafts', 'relief', 'lanternShadows', 'skyShade'))]
    if a.get('flags', '').strip(): out.append(f"- Opciones de arranque: `{a['flags'].strip()}`")
    if not a.get('optimised', True): out.append('- **Compilado sin optimizar (Debug): estos tiempos de CPU no valen. Compilar con `--config Release`.**')
    return out + ['']


def tour(s, out, todo):
    by = collections.defaultdict(list)
    for r in s.seconds: by[(r['variant'], r['place'])].append(r)
    variants = list(dict.fromkeys(r['variant'] for r in s.seconds))
    views = list(dict.fromkeys(r['place'] for r in s.seconds))
    base = [v for v in variants if v.startswith('base')] or variants[:1]
    cost = {k: (s.gpu(v), mean(v, 'frame'), mean(v, 'frame') - mean(v, 'swap')) for k, v in by.items()}
    def usual(view, i): return statistics.fmean(cost[(b, view)][i] for b in base if (b, view) in cost)
    out += ['## El recorrido, vista a vista (calidad alta)', '']
    body = []
    for v in views:
        data = [r for b in base for r in by.get((b, v), [])]
        if not data: continue
        top = parts(data, GPU)[:3]
        body.append((usual(v, 1), [v, f(1000 / usual(v, 1), 0), f(usual(v, 0)), f(usual(v, 2)), f(mean(data, 'ktris') / 1000, 2), f(mean(data, 'calls'), 0), ', '.join(f'{GPU[c][0]} {f(ms)}' for ms, c in top)]))
    out += table(['vista', 'FPS', 'GPU ms', 'CPU ms', 'M triáng.', 'llamadas', 'lo más caro (ms)'], [b for _, b in sorted(body, key=lambda x: -x[0])])
    noise = 0.0
    if len(base) > 1:
        gaps = [cost[(base[-1], v)][0] - cost[(base[0], v)][0] for v in views if (base[0], v) in cost and (base[-1], v) in cost]
        gaps = [g for g in gaps if math.isfinite(g)]
        noise = abs(statistics.fmean(gaps)) if gaps else 0.0
    out += ['## Lo que cuesta cada cosa', '', f'Media de todas las vistas frente a la calidad alta. El recorrido repite la base al final: difiere {f(noise, 2)} ms, así que un cambio menor que eso no dice nada.', '']
    body = []
    for name in variants:
        if name in base: continue
        shared = [v for v in views if (name, v) in cost and math.isfinite(cost[(name, v)][0]) and any((b, v) in cost for b in base)]
        if not shared: continue
        change = [cost[(name, v)][0] - usual(v, 0) for v in shared]
        was = statistics.fmean(usual(v, 0) for v in shared)
        worst = min(range(len(shared)), key=lambda i: change[i]) if statistics.fmean(change) < 0 else max(range(len(shared)), key=lambda i: change[i])
        d = statistics.fmean(change)
        body.append((d, [name, ('+' if d > 0 else '') + f(d, 2), ('+' if d > 0 else '') + f(100 * d / was if was else math.nan, 0) + ' %', f'{shared[worst]} ({"+" if change[worst] > 0 else ""}{f(change[worst], 2)})']))
        if d < -max(1.0, 2 * noise) and name not in ('baja', 'escala_75'): todo.append((-d, f'`{name}` ahorra {f(-d)} ms de GPU de media ({f(-100 * d / was, 0)} %): primer sitio donde optimizar, más en «{shared[worst]}».'))
    out += table(['cambio', 'GPU ms', '%', 'donde más'], [b for _, b in sorted(body, key=lambda x: x[0])])


def report(s, before=None):
    out, todo = [f"# Rendimiento: {os.path.basename(os.path.normpath(s.folder))}", ''] + about(s), []
    data = s.play
    if not data: return out + ['No hay ningún fotograma medido.', '']
    if s.tour: tour(s, out, todo)
    else:
        whole = [number(r['frame']) for r in s.frames if number(r['frame']) > 0]
        time = sum(whole) / 1000.0
        out += ['## Cómo va', '']
        low = sorted(whole)[-max(len(whole) // 100, 1):]
        hz = s.about.get('screen_hz') or 60
        out += [f'- {f(time / 60)} minutos, {len(whole)} fotogramas: **{f(1000 / statistics.fmean(whole), 0)} FPS de media**, 1 % peor {f(1000 / statistics.fmean(low), 0)} FPS',
                f'- Fotograma: mediana {f(share(whole, .5))} ms, 95 % por debajo de {f(share(whole, .95))} ms, 99 % por debajo de {f(share(whole, .99))} ms',
                f'- Por debajo de 60 FPS el {f(100 * sum(w for w in whole if w > 17.5) / sum(whole), 0)} % del tiempo; de 30 FPS, el {f(100 * sum(w for w in whole if w > 34) / sum(whole), 0)} %', '']
        who = collections.Counter()
        for r in data: who[limit(r)] += number(r['frame']) * number(r['frames'])
        total = sum(who.values()) or 1.0
        names = {'gpu': 'la GPU va al límite', 'cpu': 'la CPU va al límite', 'pantalla': f'sobra tiempo: espera a la pantalla ({hz} Hz)', 'reparto': 'repartido o esperando al controlador'}
        out += ['**Quién manda:** ' + '; '.join(f'{names[k]} el {f(100 * v / total, 0)} %' for k, v in who.most_common()) + '.', '']
        if who['pantalla'] > 0.5 * total: out += ['Con sincronización vertical la tarjeta baja su frecuencia cuando le sobra tiempo, y sus milisegundos parecen más de los que serían a tope: para comparar costes, usar el recorrido (`--bench`).', '']
        elif who['cpu'] > who['gpu']: todo.append((1e9, 'Manda la CPU: bajar resolución o efectos no ayudará; mirar la tabla de CPU.'))
        elif who['gpu'] > 0.3 * total: todo.append((1e9, 'Manda la GPU: empezar por la fila de arriba de su tabla.'))
    gpu, work = s.gpu(), mean(data, 'frame') - mean(data, 'swap')
    out += ['## GPU, por fases', '', f'{f(gpu)} ms de media' + (' (calidad alta).' if s.tour else '.'), '']
    body = []
    for ms, c in parts(data, GPU):
        if ms < 0.02: continue
        peak = share([number(r[c]) for r in data], .95)
        body.append([GPU[c][0], f(ms, 2), f(100 * ms / gpu if gpu else math.nan, 0) + ' %', f(peak, 2), GPU[c][1]])
        if ms > 0.18 * gpu and ms > 1.0: todo.append((ms, f'**{GPU[c][0]}**: {f(ms)} ms, el {f(100 * ms / gpu, 0)} % de la GPU. {GPU[c][1][:1].upper() + GPU[c][1][1:]}.'))
    out += table(['fase', 'ms', '%', '95 %', 'qué la baja'], body)
    out += ['## CPU, por partes', '', f'{f(work)} ms de trabajo de media (sin la espera a la pantalla, {f(mean(data, "swap"))} ms).', '']
    body = []
    for ms, c in parts(data, CPU):
        body.append([CPU[c][0], f(ms, 2), f(100 * ms / work if work else math.nan, 0) + ' %', f(share([number(r[c]) for r in data], .95), 2), CPU[c][1]])
        if ms > 4.0 and work > 1.1 * gpu: todo.append((ms, f'**CPU, {CPU[c][0]}**: {f(ms)} ms. {CPU[c][1][:1].upper() + CPU[c][1][1:]}.'))
    out += table(['parte', 'ms', '%', '95 %', 'qué es'], body)
    if gpu >= 0.9 * work: out += ['Con la GPU al límite el controlador hace esperar a la CPU dentro de «enviar a la GPU»: esos ms no son trabajo suyo.', '']
    out += [f"De «enviar a la GPU»: descartar lo que no se ve {f(mean(data, 'cpu_cull'), 2)} ms, sombras {f(mean(data, 'cpu_shadow'), 2)} ms, objetos {f(mean(data, 'cpu_objects'), 2)} ms. "
            f"Llamadas {f(mean(data, 'calls'), 0)} (sombras {f(mean(data, 'calls_shadow'), 0)}); {f(mean(data, 'ktris') / 1000, 2)} M de triángulos (sombras {f(mean(data, 'ktris_shadow') / 1000, 2)}, escena {f(mean(data, 'ktris_scene') / 1000, 2)}, hierba {f(mean(data, 'ktris_grass') / 1000, 2)}); sube {f(mean(data, 'upload_kb'), 0)} KB por fotograma.", '']
    if not s.tour:
        by = collections.defaultdict(list)
        for r in data: by[r['place']].append(r)
        body = []
        for place, rs in by.items():
            n = sum(number(r['frames']) for r in rs)
            if n < 30: continue
            top = parts(rs, GPU)[:2]
            worst = max(rs, key=lambda r: number(r['p50']))
            body.append((mean(rs, 'frame'), [place, f(n * mean(rs, 'frame') / 1000, 0), f(1000 / mean(rs, 'frame'), 0), f(s.gpu(rs)), f(mean(rs, 'frame') - mean(rs, 'swap')), ', '.join(f'{GPU[c][0]} {f(ms)}' for ms, c in top),
                         f"{f(number(worst['x']), 0)}; {f(number(worst['y']), 0)} mirando a {f(number(worst['yaw']) % 360, 0)}°, {f(number(worst['hour']))} h"]))
        out += ['## Por sitios, de peor a mejor', ''] + table(['zona', 's', 'FPS', 'GPU ms', 'CPU ms', 'lo más caro', 'su peor segundo (plano)'], [b for _, b in sorted(body, key=lambda x: -x[0])])
        by = collections.defaultdict(list)
        for r in data: by['noche' if number(r['hour']) >= 20.5 or number(r['hour']) < 6 else 'tarde' if number(r['hour']) >= 16 else 'día'].append(r)
        if len(by) > 1: out += ['## Por horas', ''] + table(['', 'FPS', 'GPU ms', 'sombras de faroles', 'niebla'], [[k, f(1000 / mean(v, 'frame'), 0), f(s.gpu(v)), f(mean(v, 'gpu_lamp_shadow'), 2), f(mean(v, 'gpu_air_fill') + mean(v, 'gpu_air'), 2)] for k, v in by.items()])
        slow = [r for r in s.slow if 'mark' not in r['causes'] and r['place'] not in ('menu', 'arrival')]
        minutes = max(sum(number(r['frame']) * number(r['frames']) for r in data) / 60000.0, 1e-6)
        out += ['## Tirones', '', f'{len(slow)} fotogramas mucho más largos que los de alrededor ({f(len(slow) / minutes)} por minuto).', '']
        by = collections.defaultdict(list)
        for r in slow: by[causes(r)].append(number(r['frame']) - number(r['usual']))
        if by:
            ranked = sorted(by.items(), key=lambda kv: -sum(kv[1]))
            out += table(['causa', 'veces', 'peor (ms de más)', 'suma (ms)'], [[CAUSES.get(k, k), len(v), f(max(v), 0), f(sum(v), 0)] for k, v in ranked])
            out += ['Los peores:', ''] + [f"- {f(number(r['t']), 0)} s, {r['place']}: {f(number(r['frame']), 0)} ms en vez de {f(number(r['usual']), 0)}; {CAUSES.get(causes(r), causes(r))} (CPU: juego {f(number(r['cpu_update']))}, escena {f(number(r['cpu_prepare']))}, envío {f(number(r['cpu_render']))}, interfaz {f(number(r['cpu_interface']))}; espera {f(number(r['swap']))}; GPU {f(number(r['gpu']))})"
                                            for r in sorted(slow, key=lambda r: number(r['usual']) - number(r['frame']))[:8]] + ['']
            if len(slow) / minutes > 2: todo.append((20, f'Tirones: {f(len(slow) / minutes)} por minuto; la causa que más pesa es «{CAUSES.get(ranked[0][0], ranked[0][0])}».'))
        marks = [e for e in s.events if e['what'] == 'mark']
        if marks: out += ['## Lo que marcaste con F9', ''] + [f"- {f(number(e['t']), 0)} s: `{e['detail']}`" + next((f", {r['place']}: {f(number(r['fps']), 0)} FPS, GPU {f(number(r['gpu']))} ms" for r in reversed(s.seconds) if number(r['t']) <= number(e['t'])), '') for e in marks] + ['']
    ram, video = [number(r['ram_mb']) for r in data], [number(r['vram_mb']) for r in data]
    line = f'Memoria del juego: de {f(ram[0], 0)} a {f(ram[-1], 0)} MB.'
    if any(math.isfinite(v) for v in video):
        most, size = max(v for v in video if math.isfinite(v)), s.about.get('vram_mb') or 0
        line += f' De la tarjeta (con los demás programas): hasta {f(most, 0)} de {size or "?"} MB.'
        gone = [number(r['vram_evicted']) for r in data if math.isfinite(number(r['vram_evicted']))]
        if size and most > 0.92 * size: todo.append((50, f'La memoria de la tarjeta se llena ({f(most, 0)} de {size} MB): de ahí pueden venir tirones; texturas más pequeñas o menos mapas de sombra.'))
        elif gone and gone[-1] > gone[0]: line += f' El controlador sacó cosas de ella {f(gone[-1] - gone[0], 0)} veces.'
    if len(ram) > 300 and ram[-1] > 1.3 * ram[60]: todo.append((30, f'La memoria del juego crece ({f(ram[60], 0)} → {f(ram[-1], 0)} MB): puede haber una fuga.'))
    out += ['## Memoria', '', line, '']
    if before:
        old = before.play
        body = [['fotograma', f(mean(old, 'frame'), 2), f(mean(data, 'frame'), 2)], ['GPU', f(before.gpu(), 2), f(gpu, 2)], ['CPU (trabajo)', f(mean(old, 'frame') - mean(old, 'swap'), 2), f(work, 2)]]
        for c, (name, _) in list(GPU.items()) + list(CPU.items()):
            a, b = mean(old, c), mean(data, c)
            if math.isfinite(a) and math.isfinite(b) and abs(a - b) > 0.1: body.append([('CPU ' if c in CPU else '') + name, f(a, 2), f(b, 2)])
        out += [f'## Frente a {os.path.basename(os.path.normpath(before.folder))}', '']
        if not (s.tour and before.tour): out += ['(Dos partidas no pasan por los mismos sitios: para comparar de verdad, dos recorridos.)', '']
        out += table(['ms', 'antes', 'ahora'], body)
    out += ['## Por dónde empezar', ''] + ([f'{i + 1}. {t}' for i, (_, t) in enumerate(sorted(todo, key=lambda x: -x[0])[:8])] or ['Nada destaca: va sobrado.']) + ['']
    return out


def newest():
    base = os.path.join(os.environ['APPDATA'], 'GB') if os.environ.get('APPDATA') else os.path.join(os.environ.get('XDG_DATA_HOME') or os.path.expanduser('~/.local/share'), 'GB')
    base = os.path.join(base, 'incremental', 'telemetry')
    found = [os.path.join(base, d) for d in os.listdir(base) if os.path.exists(os.path.join(base, d, 'session.json'))] if os.path.isdir(base) else []
    if not found: sys.exit(f'No hay ninguna sesión en {base}: activa «Medir rendimiento» en Opciones > Gráficos, o arranca el juego con --bench')
    return max(found, key=os.path.getmtime)


def main():
    if hasattr(sys.stdout, 'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('folders', nargs='*')
    p.add_argument('--compare', metavar='ANTES')
    p.add_argument('--zip', action='store_true')
    a = p.parse_args()
    before = Session(a.compare) if a.compare else None
    for folder in a.folders or [newest()]:
        text = '\n'.join(report(Session(folder), before))
        with open(os.path.join(folder, 'informe.md'), 'w', encoding='utf-8') as out: out.write(text)
        print(text)
        if a.zip:
            name = os.path.normpath(folder) + '.zip'
            with zipfile.ZipFile(name, 'w', zipfile.ZIP_DEFLATED) as z:
                for one in sorted(os.listdir(folder)): z.write(os.path.join(folder, one), os.path.basename(os.path.normpath(folder)) + '/' + one)
            print('Para enviar:', name)


if __name__ == '__main__': main()
