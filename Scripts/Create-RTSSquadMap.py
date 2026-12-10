"""Creates /Game/Maps/SQUAD_3VS4: a war-torn town with a park in the middle.

Run it in the editor:  UnrealEditor-Cmd Test.uproject -run=pythonscript -script=<this file>
Outside Unreal it only plans the map and checks the layout:
    python3 Scripts/Create-RTSSquadMap.py [preview.svg]
"""
import math
import random
import sys
from pathlib import Path

try:
    import unreal
except ImportError:  # plain Python: plan and preview only
    unreal = None


MAP = "/Game/Maps/SQUAD_3VS4"
ART = "/Game/Art/CityPrototype"
HALF_X = 5300
HALF_Y = 4000

# Colours used only when a material asset is missing. M_Sandbag is new on this map.
FALLBACK_COLORS = {
    "Concrete": (0.32, 0.34, 0.35),
    "Asphalt": (0.055, 0.066, 0.077),
    "Paint": (0.78, 0.76, 0.66),
    "Sandstone": (0.47, 0.34, 0.23),
    "Brick": (0.32, 0.17, 0.12),
    "Roof": (0.18, 0.21, 0.23),
    "Glass": (0.045, 0.115, 0.16),
    "StreetConcrete": (0.30, 0.31, 0.31),
    "Pavers": (0.36, 0.33, 0.30),
    "RoadPaint": (0.75, 0.74, 0.68),
    "Lawn": (0.13, 0.24, 0.07),
    "FlowerLeaf": (0.10, 0.22, 0.06),
    "CharredWood": (0.035, 0.030, 0.028),
    "CastIron": (0.05, 0.05, 0.055),
    "Galvanized": (0.42, 0.44, 0.45),
    "InteriorWood": (0.30, 0.19, 0.10),
    "Backlot": (0.12, 0.13, 0.13),
    "Sandbag": (0.46, 0.40, 0.27),
}

# Streets as (x0, y0, x1, y1). The park fills the middle block.
NS_ROADS = [(-3700, -HALF_Y, -3300, HALF_Y), (-1720, -HALF_Y, -1280, HALF_Y),
            (1280, -HALF_Y, 1720, HALF_Y), (3300, -HALF_Y, 3700, HALF_Y)]
EW_ROADS = [(-HALF_X, -2660, HALF_X, -2300), (-HALF_X, -1420, HALF_X, -980),
            (-HALF_X, 980, HALF_X, 1420), (-HALF_X, 2300, HALF_X, 2660)]
AVENUE = [(-HALF_X, -260, -1280, 260), (1280, -260, HALF_X, 260)]
PARK = (-1200, -900, 1200, 900)

# Buildings the soldiers can enter and grenades can break: name, x, y, length, height, wall, facade side, kind.
MASONRY = [
    ("Piekarnia", -4500, 575, 900, 310, "Brick", -1, "RTSWorkshop"),
    ("Kamienica zachodnia", -2510, 575, 980, 455, "Sandstone", -1, "RTSResidential"),
    ("Apteka", -4500, -575, 860, 340, "Sandstone", 1, "RTSOffice"),
    ("Warsztat", -2510, -575, 940, 310, "Brick", 1, "RTSWorkshop"),
    ("Kamienica wschodnia", 2510, 575, 960, 420, "Sandstone", -1, "RTSResidential"),
    ("Posterunek", 4500, 575, 880, 370, "Brick", -1, "RTSOffice"),
    ("Garaż", 2510, -575, 980, 290, "Brick", 1, "RTSWorkshop"),
    ("Magazyn", 4500, -575, 940, 315, "Brick", 1, "RTSWorkshop"),
    ("Ratusz", -640, 1735, 900, 450, "Sandstone", -1, "RTSOffice"),
    ("Poczta", 640, 1735, 880, 340, "Sandstone", -1, "RTSOffice"),
    ("Szkoła", -640, -1735, 900, 420, "Brick", 1, "RTSOffice"),
    ("Kamienica parkowa", 640, -1735, 860, 455, "Sandstone", 1, "RTSResidential"),
]

