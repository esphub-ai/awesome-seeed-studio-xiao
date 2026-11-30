from pathlib import Path
import re
import sys
import textwrap

from PIL import Image, ImageDraw, ImageFont


def render(lines, filename):
    font = ImageFont.truetype("DejaVuSansMono.ttf", 19)
    wrapped = [
        row for line in lines
        for row in textwrap.wrap(line, width=84, subsequent_indent="  ", replace_whitespace=False)
    ]
    height = max(560, 64 + 30 * len(wrapped))
    image = Image.new("RGB", (1080, height), "#151c24")
    draw = ImageDraw.Draw(image)
    top = (height - 30 * len(wrapped)) // 2
    for index, line in enumerate(wrapped):
        color = "#9fe7c1" if line.startswith("/") else "#e4ecf3"
        draw.text((48, top + 30 * index), line, fill=color, font=font)
    image.save(filename)


log = Path(sys.argv[1]).read_text(errors="replace")
lines = [
    line.strip()
    for line in re.sub(r"\x1b\[[0-9;]*m", "", log).splitlines()
    if line.strip()
]
output = Path(sys.argv[2])
output.mkdir(exist_ok=True)
cover = []
for line in lines[:lines.index("/wifi status")]:
    # UART task output can be interleaved with an ESP-IDF log line.
    gpio_result = re.search(r"Pin 4 → (?:HIGH|LOW)", line)
    if gpio_result:
        cover.append(gpio_result.group())
    elif re.search(r"main: +zclaw v|main: +AI Agent|^/diag$|^Diag: uptime=|^/gpio ", line):
        cover.append(line)
setup = [
    line for line in lines
    if re.search(r"^/wifi status$|^WiFi status:|^ZCLAW_PROVISION_|^/factory-reset|memory: Factory reset", line)
]
render(cover, output / "cover.png")
render(setup, output / "serial-setup.png")
