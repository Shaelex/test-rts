"""Build the stylized infantry GLBs, camo texture and palette data. Requires Pillow."""
from collections import defaultdict
import io
import json
import math
from pathlib import Path
import random
import struct

from PIL import Image, ImageDraw, ImageFilter

OUTPUT = Path(__file__).resolve().parents[1] / 'ArtSource' / 'Infantry'
PALETTES = {
    'PL': {'Uniform': '#92966A', 'Equipment': '#686F46'},
    'RU': {'Uniform': '#6E887E', 'Equipment': '#56655A'},
    'CN': {'Uniform': '#AD9974', 'Equipment': '#7E6651'},
}
ROLES = ['Rifleman', 'Sniper', 'Medic', 'Supply']
SLOTS = ['Uniform', 'Equipment', 'Details']
ACCENTS = {'Rifleman': '#B69D58', 'Sniper': '#74ADB2', 'Medic': '#C55649', 'Supply': '#D49A52'}


def linear(value):
    value /= 255
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def rgb(color):
    return tuple(linear(int(color[i:i + 2], 16)) for i in (1, 3, 5))


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def scale(a, n):
    return tuple(n * x for x in a)


def cross(a, b):
    x, y, z = a
    u, v, w = b
    return y*w - z*v, z*u - x*w, x*v - y*u


def unit(a):
    return scale(a, 1 / math.sqrt(sum(x*x for x in a)))


def lerp(a, b, t):
    return add(a, scale(sub(b, a), t))


def camo():
    rng = random.Random(64)
    size = 256
    image = Image.new('L', (size, size), 238)
    draw = ImageDraw.Draw(image)
    for count, low, high, shade in [(30, 18, 40, 199), (27, 8, 24, 148), (34, 3, 11, 222)]:
        for _ in range(count):
            x, y = [rng.randrange(size) for _ in range(2)]
            radius = rng.uniform(low, high)
            shape = []
            for side in range(10):
                angle = math.tau * side / 10
                extent = radius * rng.uniform(.55, 1.2)
                shape.append((math.cos(angle)*extent, math.sin(angle)*extent*.64))
            for u in (-size, 0, size):
                for v in (-size, 0, size):
                    draw.polygon([(x+u+dx, y+v+dy) for dx, dy in shape], fill=shade)
    return image.filter(ImageFilter.BoxBlur(.55)).convert('RGB')


