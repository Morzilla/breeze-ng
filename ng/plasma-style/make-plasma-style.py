#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.0-or-later
"""Builds the Breeze NG Plasma styles (Soft and Glass): Plasma's default style with the look of the Breeze NG
widget style, for what Plasma draws itself (the panel's popups, the launcher, its buttons, lists and fields).

    make-plasma-style.py soft|glass|aurora [destination]
        default destination: ~/.local/share/plasma/desktoptheme/breeze-ng-soft (or -glass)

Only the frames below are redrawn, as nine pieces each (and the popups' shadows, for their rounder corners); hints, icons and every other
file come from the default style (copied, and Plasma falls back to it for anything missing). Colours are the
colour scheme's (ColorScheme-Text as "ink", ColorScheme-Highlight), so both styles follow light and dark schemes.

  popups and tooltips   rounder; Glass translucent with a thin rim
  buttons               an ink sheet (Glass: with a rim), hover a little more ink, pressed more, focus a ring
  flat buttons          nothing at rest, a pill on hover and when pressed
  list items            a pill on hover, the highlight colour when selected
  fields                an ink sheet, a rim on hover, the highlight colour on focus
  menu bar items, tabs  pills
  scroll bars           a pill of ink, no rim, no groove
"""
import gzip
import json
import os
import re
import shutil
import sys
import xml.etree.ElementTree as E

SRC = '/usr/share/plasma/desktoptheme/default'
VARIANT = sys.argv[1] if len(sys.argv) > 1 else ''
if VARIANT not in ('soft', 'glass', 'aurora'):
    sys.exit(__doc__)
AURORA = VARIANT == 'aurora'   # Glass pushed further: more see-through popups, a brighter rim
GLASS = VARIANT in ('glass', 'aurora')
DST = sys.argv[2] if len(sys.argv) > 2 else os.path.expanduser(f'~/.local/share/plasma/desktoptheme/breeze-ng-{VARIANT}')
NS = 'http://www.w3.org/2000/svg'
E.register_namespace('', NS)
for p, u in (('sodipodi', 'http://sodipodi.sourceforge.net/DTD/sodipodi-0.dtd'), ('inkscape', 'http://www.inkscape.org/namespaces/inkscape'),
             ('xlink', 'http://www.w3.org/1999/xlink'), ('rdf', 'http://www.w3.org/1999/02/22-rdf-syntax-ns#'),
             ('cc', 'http://creativecommons.org/ns#'), ('dc', 'http://purl.org/dc/elements/1.1/')):
    E.register_namespace(p, u)
NAMES = ['topleft', 'top', 'topright', 'left', 'center', 'right', 'bottomleft', 'bottom', 'bottomright']
W = 20  # length of the stretched pieces
INK, BG, HL = 'ColorScheme-Text', 'ColorScheme-Background', 'ColorScheme-Highlight'
HLT = 'ColorScheme-HighlightedText'  # (near white on light and dark schemes alike)


def pieces(prefix, r, ox, oy, fill=None, edge=None, mask=False, pad=0):
    """The nine pieces of a rounded frame, drawn with fills only so that every bounding box is exact.
    fill and edge are (colour class, opacity) or None; fill can also be a list of them, laid one over the other.
    The edge is one pixel wide, inside the frame."""
    out = []
    # (pad: a transparent band round the visible shape, the corners and the edges thicker by it: the frame drawn inset
    # in its item, apart from its neighbours. The pieces' sizes are then not the content's margins: hints give those)
    # (pad can be two bands, (at the sides, above and below), where the frame is to stand further from its neighbours
    # one way than the other)
    PX, PY = pad if isinstance(pad, tuple) else (pad, pad)
    P = PX or PY
    xs, ys = [ox, ox + r + PX, ox + r + PX + W], [oy, oy + r + PY, oy + r + PY + W]
    ws, hs = [r + PX, W, r + PX], [r + PY, W, r + PY]
    fills = fill if isinstance(fill, list) else ([fill] if fill else [])
    paints = [{'class': f[0], 'fill': 'currentColor', 'fill-opacity': str(f[1])} for f in fills]
    paint = {'fill': '#000000'} if mask else (paints[0] if paints else None)
    line = {'class': edge[0], 'fill': 'currentColor', 'fill-opacity': str(edge[1])} if (edge and not mask) else None
    pin = {'fill': '#000000', 'fill-opacity': '0.001'}  # keeps the piece's bounds when nothing else is painted
    for i, name in enumerate(NAMES):
        cx, cy = i % 3, i // 3
        bx, by, bw, bh = xs[cx], ys[cy], ws[cx], hs[cy]   # the piece's bounds, with the band
        g = E.Element(f'{{{NS}}}g', {'id': prefix + name})
        E.SubElement(g, f'{{{NS}}}rect', {'x': str(bx), 'y': str(by), 'width': str(bw), 'height': str(bh), **(paint if (paint and mask and not P) else pin)})
        if mask and not P and (cx == 1 or cy == 1) and (cx, cy) != (1, 1):
            # (an edge of the mask a pixel in from the outer side, as its corners below: the piece keeps its bounds)
            first = g[0]
            E.SubElement(g, f'{{{NS}}}rect', {'x': str(bx + (1 if cx == 0 else 0)), 'y': str(by + (1 if cy == 0 else 0)),
                                             'width': str(bw - (1 if cx != 1 else 0)), 'height': str(bh - (1 if cy != 1 else 0)), **paint})
            first.set('fill', '#000000')
            first.set('fill-opacity', '0.001')
        # what is painted: the piece less the band on its outer sides
        x = bx + (PX if cx == 0 else 0)
        y = by + (PY if cy == 0 else 0)
        w = bw - (PX if cx != 1 else 0)
        h = bh - (PY if cy != 1 else 0)
        if cx != 1 and cy != 1:  # corner: a quarter disc around the inner corner of the piece
            px, py = (x + w if cx == 0 else x), (y + h if cy == 0 else y)   # centre of the arc
            ax, ay = (x if cx == 0 else x + w), (y if cy == 0 else y + h)   # outer corner
            sweep = 1 if (cx == 0) == (cy == 0) else 0
            if mask:
                g.remove(g[0])
                # (the mask, which gives the blur behind, a pixel in from the outer edge: KWin's blur reached a pixel
                # past the glass and the desktop showed there blurred and saturated, a bright line round every popup,
                # 2026-12-18. The piece keeps its bounds with a clear pin.)
                E.SubElement(g, f'{{{NS}}}rect', {'x': str(bx), 'y': str(by), 'width': str(bw), 'height': str(bh), **pin})
                mx, my = (ax + 1 if cx == 0 else ax - 1), (ay + 1 if cy == 0 else ay - 1)
                E.SubElement(g, f'{{{NS}}}path', {'d': f'M {mx},{py} A {r - 1},{r - 1} 0 0 {sweep} {px},{my} L {px},{py} Z', **paint})
                out.append(g)
                continue
            for one in paints:
                E.SubElement(g, f'{{{NS}}}path', {'d': f'M {ax},{py} A {r},{r} 0 0 {sweep} {px},{ay} L {px},{py} Z', **one})
            if line:
                ix, iy = (ax + 1 if cx == 0 else ax - 1), (ay + 1 if cy == 0 else ay - 1)
                d = (f'M {ax},{py} A {r},{r} 0 0 {sweep} {px},{ay} L {px},{iy} '
                     f'A {r - 1},{r - 1} 0 0 {1 - sweep} {ix},{py} Z')
                E.SubElement(g, f'{{{NS}}}path', {'d': d, **line})
        else:
            for one in ([] if mask else paints):
                E.SubElement(g, f'{{{NS}}}rect', {'x': str(x), 'y': str(y), 'width': str(w), 'height': str(h), **one})
            if line and (cx, cy) != (1, 1):
                if cy == 1:
                    E.SubElement(g, f'{{{NS}}}rect', {'x': str(x if cx == 0 else x + w - 1), 'y': str(y), 'width': '1', 'height': str(h), **line})
                else:
                    E.SubElement(g, f'{{{NS}}}rect', {'x': str(x), 'y': str(y if cy == 0 else y + h - 1), 'width': str(w), 'height': '1', **line})
        out.append(g)
    return out


