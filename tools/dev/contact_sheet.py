"""Contact sheet of a scripted run's screenshots (tools/dev/scripted_run.ps1):
contact_sheet.py <run dir> [cols] -> <run dir>/sheet.png, frame numbers drawn. Needs Pillow."""
import glob, os, re, sys
from PIL import Image, ImageDraw
base = sys.argv[1]
cols = int(sys.argv[2]) if len(sys.argv) > 2 else 4
fs = sorted([f for f in glob.glob(os.path.join(base, 'build', 'shots', 'frame_*.png')) if 'alpha' not in f],
            key=lambda f: (int(re.search(r'frame_(\d+)', f).group(1)), re.search(r'frame_\d+(_s\d+)?', f).group(1) is None,
                           os.path.basename(f)))  # sub-frames (frame_N_sJ, MGTT_SHOT_SUB) before frame N
W, H = 320, 240
rows = max(1, (len(fs) + cols - 1) // cols)
s = Image.new('RGB', (W * cols, H * rows))
d = ImageDraw.Draw(s)
for i, f in enumerate(fs):
    x, y = (i % cols) * W, (i // cols) * H
    s.paste(Image.open(f).convert('RGB').resize((W, H)), (x, y))
    label = re.search(r'frame_(\d+(?:_s\d+)?)', f).group(1)
    d.rectangle([x, y, x + 8 + 6 * len(label), y + 14], fill=(0, 0, 0))
    d.text((x + 2, y + 1), label, fill=(255, 255, 0))
s.save(os.path.join(base, 'sheet.png'))
print(os.path.join(base, 'sheet.png'), len(fs))
