# ESP32 Cavius Bridge
This project is a bridge between Cavius Wireless smoke and heat detectors and a home automation system using MQTT. It uses an ESP32 to connect to a MQTT server over WiFi, and a HopeRF RFM69CW module to send and receive data from the Cavius detectors. It is compatible with Cavius detectors purchased in 

## Hardware
The following hardware is required, all can be obtained through Aliexpress or EBay

 - [ESP32 DevKit](https://www.aliexpress.com/item/1005002611857804.html) or [ESP32 Mini D1](https://www.aliexpress.com/w/wholesale-esp32-mini-d1.html)
 - [RFM69CW](https://www.aliexpress.com/item/32887379895.html) (For AU/NZ Cavius you need 915MHz, for EU Cavius you need 868MHz. Other regions TBC)
 - [RF Antenna](https://www.aliexpress.com/item/32805063234.html) (As per frequency above)

## Wiring
The RFM69 module is connected to the ESP32's hardware VSPI as follows:
The default PlatformIO environment uses VSPI. To build with HSPI instead, use
the `esp32dev-hspi` environment:

```sh
pio run -e esp32dev-hspi
```

Both environments use the ESP32 Arduino default pins for their selected bus.
|ESP32|RFM69CW|
|--|--|
| GPIO18 | SCK |
| GPIO19 | MISO |
| GPIO23 | MOSI |
| GPIO5  | NSS |
| GND | GND |
| 3V3 | 3.3V |

You will also need to solder on an antenna
![Example Photo](https://raw.githubusercontent.com/dasrue/esp_cavi/main/esp_cavi.jpg)
## Software
This project uses PlatformIO for building and uploading. You will need:

- [PlatformIO CLI](https://platformio.org/install/cli) or [PlatformIO IDE](https://platformio.org)
- [PubSubClient library](https://github.com/knolleary/pubsubclient) - automatically installed via `platformio.ini`

## Build & Upload

```bash
# Build
pio run

# Upload to ESP32
pio run -t upload

# Monitor serial output
pio device monitor
```

## Configuration

Configuration is split between two files in the `includes/` directory:

- **`config.h`**: Non-sensitive settings (MQTT topics, timeouts, Cavius group ID, discovery options)
- **`secrets.h`**: WiFi and MQTT credentials (gitignored for security)

Copy `includes/secrets.h.example` to `includes/secrets.h` and fill in your WiFi and MQTT credentials.

## Usage

### Serial Commands
Connect to the ESP32 serial console at `115200` baud and enter commands:
- `test` - Send test alarm to configured group
- `alarm` - Send alarm command to configured group
- `mute` - Send mute command to configured group

The device prints debug output showing:
- WiFi and MQTT connection status
- Received Cavius messages with device ID and message type
- Serial input echo

### MQTT Topics

**Subscribe to (incoming commands):**
- `cavius/cmd` - Send `test`, `alarm`, or `mute` commands

**Publish to (outgoing data):**
- `cavius/{netid}` - Received Cavius messages as JSON:
  ```json
  {"device": 123456, "message": "alarm"}
  ```
- `cavius/status` - Bridge status updates

### Home Assistant Discovery
When enabled (`HA_DISCOVERY_ENABLED = true`), the bridge automatically publishes device discovery configs to:
- `homeassistant/sensor/cavius_<device_id>/config`

Home Assistant will auto-create sensors for each detected Cavius device.

## Frequency Configuration

The RFM69 is currently configured for AU/NZ frequency (calibrated for 926.362MHz TX). To change frequency, edit the register values in `src/rfm69.cpp` in the `rfm69_setup()` function.

Current (926.357971 MHz programmed; approximately 926.362 MHz measured TX):
```cpp
rfm69_write_register(0x07, 0xE7); // RegFrfMsb
rfm69_write_register(0x08, 0x96); // RegFrfMid
rfm69_write_register(0x09, 0xE9); // RegFrfLsb
```

For EU (869.670 MHz), use:
```cpp
rfm69_write_register(0x07, 0xD9); // RegFrfMsb
rfm69_write_register(0x08, 0x6B); // RegFrfMid
rfm69_write_register(0x09, 0x6F); // RegFrfLsb
```

The frequency word is calculated as: `Frequency (Hz) / FSTEP` where `FSTEP = 32MHz / 2^19 = 61.03515625 Hz`


## Thanks
https://github.com/SteveCooling for writing the [Cavius driver for rtl_433](https://github.com/merbanan/rtl_433/blob/master/src/devices/cavius.c). This has been the source for most of the implementation details here
