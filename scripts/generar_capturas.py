#!/usr/bin/env python3
"""Genera capturas CLI y GUI de Fase II en docs/img/ y evidencias en docs/evidencia/."""

import ctypes
import glob
import html
import math
import os
import re
import subprocess
import sys
import tempfile
import zlib
import struct

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DOCS_IMG = os.path.join(ROOT, "docs", "img")
DOCS_EVID = os.path.join(ROOT, "docs", "evidencia")
CLI_BIN = os.path.join(ROOT, "build", "release", "simulador")


def run_cli(commands, timeout=15):
    script = "\n".join(commands) + "\n"
    proc = subprocess.run(
        [CLI_BIN],
        input=script,
        text=True,
        capture_output=True,
        cwd=ROOT,
        timeout=timeout,
    )
    return proc.returncode, proc.stdout + proc.stderr


def colorize_line_pango(line):
    esc = html.escape(line)
    if line.startswith("> "):
        return f'<span foreground="#7DD3FC">{esc}</span>'
    if "[OK]" in line:
        return f'<span foreground="#4ADE80">{esc}</span>'
    if "[ERROR" in line or "FALLO" in line:
        return f'<span foreground="#F87171">{esc}</span>'
    if "REEMPLAZO" in line:
        return f'<span foreground="#FB923C">{esc}</span>'
    if "PAGE FAULT" in line:
        return f'<span foreground="#FACC15">{esc}</span>'
    if "PAGE HIT" in line:
        return f'<span foreground="#34D399">{esc}</span>'
    if line.startswith("===") or line.startswith("RESUMEN") or line.startswith("DIAGRAMA"):
        return f'<span foreground="#E2E8F0" weight="bold">{esc}</span>'
    return f'<span foreground="#D1D5DB">{esc}</span>'


