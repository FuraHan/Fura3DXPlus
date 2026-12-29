//! The look of the game's own menus: black title bar with a red glow, grey rows, orange selection, glossy pills. All of it is drawn here, none of it
//! is the arcade's art.
use eframe::egui::{self, pos2, vec2, Align2, Color32, CornerRadius, FontData, FontFamily, FontId, Painter, Pos2, Rect, Response, Sense, Shape, Stroke, StrokeKind, Ui};
use std::sync::Arc;

pub const INK: Color32 = Color32::WHITE;
pub const SOFT: Color32 = Color32::from_rgb(0xec, 0xec, 0xec);
pub const ORANGE: Color32 = Color32::from_rgb(0xff, 0x6b, 0x0d);
pub const PEACH: Color32 = Color32::from_rgb(0xff, 0xc7, 0x9d);
pub const GREEN: Color32 = Color32::from_rgb(0x8c, 0xf0, 0x9c);
pub const TITLE_H: f32 = 94.0;

pub fn black(a: f32) -> Color32 {
    Color32::from_black_alpha((a * 255.0) as u8)
}
pub fn white(a: f32) -> Color32 {
    Color32::from_white_alpha((a * 255.0) as u8)
}
fn rgb(h: u32) -> Color32 {
    Color32::from_rgb((h >> 16) as u8, (h >> 8) as u8, h as u8)
}
pub fn reg(s: f32) -> FontId {
    FontId::new(s, FontFamily::Proportional)
}
pub fn semi(s: f32) -> FontId {
    FontId::new(s, FontFamily::Name("semi".into()))
}
fn extra(s: f32) -> FontId {
    FontId::new(s, FontFamily::Name("extra".into()))
}

pub fn setup(ctx: &egui::Context) {
    let mut d = egui::FontDefinitions::default();
    let fallback = d.families[&FontFamily::Proportional].clone(); // (for the letters Libre Franklin does not have)
    for (name, bytes) in [
        ("reg", &include_bytes!("../fonts/LibreFranklin-Regular.ttf")[..]),
        ("semi", &include_bytes!("../fonts/LibreFranklin-SemiBold.ttf")[..]),
        ("extra", &include_bytes!("../fonts/LibreFranklin-ExtraBold.ttf")[..]),
    ] {
        d.font_data.insert(name.into(), Arc::new(FontData::from_static(bytes)));
        let mut list = vec![name.to_string()];
        list.extend(fallback.iter().cloned());
        d.families.insert(if name == "reg" { FontFamily::Proportional } else { FontFamily::Name(name.into()) }, list);
    }
    ctx.set_fonts(d);
    ctx.set_theme(egui::Theme::Dark);
    ctx.all_styles_mut(|s| {
        s.spacing.item_spacing = vec2(0.0, 4.0);
        s.visuals.override_text_color = Some(INK);
        s.visuals.selection.bg_fill = rgb(0x8a4a1c);
        s.visuals.extreme_bg_color = black(0.0);
        s.visuals.text_cursor.stroke = Stroke::new(2.0_f32, ORANGE);
        s.interaction.selectable_labels = false;
    });
}

pub fn fill(p: &Painter, q: Rect, round: u8, c: Color32) {
    p.rect_filled(q, CornerRadius::same(round), c);
}
fn line(p: &Painter, q: Rect, round: u8, w: f32, c: Color32) {
    p.rect_stroke(q, CornerRadius::same(round), Stroke::new(w, c), StrokeKind::Inside);
}
fn grad(p: &Painter, q: Rect, top: Color32, bot: Color32) {
    let mut m = egui::Mesh::default();
    for (pt, c) in [(q.left_top(), top), (q.right_top(), top), (q.right_bottom(), bot), (q.left_bottom(), bot)] {
        m.colored_vertex(pt, c);
    }
    m.add_triangle(0, 1, 2);
    m.add_triangle(0, 2, 3);
    p.add(Shape::mesh(m));
}

/// a line of text with the menus' hard shadow
pub fn text(p: &Painter, at: Pos2, a: Align2, s: &str, f: FontId, c: Color32) -> Rect {
    p.text(at + vec2(1.0, 1.2), a, s, f.clone(), black(0.7));
    p.text(at, a, s, f, c)
}
/// text broken into lines of width `w` from its top left corner; its height
pub fn wrapped(p: &Painter, at: Pos2, w: f32, s: &str, f: FontId, c: Color32) -> f32 {
    let g = p.layout(s.to_string(), f, c, w);
    let h = g.size().y;
    p.galley(at, g, c);
    h
}
pub fn height(ui: &Ui, w: f32, s: &str, f: FontId) -> f32 {
    ui.painter().layout(s.to_string(), f, INK, w).size().y
}
/// `s` cut with "..." in its middle until it fits `w`
pub fn fit(p: &Painter, s: &str, f: &FontId, w: f32) -> String {
    let wide = |t: &str| p.layout_no_wrap(t.to_string(), f.clone(), INK).size().x;
    if wide(s) <= w {
        return s.to_string();
    }
    let c: Vec<char> = s.chars().collect();
    let mut keep = c.len();
    while keep > 2 {
        keep -= 1;
        let t: String = c[..keep / 2].iter().chain(&['.', '.', '.']).chain(&c[c.len() - (keep - keep / 2)..]).collect();
        if wide(&t) <= w {
            return t;
        }
    }
    "...".into()
}

