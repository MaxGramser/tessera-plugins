#!/usr/bin/env python3
"""The plugin bench's engine: a plugin on the real firmware of every screen it may go on, built for this computer, with
everything it draws photographed and checked. Run it through tools/preview.py, which sets it up (docs/PREVIEW.md).

For each screen (a board of Tessera's catalog lying down or standing up, or a glass of any size and density) and each
grid asked for, it shows every tile of the plugin at every size it offers, light and dark, the card a tap on each
opens, every card of the manifest opened by its id, its top bar items with words and as icons, its screensavers in
standby (plugin API 0.14) with the sample data of their step, and its pages on the settings page. It checks what it draws (a part outside its tile, a label cut with dots, a character its font lacks, a
word too faint to read), answers the plugin's questions to Home Assistant and the states its screen reads from
preview.yaml, and writes index.html, overview.png and summary.json into <plugin>/.preview/.

It runs on a copy of Tessera (TESSERA_TREE, which tools/preview.py fetches): the firmware the screens run, built for
this computer by Tessera's own host build (tools/render/host.py) and driven by its render harness (tools/render/run.py),
and the tiles' data shaped by the app's own code (plugins.Plugins.tile_message). What the bench adds to the screen, its
actions, comes with every build of it (BENCH_ACTIONS); it changes nothing in Tessera.
"""
import argparse
import asyncio
import dataclasses
import html
import json
import math
import os
import re
import shlex
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

import logging

import yaml
from PIL import Image, ImageDraw

# The API driver says every refused try out loud; the bench says itself what went wrong.
logging.getLogger('aioesphomeapi').setLevel(logging.CRITICAL)

HERE = Path(__file__).resolve().parent
if not os.environ.get('TESSERA_TREE'):
    raise SystemExit('bench.py runs through tools/preview.py, which names the copy of Tessera it builds with')
REPO = Path(os.environ['TESSERA_TREE']).resolve()   # Tessera's repository: the firmware and the app
sys.path.insert(0, str(REPO / 'tools' / 'render'))
sys.path.insert(0, str(REPO / 'tools'))
import host  # noqa: E402
import run  # noqa: E402  (puts diagnostics/ and screen_manager/app/ on the path)
import send_layout  # noqa: E402
import core  # noqa: E402
import plugin_fetch  # noqa: E402
import plugins as app_plugins  # noqa: E402
from plugins.known import read_folder  # noqa: E402
from plugins.sizes import bounded  # noqa: E402
import profiles  # noqa: E402
import propose_grid  # noqa: E402

# What the bench asks of the screen besides the harness's own actions (tools/render/host.py): a plugin's settings page,
# where a tile lies, any card of the plugin opened by its id, what a top bar item says, and an audit of what the
# plugin drew. The audit walks every object of each plugin tile on the glass (or, with `card`, of the card that is
# open, and with `saver`, of the plugin's screensaver in standby) and counts what a person would see wrong: a part outside its tile (or the glass), a label cut with dots, a
# character its font lacks, a word too faint to read on its ground, two parts over each other. A card's top bar is the
# core's: its words (the card's title) are checked, but its parts lying over each other are how the core draws it.
BENCH_ACTIONS = '''    - action: render_settings
      variables:
        page: int
      then:
        - lambda: |-
            // The settings page at a plugin's page: 0 the list of plugins, then each plugin's own; below 0 closes it.
            if (page < 0) settings_screen::close();
            else if ((size_t) page < settings_screen::plugin_pages.size()) settings_screen::open(settings_screen::PLUGINS_PAGE + page);
            ESP_LOGI("render", "settings pages=%u", (unsigned) settings_screen::plugin_pages.size());
    - action: render_tile_box
      variables:
        index: int
      then:
        - lambda: |-
            lv_obj_update_layout(lv_screen_active());
            lv_area_t a{{0, 0, -2, -2}};
            for (auto &w : runtime_tiles::widgets)
              if (w.tile && w.index == (size_t) index && !lv_obj_is_hidden(w.tile)) lv_obj_get_coords(w.tile, &a);
            ESP_LOGI("render", "tile_box index=%d box=%d,%d,%d,%d", index, (int) a.x1, (int) a.y1, (int) a.x2, (int) a.y2);
    - action: render_open_card
      variables:
        card: string
        entity: string
        title: string
      then:
        - lambda: |-
            const bool opened = tessera::open_card("{plugin}", card.c_str(), entity, -1, title);
            ESP_LOGI("render", "card %s opened=%d", card.c_str(), (int) opened);
    - action: render_bar_item
      variables:
        key: string
      then:
        - lambda: |-
            const auto shown = header_bar::plugin_item ? header_bar::plugin_item(key) : header_bar::Shown{{}};
            ESP_LOGI("render", "bar item %s shown=%d icon=%X text=[%s]", key.c_str(), (int) shown.shown, (unsigned) shown.icon,
                     shown.text.c_str());
    - action: render_plugin_audit
      variables:
        card: bool
        saver: bool
      then:
        - lambda: |-
            lv_obj_update_layout(lv_screen_active());
            const int sw = lv_display_get_horizontal_resolution(lv_display_get_default()),
                      sh = lv_display_get_vertical_resolution(lv_display_get_default());
            // A part that shows: a label with words, or a block with a ground of its own (a bar, a badge, a dot); `own`
            // when the plugin drew it, not the core around it (a card's top bar).
            struct Part {{ lv_obj_t *o; lv_area_t a; bool label; std::string text; bool own; }};
            struct Count {{ int objects = 0, outside = 0, cut = 0, glyph = 0, faint = 0, clipped = 0, overlap = 0, margin = 0, tight = 0; std::string notes;
                           std::vector<Part> parts; }};
            // A label's ink against the ground it stands on (the nearest opaque background up its parents), as the WCAG
            // contrast ratio; below 2.5 a person cannot read it, a colour left behind by a change of look most often.
            auto luminance = [](lv_color_t c) {{
              auto channel = [](uint8_t v) {{ const float s = v / 255.0f; return s <= 0.03928f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f); }};
              return 0.2126f * channel(c.red) + 0.7152f * channel(c.green) + 0.0722f * channel(c.blue);
            }};
            // A screensaver stands on the black glass, or on the step's own picture under a clear glass (`backdrop`),
            // which the screensaver darkens or which the saver lays a shade over: the ground is the glass's black there.
            // A tile that takes the page over (plugin API 0.38) stands on its backdrop.
            lv_obj_t *backdrop = nullptr;
            auto ground = [&](lv_obj_t *o) {{
              lv_obj_t *page = backdrop ? lv_obj_get_parent(lv_obj_get_parent(backdrop)) : nullptr;
              for (lv_obj_t *p = lv_obj_get_parent(o); p && p != page; p = lv_obj_get_parent(p))
                if (lv_obj_get_style_bg_opa(p, LV_PART_MAIN) >= LV_OPA_80) return lv_obj_get_style_bg_color(p, LV_PART_MAIN);
              if (backdrop) return lv_obj_get_style_bg_color(backdrop, LV_PART_MAIN);
              return theme::color(saver ? theme::CAMERA_PAGE : theme::PAGE);
            }};
            // The air a font keeps before a word's first letter or a number's first digit, or after the last: a page's digit has 20 pixels of it. Only
            // for a label as wide as its words, where that is where they begin and end.
            auto beside = [](lv_obj_t *o, const std::string &text, bool after) {{
              const lv_font_t *face = lv_obj_get_style_text_font(o, LV_PART_MAIN);
              const char letter = text.empty() ? 0 : after ? text.back() : text.front();
              lv_font_glyph_dsc_t g;
              if (!face || letter <= ' ' || letter > '~' || lv_obj_get_style_width(o, LV_PART_MAIN) != LV_SIZE_CONTENT ||
                  !lv_font_get_glyph_dsc(face, &g, letter, 0) || !g.box_w) return 0;
              return std::max<int>(0, after ? int(g.adv_w) - g.ofs_x - g.box_w : g.ofs_x);
            }};
            std::function<void(lv_obj_t *, const lv_area_t &, Count &, bool)> walk = [&](lv_obj_t *o, const lv_area_t &room, Count &n, bool own) {{
              if (!o || lv_obj_is_hidden(o)) return;
              ++n.objects;
              lv_area_t a; lv_obj_get_coords(o, &a);
              const bool label = lv_obj_check_type(o, &lv_label_class);
              std::string text = label ? lv_label_get_text(o) : "";
              for (char &c : text) if (c == '\\n') c = ' ';  // a break by hand is no character, and a finding is one line
              auto note = [&](const char *what) {{
                if (n.notes.size() < 160) n.notes += std::string(what) + (text.empty() ? "" : "[" + text.substr(0, 24) + "]") + ";";
              }};
              // A number by its digits: the line of the largest ones is far higher than they are, and nothing in that air is cut.
              lv_area_t whole = a;
              lv_font_glyph_dsc_t zero;
              const lv_font_t *digits = label && !text.empty() && text.find_first_not_of("0123456789-:. ") == std::string::npos
                                            ? lv_obj_get_style_text_font(o, LV_PART_MAIN) : nullptr;
              if (digits && lv_font_get_glyph_dsc(digits, &zero, '0', 0)) {{
                whole.x1 += beside(o, text, false); whole.x2 -= beside(o, text, true);
                whole.y1 += lv_font_get_line_height(digits) - digits->base_line - zero.ofs_y - zero.box_h;
                whole.y2 -= digits->base_line;
              }}
              if (whole.x2 >= whole.x1 && whole.y2 >= whole.y1 &&
                  (whole.x1 < room.x1 - 1 || whole.y1 < room.y1 - 1 || whole.x2 > room.x2 + 1 || whole.y2 > room.y2 + 1)) {{
                ++n.outside; note("outside");
              }}
              // What of it shows: a parent cuts what lies outside it (LVGL clips a child to its parent unless the parent
              // lets it overflow), as the two halves of a split-flap card each show half of their digits.
              lv_area_t seen = a;
              for (lv_obj_t *p = lv_obj_get_parent(o); p && lv_obj_get_parent(p); p = lv_obj_get_parent(p)) {{
                if (lv_obj_is_overflow_visible(p)) continue;
                lv_area_t c; lv_obj_get_coords(p, &c);
                seen.x1 = std::max(seen.x1, c.x1); seen.y1 = std::max(seen.y1, c.y1);
                seen.x2 = std::min(seen.x2, c.x2); seen.y2 = std::min(seen.y2, c.y2);
              }}
              const bool shows = seen.x2 > seen.x1 && seen.y2 > seen.y1;
              // Of words, what is seen: from the top of their capitals to the foot of their last line, not their line's box.
              if (label && shows) {{
                const lv_font_t *face = lv_obj_get_style_text_font(o, LV_PART_MAIN);
                lv_font_glyph_dsc_t g;
                if (face && (lv_font_get_glyph_dsc(face, &g, 'H', 0) || lv_font_get_glyph_dsc(face, &g, '0', 0))) {{
                  seen.y1 = std::max<int32_t>(seen.y1, a.y1 + lv_font_get_line_height(face) - face->base_line - g.ofs_y - g.box_h);
                  seen.y2 = std::min<int32_t>(seen.y2, a.y2 - face->base_line);
                }}
                seen.x1 = std::max<int32_t>(seen.x1, a.x1 + beside(o, text, false));
                seen.x2 = std::min<int32_t>(seen.x2, a.x2 - beside(o, text, true));
              }}
              if (shows && label && !text.empty() && lv_obj_get_style_text_opa(o, LV_PART_MAIN) >= LV_OPA_50 && lv_obj_get_style_opa(o, LV_PART_MAIN) >= LV_OPA_50)
                n.parts.push_back({{o, seen, true, text, own}});
              else if (shows && !label && lv_obj_get_style_bg_opa(o, LV_PART_MAIN) >= LV_OPA_50 && lv_obj_get_style_opa(o, LV_PART_MAIN) >= LV_OPA_50)
                n.parts.push_back({{o, seen, false, "", own}});
              if (label && !text.empty()) {{
                const lv_font_t *face = lv_obj_get_style_text_font(o, LV_PART_MAIN);
                // Lower than four fifths of its font's line: the letters are cut off at the top or the bottom.
                if (face && lv_obj_get_height(o) * 5 < lv_font_get_line_height(face) * 4) {{ ++n.clipped; note("clipped"); }}
                // LVGL writes the dots into the label's own text, three points, and remembers where they begin.
                const bool shortened = reinterpret_cast<const lv_label_t *>(o)->dot_begin != 0xFFFFFFFF;
                const bool ellipsis = text.size() >= 3 && text.compare(text.size() - 3, 3, "\\u2026") == 0;
                if (shortened || ellipsis) {{ ++n.cut; note("cut"); }}
                else if (face && !runtime_tiles::face_covers(face, text)) {{ ++n.glyph; note("glyph"); }}
                if (saver && lv_obj_get_style_text_opa(o, LV_PART_MAIN) >= LV_OPA_50) {{
                  const float a = luminance(lv_obj_get_style_text_color(o, LV_PART_MAIN)), b = luminance(ground(o));
                  if ((std::max(a, b) + 0.05f) / (std::min(a, b) + 0.05f) < 2.5f) {{ ++n.faint; note("faint"); }}
                }}
              }}
              for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) walk(lv_obj_get_child(o, i), room, n, own);
            }};
            // Two parts over each other where neither holds the other: words under a bar, or two lines on one place. A
            // pair that are both the core's is left out: a card's top bar is a capsule with its back key and title over
            // it, side by side in the card's root (Tessera's detail_bar::make, since Tessera 0.4.113).
            auto overlaps = [&](Count &n) {{
              // Words on a ground of their own, drawn over what lies under it (a pill on a cover): nothing shows through.
              auto grounded = [](const Part &words) {{
                for (lv_obj_t *p = lv_obj_get_parent(words.o); p; p = lv_obj_get_parent(p)) {{
                  lv_area_t g; lv_obj_get_coords(p, &g);
                  if (lv_obj_get_style_bg_opa(p, LV_PART_MAIN) >= LV_OPA_80 && g.x1 <= words.a.x1 && g.x2 >= words.a.x2 && g.y1 <= words.a.y1 && g.y2 >= words.a.y2)
                    return p;
                }}
                return static_cast<lv_obj_t *>(nullptr);
              }};
              auto holds = [](lv_obj_t *outer, lv_obj_t *inner) {{
                for (lv_obj_t *p = lv_obj_get_parent(inner); p; p = lv_obj_get_parent(p)) if (p == outer) return true;
                return false;
              }};
              for (size_t i = 0; i < n.parts.size(); ++i)
                for (size_t j = i + 1; j < n.parts.size(); ++j) {{
                  const Part &x = n.parts[i], &y = n.parts[j];
                  if ((!x.label && !y.label) || (!x.own && !y.own)) continue;
                  if (holds(x.o, y.o) || holds(y.o, x.o)) continue;
                  if (!x.label) {{
                    lv_obj_t *ground = grounded(y);
                    if (ground && !holds(ground, x.o)) continue;
                  }}
                  // Words that stand whole on a block drawn before them are a key's or a badge's: they are meant there.
                  if (!x.label && y.a.x1 >= x.a.x1 && y.a.x2 <= x.a.x2 && y.a.y1 >= x.a.y1 && y.a.y2 <= x.a.y2) continue;
                  const int w = std::min(x.a.x2, y.a.x2) - std::max(x.a.x1, y.a.x1), h = std::min(x.a.y2, y.a.y2) - std::max(x.a.y1, y.a.y1);
                  if (w > 2 && h > 2) {{
                    ++n.overlap;
                    if (n.notes.size() < 160) n.notes += "overlap[" + (x.label ? x.text : y.text).substr(0, 24) + "]" + (x.label && y.label ? "[" + y.text.substr(0, 24) + "]" : std::string("[a block]")) + ";";
                  }}
                }}
            }};
            // A card's margin: the words of a tile stand inside it on all four sides, as far from the top as from the left.
            // Measured by what is seen of a word (the top of its capitals, the foot of its last line; a letter's tail may
            // hang under it), and as far as its box goes sideways, without the air a font keeps beside its first and last
            // letter: ui::value and BigWord put the letter itself on the edge. A picture, a colour or a line may run to the card's edge.
            auto margins = [&](Count &n, const lv_area_t &room) {{
              for (const Part &p : n.parts) {{
                if (!p.label || !p.own) continue;
                const lv_font_t *face = lv_obj_get_style_text_font(p.o, LV_PART_MAIN);
                lv_font_glyph_dsc_t g;
                if (!face || !lv_font_get_glyph_dsc(face, &g, 'H', 0)) {{
                  if (!face || !lv_font_get_glyph_dsc(face, &g, '0', 0)) continue;
                }}
                lv_area_t a; lv_obj_get_coords(p.o, &a);
                const int air = lv_font_get_line_height(face) - face->base_line - g.ofs_y - g.box_h;
                const int over = std::max({{room.x1 - a.x1 - beside(p.o, p.text, false), room.y1 - (a.y1 + air),
                                           a.x2 - room.x2 - beside(p.o, p.text, true), (a.y2 - face->base_line) - room.y2}});
                if (over > 1) {{
                  ++n.margin;
                  if (n.notes.size() < 160) n.notes += "margin[" + p.text.substr(0, 24) + "] " + std::to_string(over) + " px;";
                }}
              }}
            }};
            // Where a label's words themselves stand, not its box: one as wide as its key hides that its words run out of it.
            auto words_at = [](lv_obj_t *o) {{
              lv_area_t a; lv_obj_get_coords(o, &a);
              const auto mode = lv_label_get_long_mode(o);
              const int box = lv_obj_get_content_width(o);
              lv_point_t size;
              lv_text_get_size(&size, lv_label_get_text(o), lv_obj_get_style_text_font(o, LV_PART_MAIN), lv_obj_get_style_text_letter_space(o, LV_PART_MAIN), 0,
                               mode == LV_LABEL_LONG_MODE_WRAP ? box : LV_COORD_MAX, LV_TEXT_FLAG_NONE);
              const auto align = lv_obj_get_style_text_align(o, LV_PART_MAIN);
              a.x1 += lv_obj_get_style_space_left(o, LV_PART_MAIN);
              if (align == LV_TEXT_ALIGN_CENTER) a.x1 += (box - size.x) / 2;
              else if (align == LV_TEXT_ALIGN_RIGHT) a.x1 += box - size.x;
              a.x2 = a.x1 + size.x - 1;
              return a;
            }};
            // Words and icons against what is really painted behind them, whatever painted it (a key, a drawing, a photo), as
            // Tessera chooses the ink of the bars on a page a tile took over (smart_display/bar_ink.h): the glass once more without its
            // words, and the difference in tone (L*, 0 black to 100 white) between the ink and all but the worst twentieth of the
            // points behind it. Under 33 tones (WCAG's 2.5) nobody reads a word; an icon alone is a large shape, and Tessera's own go down to 18.
            auto reads = [&](Count &n) {{
              const lv_style_selector_t whole = static_cast<lv_style_selector_t>(LV_PART_MAIN);
              std::vector<std::pair<bool, lv_style_value_t>> was;
              for (const Part &p : n.parts) {{
                lv_style_value_t v{{}};
                const bool had = lv_obj_get_local_style_prop(p.o, LV_STYLE_TEXT_OPA, &v, whole) == LV_STYLE_RES_FOUND;
                was.push_back({{had, v}});
              }}
              std::vector<int> opa;
              for (const Part &p : n.parts) opa.push_back(p.label ? lv_obj_get_style_text_opa(p.o, LV_PART_MAIN) : 0);
              for (const Part &p : n.parts) if (p.label) lv_obj_set_style_text_opa(p.o, LV_OPA_TRANSP, whole);
              lv_draw_buf_t *bare = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
              for (size_t i = 0; i < n.parts.size(); ++i) {{
                if (!n.parts[i].label) continue;
                if (was[i].first) lv_obj_set_local_style_prop(n.parts[i].o, LV_STYLE_TEXT_OPA, was[i].second, whole);
                else lv_obj_remove_local_style_prop(n.parts[i].o, LV_STYLE_TEXT_OPA, whole);
              }}
              if (!bare) return;
              auto tone = [&](lv_color_t c) {{ const float y = luminance(c); return y <= 0.008856f ? 903.3f * y : 116.0f * std::cbrt(y) - 16.0f; }};
              const int width = bare->header.w, height = bare->header.h;
              for (size_t i = 0; i < n.parts.size(); ++i) {{
                const Part &p = n.parts[i];
                if (!p.label || !p.own) continue;
                const lv_area_t at = words_at(p.o);
                const float ink = tone(lv_obj_get_style_text_color(p.o, LV_PART_MAIN));
                std::vector<float> apart;
                for (int y = std::max<int>(p.a.y1, 0); y <= std::min<int>(p.a.y2, height - 1); y += 2)
                  for (int x = std::max<int>({{p.a.x1, at.x1, 0}}); x <= std::min<int>({{p.a.x2, at.x2, width - 1}}); x += 2) {{
                    const uint16_t c = *static_cast<const uint16_t *>(lv_draw_buf_goto_xy(bare, x, y));
                    apart.push_back(std::fabs(ink - tone(lv_color_make((c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31))));
                  }}
                if (apart.size() < 4) continue;
                std::nth_element(apart.begin(), apart.begin() + apart.size() / 20, apart.end());
                const float stands = apart[apart.size() / 20] * opa[i] / 255;
                const bool word = std::any_of(p.text.begin(), p.text.end(), [](char c) {{ return c > ' ' && (unsigned char) c < 128; }});
                const int least = word ? 33 : 18;
                if (stands < least) {{
                  ++n.faint;
                  if (n.notes.size() < 160) n.notes += "faint[" + (word ? p.text.substr(0, 24) : std::string("an icon")) + "] " + std::to_string(int(stands)) + " of " + std::to_string(least) + " tones;";
                }}
              }}
              lv_draw_buf_destroy(bare);
            }};
            // A key's words keep air to its ends: a quarter of its height, at most a millimetre and a half.
            auto tight = [&](Count &n, const lv_area_t &room) {{
              for (size_t i = 0; i < n.parts.size(); ++i) {{
                const Part &p = n.parts[i];
                if (!p.label || !p.own || std::count_if(p.text.begin(), p.text.end(), [](char c) {{ return std::isalnum((unsigned char) c); }}) < 2) continue;
                const lv_label_long_mode_t mode = lv_label_get_long_mode(p.o);
                if (mode == LV_LABEL_LONG_MODE_SCROLL || mode == LV_LABEL_LONG_MODE_SCROLL_CIRCULAR) continue;
                // The block it stands on: one that holds it, or one drawn before it under its middle; never the whole card.
                lv_area_t a; lv_obj_get_coords(p.o, &a);
                const int mx = (a.x1 + a.x2) / 2, my = (a.y1 + a.y2) / 2;
                lv_obj_t *key = nullptr;
                for (const Part &b : n.parts) {{
                  if (&b == &p) break;
                  lv_area_t k; lv_obj_get_coords(b.o, &k);
                  if (!b.label && b.own && k.x1 <= mx && k.x2 >= mx && k.y1 <= my && k.y2 >= my &&
                      (k.x2 - k.x1 < room.x2 - room.x1 - 8 || k.y2 - k.y1 < room.y2 - room.y1 - 8)) key = b.o;
                }}
                if (!key || !lv_obj_is_clickable(key)) continue;
                lv_area_t k; lv_obj_get_coords(key, &k);
                const lv_area_t at = words_at(p.o);
                const int least = std::min<int>((k.y2 - k.y1 + 1) / 4, tessera::ui::mm(3) / 2);
                const int air = std::min<int>(at.x1 - k.x1, k.x2 - at.x2);
                if (air + 1 < least) {{
                  ++n.tight;
                  if (n.notes.size() < 160) n.notes += "tight[" + p.text.substr(0, 24) + "] " + std::to_string(air) + " px of " + std::to_string(least) + ";";
                }}
              }}
            }};
            if (saver) {{
              // A plugin's screensaver (plugin API 0.14): its parts in the stage the host gave it (a child of the black
              // glass runtime_tiles laid on the top layer), whose area is the saver's, wherever the drift has moved it.
              Count n;
              lv_obj_t *root = runtime_tiles::saver_root;
              for (uint32_t s = 0; root && s < lv_obj_get_child_count(root); ++s) {{
                lv_obj_t *stage = lv_obj_get_child(root, s);
                lv_area_t room; lv_obj_get_coords(stage, &room);
                for (uint32_t i = 0; i < lv_obj_get_child_count(stage); ++i) walk(lv_obj_get_child(stage, i), room, n, true);
              }}
              overlaps(n);
              ESP_LOGI("render", "audit saver objects=%d outside=%d cut=%d glyph=%d faint=%d clipped=%d overlap=%d notes=%s", n.objects,
                       n.outside, n.cut, n.glyph, n.faint, n.clipped, n.overlap, n.notes.c_str());
              return;
            }}
            if (card) {{
              Count n; const lv_area_t glass{{0, 0, (int32_t) (sw - 1), (int32_t) (sh - 1)}};
              // The card's root is the newest object on the screen, and the card's room (its CardContext::parent) the
              // root's newest child: plugin_host::open_card makes the core's top bar first (detail_bar::make) and the
              // room last. The bar's words are the card's title and are checked as the room's are.
              lv_obj_t *screen = lv_screen_active();
              const uint32_t count = lv_obj_get_child_count(screen);
              lv_obj_t *root = count ? lv_obj_get_child(screen, count - 1) : nullptr;
              const uint32_t parts = root ? lv_obj_get_child_count(root) : 0;
              for (uint32_t i = 0; i < parts; ++i) walk(lv_obj_get_child(root, i), glass, n, i + 1 == parts);
              overlaps(n);
              tight(n, glass);
              reads(n);
              ESP_LOGI("render", "audit card objects=%d outside=%d cut=%d glyph=%d faint=%d clipped=%d overlap=%d tight=%d notes=%s", n.objects,
                       n.outside, n.cut, n.glyph, n.faint, n.clipped, n.overlap, n.tight, n.notes.c_str());
              return;
            }}
            for (auto &w : runtime_tiles::widgets) {{
              if (w.drawn != runtime_tiles::Drawn::PLUGIN || !w.tile || lv_obj_is_hidden(w.tile)) continue;
              Count n; lv_area_t room; lv_obj_get_coords(w.tile, &room);
            #ifdef SD_MOD_TAKEOVER
              backdrop = plugin_host::backdrop(w);
              // Words are never scenery: they belong in the safe area (docs/FIRMWARE_API.md, "Taking the page over").
              // An icon (a character of the private use areas) may be: a cloud, a star.
              std::function<void(lv_obj_t *)> scenery = [&](lv_obj_t *o) {{
                if (lv_obj_is_hidden(o)) return;
                if (lv_obj_check_type(o, &lv_label_class)) {{
                  const std::string text = lv_label_get_text(o);
                  if (std::any_of(text.begin(), text.end(), [](char c) {{ return std::isalnum((unsigned char) c); }})) {{
                    ++n.outside; n.notes += "words in the backdrop[" + text.substr(0, 24) + "];";
                  }}
                }}
                for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) scenery(lv_obj_get_child(o, i));
              }};
              if (backdrop) {{
                scenery(backdrop);
                lv_area_t safe; lv_obj_get_content_coords(w.tile, &safe);
                ESP_LOGI("render", "safe tile=%u %d %d %d %d", (unsigned) w.index, (int) safe.x1, (int) safe.y1, (int) safe.x2, (int) safe.y2);
              }}
            #endif
              for (uint32_t i = 0; i < lv_obj_get_child_count(w.tile); ++i) walk(lv_obj_get_child(w.tile, i), room, n, true);
              overlaps(n);
              // The side padding is the card's margin on every side, but on a card of one low row the core gives way at the
              // top and the foot (since plugin API 0.39): the room the plugin was handed is the measure there.
              lv_area_t inside = room;
              const int side = lv_obj_get_style_space_left(w.tile, LV_PART_MAIN);
              inside.x1 += side; inside.x2 -= side; inside.y1 += side; inside.y2 -= side;
              if (w.extra) {{
                lv_area_t given; lv_obj_get_coords(w.extra, &given);
                inside.y1 = std::min(inside.y1, given.y1); inside.y2 = std::max(inside.y2, given.y2);
              }}
              if (w.spot != spot_view::WIDGET) margins(n, inside);
              tight(n, room);
              reads(n);
              // A page of a large screen is read from across the room: no words in the smallest font, the hours under a drawing neither.
              if (room.x2 - room.x1 >= tessera::ui::mm(110) && room.y2 - room.y1 >= tessera::ui::mm(60)) {{
                const lv_font_t *least = tessera::ui::font(tessera::Font::BODY);
                std::string small;
                int count = 0;
                for (const Part &p : n.parts) {{
                  if (!p.label || !p.own || lv_obj_get_style_text_font(p.o, LV_PART_MAIN) != least) continue;
                  if (std::count_if(p.text.begin(), p.text.end(), [](char c) {{ return std::isalnum((unsigned char) c); }}) < 3) continue;
                  if (++count <= 4) small += "[" + p.text.substr(0, 24) + "]";
                }}
                if (count) ESP_LOGI("render", "small words tile=%u count=%d %s", (unsigned) w.index, count, small.c_str());
              }}
              ESP_LOGI("render", "audit tile=%u objects=%d outside=%d cut=%d glyph=%d faint=%d clipped=%d overlap=%d margin=%d tight=%d notes=%s",
                       (unsigned) w.index, n.objects, n.outside, n.cut, n.glyph, n.faint, n.clipped, n.overlap, n.margin, n.tight, n.notes.c_str());
            }}
            ESP_LOGI("render", "audit end");
'''

