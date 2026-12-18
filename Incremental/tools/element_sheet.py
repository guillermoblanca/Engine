# Validation captures of La isla que se hace sola (diseno-elementos.md 1.10): each element alone (Incremental --element=<id>), then one
# contact sheet with their names, to look at them all at once.
#   python -I Incremental/tools/element_sheet.py <Incremental.exe> <out dir> [id,id,...] [--emerged=N] [--time=s]
import json, os, subprocess, sys
from PIL import Image, ImageDraw, ImageFont

exe, out = sys.argv[1], sys.argv[2]
extra = [a for a in sys.argv[3:] if a.startswith('--')]
ids_arg = [a for a in sys.argv[3:] if not a.startswith('--')]
here = os.path.dirname(os.path.abspath(__file__))
content = os.path.join(here, '..', '..', 'assets', 'data', 'incremental')
elements = json.load(open(os.path.join(content, 'elements.json'), encoding='utf-8'))['elements']
ids = ids_arg[0].split(',') if ids_arg else list(elements)
os.makedirs(out, exist_ok=True)

shots = []
for i in ids:
    path = os.path.join(out, 'el_' + i + '.png')
    subprocess.run([exe, '--hidden', '--frames=40', '--size=800x600', '--element=' + i, '--screenshot=' + path] + extra,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    if os.path.exists(path):
        shots.append((i, path))
    else:
        print('no capture for', i)

cols = 4
w, h = 400, 300
rows = (len(shots) + cols - 1) // cols
sheet = Image.new('RGB', (cols * w, rows * (h + 24)), (32, 36, 40))
draw = ImageDraw.Draw(sheet)
try:
    font = ImageFont.truetype(os.path.join(content, 'fonts', 'Roboto-Medium.ttf'), 16)
except OSError:
    font = ImageFont.load_default()
for n, (i, path) in enumerate(shots):
    x, y = (n % cols) * w, (n // cols) * (h + 24)
    sheet.paste(Image.open(path).convert('RGB').resize((w, h)), (x, y + 24))
    e = elements.get(i, {})
    draw.text((x + 6, y + 3), i + '  (' + e.get('kind', '?') + ')', fill=(247, 243, 232), font=font)
sheet_path = os.path.join(out, 'sheet.png')
sheet.save(sheet_path)
print(sheet_path, len(shots), 'elements')