HINTS = ['hint-top-margin', 'hint-bottom-margin', 'hint-left-margin', 'hint-right-margin']


SHADE = [(0, .2), (1 / 3, .1), (.5, .05), (7 / 12, .025), (1, 0)]  # the default style's popup shadow, from the edge outwards


def shadows(root, r, m=10):
    """Redraw the shadow of a popup for corners of radius r. The default style's pieces are cut for its own corners
    (6 px): round a rounder popup the shadow showed inside the corner, a grey wedge between the two curves. Each piece
    is the shadow (m px outside the popup) and a clear band under the popup as deep as the corner."""
    if not any(e.get('id') == 'shadow-topleft' for e in root.iter()):
        return
    ids = {'shadow-' + n for n in NAMES}
    for parent in list(root.iter()):
        for child in list(parent):
            if child.get('id') in ids:
                parent.remove(child)
    defs = E.SubElement(root, f'{{{NS}}}defs')
    s, ox, oy = m + r, 2000, 3000

    def stops(gradient, first):
        if first > 0:
            E.SubElement(gradient, f'{{{NS}}}stop', {'offset': f'{first:.4f}', 'stop-color': '#000000', 'stop-opacity': '0'})
        for at, alpha in SHADE:
            E.SubElement(gradient, f'{{{NS}}}stop', {'offset': f'{first + at * (1 - first):.4f}', 'stop-color': '#000000', 'stop-opacity': str(alpha)})

    def clear(g, x, y, w, h):
        E.SubElement(g, f'{{{NS}}}rect', {'x': str(x), 'y': str(y), 'width': str(w), 'height': str(h), 'fill': '#000000', 'fill-opacity': '0.001'})

    xs, ys = [ox, ox + s, ox + s + W], [oy, oy + s, oy + s + W]
    sizes = [s, W, s]
    for row in range(3):
        for col in range(3):
            name = NAMES[row * 3 + col]
            g = E.SubElement(root, f'{{{NS}}}g', {'id': 'shadow-' + name})
            x, y, w, h = xs[col], ys[row], sizes[col], sizes[row]
            clear(g, x, y, w, h)
            if row == 1 and col == 1:
                continue
            gid = f'ng-shadow-{name}'
            if row != 1 and col != 1:
                # a corner: a quarter ring round the centre of the popup's own corner
                cx, cy = (x + s if col == 0 else x), (y + s if row == 0 else y)
                dx, dy = (-1 if col == 0 else 1), (-1 if row == 0 else 1)
                gradient = E.SubElement(defs, f'{{{NS}}}radialGradient', {'id': gid, 'gradientUnits': 'userSpaceOnUse', 'cx': str(cx), 'cy': str(cy), 'r': str(s)})
                stops(gradient, r / s)
                sweep = 1 if dx * dy > 0 else 0
                d = (f'M {cx + dx * s},{cy} A {s},{s} 0 0 {sweep} {cx},{cy + dy * s} L {cx},{cy + dy * r} '
                     f'A {r},{r} 0 0 {1 - sweep} {cx + dx * r},{cy} Z')
                E.SubElement(g, f'{{{NS}}}path', {'d': d, 'fill': f'url(#{gid})'})
            else:
                # an edge: the shadow in the outer m px, from the popup's edge outwards
                if row != 1:
                    y1, y2 = (y + m, y) if row == 0 else (y + r, y + s)
                    box = (x, y if row == 0 else y + r, w, m)
                    ends = {'x1': '0', 'y1': str(y1), 'x2': '0', 'y2': str(y2)}
                else:
                    x1, x2 = (x + m, x) if col == 0 else (x + r, x + s)
                    box = (x if col == 0 else x + r, y, m, h)
                    ends = {'x1': str(x1), 'y1': '0', 'x2': str(x2), 'y2': '0'}
                gradient = E.SubElement(defs, f'{{{NS}}}linearGradient', {'id': gid, 'gradientUnits': 'userSpaceOnUse', **ends})
                stops(gradient, 0)
                E.SubElement(g, f'{{{NS}}}rect', {'x': str(box[0]), 'y': str(box[1]), 'width': str(box[2]), 'height': str(box[3]), 'fill': f'url(#{gid})'})