SAFE = re.compile(r'safe tile=(\d+) (\d+) (\d+) (\d+) (\d+)')


def zones(image, safe):
    """A page a tile took over with its two zones drawn on it (docs/FIRMWARE_API.md, "Taking the page over"): the safe
    area as it is, in a green line, and the backdrop around it hatched. Whatever is hatched may be missed."""
    from PIL import Image, ImageDraw
    scale = 2
    out = image.convert('RGB').resize((image.width * scale, image.height * scale))
    x1, y1, x2, y2 = (n * scale for n in (safe[0], safe[1], safe[2] + 1, safe[3] + 1))
    hatch = Image.new('RGBA', out.size, (255, 90, 60, 46))
    pen = ImageDraw.Draw(hatch)
    for x in range(-out.height, out.width, 28):
        pen.line([(x, out.height), (x + out.height, 0)], fill=(255, 90, 60, 150), width=3)
    pen.rectangle((x1, y1, x2, y2), fill=(0, 0, 0, 0), outline=(60, 220, 120, 255), width=4)
    out.paste(hatch, (0, 0), hatch)
    pen = ImageDraw.Draw(out)
    for words, at, ground in (('SAFE AREA: context.parent', (x1 + 8, y2 - 34), (20, 110, 60)),
                              ('BACKDROP: scenery only', (8, 8), (170, 50, 25))):
        box = pen.textbbox(at, words, font_size=20)
        pen.rectangle((box[0] - 6, box[1] - 5, box[2] + 6, box[3] + 5), fill=ground)
        pen.text(at, words, fill='white', font_size=20)
    return out


def has_psram(tree, item):
    """Whether the board has PSRAM: a `psram:` block somewhere in the packages its file includes."""
    with tempfile.TemporaryDirectory() as scratch:
        chain = host.Chain()
        host.walk(tree, tree / 'packages' / 'boards' / item.file, Path(scratch), chain)
    return any(note.endswith('dropped psram:') for note in chain.notes)


class BenchBuild(host.Build):
    """Tessera's host build of a board with the plugin in it, the bench's actions beside the harness's own, and for a
    glass no board has the board's sizes, density, look and grids replaced in its mirror (`glass`: {'PANEL_W': '800',
    ..., 'look': 'compact'})."""

    def __init__(self, item, glass=None, window=False, **kw):
        super().__init__(item, **kw)
        self.glass, self.window = dict(glass or {}), window
        # A board with PSRAM keeps its pictures in a store and its pages beside the one on the glass, and Tessera's host
        # build does so only when told (KEPT_PAGES_HOST, its docs/KEPT_PAGES.md): without it the program keeps one
        # download at a time, so a page of several tiles with a picture shows only the last one that came.
        if has_psram(self.tree, item) and os.environ.get('KEPT_PAGES_HOST') != '1':
            self.defines += ('KEPT_PAGES_HOST=1',)

    def package(self):
        text = super().package()
        if self.window:
            # Tessera's host build draws without a window (set_headless at boot, for renders on a machine without a
            # display); --window keeps the window, so a person can tap and swipe it with the mouse.
            core_yaml = self.work / 'host' / self.variant.key / 'packages' / 'core.yaml'
            body = core_yaml.read_text()
            if 'id(my_display).set_headless(true);' not in body:
                raise SystemExit('Tessera\'s host build changed how it draws without a window; --window needs an update of tools/bench.py')
            core_yaml.write_text(body.replace('id(my_display).set_headless(true);', 'id(my_display).set_headless(false);'))
        if self.glass:
            item, tree = self.variant, self.tree
            mirror = self.work / 'host' / item.key / 'packages'
            mirrored = mirror / 'boards' / item.file
            board = mirrored.read_text()
            for key, value in self.glass.items():
                if key == 'look':
                    board, found = re.subn(r'(?m)^(  look: !include \.\./looks/)\w+(\.yaml)', rf'\g<1>{value}\2', board)
                else:
                    board, found = re.subn(rf'(?m)^  {key}: .*$', f'  {key}: "{value}"', board)
                    if not found:
                        board, found = re.subn(r'(?m)^substitutions:\n', f'substitutions:\n  {key}: "{value}"\n', board, count=1)
                if not found:
                    raise SystemExit(f'{item.file}: no {key} to give another glass')
            mirrored.write_text(board)
            # The chain as host.Build walked it (its displays, touch and outputs), for the SDL stand-ins at the new size.
            chain = host.Chain()
            scratch = self.work / 'host' / f'{item.key}-walk'
            host.walk(tree, tree / 'packages' / 'boards' / item.file, scratch, chain)
            if 'look' in self.glass:
                host.walk(tree, tree / 'packages' / 'looks' / f'{self.glass["look"]}.yaml', mirror, host.Chain())
            (self.work / 'host' / item.key / 'host-hw.yaml').write_text(host.host_hw(board, chain))
        # The plugin's id from its manifest, not its folder's name: a plugin in a repository of its own lives in a
        # folder named after the repository (tessera-something), and its cards are registered under its id.
        plugin_id = yaml.safe_load((self.plugin / 'tessera-plugin.yaml').read_text())['id']
        return text + BENCH_ACTIONS.format(plugin=plugin_id)


