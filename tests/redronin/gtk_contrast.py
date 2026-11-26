#!/usr/bin/env python3
"""Legibility of the DEsk GTK theme, by day (paper) and at night (ink).

Reads the two palettes in themes/gtk/DEsk/colours -- the only place the
theme's colours are written -- and checks the pairs that the rules in
gtk-3.0/desk.css and gtk-4.0/desk.css put together (a text colour on the
surface it is drawn on) against WCAG 2.x contrast:

  text  4.5:1  body text: labels, menu items, buttons, entries, tabs
  ui    3:1    graphics that carry meaning: check marks, scroll bars,
               the focus edge of a field, the edge of a check box
  info  --     disabled things (WCAG 1.4.3 exempts them): only reported

A palette value may be a hex colour, rgb()/rgba(), @another or GTK's
shade(@another, factor).
A thing with a fill and an edge (a|b) passes on the better of the two.
A translucent colour is laid over the surface it sits on before measuring.
Both palettes must define the same names (one set of rules draws both).

Ink, the night variant, has to pass everything. Paper is the day look as
it was before ink existed and is kept pixel for pixel, so the pairs it
already failed are listed in PAPER_KNOWN and reported, not failed; any
other paper failure fails the run.

Usage: tests/redronin/gtk_contrast.py [-v]     exit 0 = all pass
"""
import colorsys
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
COLOURS = os.path.join(HERE, "..", "..", "themes", "gtk", "DEsk", "colours")

# (foreground, background, kind, where) -- a background may be "a over b"
PAIRS = [
    # the paper (window) and what is written on (views, entries)
    ("theme_fg_color", "theme_bg_color", "text", "window text"),
    ("theme_text_color", "theme_base_color", "text", "lists, text views, entries"),
    ("theme_unfocused_fg_color", "theme_unfocused_bg_color", "text", "unfocused window"),
    ("theme_unfocused_text_color", "theme_unfocused_base_color", "text", "unfocused views"),
    ("theme_selected_fg_color", "theme_selected_bg_color", "text", "selection, menu item under pointer"),
    ("theme_unfocused_selected_fg_color", "theme_unfocused_selected_bg_color", "text", "selection, backdrop"),
    ("desk_link", "theme_base_color", "text", "link in a view"),
    ("desk_link", "theme_bg_color", "text", "link in a window"),
    ("desk_link_visited", "theme_base_color", "text", "visited link"),
    ("error_color", "theme_bg_color", "text", "error text"),
    ("error_color", "theme_base_color", "text", "error text in a view"),
    ("warning_color", "theme_bg_color", "text", "warning text"),
    ("success_color", "theme_bg_color", "text", "success text"),
    # bars
    ("theme_fg_color", "desk_bar_top", "text", "header bar, top"),
    ("theme_fg_color", "desk_bar_bottom", "text", "header bar, bottom"),
    ("desk_bar_backdrop_fg", "desk_bar_backdrop_top", "text", "header bar, backdrop"),
    ("desk_bar_backdrop_fg", "desk_bar_backdrop_bottom", "text", "header bar, backdrop"),
    ("desk_fg_muted", "desk_statusbar_bg", "text", "status bar"),
    ("desk_fg_muted", "desk_colhead_top", "text", "list column heading"),
    ("desk_fg_muted", "desk_colhead_bottom", "text", "list column heading"),
    # buttons
    ("theme_fg_color", "desk_button_top", "text", "button"),
    ("theme_fg_color", "desk_button_bottom", "text", "button"),
    ("theme_fg_color", "desk_button_hover_top", "text", "button, hover"),
    ("theme_fg_color", "desk_button_hover_bottom", "text", "button, hover"),
    ("theme_fg_color", "desk_button_active_top", "text", "button, pressed"),
    ("theme_fg_color", "desk_button_active_bottom", "text", "button, pressed"),
    ("theme_fg_color", "desk_flat_hover_top", "text", "flat button, hover"),
    ("theme_fg_color", "desk_flat_hover_bottom", "text", "flat button, hover"),
    ("theme_fg_color", "desk_flat_checked_top", "text", "flat button, on"),
    ("theme_fg_color", "desk_flat_checked_bottom", "text", "flat button, on"),
    ("desk_on_brass", "desk_brass_top", "text", "toggle on / suggested, top"),
    ("desk_on_brass", "desk_brass_mid", "text", "toggle on, bottom"),
    ("desk_on_brass", "desk_brass", "text", "suggested, bottom"),
    ("desk_on_brass", "desk_brass_hover_top", "text", "suggested, hover"),
    ("desk_on_shu", "desk_shu_top over desk_shu_bg", "text", "destructive, top"),
    ("desk_on_shu", "desk_shu_bottom over desk_shu_bg", "text", "destructive, bottom"),
    # menus, popovers, tooltips
    ("theme_fg_color", "desk_popover_bg", "text", "menu, popover"),
    ("desk_tooltip_fg", "desk_tooltip_bg over theme_bg_color", "text", "tooltip"),
    # side pane, tabs
    ("desk_sidebar_fg", "desk_sidebar_bg", "text", "side pane"),
    ("desk_sidebar_fg", "desk_brass@0.15 over desk_sidebar_bg", "text", "side pane row, hover (GTK 4)"),
    ("desk_tab_fg", "desk_tabs_bg", "text", "notebook tab"),
    ("theme_fg_color", "desk_tabs_bg", "text", "notebook tab, hover"),
    # news bars
    ("theme_fg_color", "desk_info_bg", "text", "info bar"),
    ("theme_fg_color", "desk_warn_bg", "text", "warning bar"),
    ("desk_on_error", "desk_error_bg", "text", "error bar"),
    ("theme_fg_color", "desk_sheen over desk_button_bottom", "text", "button on a news bar, top"),
    # libadwaita's names (GTK 4 custom properties and libadwaita programs)
    ("window_fg_color", "window_bg_color", "text", "libadwaita window"),
    ("view_fg_color", "view_bg_color", "text", "libadwaita view"),
    ("headerbar_fg_color", "headerbar_bg_color", "text", "libadwaita header bar"),
    ("headerbar_fg_color", "headerbar_backdrop_color", "text", "libadwaita header bar, backdrop"),
    ("sidebar_fg_color", "sidebar_bg_color", "text", "libadwaita sidebar"),
    ("sidebar_fg_color", "sidebar_backdrop_color", "text", "libadwaita sidebar, backdrop"),
    ("secondary_sidebar_fg_color", "secondary_sidebar_bg_color", "text", "libadwaita secondary sidebar"),
    ("card_fg_color", "card_bg_color", "text", "card"),
    ("dialog_fg_color", "dialog_bg_color", "text", "dialog"),
    ("popover_fg_color", "popover_bg_color", "text", "libadwaita popover"),
    ("thumbnail_fg_color", "thumbnail_bg_color", "text", "thumbnail"),
    ("desk_overview_fg", "desk_overview_bg", "text", "tab overview"),
    ("accent_fg_color", "accent_bg_color", "text", "accent button"),
    ("accent_color", "view_bg_color", "text", "accent text in a view"),
    ("accent_color", "window_bg_color", "text", "accent text in a window"),
    ("destructive_fg_color", "destructive_bg_color", "text", "destructive button"),
    ("destructive_color", "view_bg_color", "text", "destructive text"),
    ("success_fg_color", "success_bg_color", "text", "success button"),
    ("warning_fg_color", "warning_bg_color", "text", "warning button"),
    ("error_fg_color", "error_bg_color", "text", "error button"),
    # graphics that carry meaning
    ("desk_on_brass", "desk_brass_top", "ui", "check mark, top"),
    ("desk_on_brass", "desk_brass", "ui", "check mark, bottom"),
    ("theme_selected_bg_color", "theme_base_color", "ui", "focused field's edge"),
    ("desk_entry_border", "theme_base_color", "ui", "field's edge"),
    ("desk_check_border", "theme_bg_color", "ui", "check box's edge"),
    ("desk_scroll", "theme_base_color", "ui", "scroll bar in a view"),
    ("desk_scroll", "theme_bg_color", "ui", "scroll bar in a window"),
    ("desk_brass|desk_brass_border", "desk_trough_bg", "ui", "progress fill (or its edge) on its trough"),
    ("desk_knob_bottom|desk_knob_border", "desk_switch_bg", "ui", "switch knob (or its edge), off"),
    # disabled: reported only
    ("insensitive_fg_color", "insensitive_bg_color", "info", "disabled"),
    ("insensitive_fg_color", "desk_button_disabled_bg", "info", "disabled button"),
    ("insensitive_fg_color", "insensitive_base_color", "info", "disabled entry"),
]