# Plain blocks and ruins: name, x, y, length, depth, height, wall, state (intact, scarred, ruin).
BLOCKS = [
    ("Blok A1", -4880, 1860, 640, 600, 430, "Concrete", "scarred"),
    ("Ruina A2", -4120, 1860, 640, 600, 380, "Brick", "ruin"),
    ("Ruina B1", -2510, 1860, 1300, 620, 420, "Sandstone", "ruin"),
    ("Blok D1", 2510, 1860, 1300, 620, 520, "Concrete", "scarred"),
    ("Ruina E1", 4120, 1860, 640, 600, 400, "Brick", "ruin"),
    ("Blok E2", 4880, 1860, 640, 600, 340, "Sandstone", "intact"),
    ("Blok A3", -4500, 3250, 1340, 900, 560, "Concrete", "intact"),
    ("Blok B3", -2510, 3250, 1300, 900, 470, "Brick", "scarred"),
    ("Ruina C3", -640, 3250, 1080, 860, 440, "Sandstone", "ruin"),
    ("Blok C4", 640, 3250, 1080, 860, 600, "Concrete", "intact"),
    ("Blok D3", 2510, 3250, 1300, 900, 500, "Sandstone", "scarred"),
    ("Ruina E3", 4500, 3250, 1340, 900, 450, "Brick", "ruin"),
    ("Ruina A4", -4880, -1860, 640, 600, 390, "Sandstone", "ruin"),
    ("Blok A5", -4120, -1860, 640, 600, 360, "Brick", "intact"),
    ("Blok B4", -2510, -1860, 1300, 620, 500, "Concrete", "scarred"),
    ("Ruina D4", 2510, -1860, 1300, 620, 410, "Brick", "ruin"),
    ("Blok E4", 4120, -1860, 640, 600, 450, "Concrete", "scarred"),
    ("Ruina E5", 4880, -1860, 640, 600, 370, "Sandstone", "ruin"),
    ("Ruina A6", -4500, -3250, 1340, 900, 430, "Brick", "ruin"),
    ("Blok B6", -2510, -3250, 1300, 900, 540, "Concrete", "intact"),
    ("Blok C6", -640, -3250, 1080, 860, 480, "Sandstone", "scarred"),
    ("Ruina C7", 640, -3250, 1080, 860, 420, "Brick", "ruin"),
    ("Blok D6", 2510, -3250, 1300, 900, 580, "Concrete", "intact"),
    ("Blok E6", 4500, -3250, 1340, 900, 460, "Sandstone", "scarred"),
]

# Sandbag walls: x, y, yaw, length. Yaw 90 runs north-south and shields from fire along the avenue.
SANDBAGS = [
    (-4300, -110, 90, 300), (-4120, 110, 90, 300), (-3080, -110, 90, 300), (-2380, 120, 90, 300),
    (-1500, -230, 90, 320), (-1500, 330, 90, 300), (-820, 260, 90, 320), (-700, -360, 90, 320),
    (-360, 740, 0, 300), (-190, 430, 80, 300), (190, -430, 100, 300), (360, -740, 0, 300),
    (700, 360, 90, 320), (820, -260, 90, 320), (1500, 230, 90, 320), (1500, -330, 90, 300),
    (2380, -120, 90, 300), (3080, 110, 90, 300), (4300, 110, 90, 300), (4120, -110, 90, 300),
]
BARRIERS = [(-2720, -140, 62), (2720, 140, 62), (-2500, 1200, 96), (2500, 1200, 84),
            (-2500, -1200, 84), (2500, -1200, 96), (-1500, 1820, 8), (1500, -1820, 8)]
HEDGEHOGS = [(-3500, -120), (-3500, 110), (3500, -110), (3500, 120), (-1500, 20), (1500, -20),
             (-3500, 1200), (3500, -1200)]
# Vehicles: x, y, yaw, state tag. They are spawned by the game mode and take grenade damage.
VEHICLES = [
    (-3020, 130, 14, "RTSVehicleWreck"), (-2130, -140, 201, "RTSVehicleDamaged"),
    (3020, -130, 194, "RTSVehicleWreck"), (2130, 140, 11, "RTSVehicleDamaged"),
    (-1500, 760, 97, "RTSVehicleWreck"), (1500, -760, 263, "RTSVehicleWreck"),
    (-560, 1190, 6, "RTSVehicleDamaged"), (620, -1210, 172, "RTSVehicleWreck"),
    (-3490, 1700, 81, "RTSVehicleWreck"), (3510, -1700, 262, "RTSVehicleWreck"),
    (-3480, -2470, 31, "RTSVehicleWreck"), (3480, 2480, 212, "RTSVehicleDamaged"),
]
TREES = [(-980, 640, False), (-520, 560, True), (-1010, -560, False), (-430, -660, False),
         (480, 640, False), (1000, 600, True), (520, -560, True), (980, -640, False),
         (-1060, 120, False), (1060, -120, False), (-240, -200, True), (260, 190, False)]
