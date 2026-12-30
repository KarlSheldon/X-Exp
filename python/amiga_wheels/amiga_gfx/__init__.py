"""amiga_gfx — AmI x64 MC68060 Graphics, Windows, Screens, Sprites, BOBs & GPU API."""

from __future__ import annotations

import struct

from amiga_sys._bridge import (
    HOST_BOBS,
    HOST_NEXT_HANDLE,
    HOST_SCREENS,
    HOST_SPRITES,
    get_native,
)

from ._font8x8 import FONT_8X8

__version__ = "1.0.0"

EV_NONE = 0
EV_CLOSE = 1
EV_MOUSE_DOWN = 2
EV_MOUSE_UP = 3
EV_MOUSE_MOVE = 4
EV_KEY = 5
EV_RAWKEY = 6
EV_RESIZE = 7
EV_MENUPICK = 8
EV_TOOLBAR = 9

WIN_BORDERLESS = 0x0001
WIN_POS = 0x0002
WIN_MENU = 0x0004
WIN_FIXED = 0x0008
WIN_SCALED = 0x0010
WIN_RAW_RMB = 0x0020

SPR_F_ATTACHED = 1 << 0
SPR_F_SOFTSPRITE = 1 << 1

BOB_F_ARGB32 = 1 << 0
BOB_F_ALPHA = 1 << 1
BOB_F_DBUF = 1 << 2
BOB_F_SAVEBACK = 1 << 3

__all__ = [
    "__version__",
    "rgb",
    "argb",
    "EV_NONE",
    "EV_CLOSE",
    "EV_MOUSE_DOWN",
    "EV_MOUSE_UP",
    "EV_MOUSE_MOVE",
    "EV_KEY",
    "EV_RAWKEY",
    "EV_RESIZE",
    "EV_MENUPICK",
    "EV_TOOLBAR",
    "WIN_BORDERLESS",
    "WIN_POS",
    "WIN_MENU",
    "WIN_FIXED",
    "WIN_SCALED",
    "WIN_RAW_RMB",
    "SPR_F_ATTACHED",
    "SPR_F_SOFTSPRITE",
    "BOB_F_ARGB32",
    "BOB_F_ALPHA",
    "BOB_F_DBUF",
    "BOB_F_SAVEBACK",
    "Canvas",
    "Window",
    "Screen",
    "Sprite",
    "Bob",
    "query_screens",
    "sprite_collisions",
    "draw_all_bobs",
    "bob_collisions",
    "gpu_info",
    "mesa_info",
]


def argb(a: int, r: int, g: int, b: int) -> int:
    return ((a & 0xFF) << 24) | ((r & 0xFF) << 16) | ((g & 0xFF) << 8) | (b & 0xFF)


def rgb(r: int, g: int, b: int) -> int:
    return argb(0xFF, r, g, b)


def _cstr(s: str) -> bytes:
    return s.encode("utf-8", errors="replace")


def _next_host_handle() -> int:
    HOST_NEXT_HANDLE[0] += 1
    return HOST_NEXT_HANDLE[0]