MINIMUM = {"text": 4.5, "ui": 3.0, "info": 0.0}

# paper's pairs that fell short before ink existed (the day look is kept
# exactly; see the module's docstring)
PAPER_KNOWN = {
    ("theme_selected_fg_color", "theme_selected_bg_color"),
    ("theme_unfocused_selected_fg_color", "theme_unfocused_selected_bg_color"),
    ("warning_color", "theme_bg_color"),
    ("success_color", "theme_bg_color"),
    ("desk_knob_bottom|desk_knob_border", "desk_switch_bg"),
    ("desk_on_brass", "desk_brass_top"),
    ("desk_on_brass", "desk_brass_mid"),
    ("desk_on_brass", "desk_brass"),
    ("desk_on_brass", "desk_brass_hover_top"),
    ("desk_on_shu", "desk_shu_top over desk_shu_bg"),
    ("desk_on_error", "desk_error_bg"),
    ("accent_fg_color", "accent_bg_color"),
    ("warning_fg_color", "warning_bg_color"),
    ("desk_entry_border", "theme_base_color"),
    ("desk_check_border", "theme_bg_color"),
    ("desk_scroll", "theme_base_color"),
    ("desk_scroll", "theme_bg_color"),
}

# At night brass and shu are drawn from the names GTK knows, so that a user's
# stylesheet that recolours the accent or destructive buttons recolours them
# too and keeps its own label on them (the user's colours, not the desk's,
# then decide the contrast). These must stay references.
INK_FOLLOWS = {
    "desk_brass": "@theme_selected_bg_color",
    "desk_on_brass": "@theme_selected_fg_color",
    "desk_shu_bg": "@destructive_bg_color",
    "desk_on_shu": "@destructive_fg_color",
    "desk_on_error": "@error_fg_color",
    "desk_error_bg": "@error_bg_color",
}