pub fn check(p: &Painter, c: Pos2, s: f32, w: f32, col: Color32) {
    p.add(Shape::line(vec![c + vec2(-0.45, 0.02) * s, c + vec2(-0.1, 0.35) * s, c + vec2(0.5, -0.35) * s], Stroke::new(w, col)));
}
pub fn triangle(p: &Painter, c: Pos2, down: bool) {
    let (a, b, d) = if down { (vec2(-6.0, -5.0), vec2(6.0, -5.0), vec2(0.0, 5.0)) } else { (vec2(-5.0, -6.0), vec2(5.0, 0.0), vec2(-5.0, 6.0)) };
    p.add(Shape::convex_polygon(vec![c + a, c + b, c + d], ORANGE, Stroke::NONE));
}

/// the platforms' signs, made of lines
pub fn sign(p: &Painter, platform: &str, c: Pos2, s: f32, col: Color32) {
    let st = Stroke::new(2.0_f32, col);
    let b = |x: f32, y: f32, w: f32, h: f32| Rect::from_center_size(c + vec2(x, y) * s, vec2(w, h) * s);
    let l = |x0: f32, y0: f32, x1: f32, y1: f32| {
        p.line_segment([c + vec2(x0, y0) * s, c + vec2(x1, y1) * s], st);
    };
    match platform {
        "linux" => {
            p.rect_stroke(b(0.0, -0.08, 1.3, 0.86), 3, st, StrokeKind::Middle);
            l(-0.4, -0.28, -0.18, -0.08);
            l(-0.18, -0.08, -0.4, 0.12);
            l(-0.05, 0.14, 0.32, 0.14);
            l(-0.35, 0.56, 0.35, 0.56);
        }
        "windows" => {
            p.rect_stroke(b(0.0, 0.0, 1.2, 1.0), 3, st, StrokeKind::Middle);
            l(-0.6, -0.24, 0.6, -0.24);
            p.circle_filled(c + vec2(0.42, -0.37) * s, 1.8, col);
            p.circle_filled(c + vec2(0.24, -0.37) * s, 1.8, col);
        }
        "macos" => {
            p.rect_stroke(b(0.0, -0.1, 1.1, 0.8), 3, st, StrokeKind::Middle);
            l(-0.75, 0.44, 0.75, 0.44);
        }
        "switch" => {
            p.rect_stroke(b(0.0, 0.0, 1.6, 0.84), (0.2 * s) as u8, st, StrokeKind::Middle);
            p.rect_stroke(b(0.0, 0.0, 0.86, 0.84), 0, st, StrokeKind::Middle);
            p.circle_stroke(c + vec2(-0.61, -0.16) * s, 0.1 * s, st);
            p.circle_stroke(c + vec2(0.61, 0.16) * s, 0.1 * s, st);
        }
        _ => {
            p.rect_stroke(b(0.0, 0.0, 0.7, 1.2), (0.14 * s) as u8, st, StrokeKind::Middle);
            l(-0.1, 0.42, 0.1, 0.42);
        }
    }
}

/// the pale background with its scan-lined hills, and the title bar
pub fn backdrop(p: &Painter, q: Rect, title: &str, left: f32, version: &str) {
    fill(p, q, 0, rgb(0xe8e8e8));
    let (top, end) = (q.bottom() - 280.0, q.bottom() - 60.0);
    let hill = |x: f32| end - 130.0 - 70.0 * ((x - 130.0) / 230.0).sin().max(0.0) - 95.0 * ((x - 560.0) / 210.0).sin().max(0.0);
    let mut y = top;
    while y < end {
        let mut from = None;
        let mut x = 0.0;
        while x <= q.width() + 6.0 {
            let on = y > hill(x) && x < q.width();
            match (on, from) {
                (true, None) => from = Some(x),
                (false, Some(x0)) => {
                    let c = Color32::from_rgba_unmultiplied(0x8a, 0x8a, 0x8a, (92.0 * (1.0 - (y - top) / 260.0)) as u8);
                    p.line_segment([pos2(q.left() + x0, y), pos2(q.left() + x, y)], Stroke::new(1.5_f32, c));
                    from = None;
                }
                _ => {}
            }
            x += 6.0;
        }
        y += 4.0;
    }
    let bar = |y: f32, h: f32| Rect::from_min_size(pos2(q.left(), q.top() + y), vec2(q.width(), h));
    grad(p, bar(14.0, 40.0), rgb(0x1a1a1a), rgb(0x3c3c3c));
    grad(p, bar(54.0, 32.0), rgb(0x0c0c0c), rgb(0x141414));
    let mut y = 16.0;
    while y < 86.0 {
        fill(p, bar(y, 1.0), 0, black(0.35));
        y += 3.0;
    }
    fill(p, bar(54.0, 1.0), 0, rgb(0xb8b8b8));
    let at = q.left_top() + vec2(left, 50.0);
    for d in 0..16 {
        let t = d as f32 * std::f32::consts::TAU / 16.0;
        for (k, a) in [(1.6, 16), (3.4, 8), (5.2, 4)] {
            p.text(at + vec2(t.cos(), t.sin()) * k, Align2::LEFT_CENTER, title, extra(30.0), Color32::from_rgba_unmultiplied(0xff, 0x1a, 0x1a, a));
        }
    }
    p.text(at, Align2::LEFT_CENTER, title, extra(30.0), INK);
    p.text(q.left_top() + vec2(22.0, 43.0), Align2::LEFT_CENTER, "FURA3DXPLUS", extra(17.0), INK);
    p.text(q.left_top() + vec2(22.0, 65.0), Align2::LEFT_CENTER, format!("Setup v{version}"), semi(12.5), white(0.8));
}