class Canvas:
    """Fast ARGB32 big-endian software framebuffer with 2D primitives and 8x8 text."""

    def __init__(self, width: int, height: int, bg: int = 0xFF000000) -> None:
        self.width = int(width)
        self.height = int(height)
        px = struct.pack(">I", bg & 0xFFFFFFFF)
        self.buf = bytearray(px * (self.width * self.height))

    def clear(self, color: int = 0xFF000000) -> None:
        px = struct.pack(">I", color & 0xFFFFFFFF)
        self.buf[:] = px * (self.width * self.height)

    def set_pixel(self, x: int, y: int, color: int) -> None:
        if 0 <= x < self.width and 0 <= y < self.height:
            struct.pack_into(">I", self.buf, (y * self.width + x) * 4, color & 0xFFFFFFFF)

    def get_pixel(self, x: int, y: int) -> int:
        if 0 <= x < self.width and 0 <= y < self.height:
            return struct.unpack_from(">I", self.buf, (y * self.width + x) * 4)[0]
        return 0

    def fill_rect(self, x: int, y: int, w: int, h: int, color: int) -> None:
        nat = get_native()
        if nat is not None:
            nat.canvas_fill_rect(self.buf, self.width, self.height, int(x), int(y), int(w), int(h), int(color) & 0xFFFFFFFF)
            return
        x0 = max(0, int(x))
        y0 = max(0, int(y))
        x1 = min(self.width, int(x + w))
        y1 = min(self.height, int(y + h))
        if x1 <= x0 or y1 <= y0:
            return
        row = struct.pack(">I", color & 0xFFFFFFFF) * (x1 - x0)
        stride = self.width * 4
        span = (x1 - x0) * 4
        for yy in range(y0, y1):
            off = yy * stride + x0 * 4
            self.buf[off : off + span] = row

    def draw_rect(self, x: int, y: int, w: int, h: int, color: int) -> None:
        self.fill_rect(x, y, w, 1, color)
        self.fill_rect(x, y + h - 1, w, 1, color)
        self.fill_rect(x, y, 1, h, color)
        self.fill_rect(x + w - 1, y, 1, h, color)

    def draw_line(self, x0: int, y0: int, x1: int, y1: int, color: int) -> None:
        x0, y0, x1, y1 = int(x0), int(y0), int(x1), int(y1)
        dx = abs(x1 - x0)
        sx = 1 if x0 < x1 else -1
        dy = -abs(y1 - y0)
        sy = 1 if y0 < y1 else -1
        err = dx + dy
        while True:
            self.set_pixel(x0, y0, color)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x0 += sx
            if e2 <= dx:
                err += dx
                y0 += sy

    def fill_circle(self, cx: int, cy: int, radius: int, color: int) -> None:
        nat = get_native()
        if nat is not None:
            nat.canvas_fill_circle(self.buf, self.width, self.height, int(cx), int(cy), int(radius), int(color) & 0xFFFFFFFF)
            return
        cx, cy, r = int(cx), int(cy), int(radius)
        r2 = r * r
        px = struct.pack(">I", color & 0xFFFFFFFF)
        for dy in range(-r, r + 1):
            yy = cy + dy
            if not (0 <= yy < self.height):
                continue
            rem = r2 - dy * dy
            span = int(rem ** 0.5)
            x0 = max(0, cx - span)
            x1 = min(self.width, cx + span + 1)
            if x1 > x0:
                off = (yy * self.width + x0) * 4
                self.buf[off : off + (x1 - x0) * 4] = px * (x1 - x0)

    def draw_circle(self, cx: int, cy: int, radius: int, color: int) -> None:
        cx, cy, r = int(cx), int(cy), int(radius)
        x = r
        y = 0
        err = 1 - x
        while x >= y:
            for px, py in (
                (cx + x, cy + y), (cx + y, cy + x),
                (cx - y, cy + x), (cx - x, cy + y),
                (cx - x, cy - y), (cx - y, cy - x),
                (cx + y, cy - x), (cx + x, cy - y),
            ):
                self.set_pixel(px, py, color)
            y += 1
            if err < 0:
                err += 2 * y + 1
            else:
                x -= 1
                err += 2 * (y - x) + 1

    def draw_gradient(self, top_color: int, bottom_color: int) -> None:
        nat = get_native()
        if nat is not None:
            nat.canvas_gradient(self.buf, self.width, self.height, int(top_color) & 0xFFFFFFFF, int(bottom_color) & 0xFFFFFFFF)
            return
        tr, tg, tb = (top_color >> 16) & 0xFF, (top_color >> 8) & 0xFF, top_color & 0xFF
        br, bg_, bb = (bottom_color >> 16) & 0xFF, (bottom_color >> 8) & 0xFF, bottom_color & 0xFF
        h = max(1, self.height - 1)
        for y in range(self.height):
            t = y / h
            c = rgb(int(tr + (br - tr) * t), int(tg + (bg_ - tg) * t), int(tb + (bb - tb) * t))
            row = struct.pack(">I", c) * self.width
            off = y * self.width * 4
            self.buf[off : off + self.width * 4] = row

    def blit(self, src: "Canvas", dx: int = 0, dy: int = 0) -> None:
        sw, sh = src.width, src.height
        sx0 = max(0, -dx)
        sy0 = max(0, -dy)
        sx1 = min(sw, self.width - dx)
        sy1 = min(sh, self.height - dy)
        if sx1 <= sx0 or sy1 <= sy0:
            return
        span = (sx1 - sx0) * 4
        for y in range(sy0, sy1):
            so = (y * sw + sx0) * 4
            do = ((dy + y) * self.width + (dx + sx0)) * 4
            self.buf[do : do + span] = src.buf[so : so + span]

    def draw_text(self, x: int, y: int, text: str, color: int = 0xFFFFFFFF, scale: int = 1) -> None:
        cx = int(x)
        cy = int(y)
        sc = max(1, int(scale))
        for ch in text:
            if ch == "\n":
                cx = int(x)
                cy += 10 * sc
                continue
            glyph = FONT_8X8.get(ch, FONT_8X8[" "])
            for row_idx, bits in enumerate(glyph):
                if bits == 0:
                    continue
                for col_idx in range(8):
                    if bits & (0x80 >> col_idx):
                        if sc == 1:
                            self.set_pixel(cx + col_idx, cy + row_idx, color)
                        else:
                            self.fill_rect(cx + col_idx * sc, cy + row_idx * sc, sc, sc, color)
            cx += 8 * sc

    def to_bytes(self) -> bytes:
        return bytes(self.buf)

    def as_bytes(self) -> bytes:
        return bytes(self.buf)


