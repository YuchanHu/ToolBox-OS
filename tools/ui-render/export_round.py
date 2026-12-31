"""Export round LVGL framebuffer captures. Run after the desktop render executable."""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parents[2]
source = (Path(sys.argv[1]) if len(sys.argv) > 1 else root / "build-v25-host") / "images"
output = root / "output/round-lvgl"
output.mkdir(parents=True, exist_ok=True)
font = ImageFont.truetype(str(root / "reference/MiSans/ttf/MiSans-Regular.ttf"), 21)
mask = Image.new("L", (466, 466))
ImageDraw.Draw(mask).ellipse((0, 0, 465, 465), fill=255)


def export(name):
    # The CO5300 transfer has a non-visible column at each side of the glass.
    raw = (source / f"{name}.bgra").read_bytes()
    assert len(raw) == 468 * 466 * 4, name
    image = Image.frombytes("RGBA", (468, 466), raw, "raw", "BGRA").crop((1, 0, 467, 466))
    image.putalpha(mask)
    image.save(output / f"{name}.png")
    return image


def board(name, entries):
    sheet = Image.new("RGB", (1536, 536 * ((len(entries) + 2) // 3)), "#181818")
    draw = ImageDraw.Draw(sheet)
    for i, (scene, label) in enumerate(entries):
        x, y = 23 + i % 3 * 512, 16 + i // 3 * 536
        image = export(scene)
        sheet.paste(image, (x, y), image)
        draw.text((x+233, y+490), label, font=font, fill="#e0e0e0", anchor="mm")
    sheet.save(output / f"{name}.png")


board("overview", [
    ("stopwatch-paused", "秒表"), ("weather-today", "天气"), ("level-live", "水平仪"),
    ("timers-presets", "倒计时"), ("timers-custom", "自定义时间"), ("counter-main", "计数器"),
    ("sony-v4-connect", "相机遥控"), ("settings", "设置"), ("control", "控制中心"),
])
board("unified", [
    ("lighting-home", "灯光台"), ("lighting-group", "灯具编组"), ("lighting-cct", "灯光调节"),
    ("settings", "设置"), ("stopwatch", "秒表首帧"), ("level-live-controls", "水平仪"),
    ("camera-modes", "蓝牙遥控"), ("clock", "时间卡"), ("control", "控制中心"),
])
board("lists", [
    ("settings", "设置 · 顶部"), ("settings-mid", "设置 · 滚动中"), ("settings-more", "设置 · 底部"),
    ("weather-hourly", "逐小时天气"), ("weather-details", "天气详情"), ("level-settings", "水平仪设置"),
])
board("system", [
    ("clock", "下拉状态栏"), ("control-charging", "控制中心 · 充电中"), ("settings-more", "设置 · 下半页"),
    ("wifi", "Wi-Fi"), ("ble", "蓝牙"), ("display", "屏幕"),
    ("sound", "声音"), ("faces", "表盘样式"), ("power", "电源策略"),
    ("phone", "手机配置"), ("ap", "配网热点"), ("info", "系统信息"),
])
board("tools", [
    ("stopwatch", "秒表 · 待开始"), ("stopwatch-records", "计圈记录"), ("counter-confirm", "重置确认"),
    ("timers-run-controls", "倒计时 · 轻触唤出"), ("timers-hours", "长时倒计时"), ("level-settings", "水平仪设置"),
    ("level-live-controls", "水平仪 · 轻触唤出"), ("level-zero", "水平仪 · 达标"), ("level-pin", "水平仪 · PIN"),
    ("weather-city", "城市搜索"), ("weather-hourly", "逐小时天气"), ("weather-week", "七日预报"),
])
board("camera", [
    ("sony-v4-connect", "连接方式"), ("sony-v4-pair", "Wi-Fi 配网"), ("sony-v4-stage6-console", "相机控制台"),
    ("sony-v4-stage6-photo-entry", "拍照"), ("sony-v4-stage4-photo-parameters", "拍摄参数"), ("sony-v4-stage4-value", "参数调整"),
    ("sony-v4-stage4-recording", "录像中"), ("sony-v4-stage5-remote", "机身遥控"), ("sony-v4-stage5-dial", "拨轮与自定义键"),
    ("sony-v4-stage6-gallery", "相册"), ("sony-v4-stage7-interval", "间隔拍摄"), ("camera-modes", "蓝牙遥控"),
])
for scene in "drawer home-charging stopwatch-hours timers-run weather-details weather-city-results weather-sun weather-night weather-tomorrow camera-photo camera-movie camera-scan sony-v4-stage7-preset-confirm sony-v4-feedback".split():
    export(scene)


# Optional animation from render.exe lists, using the same 466px viewport.
if "--motion" in sys.argv:
    for name in ("list-motion", "bounce-motion", "lighting-motion", "pull-motion"):
        frames = []
        with (source / f"{name}.bgra").open("rb") as stream:
            while raw := stream.read(468 * 466 * 4):
                frame = Image.frombytes("RGBA", (468, 466), raw, "raw", "BGRA").crop((1, 0, 467, 466))
                frame.putalpha(mask)
                frames.append(frame)
        delays = [(i+1)*1000//60 - i*1000//60 for i in range(len(frames))]
        frames[0].save(output / f"{name}.png", save_all=True, append_images=frames[1:], duration=delays, loop=0)
