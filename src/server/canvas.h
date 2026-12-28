// The bot's Canvas (bot.cpp) on Linux: the same calls and the same picture, with Cairo and Pango. Part of bot.cpp, inside its namespace.
struct Bits { cairo_surface_t* s = nullptr; int w = 0, h = 0; ~Bits() { if (s) cairo_surface_destroy(s); } };
bool Decode(const std::string& raw, Bits* o) {   // PNG, JPEG, WebP
    const auto* p = (const uint8_t*)raw.data(); const size_t n = raw.size(); if (n < 12) return false;
    if (!memcmp(p, "\x89PNG", 4)) {
        struct In { const std::string* s; size_t at; } in{&raw, 0};
        o->s = cairo_image_surface_create_from_png_stream([](void* c, unsigned char* to, unsigned k) { auto& i = *(In*)c; if (i.at + k > i.s->size()) return CAIRO_STATUS_READ_ERROR; memcpy(to, i.s->data() + i.at, k); i.at += k; return CAIRO_STATUS_SUCCESS; }, &in);
        if (cairo_surface_status(o->s)) return false; o->w = cairo_image_surface_get_width(o->s); o->h = cairo_image_surface_get_height(o->s); return true;
    }
    int w = 0, h = 0; const bool webp = !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBP", 4), jpeg = p[0] == 0xFF && p[1] == 0xD8; tjhandle j = nullptr;
    if (webp ? !WebPGetInfo(p, n, &w, &h) : !jpeg || !(j = tjInitDecompress()) || tjDecompressHeader(j, (unsigned char*)p, n, &w, &h)) { if (j) tjDestroy(j); return false; }
    if (w > 8192 || h > 8192) { if (j) tjDestroy(j); return false; }
    o->s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h); uint8_t* px = cairo_image_surface_get_data(o->s); const int stride = cairo_image_surface_get_stride(o->s); bool ok = px != nullptr;
    if (webp) { ok = ok && WebPDecodeBGRAInto(p, n, px, (size_t)stride * h, stride); if (ok) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t* q = px + y * stride + x * 4; for (int c = 0; c < 3; c++) q[c] = (uint8_t)(q[c] * q[3] / 255); } }
    else { ok = ok && !tjDecompress2(j, (unsigned char*)p, n, px, w, stride, h, TJPF_BGRA, 0); tjDestroy(j); }
    cairo_surface_mark_dirty(o->s); o->w = w; o->h = h; return ok;
}
struct Canvas {
    Bot& b; float w, h; bool ok = false; cairo_surface_t* s; cairo_t* c;
    Canvas(Bot& bot, float wd, float ht) : b(bot), w(wd), h(ht), s(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)wd, (int)ht)), c(cairo_create(s)) { ok = !cairo_status(c); Fill({0, 0, w, h}, 0x0e0e11); }
    ~Canvas() { cairo_destroy(c); cairo_surface_destroy(s); }
    Canvas(const Canvas&) = delete; Canvas& operator=(const Canvas&) = delete;
    void Ink(UINT32 rgb, double a = 1) { cairo_set_source_rgba(c, (rgb >> 16 & 255) / 255.0, (rgb >> 8 & 255) / 255.0, (rgb & 255) / 255.0, a); }
    void Fill(D2D1_RECT_F r, UINT32 rgb, float round = 0) {
        const double x = r.left, y = r.top, x2 = r.right, y2 = r.bottom, k = std::min({(double)round, (x2 - x) / 2, (y2 - y) / 2}); Ink(rgb); cairo_new_path(c);
        if (k > 0) { cairo_arc(c, x2 - k, y + k, k, -M_PI / 2, 0); cairo_arc(c, x2 - k, y2 - k, k, 0, M_PI / 2); cairo_arc(c, x + k, y2 - k, k, M_PI / 2, M_PI); cairo_arc(c, x + k, y + k, k, M_PI, M_PI * 1.5); cairo_close_path(c); } else cairo_rectangle(c, x, y, x2 - x, y2 - y);
        cairo_fill(c);
    }
    float Text(const std::wstring& t, float size, DWRITE_FONT_WEIGHT wt, float x, float y, UINT32 rgb, float wd = 400, DWRITE_TEXT_ALIGNMENT al = kLeft, bool two = false) {
        const std::string u = U8(t); PangoLayout* l = pango_cairo_create_layout(c); PangoFontDescription* f = pango_font_description_from_string("Inter, Noto Sans, Droid Sans Fallback, Noto Color Emoji");
        pango_font_description_set_weight(f, (PangoWeight)wt); pango_font_description_set_absolute_size(f, size * 0.94 * PANGO_SCALE);   // Inter is a little wider than Windows' Segoe UI
        pango_layout_set_font_description(l, f); pango_font_description_free(f); pango_layout_set_text(l, u.data(), (int)u.size()); pango_layout_set_width(l, (int)(wd * PANGO_SCALE)); pango_layout_set_single_paragraph_mode(l, !two);
        int lines = pango_layout_get_line_count(l); if (two && lines > 2 && size > 17) { g_object_unref(l); return Text(t, size - 2, wt, x, y, rgb, wd, al, true); }   // a third line: smaller
        pango_layout_set_height(l, two ? -2 : -1); pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END); pango_layout_set_alignment(l, al == kCenter ? PANGO_ALIGN_CENTER : al == kRight ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT);
        PangoRectangle box; pango_layout_get_extents(l, nullptr, &box); Ink(rgb); cairo_move_to(c, x, y + size * 1.079 - (double)pango_layout_get_baseline(l) / PANGO_SCALE);   // letters stand where Segoe UI's do
        pango_cairo_show_layout(c, l); g_object_unref(l); return (float)box.width / PANGO_SCALE;
    }
    void Pic(const std::string& url, D2D1_RECT_F r, bool cover = false) {   // fitted into r, or cropped to fill it
        Bits i; if (!Decode(Cached(b, url), &i) || !i.w || !i.h) return;
        const double rw = r.right - r.left, rh = r.bottom - r.top, k = cover ? std::max(rw / i.w, rh / i.h) : std::min(rw / i.w, rh / i.h);
        cairo_save(c); cairo_rectangle(c, r.left, r.top, rw, rh); cairo_clip(c); cairo_translate(c, r.left + (rw - i.w * k) / 2, r.top + (rh - i.h * k) / 2); cairo_scale(c, k, k);
        cairo_set_source_surface(c, i.s, 0, 0); cairo_pattern_set_filter(cairo_get_source(c), CAIRO_FILTER_GOOD); cairo_pattern_set_extend(cairo_get_source(c), CAIRO_EXTEND_PAD); cairo_rectangle(c, 0, 0, i.w, i.h); cairo_fill(c); cairo_restore(c);
    }
    void Banner(const std::string& url, float bh) {   // a picture across the top, faded into the background
        Pic(url, {0, 0, w, bh}, true); cairo_pattern_t* g = cairo_pattern_create_linear(0, 0, 0, bh); for (auto [at, a] : {std::pair{0.0, 0.5}, std::pair{1.0, 0.96}}) cairo_pattern_add_color_stop_rgba(g, at, 0x0e / 255.0, 0x0e / 255.0, 0x11 / 255.0, a);
        cairo_set_source(c, g); cairo_rectangle(c, 0, 0, w, bh); cairo_fill(c); cairo_pattern_destroy(g);
    }
    bool Save(const std::wstring& png) { cairo_surface_flush(s); return ok && cairo_surface_write_to_png(s, Path(png.c_str()).c_str()) == CAIRO_STATUS_SUCCESS; }
};