class Window:
    """Native AmI x64 Workbench Intuition/RTG window."""

    def __init__(
        self,
        title: str,
        width: int,
        height: int,
        x: Optional[int] = None,
        y: Optional[int] = None,
        flags: int = 0,
    ) -> None:
        self.title = title
        self.width = int(width)
        self.height = int(height)
        self.handle = -1
        nat = get_native()
        if nat is None:
            self.handle = _next_host_handle()
            return
        if x is not None and y is not None:
            self.handle = int(nat.wb_win_open_at(title, int(x), int(y), self.width, self.height, int(flags)))
        else:
            self.handle = int(nat.wb_win_open(title, self.width, self.height, int(flags)))
        if self.handle < 0:
            raise OSError(f"Failed to open Workbench window {title!r} (rc={self.handle})")

    def blit(self, canvas: Canvas) -> int:
        nat = get_native()
        if nat is None or self.handle < 0:
            return 0
        return int(nat.wb_win_blit(self.handle, canvas.buf, canvas.width, canvas.height))

    def poll_event(self, wait_ms: int = 0) -> Optional[Dict[str, int]]:
        nat = get_native()
        if nat is None or self.handle < 0:
            return None
        return nat.wb_win_poll_event(self.handle, int(wait_ms))

    def set_title(self, title: str) -> None:
        self.title = title
        nat = get_native()
        if nat is not None and self.handle >= 0:
            nat.wb_win_set_title(self.handle, title)

    def set_size(self, width: int, height: int) -> None:
        self.width = int(width)
        self.height = int(height)
        nat = get_native()
        if nat is not None and self.handle >= 0:
            nat.wb_win_set_size(self.handle, self.width, self.height)

    def print_window(self, job_title: str = "", y_off: int = 0, crop_h: int = 0) -> int:
        nat = get_native()
        if nat is None or self.handle < 0:
            return 0
        return int(nat.wb_print_window(self.handle, job_title or self.title, int(y_off), int(crop_h)))

    def close(self) -> None:
        nat = get_native()
        if nat is not None and self.handle >= 0:
            nat.wb_win_close(self.handle)
        self.handle = -1

    def __enter__(self) -> "Window":
        return self

    def __exit__(self, *_: object) -> None:
        self.close()