class Missing(Exception):
    """A pair names a colour the palette does not define."""


DEFINE = re.compile(r"@define-color\s+([A-Za-z0-9_-]+)\s+([^;]+);")


def parse(path):
    text = re.sub(r"/\*.*?\*/", "", open(path, encoding="utf-8").read(), flags=re.S)
    return {name: value.strip() for name, value in DEFINE.findall(text)}


def colour(value, palette, seen=()):
    """A palette value as (r, g, b, a), 0-255 and 0-1."""
    value = value.strip()
    if value.startswith("@"):
        name = value[1:]
        if name not in palette:
            raise Missing(name)
        if name in seen:
            raise ValueError("colour loop at @" + name)
        return colour(palette[name], palette, seen + (name,))
    m = re.fullmatch(r"shade\(\s*(.+?)\s*,\s*([\d.]+)\s*\)", value)
    if m:
        return shade(colour(m.group(1), palette, seen), float(m.group(2)))
    m = re.fullmatch(r"#([0-9a-fA-F]{6})", value)
    if m:
        h = m.group(1)
        return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), 1.0)
    m = re.fullmatch(r"rgba?\(\s*([\d.]+)\s*,\s*([\d.]+)\s*,\s*([\d.]+)\s*(?:,\s*([\d.]+)\s*)?\)", value)
    if m:
        r, g, b = (float(m.group(i)) for i in (1, 2, 3))
        return (r, g, b, float(m.group(4)) if m.group(4) else 1.0)
    raise ValueError("cannot read colour %r" % value)


def shade(rgba, factor):
    """GTK's shade(): lightness and saturation (HLS) times factor, clamped."""
    r, g, b, a = rgba
    h, l, s = colorsys.rgb_to_hls(r / 255.0, g / 255.0, b / 255.0)
    l = min(max(l * factor, 0.0), 1.0)
    s = min(max(s * factor, 0.0), 1.0)
    r, g, b = colorsys.hls_to_rgb(h, l, s)
    return (r * 255, g * 255, b * 255, a)


def surface(spec, palette):
    """'name', 'name@alpha' or 'a over b' -> an opaque (r, g, b)."""
    layers = [s.strip() for s in spec.split(" over ")]
    r, g, b, a = (0, 0, 0, 1.0)
    for layer in reversed(layers):
        name, _, alpha = layer.partition("@")
        cr, cg, cb, ca = colour("@" + name, palette)
        if alpha:
            ca *= float(alpha)
        r, g, b = (cr * ca + r * (1 - ca), cg * ca + g * (1 - ca), cb * ca + b * (1 - ca))
    return (r, g, b)


def luminance(rgb):
    def lin(c):
        c /= 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    r, g, b = (lin(c) for c in rgb)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def ratio(fg, bg, palette):
    """fg 'a|b': a thing drawn in a with an edge of b -- the better one."""
    if "|" in fg:
        return max(ratio(f, bg, palette) for f in fg.split("|"))
    back = surface(bg, palette)
    fr, fgc, fb, fa = colour("@" + fg, palette)
    front = tuple(f * fa + k * (1 - fa) for f, k in zip((fr, fgc, fb), back))
    hi, lo = sorted((luminance(front), luminance(back)), reverse=True)
    return (hi + 0.05) / (lo + 0.05)


def main():
    verbose = "-v" in sys.argv[1:]
    palettes = {v: parse(os.path.join(COLOURS, v + ".css")) for v in ("paper", "ink")}
    failed = 0
    if set(palettes["paper"]) != set(palettes["ink"]):
        only = set(palettes["paper"]) ^ set(palettes["ink"])
        print("FAIL the palettes name different colours: " + ", ".join(sorted(only)))
        failed += 1
    for name, value in INK_FOLLOWS.items():
        if palettes["ink"].get(name) != value:
            print("FAIL ink's %s is %r, not %s: a user's own colours would no longer reach it"
                  % (name, palettes["ink"].get(name), value))
            failed += 1
    for variant, palette in palettes.items():
        print("== %s (%d colours)" % (variant, len(palette)))
        for fg, bg, kind, where in PAIRS:
            try:
                r = ratio(fg, bg, palette)
            except Missing as e:
                print("  FAIL  @%s is not defined in %s.css  -- %s" % (e, variant, where))
                failed += 1
                continue
            need = MINIMUM[kind]
            if kind == "info":
                status = "info"
            elif r >= need:
                status = "ok"
            elif variant == "paper" and (fg, bg) in PAPER_KNOWN:
                status = "known"
            else:
                status = "FAIL"
                failed += 1
            if verbose or status in ("FAIL", "known", "info"):
                print("  %-5s %5.2f:1 (need %.1f)  %s on %s  -- %s" % (status, r, need, fg, bg, where))
    print("FAILED: %d" % failed if failed else "all pairs pass")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
