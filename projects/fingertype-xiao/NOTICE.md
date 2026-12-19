# Fingertype XIAO

This original project comes from `e7h4n/fingertype-xiao` (private), revision
`030e1667f7759087bbb35af1a22c0f5bd9444690`. The firmware in `main/`,
`sdkconfig.defaults` and `tests/test_host.c` carry over to this repository
with a component wrapper, shared build configuration and a loopback-only
HTTP access check. Original source headers specify `SPDX-License-Identifier: MIT`.
The [repository license](../../LICENSE) applies.

## Hardware library credits

Seeed Studio's [XIAO Series library](https://github.com/Seeed-Studio/OPL_Kicad_Library/tree/b0035c51eb0348bb3e165fdb2f2765fa3d1d17bd/Seeed%20Studio%20XIAO%20Series%20Library)
supplies the original XIAO symbol library and SMD footprint in
`hardware/pcb/lib/Seeed_Studio_XIAO_Series.kicad_sym` and `hardware/pcb/lib/xiao.pretty/`.
Those library files and the XIAO symbol and footprint adaptations in the project
are under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
The adaptations remove underside test pads and artwork, convert battery contacts
to plated holes and update the symbol for the carrier. See
[make_xiao_fp.py](hardware/pcb/scripts/make_xiao_fp.py) and
[gen_sch.py](hardware/pcb/scripts/gen_sch.py).

The project also uses the [KiCad libraries](https://www.kicad.org/libraries/license/)
under CC BY-SA 4.0 with the KiCad library exception. These third-party terms
apply to the respective library material.
