# JK BMS Bluetooth Reader (ESP32-S3)

Firmware for the ESP32-S3 that connects to a **JK BMS** (tested target: **JK-B1A24S15P**) over Bluetooth Low Energy and reads live battery data: pack voltage, current, power, SOC, every cell voltage, temperatures, MOSFET and balancer state, alarms, and the main protection settings.

It is built with [PlatformIO](https://platformio.org/) using the Arduino framework and the [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) Bluetooth stack. You don't need a wired connection or an RS485 adapter.

```
================ JK BMS ================
Voltage      :  53.214 V
Current      :  -4.120 A  (discharging)
Power        :  -219.2 W
SOC / SOH    : 78 % / 100 %
Capacity     : 218.40 / 280.00 Ah   cycles 12 (3410.2 Ah total)
Temps        : T1 24.3 C  T2 24.1 C  MOS 27.8 C
MOSFETs      : charge ON  discharge ON  precharge off
Balancer     : ON  off  0.000 A
Cells (16)   : avg 3.326 V  delta 0.004 V  max #7  min #12
  #01 3.326 V (0.062 Ohm)  #02 3.327 V (0.058 Ohm)  ...
Alarms       : 0x0000
```
*(The values above are illustrative, not from a real capture.)*

---

## Features

- **Finds the BMS automatically.** It scans for a device named `JK…` or one advertising service `0xFFE0`, or connects to a fixed MAC address.
- **Picks the right frame layout.** It reads the BMS hardware version and uses the 24-cell layout (HW 6.x–10.x) or the 32-cell layout (HW 11.x and newer). You can force either one.
- **Reassembles the 300-byte frames** that arrive split across Bluetooth notifications, and checks each frame's checksum.
- **Reconnects on its own** if the BMS goes out of range or the link drops, and re-requests data if updates stop.
- **Keeps decoding off the Bluetooth task.** Notifications only queue the frames; decoding happens in `loop()`, so the Bluetooth stack isn't held up.
- **Can dump raw frames as hex** to help you check or extend the decoder.

## Data read

| Group | Values |
|---|---|
| Pack | Total voltage, current (signed), power, SOC, SOH |
| Capacity | Remaining Ah, nominal Ah, cycle count, total cycled Ah, runtime |
| Cells | Voltage and wire resistance per cell (up to 32), average, delta, min/max cell index |
| Temperatures | T1, T2, MOSFET |
| State | Charge / discharge / precharge MOSFET, balancer active, balancing action and current |
| Alarms | Raw 16-bit alarm bitmask |
| Settings | Cell count, cell OVP/UVP (and their recovery voltages), balance trigger and start voltage, max charge, discharge and balance current, nominal capacity |
| Device | Vendor ID, hardware/software version, serial number, device name, manufacturing date |

## Hardware

- **An ESP32-S3 board.** The project targets the `esp32-s3-devkitm-1` profile. Any S3 board with 8 MB or more of flash works, and other ESP32 boards with BLE should work with a different `board =` line.
- **A JK BMS that uses the JK02 Bluetooth protocol**, such as the JK-B1A24S15P, JK-B2A24S15P, JK-B2A24S20P or JK-B2A8S20P.
- **No wiring.** The two only talk over Bluetooth.

## Getting started

1. Install [VS Code](https://code.visualstudio.com/) with the PlatformIO extension, or the PlatformIO CLI.
2. Clone the repository:
   ```bash
   git clone https://github.com/dimuthun/JK_BMS_Bluetooth_Read.git
   ```
3. Edit [`include/config.h`](include/config.h) if needed (see [Configuration](#configuration)).
4. Set your board's COM port in [`platformio.ini`](platformio.ini) (`upload_port` / `monitor_port`), or delete those two lines to let PlatformIO detect it.
5. Build, upload and open the monitor:
   ```bash
   pio run -t upload
   pio device monitor
   ```
6. **Close the JK phone app first.** The BMS accepts only one Bluetooth connection at a time, and it stops advertising while the app is connected.

## Configuration

All the settings are in [`include/config.h`](include/config.h):

| Setting | Default | Description |
|---|---|---|
| `JK_BMS_MAC` | `""` | BMS MAC address, e.g. `"c8:47:80:12:34:56"`. If empty, the first matching device found by the scan is used. |
| `JK_BMS_NAME_PREFIX` | `"JK"` | Name prefix used by the scan. |
| `JK_PROTOCOL_MODE` | `0` | `0` = detect from the hardware version, `1` = force 24-cell layout, `2` = force 32-cell layout. |
| `PRINT_INTERVAL_MS` | `2000` | How often values are printed. |
| `CELL_INFO_TIMEOUT_MS` | `10000` | How long without data before it asks the BMS again. |
| `DEBUG_RAW_FRAMES` | `0` | Set to `1` to print every received frame as hex. |

While scanning, the serial log prints each named device it finds. You can copy your BMS's MAC from there into `JK_BMS_MAC` so it always connects to that one.

## Project structure

```
include/config.h          User settings
src/main.cpp              Serial output and main loop
src/JkBmsBle.{h,cpp}      BLE client: scan, connect, subscribe, state machine
src/JkBmsProtocol.{h,cpp} JK02 protocol: commands, frame reassembly, decoders
platformio.ini            Board and library configuration
```

Use `JkBmsBle` from your own code like this:

```cpp
JkBmsBle bms;
bms.begin("", "JK", jk::Protocol::Unknown);   // MAC, name prefix, layout (Unknown = detect)
// in loop():
bms.loop();
const jk::CellInfo &c = bms.cellInfo();
if (c.valid) { /* c.totalV, c.currentA, c.soc, c.cellV[i] ... */ }
```

## Protocol summary (JK02)

| | |
|---|---|
| Service / characteristic | `0xFFE0` / `0xFFE1` (notify + write) |
| Request (20 bytes) | `AA 55 90 EB <cmd> <len> <value LE ×4> 00×9 <crc>` |
| Response (300 bytes) | `55 AA EB 90 <type> <counter> … <crc>` |
| Checksum | Sum of all preceding bytes, `& 0xFF` |
| Commands | `0x97` device info, `0x96` cell info (the BMS then keeps sending updates) |
| Response types | `0x01` settings, `0x02` cell info, `0x03` device info |

The 32-cell layout has 8 more cell slots at the start of the frame, so most later fields sit 16 bytes further along. Field offsets follow the community reverse-engineering work in [syssi/esphome-jk-bms](https://github.com/syssi/esphome-jk-bms).

## Troubleshooting

| Symptom | What to check |
|---|---|
| `BMS not found, retrying...` | Close the JK app on every phone or tablet, move the ESP32 closer (metal battery boxes block a lot of signal), and wake the BMS. Set `JK_BMS_MAC` if the BMS has been renamed. |
| Connects, but the values are nonsense | The frame layout is wrong. Set `JK_PROTOCOL_MODE` to `1` or `2`. |
| CRC errors keep increasing | Weak signal. Move the ESP32 closer to the BMS. |
| No serial output after uploading over native USB | The ESP32-S3 can stay in the bootloader after flashing. Press **RESET** once. |
| Upload fails with `No serial data received` | Enter download mode: hold **BOOT**, then plug in USB or tap **RESET**, then release **BOOT**. |

## Limitations / TODO

- The alarm bitmask is shown as raw hex; individual alarms are not named.
- Extra temperature sensors (T3/T4) on newer hardware are not decoded.
- The app only reads. Writing settings and switching MOSFETs is not implemented.
- There is no MQTT, Wi-Fi or display output yet; the data structs are ready to plug those in.

## Acknowledgements

- [syssi/esphome-jk-bms](https://github.com/syssi/esphome-jk-bms), for the protocol documentation and field offsets
- [h2zero/NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino), for the Bluetooth stack

## Disclaimer

This project is not affiliated with JiKong (JK BMS). Use it at your own risk; lithium batteries can be dangerous.