def redraw(rel, frames, drop=(), shadow=0, margins=0, group_marks=0, thick=0, to=''):
    """Replace the nine pieces of the given frames in one file of the default style.
    frames: list of (prefix, radius, fill, edge[, mask[, pad, margin]]); drop: prefixes whose pieces are removed
    altogether. A frame with a pad (a transparent band round it) gets its content margins as hints (margin: one
    number, or the one above and below and the one beside).
    group_marks: the sign of a task with more windows (the default's is a round "+") is two short marks side by side,
    this far from the panel's edge. thick: the room above and below the widgets of a panel after its margins separator.
    to: the name of the file written, where it is not the one read."""
    root = E.fromstring(gzip.open(f'{SRC}/{rel}.svgz').read())
    ids = {f[0] + n for f in frames for n in NAMES} | {p + n for p in drop for n in NAMES}
    ids |= {f[0] + h for f in frames if len(f) > 5 and f[5] for h in HINTS}
    for parent in list(root.iter()):
        for child in list(parent):
            if child.get('id') in ids:
                parent.remove(child)
    ox = 2000  # far from the default drawings, which stay in the file for the hints
    for f in frames:
        prefix, r, fill, edge = f[:4]
        mask = len(f) > 4 and f[4]
        pad = f[5] if len(f) > 5 else 0
        for g in pieces(prefix, r, ox, 2000, fill, edge, mask, pad):
            root.append(g)
        if pad:
            for i, h in enumerate(HINTS):
                horizontal = i < 2   # top and bottom: a bar as tall as the margin
                margin = f[6] if not isinstance(f[6], tuple) else f[6][0] if horizontal else f[6][1]  # (above and below, beside)
                E.SubElement(root, f'{{{NS}}}rect', {'id': prefix + h, 'x': str(ox + 40 * i), 'y': '1900', 'width': str(20 if horizontal else margin),
                                                     'height': str(margin if horizontal else 20), 'fill': '#000000', 'fill-opacity': '0.001'})
        ox += 2 * (r + (max(pad) if isinstance(pad, tuple) else pad)) + W + 10
    if group_marks:
        for parent in list(root.iter()):
            for child in list(parent):
                if child.get('id', '').startswith('group-expander-'):
                    parent.remove(child)
        # (as wide as the two marks, and as deep as the way to the edge: Plasma lays it against the edge)
        LONG, THICK, GAP = 6, 3, 3
        for i, side in enumerate(('bottom', 'top', 'left', 'right')):
            along, deep, x, y = 2 * LONG + GAP, group_marks + THICK, 2000 + 40 * i, 2600
            flat = side in ('bottom', 'top')
            g = E.SubElement(root, f'{{{NS}}}g', {'id': f'group-expander-{side}'})
            E.SubElement(g, f'{{{NS}}}rect', {'x': str(x), 'y': str(y), 'width': str(along if flat else deep), 'height': str(deep if flat else along),
                                             'fill': '#000000', 'fill-opacity': '0.001'})
            off = group_marks if side in ('top', 'left') else 0
            for k in (0, LONG + GAP):
                E.SubElement(g, f'{{{NS}}}rect', {'x': str(x + (k if flat else off)), 'y': str(y + (off if flat else k)),
                                                 'width': str(LONG if flat else THICK), 'height': str(THICK if flat else LONG), 'rx': '1.5',
                                                 'class': INK, 'fill': 'currentColor', 'fill-opacity': '0.80'})
    if shadow:
        shadows(root, shadow)
    if margins:
        # the content's margins of the default style's own hints, made this many pixels (its 4 left the content of a
        # panel's popup against the edge of its round corners, 2026-12-18)
        for el in root.iter():
            if el.get('id', '').startswith('hint-') and el.get('id', '').endswith('-margin'):
                horizontal = el.get('id') in ('hint-top-margin', 'hint-bottom-margin')
                el.set('height' if horizontal else 'width', str(margins))
    if thick:
        for el in root.iter():
            if el.get('id', '').startswith('thick-hint-') and el.get('id', '').endswith('-margin'):
                el.set('height', str(thick))  # (the two at the sides are drawn turned: their height is the way in)
    rel = to or rel
    os.makedirs(os.path.dirname(f'{DST}/{rel}'), exist_ok=True)
    with gzip.open(f'{DST}/{rel}.svgz', 'wb') as out:
        out.write(E.tostring(root, xml_declaration=True, encoding='utf-8'))