CRATERS = [(-420, 60, 150), (560, -180, 130), (-2740, 60, 120), (2860, -40, 140), (-1500, -1190, 150),
           (1490, 1210, 120), (40, 1200, 130), (-40, -1200, 110)]
SQUADS = {"RTSSquadPL": [(-4750, -130, 0), (-4750, 0, 0), (-4750, 130, 0)],
          "RTSSquadRU": [(4750, -130, 180), (4750, 0, 180), (4750, 130, 180)]}


def rotated_bounds(x, y, length, width, yaw):
    """Axis-aligned bounds of a rectangle turned by yaw degrees."""
    c, s = abs(math.cos(math.radians(yaw))), abs(math.sin(math.radians(yaw)))
    half_x, half_y = (length * c + width * s) / 2, (length * s + width * c) / 2
    return (x - half_x, y - half_y, x + half_x, y + half_y)


def plan():
    """Lays the whole map out as plain data, so it can be checked without the editor."""
    rng = random.Random(34)
    pieces, markers, solids = [], [], []

    def piece(label, folder, center, size, material, collision="NoCollision", shape="Cube",
              yaw=0.0, pitch=0.0, roll=0.0, tags=(), shadow=True):
        pieces.append(dict(label=label, folder=folder, center=center, size=size, material=material,
                           collision=collision, shape=shape, yaw=yaw, pitch=pitch, roll=roll,
                           tags=list(tags), shadow=shadow))

    def solid(kind, name, bounds):
        solids.append((kind, name, bounds))

    # --- Ground, streets and kerbs -------------------------------------------------------------
    piece("Tło pod miastem", "Miasto/Ulice", (0, 0, -45), (29000, 29000, 86), "Backlot", shadow=False)
    piece("Płyta miasta", "Miasto/Ulice", (0, 0, -40), (2 * HALF_X, 2 * HALF_Y, 80), "Pavers", "BlockAll",
          tags=("RTSMoveSurface", "RTSCameraBounds"))
    for index, (x0, y0, x1, y1) in enumerate(NS_ROADS + EW_ROADS + AVENUE):
        top = 1.0 if index < len(NS_ROADS) else 1.2
        piece("Jezdnia", "Miasto/Ulice", ((x0 + x1) / 2, (y0 + y1) / 2, top / 2 + 0.6), (x1 - x0, y1 - y0, top),
              "Asphalt", shadow=False)

    def on_road(x, y, margin=0):
        return any(x0 - margin < x < x1 + margin and y0 - margin < y < y1 + margin
                   for x0, y0, x1, y1 in NS_ROADS + EW_ROADS + AVENUE)

    for x0, y0, x1, y1 in NS_ROADS:
        for y in range(-HALF_Y + 200, HALF_Y - 100, 420):
            if not any(e0 - 90 < y < e1 + 90 for _, e0, _, e1 in EW_ROADS) and abs(y) > 350:
                piece("Linia przerywana", "Miasto/Ulice", ((x0 + x1) / 2, y, 2.4), (9, 150, 1), "RoadPaint", shadow=False)
    for x0, y0, x1, y1 in EW_ROADS[1:3] + AVENUE:
        for x in range(int(x0) + 200, int(x1) - 100, 420):
            if not any(n0 - 90 < x < n1 + 90 for n0, _, n1, _ in NS_ROADS):
                piece("Linia przerywana", "Miasto/Ulice", (x, (y0 + y1) / 2, 2.4), (150, 9, 1), "RoadPaint", shadow=False)
    for x in (-1500, 1500):
        for offset in range(-180, 181, 60):
            piece("Przejście dla pieszych", "Miasto/Ulice", (x + offset, 0, 2.4), (30, 230, 1), "RoadPaint", shadow=False)

    xs = [-HALF_X] + [edge for x0, _, x1, _ in NS_ROADS for edge in (x0, x1)] + [HALF_X]
    ys = [-HALF_Y] + [edge for _, y0, _, y1 in EW_ROADS for edge in (y0, y1)] + [HALF_Y]
    city_blocks = []
    for column in range(0, len(xs), 2):
        for row in range(0, len(ys), 2):
            x0, x1, y0, y1 = xs[column], xs[column + 1], ys[row], ys[row + 1]
            if y0 < 0 < y1:  # the middle row: the park, or two blocks split by the avenue
                city_blocks += [(x0, y0, x1, y1)] if x0 < 0 < x1 else [(x0, y0, x1, -260), (x0, 260, x1, y1)]
            else:
                city_blocks.append((x0, y0, x1, y1))
    for x0, y0, x1, y1 in city_blocks:
        for cx, cy, sx, sy in (((x0 + x1) / 2, y0 + 7, x1 - x0, 14), ((x0 + x1) / 2, y1 - 7, x1 - x0, 14),
                               (x0 + 7, (y0 + y1) / 2, 14, y1 - y0), (x1 - 7, (y0 + y1) / 2, 14, y1 - y0)):
            if abs(cx) < HALF_X - 10 and abs(cy) < HALF_Y - 10:
                piece("Krawężnik", "Miasto/Ulice", (cx, cy, 4), (sx, sy, 8), "StreetConcrete")

    # --- Park ----------------------------------------------------------------------------------
    px0, py0, px1, py1 = PARK
    piece("Trawnik parku", "Miasto/Park", (0, 0, 1.6), (px1 - px0, py1 - py0, 2), "Lawn", shadow=False)
    piece("Aleja parkowa", "Miasto/Park", (0, 0, 2.2), (px1 - px0, 130, 2.4), "Pavers", shadow=False)
    piece("Aleja parkowa", "Miasto/Park", (0, 0, 2.3), (130, py1 - py0, 2.6), "Pavers", shadow=False)
    piece("Plac z pomnikiem", "Miasto/Park", (0, 0, 2.0), (560, 560, 3.2), "Pavers", shape="Cylinder", shadow=False)
    piece("Cokół pomnika", "Miasto/Park", (0, 0, 40), (170, 170, 80), "StreetConcrete", "BlockAll")
    piece("Kolumna pomnika", "Miasto/Park", (0, 0, 165), (66, 66, 170), "Sandstone", "BlockAll", shape="Cylinder")
    piece("Strącona kolumna", "Miasto/Park", (150, -120, 30), (62, 62, 210), "Sandstone", shape="Cylinder",
          pitch=90, yaw=37)
    solid("monument", "Pomnik", (-85, -85, 85, 85))
    for index, (x, y, burnt) in enumerate(TREES, start=1):
        height = 190 if burnt else 270
        piece(f"Drzewo {index}", "Miasto/Park", (x, y, height / 2), (30, 30, height),
              "CharredWood" if burnt else "InteriorWood", "BlockAll", shape="Cylinder",
              pitch=rng.uniform(-7, 7) if burnt else 0)
        if burnt:
            piece("Spalony konar", "Miasto/Park", (x + 30, y - 12, height * 0.72), (120, 12, 12), "CharredWood",
                  pitch=rng.uniform(20, 40), yaw=rng.uniform(0, 360))
        else:
            piece("Korona drzewa", "Miasto/Park", (x, y, height + 55), (250, 250, 190), "FlowerLeaf", shape="Sphere")
        solid("tree", f"Drzewo {index}", (x - 20, y - 20, x + 20, y + 20))
    for x, y, yaw in ((-330, 110, 0), (330, -110, 0), (110, 330, 90), (-110, -330, 90), (-760, -110, 0), (760, 110, 0)):
        piece("Ławka", "Miasto/Park", (x, y, 24), (150, 44, 9), "InteriorWood", yaw=yaw)
        piece("Ławka", "Miasto/Park", (x, y, 11), (130, 30, 22), "CastIron", yaw=yaw)

    # --- Craters -------------------------------------------------------------------------------
    for index, (x, y, radius) in enumerate(CRATERS, start=1):
        piece(f"Lej {index}", "Miasto/Zniszczenia", (x, y, 2.9), (2 * radius, 2 * radius, 1.6), "CharredWood",
              shape="Cylinder", shadow=False)
        for _ in range(7):
            angle, reach, size = rng.uniform(0, math.tau), rng.uniform(0.8, 1.25) * radius, rng.uniform(22, 58)
            piece("Gruz z leja", "Miasto/Zniszczenia",
                  (x + math.cos(angle) * reach, y + math.sin(angle) * reach, size * 0.25),
                  (size * 1.3, size, size * 0.6), rng.choice(("StreetConcrete", "Asphalt", "Concrete")),
                  yaw=rng.uniform(0, 180), roll=rng.uniform(-18, 18))

    def rubble(folder, x, y, spread_x, spread_y, count, wall):
        for _ in range(count):
            size = rng.uniform(34, 120)
            piece("Gruz", folder, (x + rng.uniform(-spread_x, spread_x), y + rng.uniform(-spread_y, spread_y), size * 0.22),
                  (size * rng.uniform(1.0, 1.7), size, size * rng.uniform(0.35, 0.6)),
                  rng.choice((wall, wall, "Concrete", "StreetConcrete")),
                  yaw=rng.uniform(0, 180), pitch=rng.uniform(-14, 14), roll=rng.uniform(-14, 14))

    # --- Buildings that can be entered and destroyed --------------------------------------------
    for name, x, y, length, height, wall, facade, kind in MASONRY:
        folder = f"Miasto/{name}"
        facade_y = y + facade * 247
        piece(name, folder, (x, y, height / 2), (length, 490, height), wall, "BlockAll", tags=(kind,))
        piece("Dach", folder, (x, y, height + 12), (length + 18, 508, 24), "Roof")
        piece("Wejście", folder, (x, facade_y, 66), (92, 12, 132), "Glass")
        for z in range(150, height - 35, 100):
            for dx in (-0.36, -0.18, 0, 0.18, 0.36):
                piece("Okno od ulicy", folder, (x + dx * length, facade_y, z), (84, 10, 55), "Glass")
            for y_offset in (-140, 0, 140):
                piece("Okno boczne", folder, (x - length / 2 - 3, y + y_offset, z), (10, 76, 55), "Glass")
        solid("building", name, (x - length / 2 - 9, y - 254, x + length / 2 + 9, y + 254))

    # --- Plain blocks and ruins ------------------------------------------------------------------
    for name, x, y, length, depth, height, wall, state in BLOCKS:
        folder = f"Miasto/{name}"
        solid("building", name, (x - length / 2, y - depth / 2, x + length / 2, y + depth / 2))
        if state == "ruin":
            thickness = 44
            piece("Spalona podłoga", folder, (x, y, 1.9), (length - 2 * thickness, depth - 2 * thickness, 1.4),
                  "CharredWood", shadow=False)
            for along_x in (True, False):
                span = length if along_x else depth - 2 * thickness
                count = max(2, round(span / 250))
                step = span / count
                for side in (-1, 1):
                    for index in range(count):
                        corner = along_x and index in (0, count - 1)
                        share = rng.choice((0.62, 0.8, 1.0)) if corner else rng.choice((0.0, 0.0, 0.22, 0.3, 0.5, 0.75, 1.0))
                        wall_height = round(height * share)
                        if wall_height < 40:
                            continue
                        offset = -span / 2 + step * (index + 0.5)
                        center = (x + offset, y + side * (depth - thickness) / 2, wall_height / 2) if along_x else \
                            (x + side * (length - thickness) / 2, y + offset, wall_height / 2)
                        size = (step, thickness, wall_height) if along_x else (thickness, step, wall_height)
                        piece("Mur ruiny", folder, center, size, wall, "BlockAll")
            rubble(folder, x, y, length / 2 + 110, depth / 2 + 110, 12, wall)
            for _ in range(4):
                piece("Zwęglona belka", folder, (x + rng.uniform(-0.35, 0.35) * length, y + rng.uniform(-0.3, 0.3) * depth,
                                                 rng.uniform(40, 95)),
                      (rng.uniform(230, 400), 17, 17), "CharredWood", yaw=rng.uniform(0, 180), pitch=rng.uniform(8, 32))
            continue

        piece("Bryła", folder, (x, y, height / 2), (length, depth, height), wall, "BlockAll")
        piece("Dach bloku", folder, (x, y, height + 9), (length + 16, depth + 16, 18), "Roof")
        for z in range(150, height - 60, 110):
            for side in (-1, 1):
                piece("Pas okien", folder, (x, y + side * (depth / 2 + 2), z), (length * 0.86, 8, 56), "Glass")
                piece("Pas okien", folder, (x + side * (length / 2 + 2), y, z), (8, depth * 0.8, 56), "Glass")
        street_side = -1 if y > 0 else 1
        piece("Drzwi bloku", folder, (x, y + street_side * (depth / 2 + 3), 62), (96, 10, 124), "CastIron")
        if state == "scarred":
            for _ in range(3):
                side = rng.choice((-1, 1))
                piece("Osmalenie", folder, (x + rng.uniform(-0.35, 0.35) * length, y + side * (depth / 2 + 4),
                                            rng.uniform(120, height - 110)),
                      (rng.uniform(110, 190), 7, rng.uniform(120, 200)), "CharredWood", shadow=False)
            corner = rng.choice((-1, 1))
            rubble(folder, x + corner * length / 2, y + street_side * (depth / 2 + 70), 130, 60, 7, wall)

    # --- Cover and obstacles --------------------------------------------------------------------
    for index, (x, y, yaw, length) in enumerate(SANDBAGS, start=1):
        folder = "Miasto/Zasłony"
        ax, ay = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        piece(f"Worki z piaskiem {index}", folder, (x, y, 52), (length, 56, 104), "Sandbag", "BlockAll", yaw=yaw,
              tags=("RTSCover",))
        bags = round(length / 62)
        for layer, z in enumerate((93, 67)):
            for bag in range(bags - layer):
                offset = (bag + 0.5 + layer * 0.5) * length / bags - length / 2
                piece("Worek", folder, (x + ax * offset, y + ay * offset, z), (length / bags + 6, 66 + layer * 6, 30),
                      "Sandbag", shape="Sphere", yaw=yaw + rng.uniform(-6, 6))
        solid("cover", f"Worki z piaskiem {index}", rotated_bounds(x, y, length, 56, yaw))
    for index, (x, y, yaw) in enumerate(BARRIERS, start=1):
        piece(f"Zapora betonowa {index}", "Miasto/Zasłony", (x, y, 43), (230, 52, 86), "StreetConcrete", "BlockAll",
              yaw=yaw, tags=("RTSCover",))
        piece("Pas ostrzegawczy", "Miasto/Zasłony", (x, y, 70), (232, 54, 14), "RoadPaint", yaw=yaw)
        solid("cover", f"Zapora betonowa {index}", rotated_bounds(x, y, 230, 52, yaw))
    for index, (x, y) in enumerate(HEDGEHOGS, start=1):
        turn = rng.uniform(0, 120)
        piece(f"Jeż przeciwczołgowy {index}", "Miasto/Zasłony", (x, y, 34), (46, 46, 68), "CastIron", "BlockAll", yaw=turn)
        for arm in range(3):
            piece("Belka jeża", "Miasto/Zasłony", (x, y, 62), (176, 13, 13), "CastIron", yaw=turn + arm * 120, pitch=36)
        solid("obstacle", f"Jeż {index}", (x - 23, y - 23, x + 23, y + 23))

    # --- Start points ---------------------------------------------------------------------------
    for index, (x, y, yaw, state) in enumerate(VEHICLES, start=1):
        markers.append(dict(label=f"Wrak {index}", center=(x, y, 0), yaw=yaw, tags=["RTSVehicleStart", state]))
        solid("vehicle", f"Wrak {index}", rotated_bounds(x, y, 250, 110, yaw))
    for tag, starts in SQUADS.items():
        side = "Polska" if tag == "RTSSquadPL" else "Rosja"
        for index, (x, y, yaw) in enumerate(starts, start=1):
            markers.append(dict(label=f"Strzelec {side} {index}", center=(x, y, 0), yaw=yaw, tags=[tag]))

    return dict(pieces=pieces, markers=markers, solids=solids, on_road=on_road)


