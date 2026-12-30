// Letters the kit's font picture lacks: the list goes to the payload (payload/letters.hpp), which draws them. Included
// by core.cpp.
static int l_letters(lua_State *l) { // list of letters (2 bytes each) | nothing -> asked, done, height of the picture
                                     // (0: none could be made)
    if (!lua_isnoneornil(l, 1)) {
        size_t n = 0;
        const void *d = luaL_checkbuffer(l, 1, &n);
        if (S.lt_want == S.lt_have && n && n <= 2048) {
            static u8 *mine;
            if (!mine) mine = (u8 *)h_alloc(2048);
            if (mine) {
                memcpy(mine, d, n);
                S.lt_at = (u64)mine;
                S.lt_n = (u32)(n / 2);
                __atomic_thread_fence(__ATOMIC_SEQ_CST);
                S.lt_want = S.lt_want + 1;
            }
        }
    }
    lua_pushnumber(l, S.lt_want);
    lua_pushnumber(l, S.lt_have);
    lua_pushnumber(l, S.lt_h);
    return 3;
}
