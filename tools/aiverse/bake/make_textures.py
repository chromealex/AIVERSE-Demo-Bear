# Converts the original three.js textures (webp, at 4f903fe) into the engine's formats (JPEG / PNG, glTF orientation).
import sys, os
from PIL import Image, ImageOps
import numpy as np
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
def load(n): return Image.open(os.path.join(src, n + '.webp'))
def mirror2(im):  # MirroredRepeatWrapping -> a seamless REPEAT tile
    w, h = im.size; big = Image.new(im.mode, (w * 2, h * 2))
    big.paste(im, (0, 0)); big.paste(ImageOps.mirror(im), (w, 0)); big.paste(ImageOps.flip(im), (0, h)); big.paste(ImageOps.flip(ImageOps.mirror(im)), (w, h))
    return big.resize((1024, 1024), Image.LANCZOS)
def rgba(im, path):  # 256-colour palette with the alpha mask: a quarter of the size, the cut-out stays exact
    im.quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE).save(path, optimize=True)
bark = load('bark'); bark.convert('RGB').resize((1024, 1024), Image.LANCZOS).save(os.path.join(out, 'bark.jpg'), quality=84)
moss = load('moss'); mirror2(moss.convert('RGB').resize((627, 627), Image.LANCZOS)).save(os.path.join(out, 'moss.jpg'), quality=84)
velvet = load('velvet'); mirror2(velvet.convert('RGB').resize((627, 627), Image.LANCZOS)).save(os.path.join(out, 'velvet.jpg'), quality=84)
wood = load('wood').convert('RGB'); w, h = wood.size
# forest.js tile(): quadrant `offset` sampled with a mirrored fract -> each quadrant mirrored is seamless. Image rows: three.js flipY.
for name, (ox, oy) in {'stone': (.5, .5), 'soil': (0, 0)}.items():
    q = wood.crop((int(ox * w), int((1 - oy - .5) * h), int((ox + .5) * w), int((1 - oy) * h)))
    mirror2(q).save(os.path.join(out, name + '.jpg'), quality=84)
fol = np.asarray(load('foliage').convert('RGB')).astype(np.float32)
a = (fol.max(axis=2) >= .114 * 255).astype(np.uint8) * 255
rgba(Image.fromarray(np.dstack([fol.astype(np.uint8), a]), 'RGBA').resize((1024, 1024), Image.LANCZOS), os.path.join(out, 'needles.png'))
rgba(load('botany').convert('RGBA').resize((1024, 1024), Image.LANCZOS), os.path.join(out, 'botany.png'))
for n in ('carpet', 'riverbed'): load(n).convert('RGB').resize((1024, 1024), Image.LANCZOS).save(os.path.join(out, n + '.jpg'), quality=84)