def check(layout):
    """Fails when solid things overlap, stand on a street or block a squad start."""
    problems = []
    solids = layout["solids"]

    def overlap(a, b, margin=0):
        return a[0] < b[2] + margin and b[0] < a[2] + margin and a[1] < b[3] + margin and b[1] < a[3] + margin

    for index, (kind, name, bounds) in enumerate(solids):
        if not (-HALF_X < bounds[0] and bounds[2] < HALF_X and -HALF_Y < bounds[1] and bounds[3] < HALF_Y):
            problems.append(f"{name} leaves the map")
        for other_kind, other_name, other in solids[index + 1:]:
            if overlap(bounds, other, 30 if "building" in (kind, other_kind) else 0):
                problems.append(f"{name} overlaps {other_name}")
        if kind == "building":
            for road in NS_ROADS + EW_ROADS + AVENUE + [PARK]:
                if overlap(bounds, road):
                    problems.append(f"{name} stands on a street or in the park")
    for marker in layout["markers"]:
        if not marker["tags"][0].startswith("RTSSquad"):
            continue
        x, y, _ = marker["center"]
        for _, name, bounds in solids:
            if overlap((x - 90, y - 90, x + 90, y + 90), bounds):
                problems.append(f"{marker['label']} is blocked by {name}")
    if problems:
        raise RuntimeError("Layout problems:\n  " + "\n  ".join(problems))