class Screen:
    """Mixed-mode Z-ordered Amiga custom screen."""

    def __init__(
        self,
        title: str,
        width: int,
        height: int,
        depth: int = 32,
        display_id: int = 0,
        left: int = 0,
        top: int = 0,
        flags: int = 0,
    ) -> None:
        self.title = title
        self.width = int(width)
        self.height = int(height)
        self.depth = int(depth)
        self.handle = -1
        nat = get_native()
        if nat is None:
            self.handle = _next_host_handle()
            HOST_SCREENS[self.handle] = {
                "handle": self.handle, "title": title, "w": self.width, "h": self.height,
                "depth": self.depth, "left": left, "top": top, "z_order": len(HOST_SCREENS),
                "display_id": display_id, "front": True,
            }
            return
        self.handle = int(nat.gfx_scr_open(
            title, self.width, self.height, self.depth,
            int(left), int(top), int(flags), int(display_id),
        ))
        if self.handle < 0:
            raise OSError(f"Failed to open custom screen {title!r} (rc={self.handle})")

    def to_front(self) -> int:
        nat = get_native()
        return 0 if nat is None else int(nat.gfx_scr_depth(self.handle, 1))

    def to_back(self) -> int:
        nat = get_native()
        return 0 if nat is None else int(nat.gfx_scr_depth(self.handle, 0))

    def move(self, x: int, y: int, spos_flags: int = 0) -> int:
        nat = get_native()
        return 0 if nat is None else int(nat.gfx_scr_move(self.handle, int(x), int(y), int(spos_flags)))

    def set_palette(self, colors_argb: Sequence[int], start_pen: int = 0) -> int:
        nat = get_native()
        if nat is None:
            return 0
        vals = [int(c) & 0xFFFFFFFF for c in colors_argb]
        raw = struct.pack(f">{len(vals)}I", *vals) if vals else b""
        return int(nat.gfx_scr_set_palette(self.handle, int(start_pen), raw, len(vals)))

    def blit(self, canvas: Canvas, x: int = 0, y: int = 0, fmt: int = 0) -> int:
        nat = get_native()
        if nat is None:
            return 0
        return int(nat.gfx_scr_blit(self.handle, canvas.buf, int(x), int(y), canvas.width, canvas.height, int(fmt)))

    def is_front(self) -> bool:
        nat = get_native()
        if nat is None:
            return bool(HOST_SCREENS.get(self.handle, {}).get("front", False))
        return int(nat.gfx_scr_is_front(self.handle)) != 0

    def close(self) -> None:
        nat = get_native()
        if nat is None:
            HOST_SCREENS.pop(self.handle, None)
        elif self.handle >= 0:
            nat.gfx_scr_close(self.handle)
        self.handle = -1

    def __enter__(self) -> "Screen":
        return self

    def __exit__(self, *_: object) -> None:
        self.close()


def query_screens(max_screens: int = 16) -> List[Dict[str, Any]]:
    nat = get_native()
    if nat is None:
        return list(HOST_SCREENS.values())
    return list(nat.gfx_scr_query_stack(int(max_screens)))


class Sprite:
    """Enhanced Amiga hardware/soft sprite (16/32/64 wide, 2/4/32-bit)."""

    def __init__(
        self,
        width: int = 16,
        height: int = 16,
        depth: int = 32,
        screen: int = 0,
        req_num: int = -1,
        attached: bool = False,
        softsprite: bool = False,
    ) -> None:
        self.width = int(width)
        self.height = int(height)
        self.depth = int(depth)
        self.screen = int(screen)
        flags = (SPR_F_ATTACHED if attached else 0) | (SPR_F_SOFTSPRITE if softsprite else 0)
        nat = get_native()
        if nat is None:
            self.slot = _next_host_handle()
            HOST_SPRITES[self.slot] = {"w": self.width, "h": self.height, "x": 0, "y": 0, "visible": False}
            return
        self.slot = int(nat.gfx_spr_alloc(self.width, self.height, self.depth, int(req_num), flags, self.screen))
        if self.slot < 0:
            raise OSError(f"Failed to allocate sprite (rc={self.slot})")

    def set_pixels(self, canvas: Canvas, fmt: int = 0) -> int:
        nat = get_native()
        if nat is None:
            return 0
        return int(nat.gfx_spr_set_pixels(self.slot, canvas.buf, int(fmt)))

    def move(self, x: int, y: int, z_priority: int = 0, x_rep: int = 1, y_rep: int = 1) -> int:
        nat = get_native()
        if nat is None:
            if self.slot in HOST_SPRITES:
                HOST_SPRITES[self.slot].update({"x": int(x), "y": int(y)})
            return 0
        return int(nat.gfx_spr_move(self.slot, int(x), int(y), int(z_priority), int(x_rep), int(y_rep), -1))

    def show(self, visible: bool = True) -> int:
        nat = get_native()
        if nat is None:
            if self.slot in HOST_SPRITES:
                HOST_SPRITES[self.slot]["visible"] = bool(visible)
            return 0
        return int(nat.gfx_spr_show(self.slot, 1 if visible else 0))

    def free(self) -> None:
        nat = get_native()
        if nat is None:
            HOST_SPRITES.pop(self.slot, None)
        elif self.slot >= 0:
            nat.gfx_spr_free(self.slot)
        self.slot = -1

    def __enter__(self) -> "Sprite":
        return self

    def __exit__(self, *_: object) -> None:
        self.free()