def sample_photo(width, height):
    """A photo for the photos step when preview.yaml names none: a sky, a sun and hills, the glass's shape, as PNG."""
    import io
    width, height = max(64, width), max(64, height)
    image = Image.new('RGB', (width, height))
    draw = ImageDraw.Draw(image)
    for y in range(height):
        t = y / height
        draw.line((0, y, width, y), fill=(round(70 + 150 * t), round(130 + 80 * t), round(210 - 40 * t)))
    sun = min(width, height) // 7
    draw.ellipse((width * 0.68 - sun, height * 0.3 - sun, width * 0.68 + sun, height * 0.3 + sun), fill=(255, 226, 150))
    draw.polygon([(0, height * 0.72), (width * 0.3, height * 0.55), (width * 0.6, height * 0.7), (width, height * 0.58),
                  (width, height), (0, height)], fill=(62, 110, 72))
    draw.polygon([(0, height * 0.86), (width * 0.45, height * 0.74), (width, height * 0.88), (width, height), (0, height)],
                 fill=(40, 78, 52))
    out = io.BytesIO()
    image.save(out, 'PNG')
    return out.getvalue()


def asked_only(result, data):
    """Of an answer by id (the statistics of entities) only the ids the question names, as Home Assistant gives: a graph of the
    bed must not show the nozzle's hour because preview.yaml has both. An answer with none of them is one for every question."""
    wanted = data.get('statistic_ids') if isinstance(data, dict) else None
    if isinstance(wanted, list) and isinstance(result, dict):
        return {key: value for key, value in result.items() if key in wanted} or result
    return result


def answer_of(entry, ask, result, zone=None):
    """What a screen gets of Home Assistant's answer to a plugin's command, as the app sends it (Plugins.answer): the
    fields of the manifest's `answers` when it maps that command, else the answer as it came; both bounded."""
    spec = next((a for a in entry.manifest.get('answers') or [] if a['command'] == ask), None)
    if spec:
        result = {name: plugin_fetch.field_value(result, {**field, 'tz': field.get('tz') or zone})
                  for name, field in spec['fields'].items()}
    return bounded(result)


# Small, middle and large glass (tools/profiles.RENDER_SAMPLE) and one standing up: the screens a bench builds unless it
# is told others.
DEFAULT_BOARDS = ('cyd', 'guition', 'waveshare43-portrait', 'jc8012p4a1')
# A glass no board has is built on the Guition's chain with its sizes, density, look and grids replaced.
CUSTOM_BASE = 'guition'
# Beside run.py's plugin builds (+100), so the two never meet on one port. Two benches at once: another number for one of them.
PORT_OFFSET = int(os.environ.get('TESSERA_BENCH_PORTS') or 200)
REGION = dict(keepalive=120, clock_24h=True, numbers='point', group_min=1, percent_space=False)
SETTINGS = re.compile(r'settings pages=(\d+)')
AUDIT = re.compile(r'audit (?:tile=(\d+)|card|saver) objects=(\d+) outside=(\d+) cut=(\d+) glyph=(\d+) faint=(\d+) clipped=(\d+) overlap=(\d+)(?: margin=(\d+))?(?: tight=(\d+))? notes=(.*)$')
SMALL = re.compile(r'small words tile=(\d+) count=(\d+) (.*?)(?:\x1b.*)?$')
BOX = re.compile(r'box=(-?\d+),(-?\d+),(-?\d+),(-?\d+)')
ZONE = 'Europe/Amsterdam'
SHOWN = re.compile(r'[^a-z0-9_.-]+')
# A plugin's screensaver (plugin API 0.14, docs/PREVIEW.md "Screensavers"): the step's own picture, the line the screen
# logs when a saver comes on the glass, and what each step draws from when preview.yaml gives nothing (the contract of
# docs/FIRMWARE_API.md, "A screensaver"). Home Assistant's MediaPlayerEntityFeature: PAUSE 1, VOLUME_SET 4,
# VOLUME_MUTE 8, PREVIOUS_TRACK 16, NEXT_TRACK 32, VOLUME_STEP 1024, PLAY 16384.
SAVER_PICTURE = 'step:'
SAVER_SHOWN = re.compile(r'screensaver (plugin:\S+) \(\w+\) on the glass')
STEP_SAMPLES = {
    'clock': {'temperature': '21°', 'items': []},
    'media': {'entity': 'media_player.living_room', 'name': 'Living room', 'title': 'Evening Drive', 'artist': 'Nova Coast',
              'album': 'Coastlines', 'state': 'playing', 'features': 1 | 4 | 8 | 16 | 32 | 1024 | 16384, 'muted': False,
              'volume': 0.4, 'picture': SAVER_PICTURE, 'mark': 'c0ffee1234', 'colour': '#35506b'},
    'photos': {'picture': SAVER_PICTURE, 'mark': 'a1b2c3d4e5', 'index': 3, 'count': 24, 'album': 'Summer'},
}


# ---- the screens

@dataclasses.dataclass
class Screen:
    """One screen of the bench: what it is built from and what its glass is."""
    key: str                 # 'guition', 'waveshare43-portrait', 'custom-1280x800-149'
    variant: host.Variant
    title: str               # 'Guition 4.0 in, lying down'
    width: int
    height: int
    dpi: int
    look: str
    columns: int
    rows: int
    glass: dict = dataclasses.field(default_factory=dict)   # host.Build's substitutions for a glass no board has


def board_screen(key, index):
    item = host.variant(key)
    shape = json.loads((REPO / 'screen_manager/app/boards.json').read_text())[item.board]
    side = shape['orientations']['portrait' if item.rotation else 'landscape']
    catalog = shape['catalog']
    title = f'{catalog["name"]} {catalog["inch"]:g} in, {"standing up" if item.rotation else "lying down"}'
    return Screen(key, dataclasses.replace(item, key=f'{item.key}-pv', port=item.port + PORT_OFFSET), title,
                  side['width'], side['height'], shape['dpi'], shape['look'], side['columns'], side['rows'])


GLASS = re.compile(r'^(\d+)x(\d+)(?:@(\d+(?:\.\d+)?)|:(\d+))(?:/(standard|compact))?$')


def custom_screen(text, index):
    """A glass given as WIDTHxHEIGHT@INCHES or WIDTHxHEIGHT:DPI (lying as given), with /standard or /compact to choose
    the look; the grid is the one tools/propose_grid.py proposes, as for a new board."""
    found = GLASS.match(text.strip())
    if not found:
        raise SystemExit(f'--screen {text}: as 800x480@7 (pixels and inches) or 800x480:133 (pixels and dpi), '
                         'optionally with /standard or /compact')
    width, height = int(found[1]), int(found[2])
    inch = float(found[3]) if found[3] else math.hypot(width, height) / int(found[4])
    proposal = propose_grid.propose(width, height, inch, found[5])
    base = host.variant(CUSTOM_BASE)
    key = f'custom-{width}x{height}-{proposal["dpi"]}'
    glass = {'PANEL_W': width, 'PANEL_H': height, 'DISPLAY_DPI': proposal['dpi'], 'GRID_COLS': proposal['cols'],
             'GRID_ROWS': proposal['rows'], 'GRID_COLS_PORTRAIT': proposal['cols'], 'GRID_ROWS_PORTRAIT': proposal['rows'],
             'look': proposal['look']}
    variant = dataclasses.replace(base, key=f'{key}-pv', port=host.PORT_BASE + PORT_OFFSET + 150 + index)
    return Screen(key, variant, f'Your glass {width} x {height}, {inch:.1f} in', width, height, proposal['dpi'],
                  proposal['look'], proposal['cols'], proposal['rows'], {k: str(v) for k, v in glass.items()})


def all_screens():
    return [variant.key for variant in host.variants()]


# ---- preview.yaml

MOMENT = re.compile(r'\{(now|epoch)(?:([+-]\d+)([smhd]))?\}')
UNITS = {'s': 1, 'm': 60, 'h': 3600, 'd': 86400}


def moments(value, zone, now):
    """preview.yaml's moments made from the time of the render, so a countdown never runs out: "{now+5m}" is the local
    time in five minutes as ISO text (2026-10-11T15:20:00), "{epoch-2h}" two hours ago in seconds since 1970 (a number
    when it is the whole text)."""
    def at(match):
        return now + (int(match[2]) * UNITS[match[3]] if match[2] else 0)

    def word(match):
        moment = at(match)
        return str(int(moment)) if match[1] == 'epoch' else datetime.fromtimestamp(moment, ZoneInfo(zone)).strftime('%Y-%m-%dT%H:%M:%S')
    if isinstance(value, str):
        whole = MOMENT.fullmatch(value)
        if whole and whole[1] == 'epoch':
            return int(at(whole))
        return MOMENT.sub(word, value)
    if isinstance(value, list):
        return [moments(v, zone, now) for v in value]
    if isinstance(value, dict):
        return {k: moments(v, zone, now) for k, v in value.items()}
    return value


def read_preview(folder):
    """The plugin's preview.yaml (docs/PREVIEW.md in the plugins repository), or an empty one."""
    path = folder / 'preview.yaml'
    if not path.is_file():
        return {}
    spec = yaml.safe_load(path.read_text(encoding='utf-8')) or {}
    if not isinstance(spec, dict) or set(spec) - {'tiles', 'answers', 'states', 'commands', 'cards', 'time_zone', 'pictures', 'savers'}:
        raise SystemExit(f'{path}: a mapping of tiles, answers, states, commands, cards, savers, pictures and time_zone (docs/PREVIEW.md)')
    return spec


# ---- what the plugin adds, from its manifest and its code

CODE = {
    'tiles': re.compile(r'\badd_tile\(\s*"(\w+)"'),
    'cards': re.compile(r'\badd_card\(\s*"(\w+)"'),
    'bar_items': re.compile(r'\badd_bar_item\(\s*"(\w+)"'),
    'tap_actions': re.compile(r'\badd_tap_action\(\s*"(\w+)"'),
    'savers': re.compile(r'\badd_saver\(\s*"(\w+)"'),
}
SETTINGS_ROWS = re.compile(r'\bbool\s+(?:\w+::)?settings\s*\(\s*(?:tessera::)?SettingsPage\s*&')
ACTION = re.compile(r'tessera::action\(\s*"([\w.]+)"')
API_0_9 = re.compile(r'Font::DIGITS|ui::covers\(|Tone::GOOD|ui::set_fill\(|ui::tone_color\(')
# The parts of a screensaver (plugin API 0.14), as tools/check.py's API_PARTS names them.
API_0_14 = re.compile(r'\badd_saver\s*\(|\bSaver\b|\bSaverContext\b|\bSaverStep\b|\bui::takes_taps\s*\(|\btessera::wish\s*\(|\bWish::')


def adds(entry, folder):
    """What the plugin adds, as its manifest says it and as its code registers it, and where the two differ."""
    code = '\n'.join(path.read_text(encoding='utf-8', errors='replace')
                     for path in sorted((folder / 'components').rglob('*')) if path.suffix in ('.h', '.cpp', '.hpp', '.c'))
    manifest = entry.manifest
    out = {'tiles': [{'id': k['id'], 'name': entry.text(k['name']), 'sizes': 'only the whole page' if not k.get('min') else f'{k["min"]} to {k["max"]}' + (', and the whole page' if k.get('full') else ''),
                      'memory': k['memory'], 'data': 'a fetch' if k.get('data') else 'an entity' if k.get('domains') else 'none'}
                     for k in manifest['tiles']],
           'cards': [{'id': c['id'], 'name': entry.text(c['name'])} for c in manifest['cards']],
           'bar_items': [{'id': b['id'], 'name': entry.text(b['label'])} for b in manifest['bar_items']],
           'tap_actions': [{'id': a['id'], 'name': entry.text(a['label']), 'domains': a['domains']} for a in manifest['tap_actions']],
           'savers': [{'id': v['id'], 'name': entry.text(v['name']), 'step': v['step'], 'pictures': v['pictures'],
                       'taps': v['taps'], 'moves': v['moves'], 'memory': v['memory']} for v in manifest.get('savers') or []],
           'settings_entities': [s['key'] for s in manifest['settings']],
           'settings_rows': bool(SETTINGS_ROWS.search(code)),
           'questions': manifest['permissions']['ha_commands'],
           'actions': sorted(set(ACTION.findall(code))),
           'api_0_9': bool(API_0_9.search(code)), 'mismatches': []}
    for part, pattern in CODE.items():
        named = {item['id'] for item in manifest.get(part) or []}
        found = set(pattern.findall(code))
        for missing in sorted(named - found):
            out['mismatches'].append(f'the manifest names {part[:-1].replace("_", " ")} {missing!r}, the code registers none of that id')
        for extra in sorted(found - named):
            out['mismatches'].append(f'the code registers {part[:-1].replace("_", " ")} {extra!r}, the manifest does not name it, '
                                     'so the app never offers it')
    allowed = set(manifest['permissions']['home_assistant_actions'])
    for action in out['actions']:
        if action not in allowed:
            out['mismatches'].append(f'the code calls {action}, which permissions.home_assistant_actions does not name')
    api = tuple(int(n) for n in str(manifest['api']).split('.'))
    if out['api_0_9'] and api < (0, 9):
        out['mismatches'].append(f'the code uses a part of plugin API 0.9 (Font::DIGITS, ui::covers, Tone::GOOD, ui::set_fill, ui::tone_color): the manifest '
                                 f'says api "{manifest["api"]}"')
    if API_0_14.search(code) and api < (0, 14):
        out['mismatches'].append(f'the code uses a part of plugin API 0.14 (a screensaver: add_saver, Saver, ui::takes_taps, '
                                 f'tessera::wish): the manifest says api "{manifest["api"]}"')
    if manifest.get('savers') and not manifest['tiles'] and re.search(r'\bui::takes_taps\s*\(', code) and not any(v['taps'] for v in manifest.get('savers') or []):
        out['mismatches'].append('the code makes a part with ui::takes_taps, but no saver of the manifest says taps: true: '
                                 'say it there, so the app and a person know a tap on the saver may do something')
    if manifest['tiles'] and api < (0, 31) and not manifest.get('savers') and re.search(r'\bui::takes_taps\s*\(', code):
        out['mismatches'].append(f'ui::takes_taps on a tile, a card or a popup is plugin API 0.31: the manifest says api "{manifest["api"]}"')
    return out


# ---- the app's side, with one plugin and no Home Assistant

class SampleFetcher:
    """Stands in for plugin_fetch.Fetcher: the answer of a fetch is the one preview.yaml gives for its id. For a fetch
    the screen asks for (plugin API 0.27, `asked`), `answers.<id>` may hold one answer per value: a mapping whose keys
    are all "<asked name>=<value>" (`row=KL1234`), of which the one for the value the screen gave is the answer. A fetch
    that reads an attribute of a chosen entity (`{place.latitude}`, 0.27) waits as not filled in, as in the app, while
    preview.yaml's `states` lack it."""

    def __init__(self):
        self.answers = {}

    async def get(self, plugin, manifest, fetch, values, secrets, **asked):
        return None, self.peek(plugin, fetch, values, secrets)

    def current(self, plugin, fetch, values, secrets, **asked):
        return None, self.peek(plugin, fetch, values, secrets)

    def peek(self, plugin, fetch, values, secrets, **asked):
        word = getattr(plugin_fetch, 'attribute_word', None)
        for read in fetch.get('reads') or ():
            name = f'{read["option"]}.{read["attribute"]}'
            if word and word(values.get(name), read['decimals']) is None:
                raise plugin_fetch.FetchRefused(f'not filled in: {name}')
        if fetch['id'] not in self.answers:
            return None
        data = self.answers[fetch['id']]
        names = fetch.get('asked') or ()
        if names and per_value(data, names):
            data = next((answer for key, answer in data.items()
                         if str(values.get(key.split('=', 1)[0], '')) == key.split('=', 1)[1]), None)
            if data is None:
                return None
        return {'data': data, 'error': None, 'stale': False}


def per_value(data, names):
    """Whether preview.yaml's answer of a fetch the screen asks for holds one answer per value: a mapping whose keys are
    all "<a name of asked>=<value>"."""
    return isinstance(data, dict) and bool(data) and all(
        isinstance(key, str) and '=' in key and key.split('=', 1)[0] in names for key in data)