def preview(layout, path):
    """A top-down sketch of the plan (north up), for a quick look without the editor."""
    scale = 0.1
    width, height = 2 * HALF_X * scale, 2 * HALF_Y * scale

    def rect(bounds, fill, extra=""):
        x0, y0, x1, y1 = bounds
        return (f'<rect x="{(x0 + HALF_X) * scale:.1f}" y="{(HALF_Y - y1) * scale:.1f}" '
                f'width="{(x1 - x0) * scale:.1f}" height="{(y1 - y0) * scale:.1f}" fill="{fill}" {extra}/>')

    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width:.0f}" height="{height:.0f}" '
           f'viewBox="0 0 {width:.0f} {height:.0f}" font-family="Helvetica, Arial, sans-serif">',
           rect((-HALF_X, -HALF_Y, HALF_X, HALF_Y), "#8a8378")]
    out += [rect(road, "#3b3f45") for road in NS_ROADS + EW_ROADS + AVENUE]
    out.append(rect(PARK, "#4f7a3a"))
    out.append(rect((PARK[0], -65, PARK[2], 65), "#a39a8b"))
    out.append(rect((-65, PARK[1], 65, PARK[3]), "#a39a8b"))
    masonry = {entry[0] for entry in MASONRY}
    states = {entry[0]: entry[7] for entry in BLOCKS}
    colors = {"tree": "#24521f", "cover": "#d9b25f", "obstacle": "#1c1c1c", "vehicle": "#b0492f", "monument": "#d8d2c4"}
    for kind, name, bounds in layout["solids"]:
        if kind == "building":
            fill = "#b98052" if name in masonry else "#5f5a55" if states[name] == "ruin" else "#9a9690"
            dash = 'stroke="#1b1b1b" stroke-dasharray="4 3" fill-opacity="0.55"' if states.get(name) == "ruin" else 'stroke="#1b1b1b"'
            out.append(rect(bounds, fill, dash))
        else:
            out.append(rect(bounds, colors[kind]))
    for marker in layout["markers"]:
        x, y, _ = marker["center"]
        if marker["tags"][0].startswith("RTSSquad"):
            fill = "#ffffff" if marker["tags"][0] == "RTSSquadPL" else "#ff3b30"
            out.append(f'<circle cx="{(x + HALF_X) * scale:.1f}" cy="{(HALF_Y - y) * scale:.1f}" r="6" fill="{fill}" stroke="#000"/>')
    legend = [("#b98052", "budynek z wnętrzem (do zniszczenia)"), ("#9a9690", "blok"), ("#5f5a55", "ruina"),
              ("#d9b25f", "worki z piaskiem / zapora"), ("#b0492f", "wrak pojazdu"),
              ("#ffffff", "strzelcy PL (gracz)"), ("#ff3b30", "strzelcy RU (AI)")]
    for index, (fill, text) in enumerate(legend):
        out.append(f'<rect x="12" y="{12 + index * 20}" width="14" height="14" fill="{fill}" stroke="#000"/>')
        out.append(f'<text x="32" y="{24 + index * 20}" font-size="13" fill="#fff" stroke="#000" stroke-width="0.4">{text}</text>')
    out.append("</svg>")
    Path(path).write_text("\n".join(out), encoding="utf-8")


