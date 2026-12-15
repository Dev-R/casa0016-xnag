import math
import adsk.core, adsk.fusion

# Extractor Nag box v4: matches the concept page front (light bar on top,
# OLED below left, X-NAG label over the mute button, privacy line), with
# rounded corners and a drip ridge around the vents. Units in mm.
# v4: part sizes checked against the makers' data for the exact parts in
# the build (see parts-dimensions.md next to this script).
#   OLED: the lid now locates the glass (a standard 0.96 in panel part),
#   not the circuit board, so the window sits over the lit area.
#   Light bar: the pocket runs on past both ends for the straight header
#   pins and the jumper housing, and the top posts are notched for them.
#   SGP30 rails: 19 mm apart, the Pimoroni board size.
#   Both parts print without supports: base back face down, lid front
#   face down (45 degree slopes under the post notches and drip ridge).
# Front view coordinates: x right, y up, z out of the front lid.

W, H = 105.0, 75.0      # outside width and height
R_OUT = 8.0             # outside corner radius
WALL = 2.0              # side walls
BACK = 4.0              # back wall (holds the magnet pockets)
IN_D = 61.0             # inside depth of the base, back wall to open front
LID_T = 2.0             # lid plate thickness
BOARD_BACK = 29.0       # z of the stripboard's plain side (24 mm MKR + 1 mm)
BOARD_T = 1.6

def cm(v):
    return v / 10.0

def P(x, y):
    return adsk.core.Point3D.create(cm(x), cm(y), 0)

def VI(v):
    return adsk.core.ValueInput.createByReal(cm(v))

NEW = adsk.fusion.FeatureOperations.NewBodyFeatureOperation
JOIN = adsk.fusion.FeatureOperations.JoinFeatureOperation
CUT = adsk.fusion.FeatureOperations.CutFeatureOperation


class B:
    def __init__(self, comp):
        self.c = comp

    def plane(self, z):
        if z == 0:
            return self.c.xYConstructionPlane
        pi = self.c.constructionPlanes.createInput()
        pi.setByOffset(self.c.xYConstructionPlane, VI(z))
        pl = self.c.constructionPlanes.add(pi)
        pl.isLightBulbOn = False
        return pl

    def sketch(self, z, name):
        sk = self.c.sketches.add(self.plane(z))
        sk.name = name
        return sk

    def rrect(self, sk, x1, y1, x2, y2, r):
        L = sk.sketchCurves.sketchLines
        if r <= 0:
            L.addTwoPointRectangle(P(x1, y1), P(x2, y2))
            return
        A = sk.sketchCurves.sketchArcs
        L.addByTwoPoints(P(x1 + r, y1), P(x2 - r, y1))
        L.addByTwoPoints(P(x2, y1 + r), P(x2, y2 - r))
        L.addByTwoPoints(P(x2 - r, y2), P(x1 + r, y2))
        L.addByTwoPoints(P(x1, y2 - r), P(x1, y1 + r))
        A.addByCenterStartSweep(P(x2 - r, y1 + r), P(x2 - r, y1), math.pi / 2)
        A.addByCenterStartSweep(P(x2 - r, y2 - r), P(x2, y2 - r), math.pi / 2)
        A.addByCenterStartSweep(P(x1 + r, y2 - r), P(x1 + r, y2), math.pi / 2)
        A.addByCenterStartSweep(P(x1 + r, y1 + r), P(x1, y1 + r), math.pi / 2)

    def rects(self, z, rects, name):
        sk = self.sketch(z, name)
        for (x1, y1, x2, y2) in rects:
            sk.sketchCurves.sketchLines.addTwoPointRectangle(P(x1, y1), P(x2, y2))
        return sk

    def polys(self, z, polys, name):
        sk = self.sketch(z, name)
        L = sk.sketchCurves.sketchLines
        for pts in polys:
            for i in range(len(pts)):
                L.addByTwoPoints(P(*pts[i]), P(*pts[(i + 1) % len(pts)]))
        return sk

    def xpolys(self, x, polys, name):
        # Sketch on a plane across the box at x, points given as model (y, z)
        pi = self.c.constructionPlanes.createInput()
        pi.setByOffset(self.c.yZConstructionPlane, VI(x))
        pl = self.c.constructionPlanes.add(pi)
        pl.isLightBulbOn = False
        sk = self.c.sketches.add(pl)
        sk.name = name
        L = sk.sketchCurves.sketchLines
        for pts in polys:
            sp = [sk.modelToSketchSpace(adsk.core.Point3D.create(cm(x), cm(y), cm(z))) for (y, z) in pts]
            for i in range(len(sp)):
                L.addByTwoPoints(sp[i], sp[(i + 1) % len(sp)])
        return sk

    def circles(self, z, circles, name):
        sk = self.sketch(z, name)
        for (x, y, d) in circles:
            sk.sketchCurves.sketchCircles.addByCenterRadius(P(x, y), cm(d / 2))
        return sk

    def text(self, z, s, height, x1, y1, x2, y2, name):
        sk = self.sketch(z, name)
        ti = sk.sketchTexts.createInput2(s, cm(height))
        ti.setAsMultiLine(P(x1, y1), P(x2, y2),
                          adsk.core.HorizontalAlignments.CenterHorizontalAlignment,
                          adsk.core.VerticalAlignments.MiddleVerticalAlignment, 0)
        return sk.sketchTexts.add(ti)

    def extrude(self, profs, dist, op, body=None, name=None):
        ef = self.c.features.extrudeFeatures
        inp = ef.createInput(profs, op)
        inp.setDistanceExtent(False, VI(dist))
        if body is not None:
            inp.participantBodies = [body]
        f = ef.add(inp)
        if name:
            f.name = name
        return f

    def extrude_sym(self, profs, length, op, body, name):
        ef = self.c.features.extrudeFeatures
        inp = ef.createInput(profs, op)
        inp.setSymmetricExtent(VI(length), True)
        inp.participantBodies = [body]
        f = ef.add(inp)
        f.name = name
        return f