def render_terminal_cairo(text, title, out_png):
    cairo = ctypes.CDLL("libcairo.so.2")
    pango = ctypes.CDLL("libpango-1.0.so.0")
    pangocairo = ctypes.CDLL("libpangocairo-1.0.so.0")

    lines = [l.rstrip("\r") for l in text.splitlines()]
    if len(lines) > 58:
        lines = lines[:25] + ["... (salida abreviada) ..."] + lines[-32:]
    markup = "\n".join(colorize_line_pango(l) for l in lines)

    width = 1120
    pad_x = 24
    title_h = 38
    pad_y = 20

    # Medir alto con superficie temporal
    tmp_surf = cairo.cairo_image_surface_create(0, width, 100)
    tmp_cr = cairo.cairo_create(tmp_surf)

    pangocairo.pango_cairo_create_layout.restype = ctypes.c_void_p
    pangocairo.pango_cairo_create_layout.argtypes = [ctypes.c_void_p]
    pango.pango_font_description_from_string.restype = ctypes.c_void_p
    pango.pango_font_description_from_string.argtypes = [ctypes.c_char_p]
    pango.pango_layout_set_font_description.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    pango.pango_layout_set_width.argtypes = [ctypes.c_void_p, ctypes.c_int]
    pango.pango_layout_set_markup.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    pango.pango_layout_get_pixel_size.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)]
    pango.pango_font_description_free.argtypes = [ctypes.c_void_p]
    gobject = ctypes.CDLL("libgobject-2.0.so.0")
    gobject.g_object_unref.argtypes = [ctypes.c_void_p]

    layout = pangocairo.pango_cairo_create_layout(tmp_cr)
    font_desc = pango.pango_font_description_from_string(b"DejaVu Sans Mono 11")
    pango.pango_layout_set_font_description(layout, font_desc)
    pango.pango_layout_set_width(layout, (width - 2 * pad_x) * 1024)
    markup_bytes = markup.encode("utf-8")
    pango.pango_layout_set_markup(layout, markup_bytes, len(markup_bytes))

    lw = ctypes.c_int()
    lh = ctypes.c_int()
    pango.pango_layout_get_pixel_size(layout, ctypes.byref(lw), ctypes.byref(lh))
    gobject.g_object_unref(layout)
    cairo.cairo_destroy(tmp_cr)
    cairo.cairo_surface_destroy(tmp_surf)

    height = max(420, title_h + pad_y + lh.value + pad_y)

    surf = cairo.cairo_image_surface_create(0, width, height)
    cr = cairo.cairo_create(surf)
    cairo.cairo_set_source_rgb.argtypes = [ctypes.c_void_p, ctypes.c_double, ctypes.c_double, ctypes.c_double]
    cairo.cairo_rectangle.argtypes = [ctypes.c_void_p, ctypes.c_double, ctypes.c_double, ctypes.c_double, ctypes.c_double]
    cairo.cairo_move_to.argtypes = [ctypes.c_void_p, ctypes.c_double, ctypes.c_double]
    cairo.cairo_arc.argtypes = [ctypes.c_void_p, ctypes.c_double, ctypes.c_double, ctypes.c_double, ctypes.c_double, ctypes.c_double]

    # Fondo oscuro #14171A
    cairo.cairo_set_source_rgb(cr, 0x14 / 255.0, 0x17 / 255.0, 0x1A / 255.0)
    cairo.cairo_rectangle(cr, 0, 0, width, height)
    cairo.cairo_fill(cr)

    # Barra superior #1E2328
    cairo.cairo_set_source_rgb(cr, 0x1E / 255.0, 0x23 / 255.0, 0x28 / 255.0)
    cairo.cairo_rectangle(cr, 0, 0, width, title_h)
    cairo.cairo_fill(cr)

    # Botones decorativos
    for idx, col in enumerate([(0.95, 0.36, 0.34), (0.98, 0.74, 0.18), (0.18, 0.78, 0.35)]):
        cairo.cairo_set_source_rgb(cr, *col)
        cairo.cairo_arc(cr, 20 + idx * 20, title_h / 2.0, 6.0, 0.0, 2.0 * math.pi)
        cairo.cairo_fill(cr)

    # Titulo de ventana
    t_layout = pangocairo.pango_cairo_create_layout(cr)
    t_font = pango.pango_font_description_from_string(b"DejaVu Sans Mono Bold 10")
    pango.pango_layout_set_font_description(t_layout, t_font)
    t_bytes = f'<span foreground="#9CA3AF">{html.escape(title)}</span>'.encode("utf-8")
    pango.pango_layout_set_markup(t_layout, t_bytes, len(t_bytes))
    cairo.cairo_move_to(cr, 88, 10)
    pangocairo.pango_cairo_show_layout(cr, t_layout)
    gobject.g_object_unref(t_layout)
    pango.pango_font_description_free(t_font)

    # Cuerpo de terminal
    body_layout = pangocairo.pango_cairo_create_layout(cr)
    pango.pango_layout_set_font_description(body_layout, font_desc)
    pango.pango_layout_set_width(body_layout, (width - 2 * pad_x) * 1024)
    pango.pango_layout_set_markup(body_layout, markup_bytes, len(markup_bytes))
    cairo.cairo_move_to(cr, pad_x, title_h + pad_y)
    pangocairo.pango_cairo_show_layout(cr, body_layout)

    gobject.g_object_unref(body_layout)
    pango.pango_font_description_free(font_desc)
    cairo.cairo_surface_write_to_png.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
    cairo.cairo_surface_write_to_png(surf, out_png.encode("utf-8"))
    cairo.cairo_destroy(cr)
    cairo.cairo_surface_destroy(surf)


