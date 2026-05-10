# esphome-noritake-gu7000

ESPHome external component for **Noritake-itron GU-7000 series** Vacuum Fluorescent Display (VFD) modules over their async-serial interface. Plugs into ESPHome's `display:` infrastructure, so all the standard `lambda:` drawing primitives (`it.print()`, `it.line()`, `it.image()`, `it.graph()`, ESPHome `font:` / `image:` / `graph:` components) work as-is.

## Tested with

- **GU128x32D-7000** (128 × 32 monochrome) on an ESP32-P4-EVB at 38400 baud, RS-232 polarity (TX inverted in software)
- ESPHome 2026.4.x

The GU-7000 series shares one command set across the whole family, so the same component should work on the larger panels (GU140×32, GU256×64, etc.) by setting `width:` and `height:` accordingly.

## Hardware requirements

- A GU-7000-series module with the async-serial interface enabled (factory default for most modules — verify with the DIP switches on the back if it's not responding).
- Three signals between the MCU and the panel: **SIN** (data into the panel), **SBUSY** (busy-out from the panel), **/RESET** (active-low reset input). Plus +5 V and GND.
- An ESP32 with at least one hardware UART, a free GPIO for SBUSY (input), and a free GPIO for /RESET (output).

### RS-232 vs CMOS variants

Noritake ships GU-7000 modules in two electrical flavours:

| Suffix | Logic levels | Polarity | TX inversion |
|---|---|---|---|
| `-7000`  | RS-232 (±12 V) | inverted | **required** (`inverted: true` on `tx_pin`, or external inverter) |
| `-7003`, `-7903` | CMOS (3.3 / 5 V) | non-inverted | not needed |

If your module suffix ends in plain `-7000`, you almost certainly need `inverted: true` on the `tx_pin`. SBUSY may also be at 5 V — a simple non-inverting level shifter on that one line is enough.

## Installation

```yaml
external_components:
  - source: github://hinoserm/esphome-noritake-gu7000
    components: [noritake_gu7000]
```

To always pull the latest commit during development, add `refresh: 0s`. To pin to a specific commit/tag for reproducibility, use the explicit git source form with `ref:`.

## Configuration

```yaml
uart:
  - id: vfd_uart
    tx_pin:
      number: GPIO20
      inverted: true     # only for the RS-232 (-7000) variant
    baud_rate: 38400     # check your module's DIP switches; 115200 is also common

font:
  - file: "gfonts://Silkscreen"
    id: pixelfont
    size: 8

display:
  - platform: noritake_gu7000
    id: vfd
    uart_id: vfd_uart
    busy_pin:
      number: GPIO21
      mode: { input: true }
    reset_pin: GPIO22
    width: 128
    height: 32
    brightness: 8         # 1..8, 8 = 100 %
    update_interval: 250ms
    lambda: |-
      it.printf(0, 0, id(pixelfont), "Hello, VFD!");
```

See [`example.yaml`](example.yaml) for a more complete reference including a live line-graph and small icons.

## Configuration options

| Option | Required | Default | Description |
|---|---|---|---|
| `uart_id` | yes | — | Reference to a `uart:` block. The component drives this UART exclusively. |
| `busy_pin` | yes | — | Input pin connected to the panel's SBUSY output. The driver polls this between data chunks. |
| `reset_pin` | yes | — | Output pin connected to the panel's `/RESET` input. Pulsed low at boot. |
| `width` | no | `128` | Panel width in pixels. Multiples of 8 only. |
| `height` | no | `32` | Panel height in pixels. **Must be a multiple of 8.** |
| `brightness` | no | `8` | Initial brightness, 1 (dimmest) to 8 (brightest). Sent as a `1F 58 n` command at boot. |
| `update_interval` | no | `1s` | How often the framebuffer is pushed to the panel. |
| `lambda` / `pages` | no | — | Standard ESPHome display drawing inputs. |

The display also accepts `rotation`, `auto_clear_enabled`, `pages`, and the other usual `display:` options, since it inherits from `display::DisplayBuffer`.

## Notes

- **Bitmap fonts render best.** GU-7000 modules are 1 bit per pixel; vector fonts at small sizes get anti-aliased and look fuzzy. Bitmap-style TTFs designed for low-resolution displays — `Silkscreen`, `Press Start 2P`, `VT323`, `Tiny5` — render pixel-aligned and look much sharper than `Roboto` or other vector fonts at the same point size.
- **Drawing icons by hand is cheap.** `it.line()`, `it.rectangle()`, `it.filled_rectangle()` are great for small bespoke icons (battery, plug, signal bars) that you'd otherwise need to load as bitmap images.
- **Graph smoothness is sample-rate-bound.** On a 32-px-tall plot, a `line_thickness: 2` in `traces:` fills in single-pixel diagonal gaps that `1` leaves visible. For data sources that update every few seconds, plotting an exponentially-smoothed companion sensor at higher rate (~5 Hz) gives a continuous-looking line on the chart while the headline number reflects the real reading.
- **The framebuffer layout matches the wire format**, so `update()` does no transposition — it `write_array`s the buffer straight to UART. CPU cost per frame is dominated by the user's `lambda:`.

## License

MIT — see [`LICENSE`](LICENSE).
