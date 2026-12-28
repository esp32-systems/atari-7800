# Sources

| Source | |
| --- | --- |
| 7800.8bitdev.org, "7800 Software Guide" and "A78 Header Specification" | MARIA, its lists, the time that it takes, the boards, and what a header says |
| What is generally known of the 2600, which Claude knew. No page was read for it | The TIA, the RIOT, and how each board switches |
| SingleStepTests | What the 6502 does in each cycle. They aren't here |
| MAME 0.289, running | Pictures and times to compare with. Its source wasn't used |
| The games themselves | What to do about wrong headers, which board a file had, and the light gun |

Stella and ProSystem are GPL, and no code is from them.

## Code from the owner's other projects

| | |
| --- | --- |
| `nes` (233cc6b) | Everything that isn't below, and what the processor's core was made from |
| `atari-8-bit` (9345bdb) | The POKEY |
| `genesis` (42af221) | Parts of the framework |

`tia`, `riot`, `maria` and `atari` are new.

## Code by others

| | |
| --- | --- |
| `display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 |
| `common/src/font.c` | From the Neo6502 firmware, MIT |
| `storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

**The licence is MIT** (`LICENSE`), with the parts by others in `NOTICE`.
