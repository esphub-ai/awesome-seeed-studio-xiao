"""Single source of truth for the Fingertype XIAO carrier board (Scheme B).

Both the schematic generator and the PCB generator read this file, so the
schematic and the board cannot drift apart.
"""

PROJECT = "fingertype-xiao"

# ref: (symbol lib_id, value, footprint lib_id, LCSC part, {pin: net or None})
PARTS = {
    "U1": ("fingertype:XIAO-ESP32-S3-SMD-BATPTH", "XIAO ESP32-S3",
           "fingertype:XIAO-ESP32-S3-SMD-BATPTH", "",
           {"1": "VDIV", "2": "ZW_TOUCH", "3": "ZW_PWR_EN", "4": None,
            "5": "ZW_RX", "6": None, "7": None, "8": "ZW_TX", "9": None,
            "10": None, "11": None, "12": "+3V3", "13": "GND", "14": None,
            "23": "VBAT", "24": "GND"}),
    "Q1": ("Transistor_FET:AO3401A", "AO3401A", "Package_TO_SOT_SMD:SOT-23",
           "C15127", {"1": "ZW_PWR_EN", "2": "+3V3", "3": "ZW_VCC"}),
    "R1": ("Device:R", "200k 1%", "Resistor_SMD:R_0603_1608Metric", "C25811",
           {"1": "VBAT", "2": "VDIV"}),
    "R2": ("Device:R", "200k 1%", "Resistor_SMD:R_0603_1608Metric", "C25811",
           {"1": "VDIV", "2": "GND"}),
    "R3": ("Device:R", "10k", "Resistor_SMD:R_0603_1608Metric", "C25804",
           {"1": "+3V3", "2": "ZW_PWR_EN"}),
    "C1": ("Device:C", "100n", "Capacitor_SMD:C_0603_1608Metric", "C14663",
           {"1": "VDIV", "2": "GND"}),
    "C2": ("Device:C", "10u", "Capacitor_SMD:C_0603_1608Metric", "C19702",
           {"1": "+3V3", "2": "GND"}),
    "SW1": ("Switch:SW_SPDT", "MSK12C02", "Button_Switch_SMD:SW_SPDT_Shouhan_MSK12C02",
            "C431540", {"1": "BAT_RAW", "2": "VBAT", "3": None}),
    "J1": ("Connector_Generic:Conn_01x02", "BAT 1S LiPo",
           "fingertype:BAT_Pads_1x02_P2.54mm", "",
           {"1": "BAT_RAW", "2": "GND"}),
    "J2": ("Connector_Generic:Conn_01x06", "ZW111 SH1.0-6P",
           "Connector_JST:JST_SH_SM06B-SRSS-TB_1x06-1MP_P1.00mm_Horizontal", "C160405",
           {"1": "+3V3", "2": "ZW_TOUCH", "3": "ZW_VCC", "4": "ZW_TX", "5": "ZW_RX",
            "6": "GND"}),
    "J3": ("Connector_Generic:Conn_01x06", "ZW111 wire pads",
           "fingertype:ZW111_WirePads_1x06_P2.0mm", "",
           {"1": "+3V3", "2": "ZW_TOUCH", "3": "ZW_VCC", "4": "ZW_TX", "5": "ZW_RX",
            "6": "GND"}),
}

# Hand-soldered wire pads: not a purchasable part, so excluded from the BOM.
NOT_IN_BOM = {"J3"}

POWER_NETS = {"+3V3", "GND", "VBAT", "BAT_RAW", "ZW_VCC"}

# Human-readable pin descriptions used on the schematic.
ZW111_PINS = ["V_TOUCH", "TOUCH_OUT", "VCC", "TX", "RX", "GND"]
ZW111_WIRE = ["WHT", "BLU", "GRN", "YEL", "BLK", "RED"]