# the tones of the Breeze NG widget style (kstyle/breezehelper.cpp, renderNgButtonFrame)
sheet = 0.09 if GLASS else 0.08            # an ink sheet at rest
rim = (INK, 0.14) if GLASS else None        # Glass: a thin rim
hover = 0.06                                # a little more ink under the pointer
pressed = 0.18 if GLASS else 0.16
focus = (HL, 0.85)
R_BUTTON, R_ITEM, R_POPUP, R_TIP = 9, 7, 14, 9
PANEL_RADII = (6, 9, 18, 14)  # the panel's corners the settings offer (AuroraPanelCorners); the last one is left in place
popup_rim = 0.22 if AURORA else 0.16 if GLASS else 0.10
# (Aurora's translucent popups, 2026-12-18: the light line round the glass, over a coloured desktop, read as a see-through
# border with the shadow beyond it. Their edge is a denser band of the sheet's own colour instead: the glass ends in
# itself, as a slab does)
POPUP_EDGE = (BG, 0.92) if AURORA else (INK, popup_rim)  # (nearly whole: the blur behind does not reach its pixel, and a thinner one let the desktop through sharp)
# (Aurora: 50 % let the wallpaper through, boosted by the contrast effect's saturation: dark text on a strong blue,
# hard to read. The launcher and the panel popups hold as much sheet as the applications' menus)
glass_popup = 0.75 if AURORA else 0.62
# (Aurora: the popup's own sheet is readable by itself. Breeze NG's Kirigami plugin, where it runs, thins it to a fifth
# and lays the windows' glass, wash and lights over it (PlasmaLights), so that a popup is the same glass as a window.
# Without the plugin, as between an update and the next login, the popup is this plain sheet)
AURORA_POPUP_SVG = 0.75

# Aurora: the controls of the widget style's Aurora (the 2026-11-24 mockups), one SVG for light and dark schemes:
#   a key is the background colour with a veil of near white over it: white on a light scheme, a lighter grey key
#   on a dark one; a field is the background colour, dense: white, or a dark slot in the glass; a selection a sheet
#   of the accent; no rims but the keys' faint edge, no separator lines, no header and footer bands in the popups
KEY = [(BG, 0.70), (HLT, 0.22)]
# (2026-12-02, asked for: the glass of the panel, of the popups and of the tooltips takes a tinge of the accent, as the
# applications' menus and the lights of a window do: a thin sheet of the highlight colour over the background's)
TINGE = [(HL, 0.10)] if AURORA else []


def sheet_of(opacity):
    return [(BG, opacity)] + TINGE if TINGE else (BG, opacity)

KEY_EDGE = (INK, 0.12)

# popups (the panel's, the launcher) and tooltips
redraw('dialogs/background', [('', R_POPUP, sheet_of(1 if not GLASS else glass_popup), (INK, popup_rim)), ('mask-', R_POPUP, None, None, True)], shadow=R_POPUP, margins=8)
redraw('translucent/dialogs/background', [('', R_POPUP, sheet_of(AURORA_POPUP_SVG if AURORA else glass_popup if GLASS else 0.86), POPUP_EDGE), ('mask-', R_POPUP, None, None, True)], shadow=R_POPUP, margins=8)
redraw('widgets/tooltip', [('', R_TIP, sheet_of(1), (INK, popup_rim)), ('mask-', R_TIP, None, None, True)], shadow=R_TIP)
redraw('translucent/widgets/tooltip', [('', R_TIP, sheet_of(0.72 if GLASS else 0.9), (INK, popup_rim)), ('mask-', R_TIP, None, None, True)], shadow=R_TIP)

# the panel (Aurora): glass as the popups, the desktop showing through blurred (the default's is nearly solid)
if AURORA:
    # (see-through, the compositor's blur behind it, under a light mask: a little of the background colour and a veil of
    # near white, frost on a light scheme and a lighter glass on a dark one)
    # (the floor, readable by itself: Breeze NG's plugin adds to it, up to the density of the settings)
    # (rounded as the popups: seen when the panel floats; against a screen edge Plasma draws no corners)
    # (its shadow too, for the same corners: the default's is cut for 6 px, and round a floating panel it showed as a
    # dark wedge on the clear corner, between the two curves)
    # (2026-12-18, asked for: a dark grey on a dark scheme, lighter on a light one. It was a quarter of the background
    # with 22 % of near white and the accent's tinge over it: a lighter glass, blue over a blue wallpaper. Now the
    # background alone, dense; the colour comes from the faint halos of Breeze NG's plugin)
    # (the plugin counts this sheet as the floor of the panel's density, and adds the rest up to the settings' density,
    # 85 % by default: 40 %, the least the settings offer, so that every density they offer shows. At 85 % every lower
    # setting painted the same; review. Keep the two in step)
    # (2026-12-19, issue #26: Plasma draws no panel thinner than its background's two corners, and with the popups'
    # 14 px corners the panel stopped at 55 px. The corners are an option of the settings, AuroraPanelCorners: the panel
    # is drawn here for each radius, kept in ng/, and the settings put the one chosen in the place of this file, in the
    # user's own data folder, and restart Plasma. The file in its place is the default, the popups' 14 px.)
    # (2026-12-24, the panel of the "Vetrina" mock-up: a fine lit edge all round, near white on both schemes, as the
    # menu's; on a light scheme the plugin makes it brighter. Its 18 px corners are one more choice; the default stays,
    # as the settings' own 14 px are written in the file of whoever pressed Apply once)
    # (10 px above and below the widgets after the separator, 8 in the default style: on a panel of 50 px the icon of a
    # widget of one icon, "show the desktop", came out at 32 px beside the tray's of 22)
    os.makedirs(f'{DST}/ng', exist_ok=True)
    for r_panel in PANEL_RADII:
        redraw('translucent/widgets/panel-background', [('', r_panel, (BG, 0.40), (HLT, 0.24)), ('mask-', r_panel, None, None, True)], shadow=r_panel, thick=10)
        shutil.copyfile(f'{DST}/translucent/widgets/panel-background.svgz', f'{DST}/ng/panel-background-{r_panel}.svgz')

