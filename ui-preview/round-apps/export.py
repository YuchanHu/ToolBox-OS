"""Build the offline preview with python ui-preview/round-apps/export.py."""
import base64
from io import BytesIO
from pathlib import Path

ROOT = Path(__file__).resolve().parent
OUT = ROOT.parents[1] / "output" / "round-apps"


def font_data(path, text):
    try:
        from fontTools import subset
        from fontTools.ttLib import TTFont
        import brotli  # noqa: F401  # enables WOFF2
    except ImportError:
        return path.read_bytes()
    with TTFont(path) as font:
        options = subset.Options()
        options.name_IDs = ["*"]
        sub = subset.Subsetter(options=options)
        sub.populate(text=text + "".join(map(chr, range(32, 127))) + "一二三四五六日年月周")
        sub.subset(font)
        buffer = BytesIO()
        font.save(buffer)
        return buffer.getvalue()


def build():
    page = (ROOT / "index.html").read_text(encoding="utf-8-sig")
    for script in ROOT.glob("*.js"):
        js = script.read_text(encoding="utf-8-sig")
        page = page.replace(f'<script src="{script.name}"></script>', f"<script>\n{js}\n</script>")
    css = (ROOT / "style.css").read_text(encoding="utf-8-sig")
    for face in ("Regular", "Semibold"):
        url = f"../assets/MiSans-{face}.woff2"
        data = font_data(ROOT / url, page + css)
        css = css.replace(url, "data:font/woff2;base64," + base64.b64encode(data).decode())
    page = page.replace('<link rel="stylesheet" href="style.css">', f"<style>\n{css}\n</style>")
    OUT.mkdir(exist_ok=True, parents=True)
    (OUT / "ToolBox-OS.html").write_text(page, encoding="utf-8")


if __name__ == "__main__":
    build()
