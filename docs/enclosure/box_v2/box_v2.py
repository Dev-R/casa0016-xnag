import math
import adsk.core, adsk.fusion

# Extractor Nag box v2: matches the concept page front (light bar on top,
# OLED below left, X-NAG label over the mute button, privacy line), with
# rounded corners and a drip ridge around the vents. Units in mm.
# Front view coordinates: x right, y up, z out of the front lid.

W, H = 105.0, 75.0      # outside width and height
R_OUT = 8.0             # outside corner radius
WALL = 2.0              # side walls
BACK = 4.0              # back wall (holds the magnet pockets)
IN_D = 56.0             # inside depth of the base, back wall to open front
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


def allprofs(sk):
    oc = adsk.core.ObjectCollection.create()
    for i in range(sk.profiles.count):
        oc.add(sk.profiles.item(i))
    return oc


def smallest(sk):
    return min([sk.profiles.item(i) for i in range(sk.profiles.count)],
               key=lambda p: p.areaProperties().area)


def largest(sk):
    return max([sk.profiles.item(i) for i in range(sk.profiles.count)],
               key=lambda p: p.areaProperties().area)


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

    # Magnet pockets in the back face
    mags = [(-40, -25, 10.2), (40, -25, 10.2), (-40, 25, 10.2), (40, 25, 10.2)]
    b.extrude(allprofs(b.circles(0, mags, 'magnets')), 3, CUT, base, 'Magnet pockets')

    # Air sensor seats on the bottom wall: two rails each, so the chip hangs over the vents
    rail_t = 1.5
    floor = -iy
    sgp = (-22.0, -3.4)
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

    # Accelerometer rails on the left wall, front half, glue it flat on these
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

    # Light bar across the top: pocket from the inside, 0.6 mm skin left as diffuser
    b.extrude(b.rects(front, [(-26, 20, 26, 31)], 'neopixel').profiles.item(0), 1.4, CUT, lid, 'NeoPixel pocket')

    # OLED below the light bar, on the left: window plus 4 M2 posts
    b.extrude(b.rects(front, [(-41.5, -5.5, -18.5, 6.5)], 'oled window').profiles.item(0), LID_T, CUT, lid, 'OLED window')
    op = [(-41.75, 11.25), (-18.25, 11.25), (-41.75, -12.25), (-18.25, -12.25)]
    b.extrude(allprofs(b.circles(front - 2, [(x, y, 4.5) for (x, y) in op], 'oled posts')), 2, JOIN, lid, 'OLED posts')
    b.extrude(allprofs(b.circles(front - 2, [(x, y, 1.8) for (x, y) in op], 'oled holes')), 2, CUT, lid, 'OLED screw holes')

    # Mute button on the right, under the X-NAG label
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
    for i in range(des.rootComponent.sketches.count):
        des.rootComponent.sketches.item(i).isVisible = False
    print('bodies', des.rootComponent.bRepBodies.count)
    tl = des.timeline
    bad = [tl.item(i).name for i in range(tl.count)
           if tl.item(i).healthState != adsk.fusion.FeatureHealthStates.HealthyFeatureHealthState]
    print('unhealthy', bad)