# buttons: raised ones (normal, pressed, with hover and focus drawn over them) and flat ones (toolbutton-*)
if AURORA:
    # (2026-12-15: the buttons of the widget style since its pills, Helper::renderNgButtonFrame: a pill of a veil a
    # little denser than a field's, 13 % of white on a dark scheme, no edge; more of it under the pointer and when
    # pressed. They were the keys of 2026-11-24 here still, a grey sheet with an edge and corners of 9 px, beside
    # applications whose buttons are pills. A thin sheet of the background under the veil keeps a button apart
    # from the frost on a light scheme, where white on white would not show.)
    R_PILL = 15
    PILL_KEY = [(BG, 0.15), (HLT, 0.13)]
    redraw('widgets/button', [
        ('normal-', R_PILL, PILL_KEY, None),
        ('pressed-', R_PILL, [(BG, 0.15), (HLT, 0.21)], None),
        ('hover-', R_PILL, (HLT, 0.05), None),
        ('focus-', R_PILL, None, ('ColorScheme-ButtonHover', 1.0)),
        ('mask-normal-', R_PILL, None, None, True),
        ('toolbutton-hover-', R_PILL, (INK, 0.06), None),
        ('toolbutton-pressed-', R_PILL, PILL_KEY, None),
        ('toolbutton-focus-', R_PILL, None, ('ColorScheme-ButtonHover', 1.0)),
    ], drop=('shadow-',))
else:
  redraw('widgets/button', [
    ('normal-', R_BUTTON, (INK, sheet), rim),
    ('pressed-', R_BUTTON, (INK, pressed), (INK, 0.26) if GLASS else None),
    ('hover-', R_BUTTON, (INK, hover), (INK, 0.22) if GLASS else None),
    ('focus-', R_BUTTON, None, focus),
    ('mask-normal-', R_BUTTON, None, None, True),
    ('toolbutton-hover-', R_BUTTON, (INK, sheet), rim),
    ('toolbutton-pressed-', R_BUTTON, (INK, pressed), (INK, 0.22) if GLASS else None),
    ('toolbutton-focus-', R_BUTTON, None, focus),
  ], drop=('shadow-',))

# list items (the launcher's applications and categories, the panel popups' lists)
redraw('widgets/viewitem', [
    ('normal-', R_ITEM, None, None),
    ('hover-', R_ITEM, (INK, 0.05 if AURORA else sheet), None if AURORA else rim),
    ('selected-', R_ITEM, (HL, 0.26 if AURORA else 0.30), None if AURORA else (HL, 0.45) if GLASS else None),
    ('selected+hover-', R_ITEM, (HL, 0.34 if AURORA else 0.38), None if AURORA else (HL, 0.55) if GLASS else None),
])

# menu bar items (application menus in the panel)
redraw('widgets/menubaritem', [
    ('normal-', R_ITEM, None, None),
    ('hover-', R_ITEM, (INK, sheet), rim),
    ('pressed-', R_ITEM, (INK, pressed), (INK, 0.22) if GLASS else None),
])

# fields (the launcher's search)
# (Aurora: the pill field of the widget style, Helper::renderAuroraPillField: a veil of ink, a little more under the
# pointer, a ring of the accent with the focus; round ends for a field 30 px high, which the launcher's search is)
R_FIELD = 15 if AURORA else R_BUTTON
redraw('widgets/lineedit', [
    ('base-', R_FIELD, (INK, 0.09) if AURORA else (INK, 0.06), None if AURORA else rim),
    ('hover-', R_FIELD, (INK, 0.05) if AURORA else None, None if AURORA else (INK, 0.24)),
    ('focus-', R_FIELD, None, (HL, 1.0) if AURORA else focus),
    ('focusframe-', R_FIELD, None, (HL, 1.0) if AURORA else focus),
])

# tabs (the launcher's Applications / Places)
# (Aurora: the active tab is a key, as the segments of the widget style's page tabs, a little inside its tab: the system
# tray's open applet is shown with it too, and filling the cell it reached into the icons beside)
if AURORA:
    # (2026-12-15: a sheet of the accent, as what is chosen is in the widget style, and no longer a grey key: behind
    # the system tray's open applet, and behind the active application in the task manager below, the grey read as
    # a button and not as "this one")
    # (0.34 at first: "più carina, ma poco visibile" on the panel's own blue. And further in along the panel than
    # across it: behind the whole tray, with the popup of the hidden icons open, it reached the widget beside the
    # tray, the updates' icon in his panel, and overlapped it.)
    CHOSEN = ('ColorScheme-ButtonHover', 0.58)
    # (the label's room beside is counted from the tab's edge, not from the drawn key's: 8 px of it are the band round the
    # key. With 7 in all the launcher's "Applications" touched both ends of its key, 2026-12-16)
    redraw('widgets/tabbar', [(f'{side}-active-tab-', R_ITEM, CHOSEN, None, False, (8, 3) if side in ('north', 'south') else (3, 8),
                               (R_ITEM, 8 + 9) if side in ('north', 'south') else R_ITEM) for side in ('north', 'south', 'east', 'west')])
    # (on the panel, behind the clock or the tray's icon whose popup is open, the soft tile of the active program instead of
    # that full accent, 2026-12-24: a picture of our own with the same names, which Breeze NG's plugin puts in the
    # place of the tabs' there, panelHighlights. Its band beside is the way the tray lays it past the icon's cell)
    CHOSEN_BAND = (11, 6)
    redraw('widgets/tabbar', [(f'{side}-active-tab-', 12, ('ColorScheme-ButtonHover', 0.28), None, False,
                               CHOSEN_BAND if side in ('north', 'south') else CHOSEN_BAND[::-1], R_ITEM) for side in ('north', 'south', 'east', 'west')],
           to='widgets/panel-chosen')
