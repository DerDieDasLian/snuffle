# Spielt eine fremde App: fragt das echte Portal nach einer Datei und gibt Antwort und Adressen aus.
import sys
from gi.repository import Gio, GLib
kind, folder = sys.argv[1:3]
bus = Gio.bus_get_sync(Gio.BusType.SESSION); loop = GLib.MainLoop()
path = "/org/freedesktop/portal/desktop/request/%s/t1" % bus.get_unique_name()[1:].replace(".", "_")
def answer(_c, _s, _p, _i, _n, args):
    code, res = args.unpack(); out = [str(code)] + res.get("uris", [])
    if "current_filter" in res: out.append(res["current_filter"][0])
    print(" ".join(out)); loop.quit()
bus.signal_subscribe("org.freedesktop.portal.Desktop", "org.freedesktop.portal.Request", "Response", path, None, 0, answer)
V = GLib.Variant
o = {"handle_token": V("s", "t1"), "current_folder": V("ay", folder.encode() + b"\0")}
if kind in ("open", "close"): o |= {"multiple": V("b", True), "accept_label": V("s", "_Hochladen"), "filters": V("a(sa(us))", [("Bilder", [(1, "image/png")]), ("Alle", [(0, "*")])])}
if kind == "folder": o["directory"] = V("b", True)
if kind == "save": o["current_name"] = V("s", "neu.txt")
call = lambda p, i, m, a: bus.call_sync("org.freedesktop.portal.Desktop", p, i, m, a, None, 0, 10000, None)
call("/org/freedesktop/portal/desktop", "org.freedesktop.portal.FileChooser", "SaveFile" if kind == "save" else "OpenFile", V("(ssa{sv})", ("", "Bild wählen", o)))
if kind == "close": GLib.timeout_add(700, lambda: (call(path, "org.freedesktop.portal.Request", "Close", None), loop.quit())[1])
GLib.timeout_add(9000, loop.quit); loop.run()
