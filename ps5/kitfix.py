# kitfix.py: small changes to VISE's ui_kit for the PS5, made while the payload is built (the kit's own files stay as they are)
FIX = {
    "ui_kit_draw": [
        (
            "    max_per_frame = 360,",
            "    max_per_frame = 390,",
        ),  # nothing else fills the game's list of 400 here; a full page needs up to 381
        (
            'btn_a = "A", btn_b = "B", btn_x = "X", btn_y = "Y", btn_ls = "LS", btn_rs = "RS",',
            'btn_a = "X", btn_b = "", btn_x = "", btn_y = "", btn_ls = "L", btn_rs = "R",',
        ),
        (
            'btn_lb = "LB", btn_rb = "RB", btn_lt = "LT", btn_rt = "RT"',
            'btn_lb = "L1", btn_rb = "R1", btn_lt = "L2", btn_rt = "R2"',
        ),
        (
            '    elseif name == "btn_menu" then\n',
            """    elseif name == "btn_b" then
        Draw.shape("circle", cx - w * 0.24, cy - h * 0.24, w * 0.48, h * 0.48, BUTTON_INK)
        Draw.shape("circle", cx - w * 0.145, cy - h * 0.145, w * 0.29, h * 0.29, disc)
    elseif name == "btn_x" then
        Draw.frame(cx - w * 0.2, cy - h * 0.2, w * 0.4, h * 0.4, h * 0.09, BUTTON_INK)
    elseif name == "btn_y" then
        Draw.shape("tri_down", cx -0.270 * w, cy -0.449 * h, w * 0.540, h * 0.775, BUTTON_INK, 180)
        Draw.shape("tri_down", cx -0.135 * w, cy -0.206 * h, w * 0.270, h * 0.371, disc, 180)
    elseif name == "btn_menu" then
""",
        ),
    ],
    "ui_kit_input": [
        (
            'accept = "A", back = "B", alt = "X", extra = "Y", tab_left = "LB", tab_right = "RB",',
            'accept = "Cross", back = "Circle", alt = "Square", extra = "Triangle", tab_left = "L1", tab_right = "R1",',
        )
    ],
}
DONE = set()


def fix(name, b):
    name = name.replace("\\", "/").rsplit("/", 1)[-1].split(".")[0]
    DONE.add(name)
    s = b.decode("utf8").replace("\r", "")
    for a, c in FIX.get(name, ()):
        assert s.count(a) == 1, (name, a[:60], s.count(a))
        s = s.replace(a, c)
    return s.encode("utf8")