else:
    redraw('widgets/tabbar', [(f'{side}-active-tab-', R_ITEM, (INK, 0.12), rim) for side in ('north', 'south', 'east', 'west')])

# the task manager's buttons (Aurora), as the panel of the "Vetrina" mock-up (2026-12-24): a soft tile with round
# corners under the glyph, 44 x 38 px on a panel of 50, and no edges: a veil of ink for an open window, the accent, as
# thin, for the active one, more of the same under the pointer; a minimised one is hardly there. Its place says "open",
# the short mark of Breeze NG's plugin (ChosenGradient) says how. (Before, since 2026-12-18 and 22: outlined keys of the
# scheme's background; dark icons need no such sheet under them on tiles as thin as these)
#   launcher-hover  a pinned program with no window, under the pointer: the task manager asks for that name and not for
#   "hover", and without it such a program did not answer the pointer at all
#   attention  the scheme's orange; progress  more ink, growing from the start of the tile (with small corners, to be
#   drawn narrow: Breeze NG's plugin gives it the tile's, PanelProgress)
# The room of the content is not the tile's: a glyph of 22 px on panels from 42 to 51 px, and beside it only the tile's
# own band, so that the sign of a program that plays stays at the glyph's corner and not on it.
if AURORA:
    ACCENT = 'ColorScheme-ButtonHover'
    TASK_R, TASK_BAND, TASK_MARGIN = 12, (3, 6), (10, 5)   # (band: beside, above and below; margin: above and below, beside)
    TASK_STATES = (('normal', (INK, 0.08)), ('normal-hover', (INK, 0.14)),
                   ('focus', (ACCENT, 0.28)), ('focus-hover', (ACCENT, 0.36)),
                   ('hover', (INK, 0.11)), ('launcher-hover', (INK, 0.11)), ('minimized', (INK, 0.03)),
                   ('attention', ('ColorScheme-NeutralText', 0.36)), ('attention-hover', ('ColorScheme-NeutralText', 0.44)),
                   ('progress', (INK, 0.20)))
    redraw('widgets/tasks', [(f'{loc}{state}-', 4 if state == 'progress' else TASK_R, fill, None, False, TASK_BAND[::-1] if loc in ('east-', 'west-') else TASK_BAND,
                              TASK_MARGIN[::-1] if loc in ('east-', 'west-') else TASK_MARGIN)
                             for loc in ('', 'north-', 'east-', 'west-')
                             for state, fill in TASK_STATES], group_marks=(TASK_BAND[1] + 2))
else:
    # (Soft and Glass: the corners and the tones of the active tab above, which is the tile of the launcher and of the
    # tray when open. Plasma's own tiles are square: the two stood side by side on the panel)
    TASK_BAND, TASK_MARGIN = (1, 0), (4, 5)
    ACCENT = 'ColorScheme-ButtonHover'
    TASK_STATES = (('normal', (INK, sheet), rim), ('normal-hover', (INK, sheet + hover), rim),
                   ('focus', (ACCENT, 0.34), rim), ('focus-hover', (ACCENT, 0.42), rim),
                   ('hover', (INK, sheet), rim), ('launcher-hover', (INK, sheet), rim), ('minimized', (INK, 0.03), None),
                   ('attention', ('ColorScheme-NeutralText', 0.36), None), ('attention-hover', ('ColorScheme-NeutralText', 0.44), None),
                   ('progress', (INK, 0.20), None))
    redraw('widgets/tasks', [(f'{loc}{state}-', R_ITEM, fill, edge, False, TASK_BAND[::-1] if loc in ('east-', 'west-') else TASK_BAND,
                              TASK_MARGIN[::-1] if loc in ('east-', 'west-') else TASK_MARGIN)
                             for loc in ('', 'north-', 'east-', 'west-')
                             for state, fill, edge in TASK_STATES])

# the header and footer bands of the panel popups (the launcher's user and search row, its tabs and buttons): a
# lighter band with a line under it. Aurora: nothing, the popup is one sheet of glass
if AURORA:
    redraw('widgets/plasmoidheading', [('header-', 6, None, None), ('footer-', 6, None, None)])

# scroll bars (the launcher's lists, the panel popups'): the default slider is a solid grey bar with a white rim, a
# bright line on the glass. A pill of ink with no rim, a little more ink under the pointer, and no groove
R_SCROLL = 3
redraw('widgets/scrollbar', [
    ('slider-', R_SCROLL, (INK, 0.26 if GLASS else 0.30), None),
    ('mouseover-slider-', R_SCROLL, (INK, 0.42 if GLASS else 0.45), None),
    ('background-vertical-', R_SCROLL, None, None),
    ('background-horizontal-', R_SCROLL, None, None),
])

