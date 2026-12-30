// Radio stations of mods: what the script side (lib/visl_radio.luau) cannot do itself. Included by core.cpp.
// Silence: the game works out how loud a station is for its listeners (0x6D9CD9); for a station of ours that becomes
// "nobody listens".
extern "C" {
u64 vm_quiet_at, vm_quiet_len;
}
static int
l_quiet(lua_State *l) { // where our stations are, how many bytes -> 0 the hook is not in yet, 1 in, 2 refused
    if (!lua_isnoneornil(l, 1)) {
        vm_quiet_len = 0;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        vm_quiet_at = addr(l, 1);
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        vm_quiet_len = (u64)num(l, 2, 0, 1 << 20, "a size");
        S.radio_want = 1;
    }
    lua_pushnumber(l, S.radio_in);
    return 1;
}