def ppm_to_png(ppm_path, png_path):
    with open(ppm_path, "rb") as f:
        magic = f.readline().strip()
        if magic != b"P6":
            raise RuntimeError(f"Formato PPM invalido en {ppm_path}: {magic}")
        dims = f.readline().strip().split()
        while dims[0].startswith(b"#"):
            dims = f.readline().strip().split()
        w, h = int(dims[0]), int(dims[1])
        maxval = int(f.readline().strip())
        if maxval != 255:
            raise RuntimeError(f"maxval != 255 en {ppm_path}")
        raw = f.read(w * h * 3)
        if len(raw) != w * h * 3:
            raise RuntimeError(f"Datos PPM incompletos en {ppm_path}")

    stride = w * 3
    scanlines = bytearray()
    for y in range(h):
        scanlines.append(0)
        scanlines.extend(raw[y * stride : (y + 1) * stride])

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(scanlines), level=6)
    with open(png_path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n")
        out.write(chunk(b"IHDR", ihdr))
        out.write(chunk(b"IDAT", idat))
        out.write(chunk(b"IEND", b""))


def inspect_png(png_path):
    if not os.path.isfile(png_path):
        raise RuntimeError(f"No existe {png_path}")
    size_kb = os.path.getsize(png_path) / 1024.0
    if size_kb <= 0:
        raise RuntimeError(f"Archivo vacio: {png_path}")

    with open(png_path, "rb") as f:
        sig = f.read(8)
        if sig != b"\x89PNG\r\n\x1a\n":
            raise RuntimeError(f"No es PNG valido: {png_path}")
        w = h = 0
        idat_chunks = []
        while True:
            hdr = f.read(8)
            if len(hdr) < 8:
                break
            length, tag = struct.unpack(">I4s", hdr)
            data = f.read(length)
            f.read(4)
            if tag == b"IHDR":
                w, h = struct.unpack(">II", data[:8])
            elif tag == b"IDAT":
                idat_chunks.append(data)
            elif tag == b"IEND":
                break

    if w <= 800 or h <= 0:
        raise RuntimeError(f"Dimensiones insuficientes en {png_path}: {w}x{h}")

    raw = zlib.decompress(b"".join(idat_chunks))
    # Muestreo rapido de bytes de imagen para verificar varianza > 0
    sample = raw[1::97]
    mean = sum(sample) / len(sample)
    var = sum((x - mean) ** 2 for x in sample) / len(sample)
    std = math.sqrt(var)
    if std < 1.0:
        raise RuntimeError(f"Imagen uniforme/negra ({png_path}): std={std:.2f}")
    return w, h, size_kb, std


def generar_cli():
    # 1) Escenario 1 (FIFO + RR q=2)
    rc, out1 = run_cli([
        "set_sched RR 2",
        "set_speed 20",
        "create Proc_A 5 32 1",
        "create Proc_B 3 16 2",
        "pagetable 1",
        "pagetable 2",
        "start",
        "wait",
        "mem",
        "pagetable 1",
        "pagefaults",
        "gantt",
        "stats",
        "exit",
    ])
    # Si 'wait' no existe, usar pausa breve via stdin
    if "Comando no reconocido" in out1:
        proc = subprocess.Popen(
            [CLI_BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=ROOT
        )
        import time
        for c in ["set_sched RR 2", "set_speed 20", "create Proc_A 5 32 1", "create Proc_B 3 16 2", "pagetable 1", "start"]:
            proc.stdin.write(c + "\n")
            proc.stdin.flush()
            time.sleep(0.05)
        time.sleep(0.4)
        for c in ["mem", "pagetable 1", "pagefaults", "gantt", "stats", "exit"]:
            proc.stdin.write(c + "\n")
            proc.stdin.flush()
            time.sleep(0.05)
        out1, _ = proc.communicate(timeout=10)

    with open(os.path.join(DOCS_EVID, "cli_escenario1_fifo.txt"), "w", encoding="utf-8") as f:
        f.write(out1)
    render_terminal_cairo(out1, "CLI — Escenario 1 (FIFO + RR q=2)", os.path.join(DOCS_IMG, "cli_escenario1_fifo.png"))

    # 2) Escenario 2 (LRU + SRTF + prueba_mem.txt) asegurando REEMPLAZO LRU
    out2 = ""
    import time
    for _ in range(15):
        proc = subprocess.Popen(
            [CLI_BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=ROOT
        )
        for c in ["set_repl LRU", "set_sched SRTF", "set_speed 20", "load workloads/prueba_mem.txt", "start"]:
            proc.stdin.write(c + "\n")
            proc.stdin.flush()
            time.sleep(0.04)
        time.sleep(0.55)
        for c in ["mem", "pagetable 1", "pagefaults", "gantt", "stats", "exit"]:
            proc.stdin.write(c + "\n")
            proc.stdin.flush()
            time.sleep(0.04)
        cand, _ = proc.communicate(timeout=10)
        if "REEMPLAZO LRU" in cand:
            out2 = cand
            break
        out2 = cand

    with open(os.path.join(DOCS_EVID, "cli_escenario2_lru.txt"), "w", encoding="utf-8") as f:
        f.write(out2)
    render_terminal_cairo(out2, "CLI — Escenario 2 (LRU + SRTF + prueba_mem.txt)", os.path.join(DOCS_IMG, "cli_escenario2_lru.png"))

    # 3) Validacion de errores
    _, out3 = run_cli([
        "set_repl OPT",
        "create Proc_A 5",
        "create Proc_A 5 -8",
        "pagetable abc",
        "pagetable 999",
        "mem extra",
        "load workloads/no_existe.txt",
        "mem",
        "exit",
    ])
    with open(os.path.join(DOCS_EVID, "cli_validacion_errores.txt"), "w", encoding="utf-8") as f:
        f.write(out3)
    render_terminal_cairo(out3, "CLI — Validación de Errores Fase II", os.path.join(DOCS_IMG, "cli_validacion_errores.png"))


def generar_gui():
    runner_src = os.path.join(ROOT, "scripts", "capturar_gui.cpp")
    runner_bin = "/tmp/capturar_gui_runner"
    gui_objs = [o for o in glob.glob(os.path.join(ROOT, "build", "release-gui", "*.o")) if not o.endswith("main.o")]
    imgui_objs = glob.glob(os.path.join(ROOT, "build", "release-gui", "third_party", "imgui", "*.o"))
    imgui_objs += glob.glob(os.path.join(ROOT, "build", "release-gui", "third_party", "imgui", "backends", "*.o"))

    cmd_compile = [
        "g++", "-std=c++17", "-Wall", "-Wextra", "-pthread", "-O2", "-DHABILITAR_GUI",
        "-I.", "-Iinclude", "-Ithird_party/imgui", "-Ithird_party/imgui/backends",
        runner_src, *gui_objs, *imgui_objs, "-lglfw", "-lGL", "-ldl", "-o", runner_bin,
    ]
    subprocess.run(cmd_compile, cwd=ROOT, check=True)

    with tempfile.TemporaryDirectory() as tmpdir:
        ppm1 = os.path.join(tmpdir, "gui_escenario1_tick3.ppm")
        ppm2 = os.path.join(tmpdir, "gui_escenario2_lru_reemplazo.ppm")
        ppm3 = os.path.join(tmpdir, "gui_escenario2_final.ppm")

        env = os.environ.copy()
        if not env.get("DISPLAY") and os.path.exists("/tmp/.X11-unix/X0"):
            env["DISPLAY"] = ":0"
        if not env.get("WAYLAND_DISPLAY") and os.path.exists("/mnt/wslg/runtime-dir/wayland-0"):
            env["WAYLAND_DISPLAY"] = "wayland-0"
        if not env.get("XDG_RUNTIME_DIR") and os.path.isdir("/mnt/wslg/runtime-dir"):
            env["XDG_RUNTIME_DIR"] = "/mnt/wslg/runtime-dir"

        try:
            subprocess.run([runner_bin, ppm1, ppm2, ppm3], cwd=ROOT, env=env, check=True, timeout=60)
        finally:
            if os.path.exists(runner_bin):
                os.remove(runner_bin)

        ppm_to_png(ppm1, os.path.join(DOCS_IMG, "gui_escenario1_tick3.png"))
        ppm_to_png(ppm2, os.path.join(DOCS_IMG, "gui_escenario2_lru_reemplazo.png"))
        ppm_to_png(ppm3, os.path.join(DOCS_IMG, "gui_escenario2_final.png"))


def main():
    os.makedirs(DOCS_IMG, exist_ok=True)
    os.makedirs(DOCS_EVID, exist_ok=True)

    generar_cli()
    generar_gui()

    nombres = [
        "cli_escenario1_fifo.png",
        "cli_escenario2_lru.png",
        "cli_validacion_errores.png",
        "gui_escenario1_tick3.png",
        "gui_escenario2_lru_reemplazo.png",
        "gui_escenario2_final.png",
    ]
    print("\n=== VALIDACION DE CAPTURAS ===")
    for n in nombres:
        w, h, kb, std = inspect_png(os.path.join(DOCS_IMG, n))
        print(f"OK {n:34s} | {w}x{h} | {kb:6.1f} KB | std={std:.2f}")


if __name__ == "__main__":
    main()
