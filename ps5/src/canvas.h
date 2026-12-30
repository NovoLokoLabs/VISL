#pragma once
// Live pictures (VISE's canvas): the owner changes the points whenever it likes, only the 4 x 4 blocks that differ are
// made again. A picture's memory in the game is kept and used again.
struct canvas_t {
    void *owner;
    u32 pic, w, h;
    u8 *next;
    bool seen;
};
static canvas_t canvases[16]; // next: the newest points, came while the ones before are still being made
static void canvas_free(u32 id) {
    if (!id || id > 16) return;
    canvas_t &c = canvases[id - 1];
    if (!c.owner) return;
    if (c.next) h_free(c.next);
    if (c.pic) {
        auto &m = mix[c.pic - 1];
        if (m.px) h_free(m.px);
        if (m.old) h_free(m.old);
        m.px = 0;
        m.old = 0;
        m.live = 0;
        pics[c.pic - 1].ok = false;
    }
    memset(&c, 0, sizeof c);
}
static u32 canvas_new(void *owner, u32 w, u32 h, u32 most) {
    if (!w || !h || w > most || h > most) return 0;
    const u32 W = (w + 63) & ~63u, H = (h + 63) & ~63u;
    u32 i = 0, k = 0;
    while (i < 16 && canvases[i].owner) i++;
    if (i == 16) return 0;
    while (k < PIC_N && !(pics[k].name[0] == '@' && !mix[k].live && pics[k].w == W && pics[k].h == H)) k++;
    if (k == PIC_N) {
        const int n = pic_slot("@canvas", W, H, false);
        if (n < 0) return 0;
        k = (u32)n;
    }
    mix[k].live = i + 1;
    pics[k].ok = false;
    canvases[i] = {owner, k + 1, w, h, 0, false};
    return i + 1;
}
static bool canvas_put(u32 id, void *owner, const u8 *d, size_t n, u32 stride) {
    if (!id || id > 16 || canvases[id - 1].owner != owner || !d) return false;
    canvas_t &c = canvases[id - 1];
    const u32 row = c.w * 4;
    if (!stride) stride = row;
    if (stride < row || n < (size_t)stride * (c.h - 1) + row) return false;
    auto &m = mix[c.pic - 1];
    u8 *&to = m.px ? c.next : m.px;
    if (!to) to = (u8 *)h_alloc((size_t)row * c.h);
    if (!to) return false;
    for (u32 y = 0; y < c.h; y++) memcpy(to + (size_t)y * row, d + (size_t)y * stride, row);
    if (&to == &m.px) {
        m.w = c.w;
        m.h = c.h;
        m.at = 0;
        pic_t &p = pics[c.pic - 1];
        if (!m.old) {
            const size_t z = (size_t)(p.w / 4) * (p.h / 4) * 8;
            m.old = (u64 *)h_alloc(z);
            if (m.old) memset(m.old, 0, z);
        }
        p.su = (float)c.w / p.w;
        p.sv = (float)c.h / p.h;
    }
    return true;
}
static void canvas_done(u32 i) {
    canvas_t &c = canvases[mix[i].live - 1];
    h_free(mix[i].px);
    mix[i].px = c.next;
    c.next = 0;
    mix[i].at = 0;
    c.seen = true;
}
static u64 canvas_key(u32 id, void *owner) {
    return id && id <= 16 && canvases[id - 1].owner == owner && owner && canvases[id - 1].seen
               ? PIC_KEY + canvases[id - 1].pic
               : 0;
}
static char canvas_lua;
static int l_canvas(lua_State *l) { // 0 new(width, height) -> number | nil; 1 points(number, buffer, bytes per row) ->
                                    // true / false; 2 number -> key to draw it with | nil; 3 gone
    const int op = (int)luaL_checkinteger(l, 1);
    const u32 a = (u32)luaL_checkinteger(l, 2);
    if (op == 0) {
        const u32 id = canvas_new(&canvas_lua, a, (u32)luaL_checkinteger(l, 3), 1024);
        if (id)
            lua_pushnumber(l, id);
        else
            lua_pushnil(l);
        return 1;
    }
    if (op == 1) {
        size_t n = 0;
        const void *d = luaL_checkbuffer(l, 3, &n);
        lua_pushboolean(l, canvas_put(a, &canvas_lua, (const u8 *)d, n, (u32)luaL_optinteger(l, 4, 0)));
        return 1;
    }
    const u64 k = canvas_key(a, &canvas_lua);
    if (op == 3 && a && a <= 16 && canvases[a - 1].owner == &canvas_lua) canvas_free(a);
    if (k && op == 2)
        push_hex(l, k);
    else
        lua_pushnil(l);
    return 1;
}
