import ctypes, os, subprocess, sys, time

system = {"win32": "windows", "darwin": "mac"}.get(sys.platform, "linux")
app, out = os.path.abspath(sys.argv[1]), "tests/out"
passed = 0


def run(*args, **kw):
    return subprocess.run(args, capture_output=True, text=True, encoding="utf-8", timeout=30, **kw).stdout.strip()


if system == "linux":
    def origin():
        window = run("xdotool", "search", "--name", "rulo").split()[-1]
        place = dict(line.split("=") for line in run("xdotool", "getwindowgeometry", "--shell", window).split("\n") if "=" in line)
        return int(place["X"]), int(place["Y"])

    def move(x, y): run("xdotool", "mousemove", str(x), str(y))
    def button(b, down): run("xdotool", "mousedown" if down else "mouseup", str(b))
    def wheel(n): run("xdotool", "click", "--repeat", str(abs(n)), "4" if n > 0 else "5")
    def write(text):
        for part in text.replace("Ñ", "\0Ñ\0").split("\0"):
            run("xdotool", "key", "shift+ntilde") if part == "Ñ" else run("xdotool", "type", "--delay", "20", part)
    def key(name, *mods): run("xdotool", "key", "+".join([*mods, name]))
    def shot(path): run("import", "-window", "root", path)
elif system == "windows":
    from ctypes import wintypes
    user = ctypes.WinDLL("user32", use_last_error=True)
    ctypes.windll.shcore.SetProcessDpiAwareness(2)
    VK = {"ctrl": 0x11, "shift": 0x10, "Return": 0x0D, "Tab": 0x09, "Escape": 0x1B, "Delete": 0x2E, "Down": 0x28, "Up": 0x26, "Home": 0x24, "F2": 0x71}

    class Key(ctypes.Structure):
        _fields_ = [("vk", wintypes.WORD), ("scan", wintypes.WORD), ("flags", wintypes.DWORD), ("time", wintypes.DWORD), ("extra", ctypes.c_size_t)]

    class Input(ctypes.Structure):
        _fields_ = [("type", wintypes.DWORD), ("key", Key), ("pad", ctypes.c_ubyte * 8)]

    def send(vk, scan, flags):
        i = Input(1, Key(vk, scan, flags, 0, 0))
        user.SendInput(1, ctypes.byref(i), ctypes.sizeof(i))

    def origin():
        window = user.FindWindowW("rulo", None)
        user.SetForegroundWindow(window)
        p = wintypes.POINT(0, 0)
        user.ClientToScreen(window, ctypes.byref(p))
        return p.x, p.y

    def move(x, y): user.SetCursorPos(x, y)
    def button(b, down): user.mouse_event({1: 2, 3: 8}[b] if down else {1: 4, 3: 16}[b], 0, 0, 0, 0)
    def wheel(n): user.mouse_event(0x800, 0, 0, ctypes.c_uint(120 * n).value, 0)
    def write(text):
        for unit in memoryview(text.encode("utf-16-le")).cast("H"):
            send(0, unit, 4), send(0, unit, 6), time.sleep(.02)
    def key(name, *mods):
        codes = [VK[m] for m in mods] + [VK.get(name) or ord(name.upper())]
        for c in codes: send(c, 0, 0)
        for c in reversed(codes): send(c, 0, 2)
    def shot(path):
        run("powershell", "-NoProfile", "-Command", "Add-Type -A System.Windows.Forms,System.Drawing;$b=[Windows.Forms.SystemInformation]::VirtualScreen;$i=New-Object Drawing.Bitmap $b.Width,$b.Height;[Drawing.Graphics]::FromImage($i).CopyFromScreen(0,0,0,0,$i.Size);$i.Save('%s')" % os.path.abspath(path))
