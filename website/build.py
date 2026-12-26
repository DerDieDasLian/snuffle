#!/usr/bin/env python3
"""Baut index.html (Englisch), de/index.html, sitemap.xml und robots.txt aus src/page.html,
dazu Impressum und Datenschutz aus src/legal.html und src/privacy.html.
In der Vorlage steht jeder Text doppelt: [[English||Deutsch]].
Eigene Adresse: python3 build.py https://example.org/  (wird in src/url.txt gemerkt)"""
import pathlib, re, struct, sys
here = pathlib.Path(__file__).parent
place = here / "src/url.txt"
if len(sys.argv) > 1:
    if not re.fullmatch(r"https://[\w.\-/]+", sys.argv[1]): sys.exit("Adresse bitte als https://…")
    place.write_text(sys.argv[1].rstrip("/") + "/\n")
url = place.read_text().strip()
bw, bh = struct.unpack(">II", (here / "img/whirlybyte.png").read_bytes()[16:24])
def build(lang, name="page"):
    page = (here / f"src/{name}.html").read_text()
    root, img = ("", "img/") if lang == "en" else ("../", "../img/de/")
    t = re.sub(r"\[\[(.*?)\|\|(.*?)\]\]", lambda m: m.group(1 if lang == "en" else 2), page, flags=re.S)
    def shot(m):
        kind, name, w, h, alt = m.groups(); w, h = int(w), int(h); half = w // 2
        load, sizes = ('fetchpriority="high"', "(min-width: 1320px) 1200px, 92vw") if kind == "hero" else ('loading="lazy" decoding="async"', "(min-width: 1000px) 720px, 92vw")
        for f in (f"{name}.webp", f"{name}-small.webp"):
            if not (here / (lang if lang != "en" else ".") / f"{img}{f}").exists(): sys.exit(f"{img}{f} fehlt")
        return f'<img class="shot" {load} src="{img}{name}.webp" srcset="{img}{name}-small.webp {half}w, {img}{name}.webp {w}w" sizes="{sizes}" width="{w}" height="{h}" alt="{alt}">'
    t = re.sub(r'\{\{(hero|shot) (\w+) (\d+) (\d+) "(.*?)"\}\}', shot, t)
    for k, v in {"critter": (here / "src/critter.svg").read_text().strip(), "root": root, "url": url, "bw": "190", "bh": str(round(190 * bh / bw))}.items(): t = t.replace("{{" + k + "}}", v)
    if "{{" in t or "[[" in t: sys.exit("Unersetzte Stelle in der Vorlage")
    return t
(here / "de").mkdir(exist_ok=True)
(here / "index.html").write_text(build("en")); (here / "de/index.html").write_text(build("de"))
for name, de in (("legal", "impressum"), ("privacy", "datenschutz")):
    (here / f"{name}.html").write_text(build("en", name)); (here / f"de/{de}.html").write_text(build("de", name))
alt = "".join(f'<xhtml:link rel="alternate" hreflang="{l}" href="{url}{p}"/>' for l, p in (("en", ""), ("de", "de/"), ("x-default", "")))
(here / "sitemap.xml").write_text('<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" xmlns:xhtml="http://www.w3.org/1999/xhtml">\n' + "".join(f"<url><loc>{url}{p}</loc>{alt}</url>\n" for p in ("", "de/")) + "</urlset>\n")
(here / "robots.txt").write_text(f"User-agent: *\nAllow: /\nDisallow: /src/\nSitemap: {url}sitemap.xml\n")