def load_materials(assets, names):
    """Loads the city materials. A missing one is created as a plain colour and saved."""
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    editing = unreal.MaterialEditingLibrary
    result = {}
    for name in sorted(names):
        path = f"{ART}/M_{name}"
        material = assets.load_asset(path) if assets.does_asset_exist(path) else None
        if material is None:
            material = tools.create_asset(f"M_{name}", ART, unreal.Material, unreal.MaterialFactoryNew())
            color = editing.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -320, 0)
            color.set_editor_property("constant", unreal.LinearColor(*FALLBACK_COLORS[name], 1.0))
            editing.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
            rough = editing.create_material_expression(material, unreal.MaterialExpressionConstant, -320, 180)
            rough.set_editor_property("r", 0.92)
            editing.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
            editing.recompile_material(material)
            if not assets.save_loaded_asset(material):
                raise RuntimeError(f"Could not save {path}")
            unreal.log(f"Created {path}")
        result[name] = material
    return result


def light(actors):
    """The same daylight and fixed exposure as RTS_District."""
    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(), unreal.Rotator(pitch=-44, yaw=-137))
    sun.set_actor_label("Słońce")
    for name, value in (("intensity", 5.2), ("light_source_angle", 3.2), ("use_temperature", True),
                        ("temperature", 5600.0), ("contact_shadow_length", 0.0)):
        sun.light_component.set_editor_property(name, value)

    ambient = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 200))
    ambient.set_actor_label("Światło nieba HDR")
    component = ambient.get_component_by_class(unreal.SkyLightComponent)
    component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky = f"{ART}/SurfaceTextures/T_CityDaylight"
    if unreal.get_editor_subsystem(unreal.EditorAssetSubsystem).does_asset_exist(sky):
        component.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
        component.set_editor_property("cubemap", unreal.load_asset(sky))
        component.set_editor_property("lower_hemisphere_is_black", True)
        component.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.055, 0.060, 0.074, 1))
    else:
        actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector()).set_actor_label("Atmosfera")
        component.set_editor_property("real_time_capture", True)
    component.set_editor_property("intensity", 0.68)

    volume = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector())
    volume.set_actor_label("Ekspozycja miasta")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for name, value in (("auto_exposure_min_brightness", -0.75), ("auto_exposure_max_brightness", -0.75),
                        ("auto_exposure_bias", 0.15), ("bloom_intensity", 0.22), ("vignette_intensity", 0.0)):
        settings.set_editor_property(f"override_{name}", True)
        settings.set_editor_property(name, value)
    volume.set_editor_property("settings", settings)


