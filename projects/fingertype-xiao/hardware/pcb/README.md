# Fingertype XIAO 载板 v1

XIAO ESP32-S3 + HLK-ZW111 指纹解锁器的贴片载板，电路沿用面包板验证过的 Scheme B 低功耗方案。

- 尺寸：20.0 × 34.2 mm，双层板，1.6 mm 板厚，圆角 R1。
- 元件：0603 阻容、SOT-23 MOS 管，全部放在正面，可以直接下单 JLC SMT 贴片。
- XIAO：贴片焊接在正面，USB-C 一端与板子上沿齐平。

> **电池供电限制**　原版 SW1（MSK12C02）额定 50 mA，串在电池充放电路径上。Wi-Fi 峰值可能超出规格。复刻时请先断开电池，用 USB 供电测试。使用电池前须解决开关载流能力问题，并核对替代方案的封装、行程和外壳空间。

[整机 BOM](../BOM.csv) · [装配与接线说明](../../README.md) · [第三方库来源和许可](../../NOTICE.md)

## 电路

| 网络 | XIAO 引脚 | 去向 |
|---|---|---|
| VDIV | D0 | R1/R2 200k 分压，C1 100n 滤波 |
| ZW_TOUCH | D1 | ZW111 TOUCH_OUT（深睡唤醒） |
| ZW_PWR_EN | D2 | Q1 AO3401A 栅极，R3 10k 上拉到 3V3 |
| ZW_RX | D4 | ZW111 RX |
| ZW_TX | D7 | ZW111 TX |
| +3V3 | 3V3 | ZW111 V_TOUCH，Q1 源极，C2 10µ |
| ZW_VCC | — | Q1 漏极 → ZW111 VCC |
| VBAT | 背面 BAT+ 焊盘 | SW1 公共端，R1 |
| BAT_RAW | — | 电池 + → SW1 |

ZW111 线序（Hi-Link 数据手册 / 套件线颜色）：

| 引脚 | 信号 | 线色 |
|---|---|---|
| 1 | V_TOUCH | 白 |
| 2 | TOUCH_OUT | 蓝 |
| 3 | VCC | 绿 |
| 4 | TX | 黄 |
| 5 | RX | 黑 |
| 6 | GND | **红** |

套件线的红色是 GND，不是 VCC。

## 板上接口

- **J2**：SH1.0 6P 卧式座（JST SM06B-SRSS-TB），开口朝板子下沿。
  - 1 脚是左边那只，丝印标有 “1”。
  - 需要配 1.0 mm 6P 的**同向**线，ZW111 的 1 脚对 J2 的 1 脚。
  - 插好线后、上电前用万用表确认：ZW111 的 GND 脚（套件线红线那一脚）和 J2 第 6 脚（右端）导通。
- **J3**：背面 6 个 2.0 mm 间距焊盘，可以直接焊套件原线。
  - 背面丝印按颜色标注，从背面看左到右为 R K Y G B W。
  - J2 和 J3 是并联的，二选一即可。
- **J1**：电池焊盘，左 “+” 右 “−”，正反面都有丝印。
  - 孔径 1.0 mm，可以直焊电池线，也可以装 2.54 或 2.5 mm 两针座。
- **SW1**：MSK12C02 拨动开关，拨柄伸出板子下沿。
  - 中间脚（2 脚）是 VBAT 公共端，1 脚接电池。
  - 按规格书，拨柄拨向 J1 一侧（左）应为导通，首次使用请用万用表确认。

## 下单（JLCPCB）

1. **PCB**：上传 `out/fingertype-xiao-gerbers.zip`。
   - 2 层，1.6 mm 板厚（想更薄可选 1.2 或 1.0 mm），颜色不限。
   - 表面处理建议选 ENIG（沉金），方便手焊背面的 BAT 孔和 J3。
2. **SMT 贴片**：选 Top side。后盖内走线采用 J3 直焊，使用此方案时请在贴片订单中取消 J2。
   - BOM 上传 `out/fingertype-xiao-bom-jlcpcb.csv`，CPL 上传 `out/fingertype-xiao-cpl-jlcpcb.csv`。
   - CPL 里的角度是 KiCad 原始值。在 JLC 贴片预览里重点核对 Q1（SOT-23）、J2 和 SW1 的方向，必要时在预览里旋转。
   - 0603 阻容是对称的，方向无所谓。
3. **自备、不贴的件**：U1（XIAO）、J1（电池）、J3（线焊盘）。

## 焊接 XIAO

1. 把 XIAO 对齐放好，USB-C 朝板子上沿，先焊两个对角的邮票孔定位，再焊完 14 个邮票孔。
2. 翻到背面焊 VBAT 和 GND：两个 0.7 mm 金属化孔正对 XIAO 背面的 BAT+/BAT− 焊盘，背面丝印标有 “BAT+” 和 “GND”。
   - 烙铁加热孔环后送锡，焊锡会顺孔爬到 XIAO 的焊盘上。
3. 用万用表检查：
   - J1 “+” 到 BAT+ 孔：开关一档通、另一档断。
   - BAT+ 孔对 GND 不短路。
   - 3V3 对 GND 不短路。
4. 先断开电池和 ZW111，用 USB 上电确认 3V3 正常。固件启动时会开启 Q1。断电后再接 ZW111。

## 设计说明

- XIAO 背面的 JTAG、USB D+/D−、EN 测试焊盘和中心焊盘，对应位置的正面一律不走线、不铺铜、不打过孔（`XIAO_BOTTOM_PADS` 禁布区），避免短路。
- XIAO 用外置天线（U.FL），所以模块下方铺 GND 不影响射频。
- 左侧信号从 XIAO 焊盘旁过孔下到背面走线；3V3 和 TX 走正面右侧。地由双面铺铜加缝合过孔连接。
- 线宽：信号 0.3 mm；电源（VBAT、3V3、ZW_VCC、GND）0.4 mm。过孔 0.6/0.3 mm，电源过孔 0.7/0.35 mm。过孔全部盖油。
- SW1 断开时 USB 不能给电池充电。即使开关断开，电池端仍带电。
- 3D 预览里 XIAO 和 MSK12C02 是按尺寸画的方块模型（`lib/3d/*.wrl`），其余器件用 KiCad 官方模型。

## 文件

- `fingertype-xiao.kicad_pro/.kicad_sch/.kicad_pcb`：KiCad 9 工程。
- `lib/`：项目库，包括：
  - 去掉底部测试焊盘、BAT 焊盘改成金属化孔的 XIAO 封装；
  - J1/J3 封装；
  - 3D 方块模型。
- `scripts/`：工程全部由脚本生成，`netlist.py` 是唯一连接定义。
  - 生成顺序：`make_xiao_fp.py` → `make_3d.py` → `gen_sch.py` → `gen_pcb.py` → `drc.py` → `export.py`
- `out/`：
  - Gerber、BOM、CPL；
  - 原理图 PDF；
  - 3D 渲染图；
  - ERC/DRC 报告（`reports/`）。

请在工程副本内使用 KiCad 9、其 pcbnew Python 模块及标准库重新生成。脚本默认使用 Linux 的 /usr/share/kicad。export.py 会重建 out 目录，组合预览图请单独保留。