class PreviewApp(app_plugins.Plugins):
    """The app's plugin side with one plugin from a folder: tile_message, values_of, tile_data and entity_part are the
    app's own; only where they read the app's stores is something else in hand."""

    def __init__(self, entry, states, live, secrets, zone):
        self.entry, self.secret_map = entry, secrets
        self.manager = type('Manager', (), {})()
        self.manager.ha = type('HA', (), {'states': states, 'time_zone': zone})()
        self.fetcher = plugin_fetch.Fetcher(f'Tessera/{core.FIRMWARE_VERSION} (+plugins preview)') if live else SampleFetcher()

    def known(self, plugin, inbox=None):
        return self.entry if plugin == self.entry.id else None

    def secret_values(self, entry, inbox=None):
        return dict(self.secret_map)


def secrets_from_env(entry):
    """A secret input's value from TESSERA_SECRET_<ID> (never from a file in the plugin's folder, which is shared)."""
    return {i['id']: os.environ[f'TESSERA_SECRET_{i["id"].upper()}'] for i in entry.manifest['inputs']
            if i['kind'] == 'secret' and os.environ.get(f'TESSERA_SECRET_{i["id"].upper()}')}


# ---- the layout of a bench

def size_name(columns, rows, grid, full=False):
    """The layout's name for a tile of columns x rows on this grid, or None when the grid does not take it."""
    if (columns, rows) == (grid.columns, grid.rows):
        return 'full' if full else None
    if columns > grid.columns or rows > grid.rows:
        return None
    named = {(1, 1): 'single', (2, 1): 'wide', (1, 2): 'tall', (2, 2): 'square'}
    if (columns, rows) in named:
        return named[(columns, rows)]
    return f'{columns}x{rows}' if core.span_offered(columns, rows, grid) else None


def spans(kind):
    """Every columns x rows between the tile's min and max, smallest first."""
    if not kind.get('min'):
        return []  # only the whole page (plugin API 0.25)
    low, high = (tuple(int(n) for n in kind[key].split('x')) for key in ('min', 'max'))
    return [f'{c}x{r}' for r in range(low[1], high[1] + 1) for c in range(low[0], high[0] + 1)]


def on_glass(point):
    """A point of preview.yaml: [x, y], each a part from 0 to 1."""
    return isinstance(point, list) and len(point) == 2 and all(
        isinstance(n, (int, float)) and not isinstance(n, bool) and 0 <= n <= 1 for n in point)


def examples_of(entry, spec):
    """preview.yaml's tiles, or one per tile type with its defaults; each with an id for the pictures."""
    kinds = {kind['id']: kind for kind in entry.manifest['tiles']}
    examples = spec.get('tiles') or [{'tile': tile_id} for tile_id in kinds]
    out = []
    for i, example in enumerate(examples):
        kind = kinds.get(example.get('tile'))
        if not kind:
            raise SystemExit(f'preview.yaml tiles[{i}]: tile {example.get("tile")!r} is not in the manifest '
                             f'({", ".join(kinds) or "it has none"})')
        name = example.get('name') or entry.text(kind['name'])
        then = example.get('then') or []
        if not isinstance(then, list) or len(then) > 4 or not all(map(on_glass, then)):
            raise SystemExit(f'preview.yaml tiles[{i}].then: up to 4 points of the glass, each [x, y] from 0 to 1 '
                             '(docs/PREVIEW.md, "A tap further")')
        drag = example.get('drag')
        if drag is not None and (not isinstance(drag, list) or not 2 <= len(drag) <= 8 or not all(map(on_glass, drag))):
            raise SystemExit(f'preview.yaml tiles[{i}].drag: 2 to 8 points of the tile, each [x, y] from 0 to 1 '
                             '(docs/PREVIEW.md, "A finger that drags")')
        out.append({**example, 'key': f'{i + 1}-{SHOWN.sub("-", name.lower()).strip("-") or kind["id"]}',
                    'name': name, 'kind': kind,
                    'spans': example.get('sizes') or [*spans(kind), *(s for s in ('full', 'takeover') if kind.get(s))]})
    return out


# The side column of a page (the editor's sidebar): what a glass has room for, as Tessera's spot_rule.h has it.
WIDE_MM, COLUMN_MM = 145, 52