else:
    lib = ctypes.CDLL("/System/Library/Frameworks/ApplicationServices.framework/ApplicationServices")

    class Point(ctypes.Structure):
        _fields_ = [("x", ctypes.c_double), ("y", ctypes.c_double)]

    for name, args in {"CGEventCreateMouseEvent": [ctypes.c_void_p, ctypes.c_uint32, Point, ctypes.c_uint32], "CGEventCreateKeyboardEvent": [ctypes.c_void_p, ctypes.c_uint16, ctypes.c_bool], "CGEventCreateScrollWheelEvent": [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_int32]}.items():
        getattr(lib, name).argtypes, getattr(lib, name).restype = args, ctypes.c_void_p
    lib.CGEventPost.argtypes = [ctypes.c_uint32, ctypes.c_void_p]
    lib.CGEventSetFlags.argtypes = [ctypes.c_void_p, ctypes.c_uint64]
    lib.CGEventKeyboardSetUnicodeString.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_char_p]
    CODES = {"Return": 36, "Tab": 48, "Escape": 53, "Delete": 117, "Down": 125, "Up": 126, "Home": 115, "F2": 120, "a": 0, "s": 1, "z": 6, "x": 7, "c": 8, "v": 9, "t": 17, "f": 3, "b": 11, "q": 12}
    at, held = Point(0, 0), 0

    def origin():
        place = run("osascript", "-e", 'tell application "System Events" to tell (first process whose name is "rulo") to get position of window 1')
        x, y = map(int, place.split(","))
        return x, y + 32

    def post(e): lib.CGEventPost(0, e), time.sleep(.02)
    def move(x, y):
        global at
        at = Point(x, y)
        post(lib.CGEventCreateMouseEvent(None, 6 if held else 5, at, 0))
    def button(b, down):
        global held
        held = down and b == 1
        post(lib.CGEventCreateMouseEvent(None, (1 if down else 2) if b == 1 else (3 if down else 4), at, 0 if b == 1 else 1))
    def wheel(n): post(lib.CGEventCreateScrollWheelEvent(None, 1, 1, n))
    def write(text):
        for c in text:
            for down in (True, False):
                e = lib.CGEventCreateKeyboardEvent(None, 0, down)
                lib.CGEventSetFlags(e, 0)
                data = c.encode("utf-16-le")
                lib.CGEventKeyboardSetUnicodeString(e, len(data) // 2, data)
                post(e)
    def key(name, *mods):
        flags = sum({"ctrl": 1 << 20, "shift": 1 << 17}[m] for m in mods)
        for down in (True, False):
            e = lib.CGEventCreateKeyboardEvent(None, CODES[name], down)
            lib.CGEventSetFlags(e, flags)
            post(e)
    def shot(path): run("screencapture", "-x", path)


def click(x, y, b=1):
    move(ox + x, oy + y), time.sleep(.05)
    button(b, True), button(b, False), time.sleep(.15)


def drag(x0, y0, x1, y1):
    move(ox + x0, oy + y0), time.sleep(.05), button(1, True)
    for i in range(1, 9): move(ox + x0 + (x1 - x0) * i // 8, oy + y0 + (y1 - y0) * i // 8), time.sleep(.02)
    button(1, False), time.sleep(.15)


def ask(tool, args="{}"):
    call = '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"%s","arguments":%s}}\n' % (tool, args)
    return run(app, "--mcp", input=call)


def same(what, got, want):
    global passed
    if want not in got:
        shot(f"{out}/failed.png")
        sys.exit(f"FAIL {what}\n  got  {got}\n  want {want}")
    passed += 1


def cell(at, formulas="false"): return ask("read", '{"range":"%s","formulas":%s}' % (at, formulas))


os.makedirs(out, exist_ok=True)
if system == "windows":
    with open(app, "rb") as f: head = f.read(4096)
    assert head[int.from_bytes(head[60:64], "little") + 92] == 2, "it would open a console window"
book = f"{out}/drive.csv"
with open(book, "w", newline="") as f: f.write("name,value\n" + "".join(f"row {i},{i}\n" for i in range(2, 101)))
window = subprocess.Popen([app, book], env={**os.environ, "RULO_SCALE": "1"})
try:
    time.sleep(3)
    ox, oy = origin()
    X = lambda c: 95 + 100 * c
    Y = lambda r: 85 + 27 * (r - 1)
    ask("format", '{"range":"A1:F1","width":100}')
    shot(f"{out}/{system}-light.png")

    click(X(3), Y(3)), write("hola Ñandú 日本 €"), key("Return"), time.sleep(.3)
    same("typing", cell("D3"), "hola Ñandú 日本 €")
    write("=SUM("), drag(X(1), Y(2), X(1), Y(5)), write(")"), key("Return"), time.sleep(.3)
    same("formula built with the mouse", cell("D4", "true"), "=SUM(B2:B5)")
    same("formula result", cell("D4"), "14")
    drag(X(0), Y(2), X(1), Y(4)), key("c", "ctrl"), time.sleep(.2), click(X(4), Y(2)), key("v", "ctrl"), time.sleep(.4)
    same("copy and paste", cell("E4:F4"), "row 4")
    key("z", "ctrl"), time.sleep(.3)
    assert "row 4" not in cell("E4:F4")
    click(X(3), Y(3)), key("Delete"), time.sleep(.3)
    assert "hola" not in cell("D3")
    click(X(0), Y(5)), click(X(0), Y(5), 3), time.sleep(.3), shot(f"{out}/{system}-menu.png"), key("Escape")
    move(ox + X(2), oy + Y(10)), wheel(-5), time.sleep(.5), click(X(3), Y(10)), write("lejos"), key("Return"), time.sleep(.3)
    same("scrolling five notches moves fifteen rows", cell("D25"), "lejos")
    key("t", "ctrl"), time.sleep(.5), shot(f"{out}/{system}-dark.png"), key("t", "ctrl")
    key("s", "ctrl"), time.sleep(.5)
    same("saving", open(book, encoding="utf-8").read(), "lejos")
    key("q", "ctrl")
    window.wait(5)
    passed += 1
    print(passed, "window checks passed")
finally:
    window.poll() is None and window.kill()