def allprofs(sk):
    oc = adsk.core.ObjectCollection.create()
    for i in range(sk.profiles.count):
        oc.add(sk.profiles.item(i))
    return oc


def smallest(sk):
    return min([sk.profiles.item(i) for i in range(sk.profiles.count)],
               key=lambda p: p.areaProperties().area)


def corner_l(cx, cy, sx, sy, t, leg):
    # L-shaped stop round a pocket corner (cx, cy); sx, sy point outwards
    return [(cx + sx * t, cy + sy * t), (cx - sx * leg, cy + sy * t),
            (cx - sx * leg, cy), (cx, cy),
            (cx, cy - sy * leg), (cx + sx * t, cy - sy * leg)]


def run(_context: str):
    app = adsk.core.Application.get()
    app.documents.add(adsk.core.DocumentTypes.FusionDesignDocumentType)
    des = adsk.fusion.Design.cast(app.activeProduct)
    des.designType = adsk.fusion.DesignTypes.ParametricDesignType
    b = B(des.rootComponent)

    hx, hy = W / 2, H / 2
    ix, iy = hx - WALL, hy - WALL
    r_in = R_OUT - WALL
    front = BACK + IN_D

    # BASE: rounded block, rounded cavity, open at the front
    sk = b.sketch(0, 'base outline')
    b.rrect(sk, -hx, -hy, hx, hy, R_OUT)
    base = b.extrude(sk.profiles.item(0), front, NEW, name='Base block').bodies.item(0)
    base.name = 'Base'
    sk = b.sketch(BACK, 'cavity')
    b.rrect(sk, -ix, -iy, ix, iy, r_in)
    b.extrude(sk.profiles.item(0), IN_D, CUT, base, 'Cavity')

    # Board support pads (plain side), clear of pins, MKR and USB plug
    pads = [(-35, 27.2, -29, iy + 0.1), (29, 27.2, 35, iy + 0.1),
            (-35, -iy - 0.1, -29, -27.2), (29, -iy - 0.1, 35, -27.2)]
    b.extrude(allprofs(b.rects(BACK, pads, 'board pads')), BOARD_BACK - BACK, JOIN, base, 'Board pads')

    # Side fences that stop the board sliding left and right
    fences = [(-ix - 0.1, -6, -48.0, 6), (48.0, -6, ix + 0.1, 6)]
    b.extrude(allprofs(b.rects(BACK, fences, 'board fences')), BOARD_BACK + 2.5 - BACK, JOIN, base, 'Board side fences')

    # Magnet pockets in the back face, for 10 x 3 mm N42 discs (+/- 0.1 mm)
    mags = [(-40, -25, 10.2), (40, -25, 10.2), (-40, 25, 10.2), (40, 25, 10.2)]
    b.extrude(allprofs(b.circles(0, mags, 'magnets')), 3, CUT, base, 'Magnet pockets')

    # Air sensor seats on the bottom wall: two rails each, so the chip hangs
    # over the vents. SGP30: Pimoroni PIM480, 19 x 19 mm. Humidity: the green
    # HDC1080 board, 18.9 x 14.6 mm as measured (no maker drawing for it).
    rail_t = 1.5
    floor = -iy
    sgp = (-22.2, -3.2)
    hum = (2.0, 16.6)
    z0, z1 = 35.5, 54.5
    rails = []
    for (a, c) in (sgp, hum):
        rails.append((a, floor - 0.1, a + 1.5, floor + rail_t))
        rails.append((c - 1.5, floor - 0.1, c, floor + rail_t))
    b.extrude(allprofs(b.rects(z0, rails, 'sensor rails')), z1 - z0, JOIN, base, 'Air sensor rails')

    # Vent slots between the rails, under the sensor chips
    vents = [(-19, -hy - 1, -16, floor + 0.01), (-14.2, -hy - 1, -11.2, floor + 0.01),
             (-9.4, -hy - 1, -6.4, floor + 0.01), (5, -hy - 1, 8, floor + 0.01),
             (10.6, -hy - 1, 13.6, floor + 0.01)]
    b.extrude(allprofs(b.rects(36.5, vents, 'vents')), 17, CUT, base, 'Bottom vents')

    # Drip ridge round the vent field on the outside of the bottom wall
    ry0, ry1 = -hy - 1.5, -hy + 0.1
    ridge_x = [(-25, ry0, 20, ry1)]
    b.extrude(allprofs(b.rects(33.5, ridge_x, 'drip ridge back')), 1.2, JOIN, base, 'Drip ridge back')
    b.extrude(allprofs(b.rects(55.3, ridge_x, 'drip ridge front')), 1.2, JOIN, base, 'Drip ridge front')
    ridge_z = [(-25, ry0, -23.8, ry1), (18.8, ry0, 20, ry1)]
    b.extrude(allprofs(b.rects(33.5, ridge_z, 'drip ridge sides')), 23, JOIN, base, 'Drip ridge sides')

    # 45 degree fillets under the two ridge bars, so the base prints back
    # face down without supports
    under = [[(-37.4, 32.0), (-37.4, 33.5), (-39.0, 33.5)],
             [(-37.4, 53.8), (-37.4, 55.3), (-39.0, 55.3)]]
    b.extrude_sym(allprofs(b.xpolys(-2.5, under, 'ridge chamfers')), 45.0, JOIN, base, 'Drip ridge chamfers')

    # Accelerometer rails on the left wall, front half. GY-9250/6500 board,
    # 25.5-26.2 x 15.4-15.6 mm. Glue it hard (superglue or epoxy), not foam
    # tape, so the hood's vibration reaches the chip.
    acc = [(-ix - 0.1, -24, -ix + 1.5, -22.5), (-ix - 0.1, 0.3, -ix + 1.5, 1.8)]
    b.extrude(allprofs(b.rects(33, acc, 'accel rails')), 15.2, JOIN, base, 'Accelerometer rails')

    # USB notch in the top wall, lined up with the MKR's USB socket
    b.extrude(b.rects(BACK, [(-9, iy - 0.01, 9, hy + 1)], 'usb').profiles.item(0), 13, CUT, base, 'USB notch')

    # LID: rounded plate, push-fit lip, board retaining posts
    sk = b.sketch(front, 'lid outline')
    b.rrect(sk, -hx, -hy, hx, hy, R_OUT)
    lid = b.extrude(sk.profiles.item(0), LID_T, NEW, name='Lid plate').bodies.item(0)
    lid.name = 'Lid'
    c, t = 0.2, 1.5
    sk = b.sketch(front - 4, 'lid lip')
    b.rrect(sk, -ix + c, -iy + c, ix - c, iy - c, r_in - c)
    b.rrect(sk, -ix + c + t, -iy + c + t, ix - c - t, iy - c - t, r_in - c - t)
    b.extrude(smallest(sk), 4, JOIN, lid, 'Lid lip')
    pz = BOARD_BACK + BOARD_T + 0.3
    posts = [(-35, 27.2, -29, iy - c - 0.1), (29, 27.2, 35, iy - c - 0.1),
             (-35, -iy + c + 0.1, -29, -27.2), (29, -iy + c + 0.1, 35, -27.2)]
    b.extrude(allprofs(b.rects(pz, posts, 'retaining posts')), front - pz, JOIN, lid, 'Board retaining posts')

    # Notch the top posts next to the lid, where the light bar's header pins
    # and jumper housing pass
    notch = [(-35.1, 27.0, -28.9, 31.0), (28.9, 27.0, 35.1, 31.0)]
    b.extrude(allprofs(b.rects(front - 3.5, notch, 'post notches')), 3.5, CUT, lid, 'Post notches')

    # 45 degree slope under each notch, so the lid prints front face down
    # without supports
    for x in (-32.0, 32.0):
        sk = b.xpolys(x, [[(27.0, 57.5), (27.0, 61.5), (31.0, 61.5)]], 'post chamfer')
        b.extrude_sym(allprofs(sk), 6.4, CUT, lid, 'Post notch chamfers')

    # Light bar across the top: Adafruit NeoPixel Stick 8 (51.1 x 10.2 x 3.2),
    # LEDs towards the lid, pocket from the inside leaving a 0.6 mm skin as
    # the diffuser. It runs on past both ends for the straight header pins:
    # jumper housing on the left, spare DOUT pins on the right.
    b.extrude(b.rects(front, [(-43, 18.5, 36, 29.5)], 'neopixel').profiles.item(0), 1.4, CUT, lid, 'NeoPixel pocket')

    # OLED: JMD0.96C module, 0.96 in 128 x 64 SSD1306 panel. The lid locates
    # the glass, which is the same on every 0.96 in panel: 26.7 x 19.26 x 1.4,
    # lit area 21.744 x 10.864, 2.1 below the glass edge on the header side
    # and centred left to right. The window is the panel's viewing area (lit
    # area + 1 mm) with 0.4 mm spare each side.
    gx, gt = -30.0, 9.3                 # glass centre x, glass top edge y
    gw, gh = 26.7, 19.26
    aa_w, aa_h, aa_top = 21.744, 10.864, 2.1
    m = 1.0 + 0.4
    win = (gx - aa_w / 2 - m, gt - aa_top - aa_h - m, gx + aa_w / 2 + m, gt - aa_top + m)
    b.extrude(b.rects(front, [win], 'oled window').profiles.item(0), LID_T, CUT, lid, 'OLED window')

    # Four L-shaped stops round the glass corners. 1.2 mm tall, so they stay
    # under the 1.4 mm glass and never touch the board; the bottom ones keep
    # clear of the ribbon cable in the middle. A dab of hot glue holds it.
    gc, st, leg, sh = 0.2, 0.8, 4.0, 1.2
    xl, xr = gx - gw / 2 - gc, gx + gw / 2 + gc
    yt, yb = gt + gc, gt - gh - gc
    stops = [corner_l(xl, yt, -1, 1, st, leg), corner_l(xr, yt, 1, 1, st, leg),
             corner_l(xl, yb, -1, -1, st, leg), corner_l(xr, yb, 1, -1, st, leg)]
    b.extrude(allprofs(b.polys(front - sh, stops, 'oled stops')), sh, JOIN, lid, 'OLED glass stops')

    # Mute button on the right, under the X-NAG label. R16-503 16 mm latching
    # button: 18 mm square flange, 7 mm nut inside, 24 mm behind the flange.
    b.extrude(b.circles(front, [(31, -9, 16.2)], 'button').profiles.item(0), LID_T, CUT, lid, 'Button hole')

    # Engraved label and privacy line on the outside face
    face = front + LID_T
    t1 = b.text(face - 0.6, 'X-NAG', 6.0, 16, 2, 46, 12, 'label')
    b.extrude(t1, 0.6, CUT, lid, 'Label X-NAG')
    t2 = b.text(face - 0.5, 'air + vibration · no mic · no camera', 3.5, -46, -29, 46, -21, 'privacy line')
    b.extrude(t2, 0.5, CUT, lid, 'Privacy line')

    for bd in (base, lid):
        bb = bd.boundingBox
        print(bd.name, [round(v * 10, 1) for v in (bb.minPoint.x, bb.minPoint.y, bb.minPoint.z,
                                                    bb.maxPoint.x, bb.maxPoint.y, bb.maxPoint.z)],
              round(bd.volume * 1000), 'mm3', 'faces', bd.faces.count)
    print('window', [round(v, 2) for v in win])
    for i in range(des.rootComponent.sketches.count):
        des.rootComponent.sketches.item(i).isVisible = False
    print('bodies', des.rootComponent.bRepBodies.count)
    tl = des.timeline
    bad = [tl.item(i).name for i in range(tl.count)
           if tl.item(i).healthState != adsk.fusion.FeatureHealthStates.HealthyFeatureHealthState]
    print('unhealthy', bad)