# Aurora: the controls of the widget style (2026-12-04, "Pillola piena"), for what Plasma draws itself: the switches,
# sliders and progress bars of the panel's popups were still the default style's (a dark knob on a thin groove) beside
# applications whose own are pills; asked for with a picture of the network popup, 2026-12-15.
#   switch       a pill 24 px high, the veil of a field; the accent fills it from its start to the knob; the knob a
#                white disc of 18 px inside the pill (a switch is a slider of two positions)
#   slider       the same pill and knob
#   progress     a pill 10 px high, veil and accent
#   radio        18 px: a disc of the veil, of the accent with a white dot when chosen
# These files are written whole, not the default's with some pieces replaced: nothing of the default's shapes is used.
def blank(rel):
    """A new picture for rel: only the colour scheme's stylesheet of the default one is kept."""
    old = E.fromstring(gzip.open(f'{SRC}/{rel}.svgz').read())
    root = E.Element(f'{{{NS}}}svg', {'width': '600', 'height': '200', 'viewBox': '0 0 600 200', 'version': '1.1'})
    defs = E.SubElement(root, f'{{{NS}}}defs')
    for node in old.iter():
        if node.get('id') == 'current-color-scheme':
            defs.append(node)
            break
    else:
        raise SystemExit(f'{rel}: the default picture has no colour scheme stylesheet')
    return root


def write(rel, root):
    os.makedirs(os.path.dirname(f'{DST}/{rel}'), exist_ok=True)
    with gzip.open(f'{DST}/{rel}.svgz', 'wb') as out:
        out.write(E.tostring(root, xml_declaration=True, encoding='utf-8'))


def paint_of(colour, opacity=1.0):
    if colour.startswith('#'):
        return {'fill': colour, 'fill-opacity': str(opacity)}
    return {'class': colour, 'fill': 'currentColor', 'fill-opacity': str(opacity)}


def box(root, name, x, y, w, h):
    """An element that is only its size: a hint, or the bounds of something drawn inside it."""
    g = E.SubElement(root, f'{{{NS}}}g', {'id': name})
    E.SubElement(g, f'{{{NS}}}rect', {'x': str(x), 'y': str(y), 'width': str(w), 'height': str(h), 'fill': '#000000', 'fill-opacity': '0.001'})
    return g


def disc(g, cx, cy, r, colour, opacity=1.0, ring=0):
    """A disc, or a ring of that width just inside the radius."""
    if ring:
        E.SubElement(g, f'{{{NS}}}path', {'d': f'M {cx - r},{cy} a {r},{r} 0 1 0 {2 * r},0 a {r},{r} 0 1 0 {-2 * r},0 z '
                                               f'M {cx - r + ring},{cy} a {r - ring},{r - ring} 0 1 1 {2 * (r - ring)},0 a {r - ring},{r - ring} 0 1 1 {-2 * (r - ring)},0 z',
                                          'fill-rule': 'evenodd', **paint_of(colour, opacity)})
    else:
        E.SubElement(g, f'{{{NS}}}circle', {'cx': str(cx), 'cy': str(cy), 'r': str(r), **paint_of(colour, opacity)})


def knobs(root, names, x, y, side=24, knob=18):
    """The knob of a switch or a slider in its states: (at rest, hover, pressed, focus, shadow) element names."""
    rest, over, down, focused, shade = names
    for i, (name, parts) in enumerate((
            (rest, [(knob / 2, '#ffffff', 1.0, 0)]),
            (over, [(knob / 2, '#ffffff', 1.0, 0), (knob / 2 + 2, HL, 0.55, 2)]),
            (down, [(knob / 2 - 1, '#ffffff', 1.0, 0)]),
            (focused, [(knob / 2 + 3, HL, 0.9, 2)]),
            (shade, [(knob / 2 + 1, '#000000', 0.22, 0)]))):
        if not name:
            continue
        g = box(root, name, x + i * (side + 6), y, side, side)
        for r, colour, opacity, ring in parts:
            disc(g, x + i * (side + 6) + side / 2, y + side / 2 + (1 if name == shade else 0), r, colour, opacity, ring)