def main():
    layout = plan()
    check(layout)
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(MAP):
        raise RuntimeError(f"{MAP} already exists. This script creates a new map.")
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not levels.new_level(MAP, is_partitioned_world=False):
        raise RuntimeError(f"Could not create {MAP}")

    materials = load_materials(assets, {piece["material"] for piece in layout["pieces"]})
    shapes = {name: unreal.load_asset(f"/Engine/BasicShapes/{name}.{name}") for name in ("Cube", "Cylinder", "Sphere")}
    for piece in layout["pieces"]:
        actor = actors.spawn_actor_from_class(
            unreal.StaticMeshActor, unreal.Vector(*piece["center"]),
            unreal.Rotator(roll=piece["roll"], pitch=piece["pitch"], yaw=piece["yaw"]))
        mesh = actor.static_mesh_component
        mesh.set_static_mesh(shapes[piece["shape"]])
        mesh.set_material(0, materials[piece["material"]])
        mesh.set_collision_profile_name(piece["collision"])
        if piece["collision"] == "NoCollision":
            mesh.set_editor_property("can_ever_affect_navigation", False)
        if not piece["shadow"]:
            mesh.set_editor_property("cast_shadow", False)
        actor.set_actor_scale3d(unreal.Vector(*(value / 100.0 for value in piece["size"])))
        actor.set_actor_label(piece["label"])
        actor.set_folder_path(piece["folder"])
        if piece["tags"]:
            actor.set_editor_property("tags", piece["tags"])

    for marker in layout["markers"]:
        point = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(*marker["center"]),
                                              unreal.Rotator(yaw=marker["yaw"]))
        point.set_actor_label(marker["label"])
        point.set_editor_property("tags", marker["tags"])
        point.set_folder_path("Miasto/Punkty startowe")

    # The camera starts over the player's squad.
    focus = unreal.Vector(-4300, 0, 100)
    actors.spawn_actor_from_class(unreal.PlayerStart, focus).set_actor_label("Start kamery RTS")
    light(actors)

    import runpy
    scripts = Path(__file__).parent
    runpy.run_path(str(scripts / "Create-RTSCityMap.py"))["add_navigation"](actors, HALF_X, HALF_Y)
    runpy.run_path(str(scripts / "Tag-RTSCityMasonry.py"))["tag_masonry"](actors, {entry[0] for entry in MASONRY})

    rotation = unreal.Rotator(pitch=-55, yaw=-45)
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(
        focus - rotation.get_forward_vector() * 5200, rotation)
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP}")
    unreal.log(f"Created {MAP}: {len(MASONRY) + len(BLOCKS)} buildings, {len(SANDBAGS)} sandbag walls, "
               f"{len(VEHICLES)} vehicles, {len(layout['pieces'])} mesh actors.")


if unreal:
    main()
elif __name__ == "__main__":
    plan_only = plan()
    check(plan_only)
    if len(sys.argv) > 1:
        preview(plan_only, sys.argv[1])
    print(f"Layout OK: {len(MASONRY) + len(BLOCKS)} buildings ({len(MASONRY)} with interiors), "
          f"{len(SANDBAGS)} sandbag walls, {len(BARRIERS)} barriers, {len(VEHICLES)} vehicles, "
          f"{len(plan_only['pieces'])} mesh actors, {len(plan_only['markers'])} start points.")