def column_of(screen, grid):
    """How many of the grid's columns the side column takes on this glass, 0 for a glass too narrow for one."""
    width = int(screen.width * 25.4 / screen.dpi)
    if width < WIDE_MM:
        return 0
    return next((n for n in range(1, grid.columns) if n * width // grid.columns >= COLUMN_MM), 0)


def only_column(kind):
    """Whether a tile stands in the side column and never on the page's own grid (plugin API 0.36, `places`)."""
    places = kind.get('places') or ['grid']
    return 'column' in places and 'grid' not in places


# Tessera's own tiles beside the column on its first page, so a tile of the column is seen where it will stand: entity,
# name, state, attributes, options, columns. A home nobody lives in.
_DIM = {'supported_color_modes': ['brightness'], 'color_mode': 'brightness'}
BESIDE = [
    ('climate.living_room', 'Heating', 'heat', {'current_temperature': 19.5, 'temperature': 21, 'hvac_action': 'heating', 'min_temp': 16,
     'max_temp': 30, 'target_temp_step': 0.5, 'hvac_modes': ['off', 'heat'], 'supported_features': 385}, {'icon': 'radiator'}, 2),
    ('light.dining_table', 'Dining table', 'on', {'brightness': 184, **_DIM}, {'icon': 'lamp'}, 1),
    ('light.sofa', 'Sofa', 'off', _DIM, {'icon': 'floor-lamp'}, 1),
    ('light.kitchen', 'Kitchen', 'on', {'brightness': 90, **_DIM}, {'icon': 'light-recessed'}, 1),
    ('lock.front_door', 'Front door', 'locked', {}, {}, 1),
    ('cover.curtains', 'Curtains', 'open', {'current_position': 80, 'device_class': 'curtain', 'supported_features': 15}, {'icon': 'curtains'}, 2),
    ('switch.coffee', 'Coffee', 'off', {}, {'icon': 'coffee-maker'}, 1),
    ('sensor.living_room', 'Living room', '21.5', {'unit_of_measurement': '\u00b0C', 'device_class': 'temperature', 'state_class': 'measurement'},
     {'icon': 'thermometer'}, 1),
    ('light.hall', 'Hall', 'on', {'brightness': 255, **_DIM}, {'icon': 'lightbulb'}, 1),
    ('switch.desk', 'Desk', 'on', {}, {'icon': 'power-socket-eu'}, 1),
    ('light.bedroom', 'Bedroom', 'off', _DIM, {'icon': 'lamp'}, 1),
    ('lock.back_door', 'Back door', 'locked', {}, {}, 1),
    ('light.garden', 'Garden', 'on', {'brightness': 120, **_DIM}, {'icon': 'lightbulb'}, 1),
    ('switch.fan', 'Fan', 'off', {}, {'icon': 'fan'}, 1),
]


def beside_column(grid, column, start):
    """BESIDE on the cells the column leaves free of the page that starts at slot `start`, filled in reading order."""
    out, free = [], {(row, at) for row in range(grid.rows) for at in range(column, grid.columns)}
    for entity, name, _, _, options, wide in BESIDE:
        spot = next(((row, at) for row, at in sorted(free) if all((row, at + n) in free for n in range(wide))), None)
        if spot:
            free -= {(spot[0], spot[1] + n) for n in range(wide)}
            out.append({'entity': entity, 'name': name, 'options': {**options, 'size': 'wide' if wide == 2 else 'single'},
                        'slot': start + spot[0] * grid.columns + spot[1]})
    return out


def column_spans(example, column, grid):
    """The sizes of a tile of the column: always as wide as the column, as high as each size asks and the column is."""
    low, high = (int(example['kind'][key].split('x')[0]) for key in ('min', 'max'))
    if not low <= column <= high:
        return []
    rows = [min(int(span.split('x')[1]), grid.rows) for span in example['spans'] if re.fullmatch(r'\d+x\d+', span)]
    return [f'{column}x{high}' for high in dict.fromkeys(rows)]


def layout_of(entry, examples, grid, column=0):
    """(record, compiled tiles, [(example, span)] by tile index, bars, left out with whether only the pages were
    full) of the bench's layout on this grid:
    every example at every span this grid takes, packed in order. A tile made for the side column alone stands there,
    `column` columns wide, on a page of its own for each size, the first with tiles of Tessera's beside it (they have no
    example); a glass without a column (0) shows none."""
    wanted, left = [], []
    sided = [example for example in examples if only_column(example['kind'])]
    examples = [example for example in examples if not only_column(example['kind'])]
    for example in examples:
        for span in example['spans']:
            name = 'full' if span in ('full', 'takeover') else size_name(*(int(n) for n in span.split('x')), grid, example['kind'].get('full'))
            if not name:
                left.append((example, span, False))
                continue
            options = {'size': name, 'plugin': dict(example.get('options') or {})}
            if example.get('entity'):
                options['plugin_entity'] = example['entity']
            wanted.append(({'entity': f'plugin:{entry.id}.{example["kind"]["id"]}', 'name': example['name'],
                            'options': options}, (example, span)))
    slots = grid.pack([tile for tile, _ in wanted]) if wanted else []
    kept = []
    for (tile, origin), slot in zip(wanted, slots):
        if grid.footprint(slot, core.tile_size(tile))[-1] >= grid.max_slots:
            left.append((*origin, True))
            continue
        kept.append((dict(tile, slot=slot), origin))
    first = page = max((grid.page_of(slot) + 1 for slot in (tile['slot'] for tile, _ in kept)), default=0)
    beside = []
    for example, span in ((e, s) for e in sided if column for s in column_spans(e, column, grid)):
        if page >= grid.pages:
            left.append((example, span, True))
            continue
        options = {'size': size_name(*(int(n) for n in span.split('x')), grid), 'plugin': dict(example.get('options') or {})}
        if example.get('entity'):
            options['plugin_entity'] = example['entity']
        kept.append(({'entity': f'plugin:{entry.id}.{example["kind"]["id"]}', 'name': example['name'], 'options': options,
                      'slot': page * grid.slots}, (example, span)))
        beside = beside or beside_column(grid, column, page * grid.slots)
        page += 1
    title = 'Home'
    record = send_layout.migrate_legacy(dict(title=title, tiles=[tile for tile, _ in kept] + beside), grid)
    for n in range(first, page):
        record['layout']['pages'][n]['sections'] = [{'id': f'5ec7{n:012x}', 'place': 'widgets', 'placement': {
            'column': 0, 'row': 0, 'columns': column, 'rows': grid.rows}}]
    compiled = send_layout.compile_tiles(record['layout'], grid)
    # compile_tiles keeps the order of the slots, which is the order they were packed in
    by_slot = {tile['slot']: origin for tile, origin in kept}
    origins = {i: by_slot.get(tile.get('slot')) for i, tile in enumerate(compiled)}
    items = [{'k': 'plugin', 't': f'plugin:{entry.id}.{item["id"]}'} for item in entry.manifest['bar_items']]
    bars = [items + [{'k': 'clock'}] for _ in record['layout']['pages']]
    return record, compiled, origins, bars, left


async def messages(app, compiled, origins, spec, now):
    """The state message of every tile, as the app shapes it, from preview.yaml's answers (or the services)."""
    zone = spec.get('time_zone') or ZONE
    out = []
    home = {entity: {'state': state, 'attributes': attributes} for entity, _, state, attributes, *_ in BESIDE}
    for i, tile in enumerate(compiled):
        if tile['entity'] in home:   # Tessera's own, beside the column
            out.append(send_layout.state_message(i, tile, home))
            continue
        example = (origins.get(i) or ({}, None))[0]
        if isinstance(app.fetcher, SampleFetcher):
            app.fetcher.answers = moments({**(spec.get('answers') or {}), **(example.get('answers') or {})}, zone, now)
        message = await app.tile_message(i, tile)
        # A tile over the whole page takes the page over by itself (0.38); the bench shows both, each by its span.
        message['o'].pop('takeover', None)
        if (origins.get(i) or (None, ''))[1] == 'takeover':
            message['o']['takeover'] = True
        if 'data' in example:   # what the screen gets, as it is: a state the map cannot reach (a "wait")
            message['x'] = moments(example['data'], zone, now)
        out.append(message)
    return out


def saver_examples(entry, spec):
    """preview.yaml's savers (docs/PREVIEW.md, "Screensavers"), or one per saver of the manifest with its step's sample
    data; each with a key for the pictures."""
    kinds = {kind['id']: kind for kind in entry.manifest.get('savers') or []}
    given = spec.get('savers') or [{'saver': saver_id} for saver_id in kinds]
    if not isinstance(given, list):
        raise SystemExit('preview.yaml savers: a list of {saver, name, options, data, picture, entity, answers}')
    out = []
    for i, example in enumerate(given):
        kind = kinds.get(example.get('saver')) if isinstance(example, dict) else None
        if not kind:
            raise SystemExit(f'preview.yaml savers[{i}]: saver {(example or {}).get("saver")!r} is not in the manifest '
                             f'({", ".join(kinds) or "it has none"})')
        if example.get('picture') and kind['step'] not in ('media', 'photos'):
            raise SystemExit(f'preview.yaml savers[{i}]: a picture is the music\'s cover or the photos\' photo; a saver of '
                             f'step {kind["step"]} has none')
        name = example.get('name') or entry.text(kind['name'])
        out.append({**example, 'kind': kind, 'name': name,
                    'key': f'{i + 1}-{SHOWN.sub("-", name.lower()).strip("-") or kind["id"]}'})
    return out


def saver_word(entry, kind, options, data, motion=False):
    """The app's word for the screensaver (screen_saver.message) with the plugin's saver in `pf`: a face goes with its
    step's own fields, so a screen that lacks the plugin would show the step's own face; a step of its own is `plugin`."""
    pf = {'p': f'plugin:{entry.id}.{kind["id"]}', 'o': dict(options or {}), 'x': data}
    word = {'v': 1, 'op': 'saver', 'pf': pf}
    step = kind['step']
    if step == 'clock':
        return {**word, 'k': 'clock', 'w': data.get('temperature') or ''}
    if step == 'media':
        extra = {key: data[key] for key in ('artist', 'album') if data.get(key)}
        if data.get('mark'):
            extra['pic'] = data['mark']
        return {**word, 'k': 'media', 'e': data.get('entity') or STEP_SAMPLES['media']['entity'], 'n': data.get('name') or '',
                't': data.get('title') or '', 'x': extra, 's': data.get('state') or '', 'f': int(data.get('features') or 0),
                **({'m': 1} if data.get('muted') else {})}
    if step == 'photos':
        # `motion: true` of the example: the photos move slowly (the person's Motion: Slow), under a face of `backdrop`.
        return {**word, 'k': 'photos', 'e': 'saver.photos', 'n': '', 'x': {'pic': data.get('mark') or '', **({'mv': 1} if motion else {})}}
    return {**word, 'k': 'plugin'}


# ---- one screen's program

class Bench(run.Run):
    """One screen's program with the plugin built in, driven over its API, every picture and finding kept."""

    def __init__(self, build, screen, out, entry, spec, args):
        super().__init__(build, out, run.Pictures(), (960, 540), 'plugin')
        self.screen, self.entry, self.spec, self.args = screen, entry, spec, args
        self.views, self.findings, self.asked, self.actions = [], [], [], []
        self.now = int(time.time())
        self.watch = None
        self.states = {entity: {'state': str(value.get('state', '')), 'attributes': value.get('attributes') or {}}
                       for entity, value in moments(spec.get('states') or {}, spec.get('time_zone') or ZONE, self.now).items()}
        self.read = set()
        self.small = {}           # tile index -> (how many labels in the smallest font on a large page, some of them)
        self.moves = False        # whether the glass was ever seen not to stand still (render)
        self.saver_shown = None   # the example of preview.yaml's savers on the glass, for its picture
        # What answers a fetch the screen asks for (plugin API 0.27): the app's own code (Plugins.fetch_reply) with its
        # own stand-in for the service, so preview.yaml's answers map as in the app whatever the tiles are given.
        self.asker = PreviewApp(entry, self.states, args.live, secrets_from_env(entry), spec.get('time_zone') or ZONE)
        if isinstance(self.asker.fetcher, SampleFetcher):
            self.asker.fetcher.answers = moments(spec.get('answers') or {}, spec.get('time_zone') or ZONE, self.now)

    def find(self, level, where, text):
        self.findings.append({'level': level, 'screen': self.screen.key, 'where': where, 'text': text})

    async def connect(self):
        # Again here: a module of the driver may have set a level of its own since it was imported.
        for name in [n for n in logging.root.manager.loggerDict if n.startswith('aioesphomeapi')]:
            logging.getLogger(name).setLevel(logging.CRITICAL)
        self.client = run.APIClient('127.0.0.1', self.item.port, None)
        for _ in range(240):
            if self.process.poll() is not None:
                raise RuntimeError(f'the program exited with {self.process.returncode}; see {self.out / "program.log"}')
            # The port first: until the program listens, a try to connect only fills the output with refusals.
            if run.free(self.item.port):
                await asyncio.sleep(0.5)
                continue
            try:
                await self.client.connect(login=True)
                break
            except Exception:
                await asyncio.sleep(0.5)
        else:
            raise RuntimeError('the API never came up')
        entities, services = await self.client.list_entities_services()
        self.services = {s.name: s for s in services}
        self.inbox = next(e for e in entities if type(e).__name__ == 'TextInfo' and e.name == 'Tile settings')
        self.dark_switch = next(e for e in entities if getattr(e, 'name', '') == 'Dark mode')
        self.subscribe_logs()
        self.client.subscribe_service_calls(self.heard)
        # The bench stands in for Home Assistant: an entity the screen reads itself (a homeassistant sensor of the
        # plugin's plugin.yaml) gets preview.yaml's state, as Home Assistant would send it.
        self.client.subscribe_home_assistant_states(self.wants)
        if 'render_skip_calibration' in self.services:
            await self.call('render_skip_calibration')
        # One moment for the whole bench, the one preview.yaml's {now} is made from, so nothing ticks between pictures.
        await self.call('render_time', epoch=self.now)
        self.sender = send_layout.api_sender(self.client, services)

    def wants(self, entity, attribute):
        if (entity, attribute) in self.read:
            return
        self.read.add((entity, attribute))
        known = self.states.get(entity)
        # The API sends "" for a sensor of the entity's state, not None: both are the state.
        value = None if not known else known['state'] if not attribute else known['attributes'].get(attribute)
        if value is None:
            self.find('info', 'Home Assistant', f'the screen reads {entity}{" " + attribute if attribute else ""}; '
                      'preview.yaml has no such state, so it stays empty')
            return
        text = json.dumps(value) if isinstance(value, (list, dict)) else str(value).lower() if isinstance(value, bool) else str(value)
        self.client.send_home_assistant_state(entity, attribute, text)

    def heard(self, call):
        """A call of the screen to Home Assistant: a plugin's question (answered from preview.yaml), a plugin tile's,
        card's or screensaver's question for its pictures (answered from preview.yaml's pictures, plugin API 0.10) or an
        action."""
        if call.service == 'esphome.screen_plugin':
            asyncio.get_running_loop().create_task(self.answer(call.data))
        elif call.service == 'esphome.screen_camera' and call.data.get('saver') in ('media', 'photos'):
            # The step's own picture under a face of `backdrop: true` (plugin API 0.14): as the app makes it.
            asyncio.get_running_loop().create_task(self.answer_backdrop(dict(call.data)))
            self.last_ask = time.monotonic()
        elif call.service == 'esphome.screen_camera' and 'q' in call.data:
            # A question of the one picture system (picture_question): a plugin's tile, card, popup or screensaver.
            job = asyncio.get_running_loop().create_task(self.answer_question(dict(call.data)))
            self.picture_jobs = getattr(self, 'picture_jobs', set())
            self.picture_jobs.add(job)
            job.add_done_callback(self.picture_jobs.discard)
            self.last_ask = time.monotonic()
        elif call.service == 'esphome.screen_camera' and core.plugin_tile(str(call.data.get('tiles') or '')):
            job = asyncio.get_running_loop().create_task(self.answer_pictures(dict(call.data)))
            self.picture_jobs = getattr(self, 'picture_jobs', set())
            self.picture_jobs.add(job)
            job.add_done_callback(self.picture_jobs.discard)
            self.last_ask = time.monotonic()
        elif not call.service.startswith('esphome.'):
            self.actions.append(f'{call.service} {dict(call.data)}')

    async def pictures_settled(self, timeout=8.0):
        """Until the pictures the screen asked for are answered (and a moment for their download and drawing), so a
        snapshot shows the posters, not the blocks before them: no question open, none new for 0.8 s."""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if not getattr(self, 'picture_jobs', None) and time.monotonic() - getattr(self, 'last_ask', 0) > 0.8:
                break
            await asyncio.sleep(0.1)
        if getattr(self, 'last_ask', 0):
            await asyncio.sleep(0.6)

    async def answer_backdrop(self, data):
        """The step's own picture under a face of `backdrop: true`: the example's `picture` or a drawn cover or photo, made
        as the app makes the screensaver's (camera_feed.encode_photo, moving a little larger where the word says `mv`;
        encode_saver for the music), answered as "saver"."""
        import camera_feed
        import media_art
        shown = self.saver_shown or {}
        kind = data.get('saver')
        box = camera_feed.capped((self.screen.width, self.screen.height), cap=camera_feed.picture_cap(data))
        if shown.get('picture'):
            raw = (self.args.plugin.resolve() / str(shown['picture'])).read_bytes()
        else:
            raw = sample_photo(self.screen.width, self.screen.height) if kind == 'photos' else media_art.png(7, 640)
        if kind == 'photos':
            moving = camera_feed.motion_box(box, camera_feed.picture_cap(data)) if shown.get('motion') else None
            body = camera_feed.encode_photo(raw, box, 'fill', moving)
        else:
            body = camera_feed.encode_saver(raw, box, 'media', 0)
        try:
            view = int(data.get('view', 0))
        except (TypeError, ValueError):
            view = 0
        url = self.pictures.url(f'{self.screen.key}-backdrop-{view}.bmp', body)
        await self.send({'v': 1, 'op': 'camera', 't': 'saver', 'e': data.get('entity', ''), 'u': url, 'view': view})

    async def answer_question(self, data):
        """A plugin's question for its pictures in the one picture system (picture_question, as a screen with the plugin
        API 0.17 and later asks): read and answered as the app does (Manager.answer_camera, plugin_place,
        plugin_picture_refused, picture_service), with the files preview.yaml's `pictures` names for each address, a
        drawn stand-in for an address it names none for, and the step's own picture for a screensaver's `step:`."""
        import dataclasses
        import media_art
        import picture_paint
        import picture_question as pq
        import picture_service
        import picture_sources
        import plugin_pictures
        try:
            number = int(data.get('n'))
        except (TypeError, ValueError):
            return
        question = pq.parse(data['q'], number, (self.screen.width, self.screen.height))
        if not question or not str(question.owner.kind).startswith('plugin_'):
            return
        owner = question.owner
        part = str(owner.key).split('.', 1)[1] if '.' in str(owner.key) else ''
        if owner.kind == 'plugin_card':
            # A card's, or a popup's (plugin API 0.27): a popup has only the hosts of permissions.network.
            kind = self.entry.card(part) if hasattr(self.entry, 'card') else None
            of = False if (kind or {}).get('popup') else bool(owner.of)
        elif owner.kind == 'plugin_saver':
            kind = self.entry.saver(part) if hasattr(self.entry, 'saver') else None
            of = bool(owner.of)
        else:
            kind, of = self.entry.tile(part), None
        named = self.spec.get('pictures') or {}
        raws = []
        for n, source in enumerate(question.sources):
            url = getattr(source, 'text', '') or ''
            problem = plugin_pictures.refused_source(source, len(question.sources), self.entry.manifest, kind, of)
            if problem:
                self.find('warning', 'pictures', f'{owner.key} asked for {url[:80]}, which the app refuses: {problem}')
                raws.append(None)
                continue
            file = named.get(url) if isinstance(named, dict) else None
            if not file and isinstance(named, dict) and getattr(source, 'kind', '') in ('entity', 'cover', 'camera'):
                # One of the core's own sources for an entity (plugin API 0.17): the app takes the entity's own picture,
                # so preview.yaml's file for the `entity_picture` of its state stands in for it.
                own = (self.states.get(getattr(source, 'ref', '')) or {}).get('attributes', {}).get('entity_picture')
                file = named.get(own) if isinstance(own, str) else None
            if getattr(source, 'kind', '') == 'model':
                raws.append(self.print_model(source, question.places[n], named))
            elif url.startswith(SAVER_PICTURE):
                shown = self.saver_shown or {}
                raws.append((self.args.plugin.resolve() / str(shown['picture'])).read_bytes() if shown.get('picture')
                            else sample_photo(self.screen.width, self.screen.height) if shown.get('step') == 'photos'
                            else media_art.png(7, 640))
            elif file:
                raws.append((self.args.plugin.resolve() / str(file)).read_bytes())
            else:
                self.find('info', 'pictures', f'preview.yaml names no picture for {url[:80]}: a drawn one stands in')
                raws.append(media_art.png(sum(map(ord, url)) + n, 320))
        # As the app paints them: within the screen's cap, each place as its source says.
        scaled = question.scaled(pq.scale_for(question.box, question.cap))
        scaled = dataclasses.replace(scaled, places=tuple(
            picture_service.Service._painted(None, scaled, place, picture_sources.Resolved(fit='within' if source.kind == 'model' else None))
            for place, source in zip(scaled.places, scaled.sources)))
        # None of its places has one: the app answers without a picture, and the plugin hears PictureState::NONE.
        url = '' if raws and all(raw is None for raw in raws) else self.pictures.url(
            f'{self.screen.key}-question-{number}.bmp', picture_paint.paint(scaled, raws))
        message = pq.answer(scaled, url, 'q', '', None)
        for attempt in range(8):
            try:
                await self.send({**message, 'view': 0})
                return
            except Exception as error:
                if attempt == 7:
                    self.find('warning', 'pictures', f'the pictures of {owner.key} did not reach the screen: {error}')
                await asyncio.sleep(0.5)

    def print_model(self, source, place, named):
        """A print being built (plugin API 0.40, `model:`), drawn by the app's own code from the files preview.yaml names for
        the `entity_picture` of the slicer's picture and of its view from above."""
        import plate_model
        import picture_question as pq

        def file_of(entity):
            address = (self.states.get(entity) or {}).get('attributes', {}).get('entity_picture')
            return (self.args.plugin.resolve() / str(named[address])).read_bytes() if address in named else None
        picture, above = file_of(source.ref), file_of(source.param('above'))
        if picture is None:
            self.find('info', 'pictures', f'preview.yaml names no picture for {source.ref}: its place stays empty')
            return None
        if source.param('above') and above is None:
            self.find('info', 'pictures', f'preview.yaml names no picture for {source.param("above")}: a level line stands in')
        models = self.__dict__.setdefault('models', {})
        key = (source.ref, source.param('above'))
        if key not in models:
            models[key] = plate_model.read_bytes(picture, above)
        if models[key] is None:
            return None
        light = sum(part * (place.ground >> shift & 0xFF) for part, shift in ((.299, 16), (.587, 8), (.114, 0)))
        return plate_model.draw(models[key], int(source.param('done', '0')) / pq.MODEL_DONE, min(place.w, place.h), light < 128,
                                int(source.param('layers', '0')))

    async def answer_pictures(self, data):
        """The pictures of a plugin tile's, card's or screensaver's places (a card: plugin API 0.13, a screensaver: 0.14),
        as the app would answer (server.answer_plugin_pictures): the frames of
        the question painted with the files preview.yaml's `pictures` names for each address (relative to the plugin's
        folder), a drawn stand-in for an address it does not name, and the checks the app makes (the manifest's
        `pictures`, where a picture may come from). A screensaver's `step:`, the step's own picture, is the
        example's `picture` of preview.yaml's `savers`, or a drawn cover (the music) or photo (the photos)."""
        import plugin_pictures
        import tile_art
        import media_art
        question = plugin_pictures.parse(data, (self.screen.width, self.screen.height))
        # A card over the page asks too (plugin API 0.13, `card`), and a popup (0.27): the app answers both as "pcard".
        card = bool(getattr(question, 'card', False))
        # A screensaver asks too (plugin API 0.14, `saver`): the app answers it as "psaver".
        saver = bool(getattr(question, 'saver', False))
        reply = {'v': 1, 'op': 'camera', 't': 'pcard' if card else 'psaver' if saver else 'live', 'e': data.get('tiles', ''), 'u': ''}
        try:
            view = int(data.get('view', 0))
        except (TypeError, ValueError):
            view = 0
        if not question:
            self.find('warning', 'pictures', f'a tile or card asked for pictures in a way the app does not take: {data}')
            return
        if saver:
            kind = self.entry.saver(question.tile) if hasattr(self.entry, 'saver') else None
            problem = plugin_pictures.refused(question, self.entry.manifest, kind, bool(question.of))
        elif card:
            # The manifest's card; Home Assistant's own pictures when the card was opened for an entity (`for`), as the
            # app allows them for a card shown for an entity of the layout.
            # A popup's places (plugin API 0.27) ask as a card's do, and have only the hosts of permissions.network.
            kind = (self.entry.card(question.tile) if hasattr(self.entry, 'card')
                    else next((c for c in self.entry.manifest.get('cards') or [] if c['id'] == question.tile), None))
            of = False if (kind or {}).get('popup') else bool(question.of)
            problem = plugin_pictures.refused(question, self.entry.manifest, kind, of)
        else:
            kind = self.entry.tile(question.tile)
            problem = plugin_pictures.refused(question, self.entry.manifest, kind)
        if problem:
            self.find('warning', 'pictures', f'{question.entity} asked for pictures the app refuses: {problem}')
        else:
            named = self.spec.get('pictures') or {}
            raws = []
            for n, url in enumerate(question.sources):
                file = named.get(url) if isinstance(named, dict) else None
                if url == SAVER_PICTURE:
                    shown = self.saver_shown or {}
                    if shown.get('picture'):
                        raws.append((self.args.plugin.resolve() / str(shown['picture'])).read_bytes())
                    else:
                        raws.append(sample_photo(self.screen.width, self.screen.height) if shown.get('step') == 'photos'
                                    else media_art.png(7, 640))
                elif file:
                    raws.append((self.args.plugin.resolve() / str(file)).read_bytes())
                else:
                    self.find('info', 'pictures', f'preview.yaml names no picture for {url[:80]}: a drawn one stands in')
                    raws.append(media_art.png(sum(map(ord, url)) + n, 320))
            # As the app paints them (plugin_pictures.Pictures.atlas): layers in their order, turned and mirrored as asked.
            paint = getattr(tile_art, 'layers', None)
            if paint and hasattr(question, 'styles'):
                body = paint(raws, question.ground, question.atlas, question.styles(), compact=True)
            else:   # a Tessera from before layers
                body = tile_art.encode(raws, [question.ground] * len(raws), question.atlas,
                                       [('fill' if fit == 'cover' else 'within', False) for fit in question.fits], compact=True)
            reply['u'] = self.pictures.url(f'{self.screen.key}-pictures-{view}.bmp', body)
        for attempt in range(8):
            try:
                await self.send({**reply, 'view': view})
                return
            except Exception as error:
                if attempt == 7:
                    self.find('warning', 'pictures', f'the pictures of {question.entity} did not reach the screen: {error}')
                await asyncio.sleep(0.5)

    async def answer(self, data):
        try:
            body = json.loads(data.get('body') or '{}')
        except ValueError:
            return
        if 'event' in body:  # tessera::emit: news for Home Assistant's automations, which nobody answers
            if body['event'] not in {event['id'] for event in self.entry.manifest.get('events') or ()}:
                self.find('warning', 'events', f'sent the event {body["event"]!r}, which the manifest does not name under events: the app refuses it')
            return
        ask, reply = body.get('ask'), {'re': body.get('re') if isinstance(body.get('re'), int) else 0}
        commands = self.spec.get('commands') or {}
        self.asked.append(ask)
        if isinstance(ask, str) and ask.startswith('fetch:'):
            await self.answer_fetch(ask, body.get('data'), reply)
        elif ask not in self.entry.manifest['permissions']['ha_commands']:
            reply.update(ok=False, error='not_allowed')
            self.find('warning', 'questions', f'asked {ask!r}, which permissions.ha_commands does not name: the app refuses it')
        elif ask not in commands:
            reply.update(ok=False, error='no answer in preview.yaml')
            self.find('info', 'questions', f'asked {ask!r}; preview.yaml has no answer under commands, so it got none')
        else:
            result = asked_only(moments(commands[ask], self.spec.get('time_zone') or ZONE, self.now), body.get('data'))
            reply.update(ok=True, result=answer_of(self.entry, ask, result, self.spec.get('time_zone') or ZONE))
        # An answer that meets a layout on its way waits for it, as the app's own does.
        for attempt in range(8):
            try:
                await self.send({'v': 2, 'op': 'plugin', 'p': self.entry.id, 'm': reply})
                return
            except Exception as error:
                if attempt == 7:
                    self.find('warning', 'questions', f'the answer to {ask!r} did not reach the screen: {error}')
                await asyncio.sleep(0.5)

    async def answer_fetch(self, ask, data, reply):
        """A fetch the screen asks for (plugin API 0.27, `fetch:<id>`), answered as the app answers it
        (Plugins.fetch_reply: the values checked, the map applied, bounded), from preview.yaml's `answers.<id>`, one
        answer for every value or one per value (SampleFetcher); with --live from the service."""
        fetch_id = ask[len('fetch:'):]
        fetch = self.entry.fetch(fetch_id)
        if not hasattr(self.asker, 'fetch_reply'):
            reply.update(ok=False, error='refused')
            self.find('warning', 'questions', f'asked {ask!r}, which this Tessera does not answer: it needs plugin API 0.27')
            return
        reply.update(await self.asker.fetch_reply(self.entry, fetch_id, data))
        shown = json.dumps(data, ensure_ascii=False)[:120]
        if not fetch or not fetch.get('asked'):
            self.find('warning', 'questions', f'asked {ask!r}, which is no fetch of the manifest with "asked": the app refuses it')
        elif reply.get('error') == 'refused':
            self.find('warning', 'questions', f'asked {ask!r} with {shown}: the app refuses it (every name of asked, '
                                              'each a text of 1 to 64 of A-Z a-z 0-9 _ . : + - and the space)')
        elif reply.get('error') == 'failed' and not self.args.live:
            self.find('info', 'questions', f'asked {ask!r} with {shown}; preview.yaml has no answer under answers.{fetch_id} '
                                           'for it, so it got "failed"')

    async def dark(self, on):
        self.client.switch_command(self.dark_switch.key, on)
        await asyncio.sleep(0.6)

    async def audit(self, card=False, saver=False):
        start = len(self.lines)
        await self.call('render_plugin_audit', card=card, saver=saver)
        if card or saver:
            what = 'saver' if saver else 'card'
            line = await self.until(lambda l: f'audit {what} ' in l, 5, f'the {what} audit', start)
            return [AUDIT.search(line).groups()]
        await self.until(lambda l: 'audit end' in l, 5, 'the tile audit', start)
        for line in self.lines[start:]:
            if match := SMALL.search(line):
                self.small[int(match[1])] = (int(match[2]), match[3])
        return [AUDIT.search(l).groups() for l in self.lines[start:] if 'audit tile=' in l]

    def faults(self, groups, where, names=None):
        for tile, _, outside, cut, glyph, faint, clipped, overlap, margin, tight, notes in groups:
            place = f'{names[int(tile)]}, {where}' if names and tile is not None and int(tile) in names else where
            found = [f'{n} {what}' for n, what in ((int(outside), 'outside its area'), (int(cut), 'cut with dots'),
                                                   (int(glyph), 'with a character its font lacks'),
                                                   (int(faint), 'too faint to read on its ground'),
                                                   (int(clipped), 'lower than its letters'),
                                                   (int(overlap), 'over another part'),
                                                   (int(margin or 0), "in the card's margin"),
                                                   (int(tight or 0), "against the edge of its key")) if int(n)]
            if found:
                self.find('warning', place, f'{", ".join(found)}: {notes.strip(";")}')

    async def box(self, index):
        start = len(self.lines)
        await self.call('render_tile_box', index=index)
        line = await self.until(lambda l: f'tile_box index={index} ' in l, 5, f'tile {index}', start)
        x1, y1, x2, y2 = (int(v) for v in BOX.search(line).groups())
        return ((x1 + x2) // 2, (y1 + y2) // 2), (x1, y1, x2, y2) if x2 > x1 else None

    async def drive(self):
        await self.connect()
        app = PreviewApp(self.entry, self.states, self.args.live, secrets_from_env(self.entry), self.spec.get('time_zone') or ZONE)
        # A tile's options may hold moments too (a date to count down to).
        examples = examples_of(self.entry, moments(self.spec, self.spec.get('time_zone') or ZONE, self.now))
        if self.args.tile:
            examples = [example for example in examples if example['tile'] in self.args.tile or example['name'] in self.args.tile]
        own = send_layout.Grid(self.screen.columns, self.screen.rows)
        grids, first = [own], True
        for grid in await self.grids_asked():
            if (grid.columns, grid.rows) != (own.columns, own.rows):
                grids.append(grid)
        for grid in grids:
            await self.view(app, examples, grid, first)
            first = False
        await self.savers(app)
        await self.settings()
        if self.args.window:
            await self.stay(app, examples, own)

    async def grids_asked(self):
        """The grids of --grid this screen takes the way it hangs; 'max' is the finest it takes."""
        if not self.args.grid:
            return []
        await self.sender.probe()
        ranges = self.sender.grids
        way = 'portrait' if self.item.rotation else 'landscape'
        if not ranges:
            self.find('info', 'grid', 'this firmware takes no other grid')
            return []
        least, most = ranges[way]['min'], ranges[way]['max']
        out = []
        for text in self.args.grid:
            columns, rows = most if text == 'max' else (int(n) for n in text.split('x'))
            if least[0] <= columns <= most[0] and least[1] <= rows <= most[1]:
                out.append(send_layout.Grid(columns, rows))
            else:
                self.find('info', 'grid', f'{columns} x {rows} is outside what this glass takes '
                                          f'({least[0]} x {least[1]} to {most[0]} x {most[1]})')
        return out

    async def view(self, app, examples, grid, own):
        """Everything of the plugin on one grid of this screen."""
        name = '' if own else f'{grid.columns}x{grid.rows}'
        out = self.out / name if name else self.out
        out.mkdir(parents=True, exist_ok=True)
        view = {'screen': self.screen.key, 'grid': f'{grid.columns} x {grid.rows}', 'folder': name, 'tiles': [],
                'pages': [], 'taps': [], 'cards': [], 'bar': None, 'settings': []}
        self.views.append(view)
        column = column_of(self.screen, grid)
        if not column and any(only_column(example['kind']) for example in examples):
            self.find('info', 'side column', 'this glass has no side column (a screen of 7 inches or more, lying down, has '
                      'one), and the tile stands nowhere else')
        record, compiled, origins, bars, left = layout_of(self.entry, examples, grid, column)
        for full in (True, False):
            spans_left = {}
            for example, span, only_full in left:
                if only_full == full:
                    spans_left.setdefault(example['name'], []).append(span)
            for name_left, missing in spans_left.items():
                self.find('advice' if full else 'info', f'{name_left} {", ".join(missing)}',
                          'not drawn: the pages are full. Put what matters first in preview.yaml, or see this one with --tile'
                          if full else f'not on a {grid.columns} x {grid.rows} grid: it does not take that size there')
        if not compiled:
            if self.entry.manifest['tiles']:
                if column or not all(only_column(kind) for kind in self.entry.manifest['tiles']):
                    self.find('warning', 'tiles', f'no tile of the plugin fits a {grid.columns} x {grid.rows} grid')
            elif self.entry.manifest['bar_items'] and own:
                await self.bar_only(record, bars, out, view)
            return
        values = await messages(app, compiled, origins, self.spec, self.now)
        for i, message in enumerate(values):
            wait = (message.get('x') or {}).get('wait')
            if wait:
                self.find('info', compiled[i]['name'], f'the tile waits ({wait}): '
                          + ('preview.yaml has no answer for its fetch' if wait == 'asking' else 'see docs/PREVIEW.md'))
        await self.sender.synchronize(self.inbox.object_id, record, REGION, values, bars)
        if not any(p['id'] == self.entry.id for p in self.sender.plugins):
            raise RuntimeError(f'the screen does not name {self.entry.id} in its hello: is register_plugin() called?')
        pages = len(record['layout']['pages'])
        if self.entry.manifest['bar_items']:
            # The top bar reads its plugin items every five seconds (runtime_tiles: the device items), so data that
            # came with the layout is in the bar after that round.
            await asyncio.sleep(5.5)
        boxes, top = {}, None
        for theme in ('light', 'dark'):
            await self.dark(theme == 'dark')
            for page in range(pages):
                await self.call('render_page', page=page)
                await self.page_done(page)
                await asyncio.sleep(1.2 if theme == 'light' else 0.3)   # the plugin's first ticks
                await self.pictures_settled()
                shot = f'page-{page + 1}-{theme}'
                image = await self.render(shot, keep=False)
                image.save(out / f'{shot}.png')
                view['pages'].append({'file': f'{shot}.png', 'theme': theme, 'page': page + 1})
                over = []   # the tiles on it that take the page over, and their pictures
                for i, tile in enumerate(compiled):
                    if grid.page_of(tile['slot']) != page or not origins.get(i):
                        continue
                    if theme == 'light':
                        boxes[i] = await self.box(i)
                    centre, area = boxes[i]
                    if not area:
                        continue
                    example, span = origins[i]
                    sided = only_column(example['kind'])
                    if not sided:   # the column starts at the glass's top, beside the bar
                        top = area[1] if top is None else min(top, area[1])
                    file = f'tile-{example["key"]}-{span}-{theme}.png'
                    pad = max(image.size) if span == 'takeover' else 3   # a tile that takes the page over is the page
                    image.crop((max(0, area[0] - pad), max(0, area[1] - pad), min(image.width, area[2] + pad + 1),
                                min(image.height, area[3] + pad + 1))).save(out / file)
                    entry = next((t for t in view['tiles'] if t['index'] == i), None)
                    if not entry:
                        entry = {'index': i, 'example': example['key'], 'name': example['name'], 'span': span,
                                 'size': tile['options'].get('size'), 'px': [area[2] - area[0] + 1, area[3] - area[1] + 1],
                                 'page': page + 1, **({'place': 'column'} if sided else {})}
                        view['tiles'].append(entry)
                    entry[theme] = file
                    if span == 'takeover' and theme == 'light':
                        over.append((i, file))
                names = {i: f'{o[0]["name"]} {o[1]}' for i, o in origins.items() if o}
                on = '' if own else f'the {grid.columns} x {grid.rows} grid, '
                start = len(self.lines)
                self.small = {}
                self.faults(await self.audit(), f'{on}page {page + 1}, {theme}', names)
                for tile, (count, some) in self.small.items() if theme == 'light' else ():
                    self.find('advice', f'{names.get(tile, tile)}, {on}page {page + 1}',
                              f'{count} in BODY on a large page, which is read from across the room: BODY_LARGE, or HEADLINE '
                              f'for a value, the hours under a drawing too: {some}')
                for i, file in over:
                    area = next((SAFE.search(l).groups()[1:] for l in self.lines[start:] if f'safe tile={i} ' in l), None)
                    if area:
                        zones(image, [int(n) for n in area]).save(out / file.replace('-light.png', '-zones.png'))
                if page == 0 and theme == 'light':
                    for item in self.entry.manifest['bar_items']:
                        start = len(self.lines)
                        key = f'plugin:{self.entry.id}.{item["id"]}'
                        await self.call('render_bar_item', key=key)
                        line = await self.until(lambda l: f'bar item {key} shown=' in l, 5, f'the bar item {item["id"]}', start)
                        if 'shown=0' in line:
                            self.find('info', f'top bar {item["id"]}', 'the item shows nothing with this data')
                if page == 0 and top is not None and self.entry.manifest['bar_items']:
                    file = f'bar-{theme}.png'
                    image.crop((0, 0, image.width, max(1, top - 2))).save(out / file)
                    view['bar'] = {**(view['bar'] or {}), theme: file}
        await self.dark(False)
        if self.entry.manifest['bar_items'] and top is not None:
            await self.icons_only(record, values, top, out, view)
        await self.taps(compiled, origins, grid, boxes, out, view)
        await self.cards(out, view)

    async def bar_only(self, record, bars, out, view):
        """A plugin that adds to the top bar and has no tile: an empty first page with its items in the bar, light and
        dark (the pages of view['pages']; tools/store_image.py shows them)."""
        items = [{'k': 'plugin', 't': f'plugin:{self.entry.id}.{item["id"]}'} for item in self.entry.manifest['bar_items']]
        bars = bars or [items + [{'k': 'clock'}]]
        await self.sender.synchronize(self.inbox.object_id, record, REGION, [], bars)
        await asyncio.sleep(5.5)   # the bar reads its plugin items every five seconds
        for theme in ('light', 'dark'):
            await self.dark(theme == 'dark')
            await self.call('render_page', page=0)
            # An empty page draws no card, so page_done (which waits for one) never ends: the page placed is enough.
            for _ in range(50):
                placed = await self.probe()
                if placed[0] == 0 and placed[1] == 0:
                    break
                await asyncio.sleep(0.2)
            await asyncio.sleep(0.6)
            shot = f'page-1-{theme}'
            (await self.render(shot, keep=False)).save(out / f'{shot}.png')
            view['pages'].append({'file': f'{shot}.png', 'theme': theme, 'page': 1})
        await self.dark(False)

    async def icons_only(self, record, values, top, out, view):
        """The top bar with the plugin's items as their icon alone, as a person may choose in the editor (Show: icon),
        then as it was."""
        items = [{'k': 'plugin', 't': f'plugin:{self.entry.id}.{item["id"]}', 'o': 1} for item in self.entry.manifest['bar_items']]
        bars = [items + [{'k': 'clock'}] for _ in record['layout']['pages']]
        await self.sender.synchronize(self.inbox.object_id, record, REGION, values, bars)
        await self.call('render_page', page=0)
        await self.page_done(0)
        await asyncio.sleep(5.5)
        for theme in ('light', 'dark'):
            await self.dark(theme == 'dark')
            image = await self.render('_icons', keep=False)
            file = f'bar-icon-{theme}.png'
            image.crop((0, 0, image.width, max(1, top - 2))).save(out / file)
            view['bar_icon'] = {**(view.get('bar_icon') or {}), theme: file}
        await self.dark(False)
        plain = [[{'k': 'plugin', 't': item['t']} for item in items] + [{'k': 'clock'}] for _ in record['layout']['pages']]
        await self.sender.synchronize(self.inbox.object_id, record, REGION, values, plain)

    async def render(self, name, keep=True, timeout=25):
        """A picture once the glass stands still. A plugin that moves (a turning drum, a pulse) never does: after the first
        picture that shows so, the others wait for a few seconds and not for all of them."""
        told = len(self.warnings)
        image = await super().render(name, keep, min(timeout, 6) if self.moves else timeout)
        self.moves = self.moves or len(self.warnings) > told
        return image

    async def taps(self, compiled, origins, grid, boxes, out, view):
        """A tap on every plugin tile: what it opens (a card of the plugin) is kept, and closed again."""
        for i, tile in enumerate(compiled):
            centre, area = boxes.get(i, (None, None))
            if not area:
                continue
            page = grid.page_of(tile['slot'])
            await self.call('render_page', page=page)
            await self.page_done(page)
            if origins[i][0].get('drag'):
                await self.drag(i, *origins[i], area, out, view)
                continue
            before = await self.render('_before', keep=False)
            heard = len(self.actions)
            await self.tap(*centre)
            await asyncio.sleep(0.6)
            await self.pictures_settled()
            after = await self.render('_after', keep=False)
            example, span = origins[i]
            did = self.actions[heard:]
            if after.tobytes() != before.tobytes() or did:
                file = f'tap-{example["key"]}-{span}.png'
                after.save(out / file)
                view['taps'].append({'file': file, 'name': example['name'], 'span': span, 'actions': did})
                if after.tobytes() != before.tobytes():
                    self.faults(await self.audit(card=True), f'the tap on {example["name"]} {span}')
            # A tap further (preview.yaml `then`): each a point of the glass, tapped after the tile's own tap and
            # photographed when the glass changed: a key on the card the tile opened, the popup that key shows.
            for step, (x, y) in enumerate(example.get('then') or [], 2):
                shown = await self.render('_before', keep=False)
                heard = len(self.actions)
                await self.tap(round(x * (self.screen.width - 1)), round(y * (self.screen.height - 1)))
                await asyncio.sleep(1.5)   # a popup that asks Home Assistant first: the answer and its first tick
                await self.pictures_settled()
                now = await self.render('_after', keep=False)
                if now.tobytes() != shown.tobytes():
                    file = f'tap-{example["key"]}-{span}-{step}.png'
                    now.save(out / file)
                    view['taps'].append({'file': file, 'name': f'{example["name"]}, tap {step}', 'span': span,
                                         'actions': self.actions[heard:]})
                else:
                    self.find('info', f'the tap on {example["name"]} {span}', f'tap {step} at {x}, {y} changed nothing on this glass')
            if example.get('then') or only_column(example['kind']):
                # A popup goes on a tap beside its card: the glass's own corner.
                await self.tap(2, self.screen.height - 3)
                await asyncio.sleep(0.4)
            await self.call('render_close_cards')
            await asyncio.sleep(0.4)

    async def drag(self, index, example, span, area, out, view):
        """A finger along the points of an example's `drag` (preview.yaml), in place of the tap: a picture while it is still
        down at the last one, and one after it let go. The same finger as the touch panel's, through the touch guard."""
        x1, y1, x2, y2 = area
        points = [(x1 + x * (x2 - x1), y1 + y * (y2 - y1)) for x, y in example['drag']]
        path = [points[0]] + [(a[0] + (b[0] - a[0]) * n / 10, a[1] + (b[1] - a[1]) * n / 10)
                              for a, b in zip(points, points[1:]) for n in range(1, 11)]
        shown = await self.render('_before', keep=False)
        heard = len(self.actions)
        for step, (x, y) in enumerate(path):
            await self.call('render_finger', x=round(x), y=round(y), down=True)
            await asyncio.sleep(0.03 if step else 0.15)
        for moment, words in (('held', 'finger down'), ('up', 'let go')):
            if moment == 'up':
                await self.call('render_finger', x=round(path[-1][0]), y=round(path[-1][1]), down=False)
            await asyncio.sleep(0.6)
            now = await self.render('_after', keep=False)
            if now.tobytes() == shown.tobytes():
                if moment == 'held':
                    self.find('info', f'the drag on {example["name"]} {span}', 'changed nothing on the glass while the finger was down')
                continue
            file = f'tap-{example["key"]}-{span}-{moment}.png'
            now.save(out / file)
            view['taps'].append({'file': file, 'name': f'{example["name"]}, {words}', 'span': span, 'actions': self.actions[heard:]})
            self.faults([g for g in await self.audit() if g[0] == str(index)], f'the drag on {example["name"]} {span}, {words}')
        await self.call('render_close_cards')
        await asyncio.sleep(0.4)

    async def cards(self, out, view):
        """Every card of the manifest, opened by its id with the entity preview.yaml gives it, light and dark."""
        given = {c.get('card'): c for c in (self.spec.get('cards') or [])}
        for card in self.entry.manifest['cards']:
            spec = given.get(card['id'], {})
            entity = spec.get('entity') or next(
                (e for e in (self.spec.get('states') or {}) if any(e.split('.')[0] in action['domains']
                                                                   for action in self.entry.manifest['tap_actions']
                                                                   if action.get('card') == card['id'])), '')
            title = spec.get('title') or self.entry.text(card['name'])
            item = {'id': card['id'], 'title': title, 'entity': entity}
            for theme in ('light', 'dark'):
                await self.dark(theme == 'dark')
                start = len(self.lines)
                await self.call('render_open_card', card=card['id'], entity=entity, title=title)
                line = await self.until(lambda l: f'card {card["id"]} opened=' in l, 5, f'card {card["id"]}', start)
                if 'opened=1' not in line:
                    self.find('warning', f'card {card["id"]}', 'the manifest names it, but the plugin registers no card '
                              'of that id (add_card)')
                    break
                await asyncio.sleep(1.2)   # a card that asks Home Assistant first: the answer and its first tick
                file = f'card-{card["id"]}-{theme}.png'
                (await self.render(f'card-{card["id"]}-{theme}', keep=False)).save(out / file)
                item[theme] = file
                self.faults(await self.audit(card=True), f'card {card["id"]}, {theme}')
                await self.call('render_close_cards')
                await asyncio.sleep(0.4)
            await self.dark(False)
            view['cards'].append(item)

    async def saver_data(self, app, example):
        """What a saver draws from: its step's contract (STEP_SAMPLES, with preview.yaml's `data` over it), or for a step
        of its own the app's own shaping of its fetch's answer and its entity, as a plugin tile's, unless `data` gives
        it whole."""
        kind = example['kind']
        if kind['step'] != 'own':
            return {**STEP_SAMPLES[kind['step']], **(example.get('data') or {})}
        if 'data' in example:
            return example['data']
        zone = self.spec.get('time_zone') or ZONE
        if isinstance(app.fetcher, SampleFetcher):
            app.fetcher.answers = moments({**(self.spec.get('answers') or {}), **(example.get('answers') or {})}, zone, self.now)
        options = app.values_of(self.entry, kind, example.get('options'))
        _, part = app.entity_part(kind, {'options': {'plugin_entity': example.get('entity') or ''}})
        fetched = await app.tile_data(self.entry, kind, options, True, None)
        return {**(part or {}), **(fetched or {})}

    async def session(self):
        """A layout on the screen, so it takes the screensaver's word: an empty page for a plugin without tiles."""
        if self.sender.session is not None:
            return
        record, _, _, bars, _ = layout_of(self.entry, [], send_layout.Grid(self.screen.columns, self.screen.rows))
        await self.sender.synchronize(self.inbox.object_id, record, REGION, [], bars or [[{'k': 'clock'}]])

    async def show_saver(self, example, data, theme):
        """The screen awake in this look, then in standby with the example's word: the saver as it comes on the glass,
        its first ticks and its pictures, photographed. None when the screen shows no screensaver."""
        kind = example['kind']
        await self.call('render_standby', enter=0)
        # No word while awake, so the next one is shown fresh (show()) rather than painted into the last (on_state).
        await self.send({'v': 1, 'op': 'saver', 'k': ''})
        await self.dark(theme == 'dark')
        await self.call('render_time', epoch=self.now)
        await self.call('render_standby', enter=1)
        await asyncio.sleep(0.4)
        self.saver_shown = {'step': kind['step'], 'picture': example.get('picture'), 'motion': bool(example.get('motion'))}
        start = len(self.lines)
        await self.send(saver_word(self.entry, kind, example.get('options'), data, bool(example.get('motion'))))
        key = f'plugin:{self.entry.id}.{kind["id"]}'
        try:
            await self.until(lambda l: (SAVER_SHOWN.search(l) or [None, None])[1] == key, 8, f'the saver {kind["id"]}', start)
        except RuntimeError:
            return None
        await asyncio.sleep(1.2)   # its first ticks
        await self.pictures_settled()
        return await self.render('_saver', keep=False)

    async def savers(self, app):
        """Every screensaver of the plugin (plugin API 0.14) in standby, with preview.yaml's data of its step (or the
        step's sample), on the screen light and dark (the saver itself is drawn dark in both): its picture, the audit
        that tiles and cards get, and the same saver two minutes later, which must not be the same picture."""
        examples = saver_examples(self.entry, moments(self.spec, self.spec.get('time_zone') or ZONE, self.now))
        if not examples:
            return
        view = self.views[0]
        view['savers'] = []
        if 'render_standby' not in self.services:
            self.find('info', 'screensavers', 'this copy of Tessera has no standby for the bench (render_standby): '
                      'python3 tools/preview.py --setup fetches a newer one')
            return
        await self.session()
        mine = next((p for p in self.sender.plugins if p['id'] == self.entry.id), {})
        named = set(mine.get('savers') or [])
        shape = json.loads((REPO / 'screen_manager/app/boards.json').read_text()).get(self.item.board) or {}
        pictured = 'camera' in shape
        for example in examples:
            kind = example['kind']
            if kind['id'] not in named:
                self.find('warning', f'saver {kind["id"]}', 'the screen does not name it in its hello: the code registers '
                          'no saver of that id in setup() (add_saver), so the app never shows it')
                continue
            if kind['step'] in ('media', 'photos') and not pictured:
                self.find('info', f'saver {example["name"]}', f'not on this screen: the {kind["step"]} step shows only on '
                          'a screen with pictures')
                continue
            data = await self.saver_data(app, example)
            item = {'key': example['key'], 'name': example['name'], 'id': kind['id'], 'step': kind['step']}
            for theme in ('light', 'dark'):
                image = await self.show_saver(example, data, theme)
                if image is None:
                    self.find('info', f'saver {example["name"]}', 'this screen showed no screensaver: it never goes into '
                              'standby (the Waveshare 4.3, 5 and 7-inch), or its standby level is 0')
                    break
                file = f'saver-{example["key"]}-{theme}.png'
                image.save(self.out / file)
                item[theme] = file
                self.faults(await self.audit(saver=True), f'saver {example["name"]}, {theme} screen')
            if item.get('light') or item.get('dark'):
                view['savers'].append(item)
        self.saver_shown = None
        await self.call('render_standby', enter=0)
        await self.send({'v': 1, 'op': 'saver', 'k': ''})
        await self.dark(False)

    async def settings(self):
        """The plugin's pages on the screen's settings page (Settings, Plugins), when it adds rows there."""
        start = len(self.lines)
        await self.call('render_settings', page=0)
        line = await self.until(lambda l: SETTINGS.search(l), 5, 'the settings page', start)
        count = int(SETTINGS.search(line).group(1))
        for page in range(count):
            await self.call('render_settings', page=page)
            await asyncio.sleep(0.4)
            file = f'settings-{page + 1}.png'
            (await self.render(f'settings-{page + 1}', keep=False)).save(self.out / file)
            self.views[0]['settings'].append({'file': file, 'title': 'Settings, Plugins' if page == 0 else f'its page {page}'})
        await self.call('render_settings', page=-1)

    async def stay(self, app, examples, grid):
        """The window stays: a person taps and swipes it with the mouse, the data goes again every 15 s as the app's loop
        sends it, until Ctrl-C or, with --watch, a change in the plugin's files."""
        record, compiled, origins, bars, _ = layout_of(self.entry, examples, grid, column_of(self.screen, grid))
        await self.sender.synchronize(self.inbox.object_id, record, REGION, await messages(app, compiled, origins, self.spec, self.now), bars)
        await self.call('render_page', page=0)
        print(f'{self.screen.key}: the window is yours, tap and swipe it with the mouse; Ctrl-C to stop', flush=True)
        while self.process.poll() is None:
            for _ in range(30):
                await asyncio.sleep(0.5)
                if self.watch and self.watch.differs():
                    return
            self.now = int(time.time())
            await self.call('render_time', epoch=self.now)
            await self.sender.synchronize(self.inbox.object_id, record, REGION,
                                          await messages(app, compiled, origins, self.spec, self.now), bars)

    async def run(self):
        self.out.mkdir(parents=True, exist_ok=True)
        for old in self.out.rglob('*.png'):
            old.unlink()
        (Path.home() / '.esphome' / 'prefs' / f'{self.item.name}.prefs').unlink(missing_ok=True)
        log = open(self.out / 'program.log', 'w')
        # Without --window the screen draws in no window at all (SDL's dummy driver): nothing pops up on the desk, and a
        # computer without a display (a CI runner) benches as well.
        env = os.environ if self.args.window else {**os.environ, 'SDL_VIDEODRIVER': 'dummy', 'SDL_RENDER_DRIVER': 'software'}
        # The port was free before the build, minutes ago. Another bench may have its screen on it now, and this one would
        # photograph that one's plugin.
        for _ in range(600):
            if run.free(self.item.port):
                break
            await asyncio.sleep(1)
        else:
            raise RuntimeError(f"port {self.item.port} stays in use: another bench runs this board")
        self.process = run.subprocess.Popen([str(self.build.program)], stdout=log, stderr=run.subprocess.STDOUT,
                                            cwd=self.build.work, env=env)
        try:
            await self.drive()
        finally:
            try:
                await self.client.disconnect()
            except Exception:
                pass
            self.process.terminate()
            try:
                self.process.wait(5)
            except run.subprocess.TimeoutExpired:
                self.process.kill()
            (self.out / 'log.txt').write_text('\n'.join(self.lines) + '\n')
            for old in self.out.glob('_*.p*'):
                old.unlink()


# ---- what a person looks at

def overview(out, entry, screens):
    """One picture of every tile at every size on every screen, light, at the screens' own pixels: a quick look, and
    what an assistant reads."""
    rows = {}
    for screen in screens:
        for view in screen['views']:
            if view['folder']:
                continue
            for tile in view['tiles']:
                rows.setdefault((tile['example'], tile['name'], tile['span']), {})[screen['key']] = out / screen['key'] / tile['light']
    if not rows:
        return
    keys = [s['key'] for s in screens]
    cell, gap, label = 300, 14, 150
    # One scale per screen, so the sizes of a tile stand side by side as they are on that glass.
    widest = {key: max((Image.open(r[key]).width for r in rows.values() if key in r and r[key].exists()), default=1) for key in keys}
    scale = {key: min(1, cell / widest[key]) for key in keys}
    heights = [max((round(Image.open(p).height * scale[k]) for k, p in r.items() if p.exists()), default=40) for r in rows.values()]
    canvas = Image.new('RGB', (label + len(keys) * (cell + gap) + gap, 46 + sum(h + gap for h in heights) + gap), (236, 236, 236))
    draw = ImageDraw.Draw(canvas)
    draw.text((gap, 12), f'{entry.id} {entry.version}: every tile at every size, light', fill=(20, 20, 20))
    for j, key in enumerate(keys):
        draw.text((label + j * (cell + gap), 30), key, fill=(60, 60, 60))
    y = 46
    for (example, name, span), height in zip(rows, heights):
        draw.text((gap, y + 4), f'{name}\n{span}', fill=(40, 40, 40))
        for j, key in enumerate(keys):
            path = rows[(example, name, span)].get(key)
            if path and path.exists():
                with Image.open(path) as image:
                    s = scale[key]
                    shown = image.resize((max(1, round(image.width * s)), max(1, round(image.height * s))), Image.LANCZOS)
                    canvas.paste(shown, (label + j * (cell + gap), y))
            else:
                draw.text((label + j * (cell + gap), y + 4), 'not on this screen', fill=(150, 150, 150))
        y += height + gap
    canvas.save(out / 'overview.png')


PAGE_STYLE = '''
:root{--bg:#f3f3f1;--card:#fff;--ink:#1d1d1f;--muted:#6b6b70;--line:#e2e2e0;--warn:#a15c00;--bad:#b00020}
@media (prefers-color-scheme:dark){:root{--bg:#141415;--card:#1e1e20;--ink:#eee;--muted:#9a9aa0;--line:#2c2c2f;--warn:#e0a040;--bad:#ff6b7f}}
*{box-sizing:border-box}body{margin:0;font:14px/1.45 system-ui,-apple-system,sans-serif;background:var(--bg);color:var(--ink)}
header{position:sticky;top:0;z-index:2;background:var(--bg);border-bottom:1px solid var(--line);padding:14px 20px;display:flex;gap:20px;align-items:center;flex-wrap:wrap}
header h1{font-size:18px;margin:0}header .controls{display:flex;gap:8px;flex-wrap:wrap}
button{font:inherit;border:1px solid var(--line);background:var(--card);color:var(--ink);border-radius:8px;padding:5px 10px;cursor:pointer}
button[aria-pressed=true]{background:var(--ink);color:var(--bg)}
main{padding:8px 20px 40px}h2{margin:28px 0 10px;font-size:16px}h3{margin:18px 0 8px;font-size:14px}
.muted{color:var(--muted)}table{border-collapse:collapse;background:var(--card);border-radius:10px;overflow:hidden}
th,td{text-align:left;padding:6px 10px;border-bottom:1px solid var(--line);vertical-align:top}
.scroll{overflow-x:auto;padding-bottom:6px}.matrix td{min-width:120px}
figure{margin:0 0 6px;display:inline-block;vertical-align:top}figure img{display:block;border-radius:6px;box-shadow:0 1px 3px #0003}
figcaption{font-size:12px;color:var(--muted);margin-top:3px}.gallery figure{margin-right:14px}
.warning{color:var(--warn)}.error{color:var(--bad)}.info{color:var(--muted)}
body[data-theme=light] .dark,body[data-theme=dark] .light{display:none}
'''

PAGE_SCRIPT = '''
const body=document.body;
function setTheme(t){body.dataset.theme=t;for(const b of document.querySelectorAll('[data-set-theme]'))b.setAttribute('aria-pressed',b.dataset.setTheme===t)}
function setScale(s){body.dataset.scale=s;for(const b of document.querySelectorAll('[data-set-scale]'))b.setAttribute('aria-pressed',b.dataset.setScale===s);
 for(const img of document.querySelectorAll('img[data-dpi]')){const w=img.naturalWidth;if(!w)continue;
  img.style.width=s==='real'?(w/img.dataset.dpi*96)+'px':s==='fit'?Math.min(w,320)+'px':w+'px'}}
for(const b of document.querySelectorAll('[data-set-theme]'))b.onclick=()=>setTheme(b.dataset.setTheme);
for(const b of document.querySelectorAll('[data-set-scale]'))b.onclick=()=>setScale(b.dataset.setScale);
window.addEventListener('load',()=>setScale(body.dataset.scale));
'''


def index_page(out, entry, screens, findings, started, parts_of):
    """The bench on one page: the screens, what it found, every tile at every size per screen, the cards, the top bar,
    the settings, and the full pages."""
    e = html.escape

    def img(screen, view, file, dpi, theme=None, caption=None):
        path = f'{screen["key"]}/{view["folder"] + "/" if view["folder"] else ""}{file}'
        cls = f' class="{theme}"' if theme else ''
        return (f'<figure{cls}><img src="{e(path)}" data-dpi="{dpi}" alt="" loading="lazy">'
                + (f'<figcaption>{e(caption)}</figcaption>' if caption else '') + '</figure>')

    def both(screen, view, item, dpi, caption=None):
        return ''.join(img(screen, view, item[t], dpi, t, caption) for t in ('light', 'dark') if item.get(t))

    views = [(s, v) for s in screens for v in s['views']]
    parts = [f'<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'
             f'<title>{e(entry.id)} bench</title><style>{PAGE_STYLE}</style>',
             '<body data-theme="both" data-scale="real"><header>'
             f'<h1>{e(entry.id)} {e(entry.version)}</h1><span class="muted">{len(screens)} screens, rendered '
             f'{started} on the real firmware</span><div class="controls">'
             '<button data-set-theme="light">Light</button><button data-set-theme="dark">Dark</button>'
             '<button data-set-theme="both" aria-pressed="true">Both</button></div><div class="controls">'
             '<button data-set-scale="real" aria-pressed="true" title="Each picture at the size of the glass, by its density">Real size</button>'
             '<button data-set-scale="pixels" title="One pixel of the glass is one pixel here">Pixels</button>'
             '<button data-set-scale="fit">Fit</button></div></header><main>']
    # What it adds
    parts.append('<h2>What your plugin adds</h2><div class="scroll"><table>')
    row = lambda what, items: parts.append(f'<tr><th>{e(what)}</th><td>{items or "<span class=muted>nothing</span>"}</td></tr>')
    row('Tiles', '<br>'.join(f'<b>{e(t["name"])}</b> <span class="muted">{e(t["id"])}</span>: {e(t["sizes"])}, data from '
                             f'{e(t["data"])}, {t["memory"]} bytes each' for t in parts_of['tiles']))
    row('Cards', ', '.join(f'<b>{e(c["name"])}</b> <span class="muted">{e(c["id"])}</span>' for c in parts_of['cards']))
    row('Top bar', ', '.join(f'<b>{e(b["name"])}</b> <span class="muted">{e(b["id"])}</span>' for b in parts_of['bar_items']))
    row('Tap actions', ', '.join(f'<b>{e(a["name"])}</b> on {e(", ".join(a["domains"]))}' for a in parts_of['tap_actions']))
    row('Screensavers', '<br>'.join(f'<b>{e(v["name"])}</b> <span class="muted">{e(v["id"])}</span>: '
                                    + (f'a step of its own' if v['step'] == 'own' else f'a face of the {e(v["step"])} step')
                                    + (f', {v["pictures"]} pictures' if v['pictures'] else '') + (', takes taps' if v['taps'] else '')
                                    + (', moves itself' if v['moves'] else '') + f', {v["memory"]} bytes'
                                    for v in parts_of.get('savers') or []))
    row('Settings', ', '.join(filter(None, ['rows on the screen\'s settings page' if parts_of['settings_rows'] else '',
                                            ', '.join(e(s) for s in parts_of['settings_entities'])])))
    row('Asks Home Assistant', ', '.join(e(q) for q in parts_of['questions']))
    row('Actions in Home Assistant', ', '.join(e(a) for a in parts_of['actions']))
    row('Parts of plugin API 0.9', 'yes' if parts_of['api_0_9'] else '')
    parts.append('</table></div>')
    # The screens
    parts.append('<h2>Screens</h2><div class="scroll"><table><tr><th>Screen</th><th>Glass</th><th>Look</th><th>Grids</th></tr>')
    for screen in screens:
        parts.append(f'<tr><td><b>{e(screen["key"])}</b><br><span class="muted">{e(screen["title"])}</span></td>'
                     f'<td>{screen["width"]} x {screen["height"]} px, {screen["dpi"]} dpi</td><td>{e(screen["look"])}</td>'
                     f'<td>{", ".join(e(v["grid"]) for v in screen["views"]) or "-"}</td>'
                     '</tr>'
                     if not screen.get('error') else
                     f'<tr><td><b>{e(screen["key"])}</b></td><td colspan="3" class="error">{e(screen["error"])}</td></tr>')
    parts.append('</table></div>')
    # What it found
    parts.append(f'<h2>Findings</h2>')
    if findings:
        order = {'error': 0, 'warning': 1, 'advice': 2, 'info': 3}
        parts.append('<div class="scroll"><table><tr><th></th><th>Screen</th><th>Where</th><th>What</th></tr>')
        for f in sorted(findings, key=lambda f: (order[f['level']], f['screen'])):
            parts.append(f'<tr><td class="{f["level"]}">{f["level"]}</td><td>{e(f["screen"])}</td><td>{e(f["where"])}</td>'
                         f'<td>{e(f["text"])}</td></tr>')
        parts.append('</table></div>')
    else:
        parts.append('<p class="muted">Nothing: every part lies inside its tile or card, no label is cut, no character is '
                     'missing and every word can be read, light and dark.</p>')
    # Every tile at every size, per screen and grid
    parts.append('<h2>Tiles</h2><p class="muted">Every size the tile offers on every screen and grid that takes it.</p>')
    examples = list(dict.fromkeys((t['example'], t['name']) for _, v in views for t in v['tiles']))
    for key, name in examples:
        spans = list(dict.fromkeys(t['span'] for _, v in views for t in v['tiles'] if t['example'] == key))
        parts.append(f'<h3>{e(name)}</h3><div class="scroll"><table class="matrix"><tr><th>Size</th>'
                     + ''.join(f'<th>{e(s["key"])}{" " + e(v["grid"]) if v["folder"] else ""}</th>' for s, v in views) + '</tr>')
        for span in spans:
            parts.append(f'<tr><td><b>{e(span)}</b></td>')
            for screen, view in views:
                tile = next((t for t in view['tiles'] if t['example'] == key and t['span'] == span), None)
                size = f'{tile["px"][0]} x {tile["px"][1]} px' if tile else ''
                parts.append(f'<td>{both(screen, view, tile, screen["dpi"], size)}</td>' if tile else '<td class="muted">not here</td>')
            parts.append('</tr>')
        parts.append('</table></div>')
    # Cards, taps, the top bar, settings, pages
    for title, field, caption in (('Cards', 'cards', lambda c: f'{c["id"]}: {c["title"]}'),
                                  ('What a tap opens', 'taps', lambda t: f'{t["name"]} {t["span"]}' + (f', asks {"; ".join(t["actions"])}' if t['actions'] else ''))):
        items = [(s, v, item) for s, v in views for item in v[field]]
        if not items:
            continue
        parts.append(f'<h2>{title}</h2>')
        for screen, view, item in items:
            if field == 'taps':
                parts.append(f'<div class="gallery">{img(screen, view, item["file"], screen["dpi"], None, screen["key"] + ": " + caption(item))}</div>')
            else:
                parts.append(f'<div class="gallery"><b>{e(screen["key"])}</b> <span class="muted">{e(caption(item))}</span><br>'
                             f'{both(screen, view, item, screen["dpi"])}</div>')
    savers = [(s, v, item) for s, v in views for item in v.get('savers') or []]
    if savers:
        parts.append('<h2>Screensavers</h2><p class="muted">In standby, with the screen light and dark: a screensaver is '
                     'drawn dark in both.</p>')
        for screen, view, item in savers:
            parts.append(f'<div class="gallery"><b>{e(screen["key"])}</b> <span class="muted">{e(item["name"])}, '
                         f'{e(item["step"])}</span><br>{both(screen, view, item, screen["dpi"])}</div>')
    bars = [(s, v) for s, v in views if v['bar']]
    if bars:
        parts.append('<h2>Top bar</h2><p class="muted">With its words, and as its icon alone (the editor\'s Show: icon).</p>'
                     + ''.join(f'<div class="gallery"><b>{e(s["key"])}</b><br>{both(s, v, v["bar"], s["dpi"])}'
                               + (both(s, v, v['bar_icon'], s['dpi']) if v.get('bar_icon') else '') + '</div>' for s, v in bars))
    settings = [(s, v, item) for s, v in views for item in v['settings']]
    if settings:
        parts.append('<h2>Settings</h2><div class="gallery">' + ''.join(img(s, v, item['file'], s['dpi'], None, f'{s["key"]}: {item["title"]}')
                                                                      for s, v, item in settings) + '</div>')
    parts.append('<h2>Pages</h2>')
    for screen, view in views:
        parts.append(f'<h3>{e(screen["key"])}{" " + e(view["grid"]) if view["folder"] else ""}</h3><div class="gallery">'
                     + ''.join(img(screen, view, p['file'], screen['dpi'], p['theme'], f'Page {p["page"]}') for p in view['pages']) + '</div>')
    parts.append(f'</main><script>{PAGE_SCRIPT}</script></body></html>')
    (out / 'index.html').write_text('\n'.join(parts) + '\n', encoding='utf-8')


# ---- the run

class Watch:
    """The plugin's files as they were; changed() says when one is newer, added or gone."""

    def __init__(self, folder):
        self.folder = folder
        self.seen = self.stamp()

    def stamp(self):
        return {str(p): p.stat().st_mtime for p in self.folder.rglob('*')
                if p.is_file() and '.preview' not in p.parts and '__pycache__' not in p.parts}

    def differs(self):
        """Whether a file changed, without taking the change: the next changed() still says so."""
        return self.stamp() != self.seen

    def changed(self):
        now = self.stamp()
        if now != self.seen:
            self.seen = now
            return True
        return False


YAML_LINE = re.compile(r'^\s*(?:- )?(?:[\w"\'.-]+:|#|$)')


def build_errors(output):
    """The lines of a failed build that say what is wrong: ESPHome's words under "Failed config" (the YAML around them
    left out), else the compiler's error lines."""
    if 'Failed config' in output:
        said = [line.strip() for line in output.split('Failed config', 1)[1].splitlines()
                if not YAML_LINE.match(line) and not re.match(r'\s*(INFO|WARNING|DEBUG) ', line)]
        if said:
            return said[:12]
    return [line for line in output.splitlines() if 'error' in line.lower()][-12:] or output.splitlines()[-20:]


def once(args, folder, screens, esphome, watch=None):
    """Build and bench every screen once; returns the number that failed."""
    try:
        entry = read_folder(folder)
    except Exception as error:
        print(f'{folder}: the manifest does not read: {error}', flush=True)
        return len(screens), 0
    hardware = sorted(set(entry.manifest['requires']['features']) | set(entry.manifest['provides']))
    if hardware:
        print(f'{entry.id} needs or brings {", ".join(hardware)}: hardware of a screen, which the firmware built for this '
              'computer does not have, so the bench cannot build it. Try it on a screen (docs/TESTING.md).', flush=True)
        return 1, 0
    boards = entry.manifest['boards']
    if boards != 'any':
        kept = [s for s in screens if not s.glass and s.variant.board in boards]
        for s in screens:
            if s not in kept:
                print(f'{s.key}: left out, {entry.id} is for {", ".join(boards)} only', flush=True)
        if not kept:
            print(f'no screen to build: name one of {", ".join(boards)} with --board', flush=True)
            return 1, 0
        screens = kept
    spec = read_preview(folder)
    started = time.strftime('%Y-%m-%d %H:%M')
    results, findings, failed = [], [], 0
    parts_of = adds(entry, folder)
    saver_examples(entry, spec)   # preview.yaml's savers name savers of the manifest, before anything builds
    findings += [{'level': 'warning', 'screen': 'all', 'where': 'manifest and code', 'text': text} for text in parts_of['mismatches']]
    print(f'{entry.id} {entry.version}: {len(parts_of["tiles"])} tiles, {len(parts_of["cards"])} cards, '
          f'{len(parts_of["bar_items"])} top bar items, {len(parts_of["savers"])} screensavers, '
          f'settings rows: {"yes" if parts_of["settings_rows"] else "no"}', flush=True)
    for text in parts_of['mismatches']:
        print(f'  warning: {text}', flush=True)
    for screen in screens:
        build = BenchBuild(screen.variant, glass=screen.glass, window=args.window, tree=REPO, work=args.work, esphome=esphome, plugin=folder)
        result = {'key': screen.key, 'title': screen.title, 'width': screen.width, 'height': screen.height,
                  'dpi': screen.dpi, 'look': screen.look, 'views': []}
        results.append(result)
        t0 = time.monotonic()
        print(f'{screen.key}: building (a first build takes several minutes, later ones only what changed)', flush=True)
        ok, output = build.compile()
        if not ok:
            failed += 1
            errors = build_errors(output)
            result['error'] = 'The build failed: ' + ' | '.join(errors)
            findings.append({'level': 'error', 'screen': screen.key, 'where': 'build', 'text': result['error']})
            print(f'{screen.key}: BUILD FAILED (the whole log: {build.work / "logs"})\n' + '\n'.join(errors), flush=True)
            continue
        t1 = time.monotonic()
        bench = Bench(build, screen, args.out / screen.key, entry, spec, args)
        bench.watch = watch
        try:
            asyncio.run(bench.run())
        except KeyboardInterrupt:
            raise
        except Exception as error:
            failed += 1
            result['error'] = f'{type(error).__name__}: {error} (the screen\'s log: {screen.key}/log.txt)'
            bench.find('error', 'run', result['error'])
            print(f'{screen.key}: STOPPED: {error}', flush=True)
        result['views'] = bench.views
        result['asked'], result['actions'] = sorted(set(a for a in bench.asked if a)), bench.actions
        findings += bench.findings
        pictures = len(list((args.out / screen.key).rglob('*.png')))
        print(f'{screen.key}: {pictures} pictures, {len(bench.findings)} findings (build {t1 - t0:.0f} s, bench '
              f'{time.monotonic() - t1:.0f} s)', flush=True)
    args.out.mkdir(parents=True, exist_ok=True)
    overview(args.out, entry, results)
    index_page(args.out, entry, results, findings, started, parts_of)
    (args.out / 'summary.json').write_text(json.dumps({'plugin': entry.id, 'version': entry.version, 'rendered': started,
                                                       'adds': parts_of, 'screens': results, 'findings': findings}, indent=1) + '\n')
    warnings = sum(f['level'] in ('warning', 'error') for f in findings)
    # The findings that need a change, on the output too: who runs the bench from a terminal (or an assistant) reads
    # them without opening a file.
    for f in [f for f in findings if f['level'] in ('error', 'warning', 'advice')][:30]:
        print(f'  {f["level"]}: {f["screen"]}, {f["where"]}: {f["text"]}', flush=True)
    print(f'{len(screens) - failed} of {len(screens)} screens rendered, {warnings} warnings; open {args.out / "index.html"}', flush=True)
    return failed, warnings


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('plugin', type=Path, help='the plugin\'s folder (the one with tessera-plugin.yaml)')
    parser.add_argument('--board', action='append', default=[], help='a board of boards.yaml, with -portrait for one '
                        f'standing up (default: {", ".join(DEFAULT_BOARDS)}); more than once for several')
    parser.add_argument('--all', action='store_true', help='every board of the catalog, lying down and standing up')
    parser.add_argument('--screen', action='append', default=[], help='a glass of your own: 800x480@7 (pixels and '
                        'inches) or 800x480:133 (pixels and dpi), /compact or /standard to choose the look')
    parser.add_argument('--grid', action='append', default=[], help='another grid on every screen that takes it, as 4x3, '
                        'or max for the finest it takes; more than once for several')
    parser.add_argument('--tile', action='append', default=[], help='only the examples of this tile (its id in the manifest), or the one of this name; '
                        'a plugin with many tiles and sizes fills the eight pages a layout has, and this shows the rest')
    parser.add_argument('--out', type=Path, help='where the pictures go (default: <plugin>/.preview)')
    parser.add_argument('--work', type=Path, help='where the builds go (default: tools/.cache/bench-build)')
    parser.add_argument('--live', action='store_true', help='ask the web services themselves instead of preview.yaml\'s '
                        'answers (secrets from TESSERA_SECRET_<INPUT ID>)')
    parser.add_argument('--window', action='store_true', help='keep the screen open in its window afterwards, to tap and '
                        'swipe with the mouse (one screen)')
    parser.add_argument('--watch', action='store_true', help='build and render again whenever a file of the plugin changes')
    parser.add_argument('--strict', action='store_true', help='exit with 2 when a finding is a warning, so a script or an '
                        'assistant knows the plugin is not done')
    parser.add_argument('--list', action='store_true', help='list the boards and stop')
    args = parser.parse_args()
    if args.list:
        for key in all_screens():
            print(f'{key:28} {board_screen(key, 0).title}')
        return 0
    folder = args.plugin.resolve()
    if not (folder / 'tessera-plugin.yaml').is_file():
        raise SystemExit(f'{folder} has no tessera-plugin.yaml')
    for text in args.grid:
        if text != 'max' and not re.fullmatch(r'[1-8]x[1-8]', text):
            raise SystemExit(f'--grid {text}: columns x rows, as 4x3, or max')
    args.out = (args.out or folder / '.preview').resolve()
    args.work = (args.work or Path(os.environ.get('TESSERA_BENCH_WORK') or HERE / '.cache' / 'bench-build')).resolve()
    keys = all_screens() if args.all else args.board or ([] if args.screen else list(DEFAULT_BOARDS))
    screens = [board_screen(key, i) for i, key in enumerate(dict.fromkeys(keys))]
    screens += [custom_screen(text, i) for i, text in enumerate(args.screen)]
    if args.window and len(screens) != 1:
        raise SystemExit('--window shows one screen: name it with --board or --screen')
    busy = [str(s.variant.port) for s in screens if not run.free(s.variant.port)]
    if busy:
        raise SystemExit(f'ports {", ".join(busy)} are in use: another bench is running. Wait for it, or give this one ports of its own: '
                         'TESSERA_BENCH_PORTS=1200')
    esphome = shlex.split(os.environ.get('ESPHOME', 'esphome'))
    watch = Watch(folder) if args.watch else None
    try:
        failed, warnings = once(args, folder, screens, esphome, watch)
        while watch:
            if not watch.changed():
                print('watching the plugin\'s files; Ctrl-C to stop', flush=True)
                while not watch.changed():
                    time.sleep(1)
            print('a file changed: building again', flush=True)
            failed, warnings = once(args, folder, screens, esphome, watch)
    except KeyboardInterrupt:
        print('stopped', flush=True)
        return 130
    if failed:
        return 1
    if args.strict and warnings:
        print(f'--strict: {warnings} warnings; see the findings in {args.out / "summary.json"}', flush=True)
        return 2
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