if AURORA:
    VEIL = (INK, 0.11)
    PILL = 24
    # (the accent as the widget style fills its pills with, Helper::auroraFill: the highlight's hue made light on a
    # dark scheme. The scheme's own colour nearest to it is the one its buttons take under the pointer; the
    # selection's background, ColorScheme-Highlight, is a deep blue on a dark scheme, and a switch that is on was
    # hardly told from one that is off)
    ACC = 'ColorScheme-ButtonHover'
    # Each in the sizes of the settings (SliderStyle of the widget style; Metrics::Slider_*): the full pill; the small
    # one; for the slider also the slim one, a line 6 px thick from knob to knob (the band of 4 px at its ends). Plasma
    # asks for the full ones: ng/kirigami-platform gives it the others (ControlSize), files of their own beside them
    def knob_names(way):
        return (f'{way}-slider-handle', f'{way}-slider-hover', None, f'{way}-slider-focus', f'{way}-slider-shadow')

    for suffix, pill, knob, width in (('', PILL, 18, 46), ('-small', 16, 12, 32)):
        # (Plasma draws the switch's bar 2 px shorter than this hint: 44 and 30, as the widget style's)
        root = blank('widgets/switch')
        for g in pieces('inactive-', pill // 2, 10, 10, VEIL, None) + pieces('active-', pill // 2, 80, 10, (ACC, 1.0), None):
            root.append(g)
        box(root, 'hint-bar-size', 10, 50, width, pill)
        box(root, 'hint-stretch-borders', 60, 50, 4, 4)
        knobs(root, ('handle', 'handle-hover', 'handle-pressed', 'handle-focus', 'handle-shadow'), 10, 90, pill, knob)
        write(f'widgets/switch{suffix}', root)

        root = blank('widgets/slider')
        for g in pieces('groove-', pill // 2, 10, 10, VEIL, None) + pieces('groove-highlight-', pill // 2, 80, 10, (ACC, 1.0), None):
            root.append(g)
        box(root, 'hint-handle-size', 10, 50, pill, pill)
        box(root, 'hint-tile-center', 60, 50, 4, 4)
        knobs(root, knob_names('horizontal'), 10, 90, pill, knob)
        knobs(root, knob_names('vertical'), 10, 130, pill, knob)
        write(f'widgets/slider{suffix}', root)
    for suffix, band in (('-slim', (4, 0)), ('-slim-vertical', (0, 4))):
        root = blank('widgets/slider')
        for g in pieces('groove-', 3, 10, 10, (INK, 0.18), None, pad=band) + pieces('groove-highlight-', 3, 80, 10, (ACC, 1.0), None, pad=band):
            root.append(g)
        box(root, 'hint-handle-size', 10, 50, PILL, PILL)
        box(root, 'hint-tile-center', 60, 50, 4, 4)
        knobs(root, knob_names('horizontal'), 10, 90, PILL, 16)
        knobs(root, knob_names('vertical'), 10, 130, PILL, 16)
        write(f'widgets/slider{suffix}', root)

    root = blank('widgets/bar_meter_horizontal')
    for g in pieces('bar-inactive-', 5, 10, 10, VEIL, None) + pieces('bar-active-', 5, 80, 10, (ACC, 1.0), None):
        root.append(g)
    box(root, 'hint-bar-size', 10, 50, 30, 10)
    box(root, 'hint-tile-center', 60, 50, 4, 4)
    write('widgets/bar_meter_horizontal', root)

    root = blank('widgets/radiobutton')
    SIDE = 18
    box(root, 'hint-size', 10, 50, SIDE, SIDE)
    for i, (name, parts) in enumerate((
            ('normal', [(SIDE / 2, INK, 0.14, 0)]),
            ('checked', [(SIDE / 2, ACC, 1.0, 0)]),
            ('symbol', [(3.5, '#ffffff', 1.0, 0)]),
            ('hover', [(SIDE / 2, INK, 0.08, 0)]),
            ('focus', [(SIDE / 2 , ACC, 0.9, 2)]),
            ('shadow', []))):
        g = box(root, name, 10 + i * (SIDE + 6), 10, SIDE, SIDE)
        for r, colour, opacity, ring in parts:
            disc(g, 10 + i * (SIDE + 6) + SIDE / 2, 10 + SIDE / 2, r, colour, opacity, ring)
    write('widgets/radiobutton', root)

# separator lines (the launcher's, the panel popups'): the default draws them in the scheme's frame colour, black
# lines on a dark glass. Breeze NG has no separator lines: a breath of ink, enough to tell two areas apart (Aurora: none,
# the areas are told apart by their tone)
line = gzip.open(f'{SRC}/widgets/line.svgz').read().decode()
line = line.replace('class="ColorScheme-Frame"\n       style="fill:currentColor"', f'class="{INK}"\n       style="fill:currentColor;fill-opacity:{0 if AURORA else 0.07}"')
if 'fill-opacity' in line:
    with gzip.open(f'{DST}/widgets/line.svgz', 'wb') as out:
        out.write(line.encode())
else:
    print('warning: the default line.svgz has changed, separator lines left as they are', file=sys.stderr)

json.dump({'KPlugin': {'Id': f'breeze-ng-{VARIANT}', 'Name': f'Breeze NG {VARIANT.capitalize()}',
                       'Description': 'The look of the Breeze NG widget style for Plasma: popups, buttons, lists, fields',
                       'Authors': [{'Name': 'Morzilla'}], 'License': 'LGPL-2.0-or-later', 'Version': '1.0',
                       'Website': 'https://github.com/Morzilla/breeze-ng'},
           'X-Plasma-API': '5.0'}, open(f'{DST}/metadata.json', 'w'), indent=4)
# (a default style without a plasmarc, as Fedora's: the effects' groups are written all the same)
if os.path.exists(f'{SRC}/plasmarc') or GLASS:
    rc = open(f'{SRC}/plasmarc').read() if os.path.exists(f'{SRC}/plasmarc') else '[ContrastEffect]\nenabled=true\ncontrast=1.0\nsaturation=1.5\n\n[AdaptiveTransparency]\nenabled=true\n'
    if GLASS:
        # the blur behind the popups at its own colours: the default saturation (1.5) turned a blue wallpaper into a
        # strong blue under the text
        # (whatever the default's value: only the key of the ContrastEffect group carries this name)
        rc = re.sub(r'(?m)^saturation=.*$', 'saturation=1.0', rc)
    if AURORA:
        # (Aurora: no contrast effect at all. The windows have the blur only, and with it a popup came out whiter and
        # more uniform than a window of the same glass, the wallpaper hardly showing through)
        rc = re.sub(r'(?ms)^(\[ContrastEffect\][^\[]*?)^enabled=true', r'\1enabled=false', rc)
        # (Aurora: the panel stays glass when a window touches it. With adaptive transparency Plasma laid the style's
        # solid/widgets/panel-background over it, which this style does not draw: the default's, nearly black on a
        # dark scheme, without the accent's tinge and without the lights, which the glass frame carries and Plasma
        # hides then. Asked for 2026-12-18: "sempre vetro", as Aurora's windows stay glass when maximised. Plasma then
        # treats every panel as translucent and does not offer the choice of opacity in the panel's settings)
        if re.search(r'(?m)^\[AdaptiveTransparency\]', rc):
            rc = re.sub(r'(?ms)^(\[AdaptiveTransparency\][^\[]*?)^enabled=true', r'\1enabled=false', rc)
        else:
            rc = rc.rstrip('\n') + '\n\n[AdaptiveTransparency]\nenabled=false\n'
    open(f'{DST}/plasmarc', 'w').write(rc)
print('written', DST)