def sprite_collisions(clear: bool = False) -> int:
    nat = get_native()
    return 0 if nat is None else int(nat.gfx_spr_collisions(1 if clear else 0))


class Bob:
    """Blitter Object (BOB) with alpha blending, double-buffering, and collision masks."""

    def __init__(
        self,
        width: int,
        height: int,
        screen: int = 0,
        depth: int = 32,
        z_order: int = 0,
        me_mask: int = 0xFFFF,
        hit_mask: int = 0xFFFF,
        alpha: bool = True,
        dbuf: bool = False,
        saveback: bool = True,
    ) -> None:
        self.width = int(width)
        self.height = int(height)
        self.screen = int(screen)
        self.z_order = int(z_order)
        self.me_mask = int(me_mask)
        self.hit_mask = int(hit_mask)
        flags = BOB_F_ARGB32
        if alpha:
            flags |= BOB_F_ALPHA
        if dbuf:
            flags |= BOB_F_DBUF
        if saveback:
            flags |= BOB_F_SAVEBACK
        nat = get_native()
        if nat is None:
            self.handle = _next_host_handle()
            HOST_BOBS[self.handle] = {"w": self.width, "h": self.height, "x": 0, "y": 0, "visible": True}
            return
        self.handle = int(nat.gfx_bob_create(
            self.width, self.height, int(depth), self.screen,
            self.me_mask, self.hit_mask, self.z_order, flags,
        ))
        if self.handle < 0:
            raise OSError(f"Failed to create BOB (rc={self.handle})")

    def set_pixels(self, canvas: Canvas) -> int:
        nat = get_native()
        if nat is None:
            return 0
        return int(nat.gfx_bob_set_pixels(self.handle, canvas.buf))

    def update(self, x: int, y: int, z_order: Optional[int] = None, visible: bool = True) -> int:
        if z_order is not None:
            self.z_order = int(z_order)
        nat = get_native()
        if nat is None:
            if self.handle in HOST_BOBS:
                HOST_BOBS[self.handle].update({"x": int(x), "y": int(y), "visible": bool(visible)})
            return 0
        return int(nat.gfx_bob_update(
            self.handle, int(x), int(y), self.z_order, self.me_mask, self.hit_mask, 1 if visible else 0
        ))

    def destroy(self) -> None:
        nat = get_native()
        if nat is None:
            HOST_BOBS.pop(self.handle, None)
        elif self.handle >= 0:
            nat.gfx_bob_destroy(self.handle)
        self.handle = -1

    def __enter__(self) -> "Bob":
        return self

    def __exit__(self, *_: object) -> None:
        self.destroy()


def draw_all_bobs(screen: int = 0) -> int:
    nat = get_native()
    return 0 if nat is None else int(nat.gfx_bob_draw_all(int(screen)))


def bob_collisions() -> int:
    nat = get_native()
    return 0 if nat is None else int(nat.gfx_bob_collisions())


def gpu_info() -> Dict[str, Any]:
    """Query active RTG / GPU hardware acceleration adapter and capabilities."""
    nat = get_native()
    if nat is None:
        return {"vendor_id": "0x1234", "device_id": "0x1111", "caps": 0, "vram_mb": 16, "name": "Host Software RTG", "native": False}
    info = nat.gpu_info()
    return {
        "vendor_id": f"0x{int(info['vendor_id']):04x}",
        "device_id": f"0x{int(info['device_id']):04x}",
        "caps": int(info["caps"]),
        "vram_mb": int(info["vram_mb"]),
        "name": str(info["name"]),
        "native": True,
    }


def mesa_info() -> Dict[str, Any]:
    """Read Mesa3D / OpenGL / Vulkan bridge registers."""
    nat = get_native()
    if nat is None:
        return {"version": 0, "caps": 0, "native": False}
    return {
        "version": int(nat.mesa_read_reg(0x00)),
        "caps": int(nat.mesa_read_reg(0x04)),
        "native": True,
    }