pub fn bottom_bar(p: &Painter, q: Rect) {
    fill(p, q, 12, rgb(0x2c2c2c));
    grad(p, Rect::from_min_size(q.min + vec2(12.0, 3.0), vec2(q.width() - 24.0, 28.0)), white(0.16), white(0.02));
    line(p, q, 12, 2.0, rgb(0x0b0b0b));
}

pub fn plate(p: &Painter, q: Rect, selected: bool) {
    if selected {
        fill(p, q, 0, Color32::from_rgba_unmultiplied(0x7a, 0x4a, 0x28, 0xeb));
        fill(p, Rect::from_min_size(q.min, vec2(5.0, q.height())), 0, ORANGE);
        fill(p, Rect::from_min_size(pos2(q.left(), q.bottom() - 2.0), vec2(q.width(), 2.0)), 0, ORANGE);
    } else {
        fill(p, q, 0, black(0.64));
    }
}
/// a grey row over the page's whole width
pub fn row(ui: &mut Ui, h: f32, selected: bool) -> Rect {
    let (q, _) = ui.allocate_exact_size(vec2(ui.available_width(), h), Sense::hover());
    plate(ui.painter(), q, selected);
    q
}

fn focus(p: &Painter, q: Rect, r: &Response) {
    if r.has_focus() {
        line(p, q.expand(3.0), 4, 2.0, ORANGE);
    }
}
pub fn button(ui: &Ui, q: Rect, id: impl std::hash::Hash) -> Response {
    let r = ui.interact(q, ui.id().with(id), Sense::click());
    focus(ui.painter(), q, &r);
    if r.hovered() && ui.is_enabled() {
        ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
    }
    r
}
/// the bottom bar's glossy button; `main` is the orange one
pub fn pill(ui: &Ui, q: Rect, s: &str, main: bool, size: f32) -> Response {
    let r = button(ui, q, (s, q.min.x as i32, q.min.y as i32));
    let p = ui.painter();
    let lit = ui.is_enabled() && r.hovered() && !r.is_pointer_button_down_on();
    fill(p, q, 9, rgb(match (main, lit) { (true, false) => 0xe2660f, (true, true) => 0xf57a22, (false, false) => 0x55565a, (false, true) => 0x6b6d72 }));
    grad(p, Rect::from_min_size(q.min + vec2(7.0, 3.0), vec2(q.width() - 14.0, q.height() * 0.32)), white(0.22), white(0.03));
    line(p, q, 9, 1.5, rgb(if main { 0xffd2ae } else { 0xc9ccd2 }));
    text(p, q.center(), Align2::CENTER_CENTER, s, semi(size), INK);
    r
}
/// one choice of several, as ON / OFF in the game's options
pub fn chip(ui: &Ui, q: Rect, s: &str, on: bool, id: impl std::hash::Hash) -> bool {
    let r = button(ui, q, (id, s));
    let p = ui.painter();
    fill(p, q, 0, if on { rgb(0x592600) } else if r.hovered() { white(0.12) } else { black(0.4) });
    if on {
        fill(p, Rect::from_min_size(pos2(q.left(), q.bottom() - 2.0), vec2(q.width(), 2.0)), 0, ORANGE);
    }
    p.text(q.center(), Align2::CENTER_CENTER, s, semi(13.0), if on || r.hovered() { INK } else { white(0.72) });
    r.clicked() && !on
}
/// words that can be pressed, ending at `right`
pub fn link(ui: &Ui, right: Pos2, s: &str) -> Response {
    let w = ui.painter().layout_no_wrap(s.into(), semi(13.0), PEACH).size().x;
    let q = Rect::from_min_max(pos2(right.x - w, right.y - 10.0), pos2(right.x, right.y + 10.0));
    let r = button(ui, q, (s, q.min.x as i32, q.min.y as i32));
    text(ui.painter(), right, Align2::RIGHT_CENTER, s, semi(13.0), if r.hovered() { INK } else { PEACH });
    if r.hovered() {
        fill(ui.painter(), Rect::from_min_size(pos2(q.left(), q.bottom() - 2.0), vec2(w, 1.0)), 0, INK);
    }
    r
}