class Model:
    def __init__(self):
        self.faces = defaultdict(list)

    def polygon(self, slot, color, vertices, uv):
        normal = unit(cross(sub(vertices[1], vertices[0]), sub(vertices[2], vertices[0])))
        for i in range(1, len(vertices) - 1):
            self.faces[slot].append([(vertices[j], normal, uv[j], color) for j in (0, i, i+1)])

    def loft(self, start, end, profile, slot, color, sides=10, square=1, guide=(1, 0, 0)):
        """W/H profiles follow the segment. X is right and -Y is forward in source coordinates."""
        direction = unit(sub(end, start))
        v_axis = unit(cross(direction, guide))
        u_axis = cross(v_axis, direction)
        tint = rgb(color)
        rings = []
        for t, width, depth in profile:
            ring = []
            for s in range(sides):
                angle = math.tau * (s + .5) / sides
                u, v = math.cos(angle), math.sin(angle)
                u = math.copysign(abs(u)**square, u) * width
                v = math.copysign(abs(v)**square, v) * depth
                ring.append(add(lerp(start, end, t), add(scale(u_axis, u), scale(v_axis, v))))
            rings.append(ring)
        span = sum(profile[0][1:] + profile[-1][1:]) * 2.2
        offset = (abs(start[0]*2.83 + start[1]*1.57 + start[2]*.73) % 1)
        for k, (bottom, top) in enumerate(zip(rings, rings[1:])):
            for i in range(sides):
                j = (i+1) % sides
                u0, u1 = [offset + index / sides * span / .44 for index in (i, i+1)]
                v0, v1 = [ring[i][2] / .46 + offset for ring in (bottom, top)]
                self.polygon(slot, tint, [bottom[i], bottom[j], top[j], top[i]],
                             [(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
        for ring in (rings[0][::-1], rings[-1]):
            self.polygon(slot, tint, ring, [(x/.44 + .53*z, y/.46+.71*z) for x, y, z in ring])

    def piece(self, center, size, color, slot='Details', bevel=.18):
        x, y, z = center
        w, d, h = [n / 2 for n in size]
        self.loft((x, y, z-h), (x, y, z+h),
                  [(0, w*(1-bevel), d*(1-bevel)), (bevel, w, d),
                   (1-bevel, w, d), (1, w*(1-bevel), d*(1-bevel))],
                  slot, color, sides=8, square=.19)

    def band(self, start, end, width, depth, color, slot='Details', guide=(1, 0, 0)):
        self.loft(start, end, [(0, width, depth), (1, width, depth)], slot, color, sides=8,
                  square=.4, guide=guide)


def soldier(role):
    m = Model()
    piece, loft, band = m.piece, m.loft, m.band
    uniform, gear = 'Uniform', 'Equipment'
    dark, strap, sole, metal = '#353B36', '#474A40', '#252B2A', '#323B40'
    skin, shadow = '#C88F6E', '#9A6252'
    accent = ACCENTS[role]

    # Loose-cut trousers, knee protection and split boot soles.
    loft((0, .02, .87), (0, .02, 1.10), [(0, .173, .112), (.55, .192, .125), (1, .171, .115)],
         uniform, '#DFE3D8', square=.55)
    for hip, knee, ankle in [
        ((-.115, .015, .99), (-.18, -.11, .56), (-.195, -.09, .18)),
        ((.116, .03, .985), (.18, .107, .55), (.222, .20, .176)),
    ]:
        loft(knee, hip, [(0, .078, .074), (.35, .097, .087), (.76, .102, .102), (1, .098, .103)],
             uniform, '#ECEEE4', square=.64)
        loft(ankle, knee, [(0, .064, .06), (.28, .072, .071), (.72, .086, .083), (1, .079, .078)],
             uniform, '#DCE0D5', square=.57)
        x, y, z = knee
        piece((x, y-.077, z), (.135, .058, .15), '#838B76', gear)
        piece((x, y-.103, z+.012), (.087, .016, .076), strap)
        x, y, z = lerp(knee, hip, .57)
        sign = -1 if x < 0 else 1
        piece((x+.073*sign, y, z), (.079, .127, .155), '#E0E2D9', uniform)
        piece((x+.11*sign, y, z+.048), (.017, .114, .026), '#AFB9A6', uniform)
        x, y, _ = ankle
        piece((x, y-.047, .026), (.150, .274, .052), sole)
        piece((x, y-.055, .074), (.142, .254, .081), '#3E413B')
        piece((x, y-.005, .136), (.127, .156, .155), dark)
        piece((x, y-.146, .073), (.119, .061, .044), '#50534A')
        for z in (.141, .168):
            piece((x, y-.078, z), (.068, .013, .013), '#5C5D4D')

    # Tunic, carrier, webbing and pockets.
    loft((0, .021, .99), (0, .007, 1.487),
         [(0, .167, .118), (.18, .172, .122), (.55, .205, .118), (.83, .223, .108), (1, .137, .076)],
         uniform, '#EBEDE6', square=.55)
    loft((0, .008, 1.03), (0, .008, 1.442),
         [(0, .153, .134), (.23, .169, .157), (.78, .192, .154), (1, .168, .106)],
         gear, '#D1D7C8', square=.34)
    piece((0, -.145, 1.278), (.288, .071, .268), '#DFE1D4', gear)
    band((0, .012, .978), (0, .012, 1.021), .174, .128, strap)
    piece((.016, -.12, 1.00), (.072, .023, .044), '#64675B')
    for x in (-.123, 0, .123):
        piece((x, -.184, 1.131), (.106, .076, .136), '#CCD3C6', gear)
        piece((x, -.216, 1.174), (.094, .02, .048), '#F0F0E9', gear)
        piece((x, -.229, 1.153), (.024, .014, .062), strap)
    for x in (-.104, .104):
        band((x, -.112, 1.329), (x, -.045, 1.463), .037, .017, strap)
        band((x, -.033, 1.463), (x, .102, 1.387), .034, .016, strap)
    piece((0, -.181, 1.354), (.115, .022, .051), '#434A43')
    piece((0, -.195, 1.354), (.086, .011, .018), accent)

    # Face, balaclava edge, covered helmet, rail and goggles.
    loft((0, -.004, 1.429), (0, -.012, 1.57),
         [(0, .095, .081), (.34, .087, .085), (.8, .068, .068), (1, .063, .064)],
         uniform, '#B5BFAB')
    loft((0, -.023, 1.507), (0, -.011, 1.755),
         [(0, .052, .061), (.20, .081, .085), (.48, .091, .09), (.85, .087, .081), (1, .059, .054)],
         'Details', skin, sides=10, square=.84)
    for side in (-1, 1):
        piece((side*.084, -.021, 1.605), (.031, .048, .074), shadow)
        band((side*.078, -.035, 1.528), (side*.108, -.004, 1.656), .012, .014, strap)
        piece((side*.039, -.099, 1.630), (.045, .023, .024), '#564740')
    piece((0, -.11, 1.605), (.033, .04, .048), '#D09979')
    piece((0, -.096, 1.548), (.071, .035, .031), '#82685A')
    loft((0, .005, 1.655), (0, .012, 1.846),
         [(0, .114, .11), (.19, .127, .118), (.49, .119, .111), (.78, .092, .089), (1, .049, .05)],
         uniform, '#F1F1E9', sides=12, square=.76)
    band((0, .004, 1.652), (0, .004, 1.678), .119, .113, strap)
    piece((0, -.109, 1.723), (.173, .037, .055), dark)
    for x in (-.042, .042):
        piece((x, -.132, 1.728), (.067, .015, .032), '#5C7979')
    for x in (-.116, .116):
        piece((x, .019, 1.69), (.025, .107, .028), '#5E6557')
    piece((0, .095, 1.768), (.071, .024, .034), accent)

    # Role-specific carried equipment stays inside each silhouette.
    if role == 'Sniper':
        piece((0, .139, 1.469), (.351, .128, .18), '#D0DBCB', uniform)
        for i, x in enumerate((-.179, -.087, 0, .087, .179)):
            piece((x, .185, 1.42-.038*(i % 3)), (.084, .088, .24), '#AEBEAD', uniform)
        piece((-.17, .197, 1.19), (.106, .108, .22), '#AAB7A6', gear)
    else:
        width, depth, height, center = {
            'Rifleman': (.31, .178, .36, 1.292),
            'Medic': (.382, .235, .412, 1.30),
            'Supply': (.44, .31, .48, 1.31),
        }[role]
        back = .115 + depth / 2
        piece((0, back, center), (width, depth, height), '#D9DBCD', gear)
        piece((0, back, center+height*.31), (width*1.04, depth*1.04, height*.32), '#E8E7DB', gear)
        for x in (-.31*width, .31*width):
            piece((x, back+depth*.5, center), (.038, .013, height*.89), strap)
            piece((x, back+depth*.54, center+.05), (.049, .02, .03), '#92917A')
        piece((0, back+depth*.45, center-.08), (width*.66, .067, height*.33), '#ECECE0', gear)

        if role == 'Medic':
            piece((0, back+depth*.55, center+.012), (.145, .036, .153), '#E9DEBD')
            piece((0, back+depth*.64, center+.012), (.029, .012, .105), accent)
            piece((0, back+depth*.65, center+.012), (.103, .012, .029), accent)
            piece((-.21, back, 1.18), (.10, .145, .192), accent)
            piece((-.263, back, 1.18), (.012, .073, .027), '#E9DEBD')
        if role == 'Supply':
            for x in (-.174, .174):
                piece((x, .235, 1.095), (.081, .263, .07), '#707260')
            piece((0, .328, 1.55), (.335, .159, .167), '#626952')
            for x in (-.105, .105):
                piece((x, .412, 1.55), (.032, .027, .159), strap)
            piece((0, .446, 1.269), (.188, .038, .121), accent)
            for x in (-.052, .052):
                piece((x, .469, 1.269), (.037, .013, .067), '#5F4F39')

    # Arms around props or cargo. Equipment shapes are stylized game silhouettes.
    left_hand, right_hand = {
        'Rifleman': ((-.203, -.41, 1.301), (.148, -.302, 1.224)),
        'Sniper': ((-.235, -.432, 1.364), (.106, -.313, 1.281)),
        'Medic': ((-.157, -.334, 1.172), (.147, -.327, 1.183)),
        'Supply': ((-.249, -.302, 1.066), (.249, -.302, 1.066)),
    }[role]
    for side, hand in [(-1, left_hand), (1, right_hand)]:
        shoulder = (side*.192, -.003, 1.417)
        elbow = (side*(.29 if role == 'Supply' else .281), -.068, 1.177)
        loft(elbow, shoulder, [(0, .068, .067), (.38, .08, .076), (.78, .1, .091), (1, .079, .08)],
             uniform, '#E8EBE1', square=.68)
        cuff = lerp(elbow, hand, .81)
        loft(cuff, elbow, [(0, .048, .046), (.23, .054, .05), (.64, .069, .067), (1, .069, .065)],
             uniform, '#E1E6DB', square=.66)
        band(lerp(elbow, hand, .72), cuff, .052, .051, strap)
        band(cuff, lerp(cuff, hand, 1.32), .048, .044, '#4D5046')
        piece((shoulder[0]+side*.064, -.061, 1.389), (.057, .093, .074), '#D0D5C7', gear)
        piece((shoulder[0]+side*.091, -.065, 1.39), (.015, .063, .038), accent)

    if role in ('Rifleman', 'Sniper'):
        start = (.236, -.112, 1.353 if role == 'Sniper' else 1.285)
        end = (-.57 if role == 'Sniper' else -.41, -.537, 1.447 if role == 'Sniper' else 1.343)
        offset = (0, 0, .042)
        def prop(a, b, w, d, color, z=0):
            lift = (0, 0, z)
            band(add(lerp(start, end, a), lift), add(lerp(start, end, b), lift),
                 w, d, color, guide=(0, 0, 1))
        prop(0, .24, .056, .04, '#616555')
        prop(.22, .58, .049, .042, metal)
        prop(.53, .78 if role == 'Rifleman' else .68, .033, .034, '#62685C')
        prop(.64, 1, .017, .017, metal)
        prop(.958, 1, .023, .022, '#464D4D')
        prop(.33, .45, .05, .033, '#414945', -.065)
        if role == 'Sniper':
            prop(.27, .58, .027, .027, '#242D30', .081)
            prop(.51, .625, .037, .038, '#474F52', .081)
            prop(.24, .32, .032, .032, '#525D60', .081)
            pos = add(lerp(start, end, .626), (0, 0, .081))
            band(pos, add(pos, scale(unit(sub(end, start)), .004)), .027, .026, '#77AFBA', guide=(0, 0, 1))
            for a in (.32, .49):
                prop(a, a+.035, .065, .018, '#373F40', .035)
        else:
            prop(.31, .47, .018, .029, '#515956', offset[2])
    if role == 'Medic':
        piece((0, -.319, 1.166), (.35, .188, .193), '#DFD9BE')
        piece((0, -.329, 1.25), (.365, .205, .062), '#BBB395')
        piece((0, -.417, 1.153), (.027, .018, .099), accent)
        piece((0, -.419, 1.153), (.099, .018, .026), accent)
        piece((0, -.332, 1.284), (.128, .046, .022), strap)
    if role == 'Supply':
        piece((0, -.311, 1.057), (.495, .249, .219), '#8A7454')
        piece((0, -.314, 1.154), (.515, .268, .067), '#A58961')
        for x in (-.194, .194):
            piece((x, -.442, 1.066), (.049, .02, .218), '#525344')
        piece((0, -.442, 1.087), (.161, .017, .063), accent)
        for x in (-.041, 0, .041):
            piece((x, -.453, 1.087), (.015, .01, .037), '#625037')
    return m


def glb(role, model, texture):
    data = bytearray()
    views, accessors = [], []

    def store(raw, target=None):
        data.extend(b'\0' * (-len(data) % 4))
        index = len(views)
        view = dict(buffer=0, byteOffset=len(data), byteLength=len(raw))
        if target:
            view['target'] = target
        views.append(view)
        data.extend(raw)
        return index

    def attribute(values, kind, bounds=False):
        columns = list(zip(*values))
        raw = struct.pack(f'<{len(columns) * len(values)}f', *(n for row in values for n in row))
        accessor = dict(bufferView=store(raw, 34962), componentType=5126, count=len(values), type=kind)
        if bounds:
            accessor.update(min=[min(c) for c in columns], max=[max(c) for c in columns])
        accessors.append(accessor)
        return len(accessors) - 1

    primitives = []
    for index, slot in enumerate(SLOTS):
        p, n, uv, c = zip(*(v for face in model.faces[slot] for v in face))
        p = [(x, z, -y) for x, y, z in p]
        n = [(x, z, -y) for x, y, z in n]
        attrs = dict(POSITION=attribute(p, 'VEC3', True), NORMAL=attribute(n, 'VEC3'),
                     TEXCOORD_0=attribute(uv, 'VEC2'), COLOR_0=attribute(c, 'VEC3'))
        primitives.append(dict(attributes=attrs, material=index))

    stream = io.BytesIO()
    texture.save(stream, format='PNG')
    image = store(stream.getvalue())
    materials = []
    for index, slot in enumerate(SLOTS):
        factor = rgb(PALETTES['PL'][slot]) if slot in PALETTES['PL'] else (1, 1, 1)
        pbr = dict(baseColorFactor=[*factor, 1], metallicFactor=0, roughnessFactor=.84)
        if slot == 'Uniform':
            pbr['baseColorTexture'] = dict(index=0)
        materials.append(dict(name=slot, pbrMetallicRoughness=pbr))
    doc = dict(asset=dict(version='2.0', generator='RTS Infantry'), scene=0,
               scenes=[dict(nodes=[0])], nodes=[dict(name=role, mesh=0)],
               meshes=[dict(name=role, primitives=primitives)], materials=materials,
               buffers=[dict(byteLength=len(data))], bufferViews=views, accessors=accessors,
               textures=[dict(source=0)], images=[dict(bufferView=image, mimeType='image/png')])
    encoded = json.dumps(doc, separators=(',', ':')).encode()
    encoded += b' ' * (-len(encoded) % 4)
    data.extend(b'\0' * (-len(data) % 4))
    return (struct.pack('<III', 0x46546C67, 2, 28+len(encoded)+len(data)) +
            struct.pack('<I4s', len(encoded), b'JSON') + encoded +
            struct.pack('<I4s', len(data), b'BIN\0') + data)


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    texture = camo()
    texture.save(OUTPUT / 'Camo.png')
    (OUTPUT / 'Palettes.json').write_text(json.dumps(PALETTES, indent=2) + '\n', encoding='utf-8')
    for role in ROLES:
        model = soldier(role)
        (OUTPUT / f'SM_Infantry_{role}.glb').write_bytes(glb(role, model, texture))
        print(role, sum(map(len, model.faces.values())), 'triangles')


if __name__ == '__main__':
    main()
