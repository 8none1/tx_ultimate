# Sonoff TX Ultimate – ESPHome Firmware

Custom ESPHome firmware for the **Sonoff TX Ultimate** smart wall switch featuring:

- ✅ Native addressable LED control (WS2812) via Home Assistant
- ✅ Custom UART-based touchpad driver
- ✅ Bluetooth Proxy for Home Assistant
- ✅ Relay control (1-4 gang support)
- ✅ ESP-IDF framework for stability

## Features

### Touch Control
The TX Ultimate uses a separate MCU for touch input, communicating over UART. This firmware includes a custom ESPHome component that:
- Parses UART frames (0xAA 0x55 header protocol)
- Maps touch events to relay toggles
- Supports short press events (long press and swipes planned)

### LED Strip
The built-in WS2812 LEDs are exposed as a single addressable light entity with:
- Full RGB control from Home Assistant
- Built-in effects (Rainbow, Color Wipe, Scan, Twinkle, Fireworks)
- Touch feedback effect via `addressable_lambda`

### Bluetooth Proxy
Acts as a Bluetooth proxy for Home Assistant, extending your BLE coverage.

## Hardware Pinout

| Function | GPIO | Notes |
|----------|------|-------|
| Touch UART RX | GPIO19 | From touch MCU |
| Touch UART TX | GPIO22 | To touch MCU |
| WS2812 LEDs | GPIO13 | ~28 LEDs |
| Relay 1 | GPIO18 | |
| Relay 2 | GPIO17 | |
| Relay 3 | GPIO27 | |
| Relay 4 | GPIO23 | Model dependent |
| Status LED | GPIO2 | Onboard |

> ⚠️ Pin assignments may vary by model. Verify with your specific hardware.

## Installation

### Prerequisites

- [ESPHome](https://esphome.io/) installed (`pip install esphome`)
- USB-to-serial adapter for initial flash
- Access to TX Ultimate's serial pins

### Setup

1. **Clone this repository:**
   ```bash
   git clone https://github.com/whizzylabs/txultimate.git
   cd txultimate
   ```

2. **Create your secrets file:**
   ```bash
   cp secrets.yaml.example secrets.yaml
   # Edit secrets.yaml with your credentials
   ```

3. **Generate an API encryption key:**
   ```bash
   python3 -c "import secrets; import base64; print(base64.b64encode(secrets.token_bytes(32)).decode())"
   ```

4. **Compile the firmware for a device:**
   ```bash
   esphome compile tx-ultimate-1.yaml
   ```

5. **Flash via USB (first time):**
   ```bash
   esphome upload tx-ultimate-1.yaml --device /dev/ttyUSB0
   ```

6. **Subsequent OTA updates:**
   ```bash
   esphome upload tx-ultimate-1.yaml
   ```

   Repeat for each device (`tx-ultimate-2.yaml`, `tx-ultimate-3.yaml`).

## Project Structure

```
.
├── README.md
├── tx-ultimate-1.yaml            # Device 1 config (1-gang)
├── tx-ultimate-2.yaml            # Device 2 config (1-gang)
├── tx-ultimate-3.yaml            # Device 3 config (3-gang)
├── secrets.yaml.example          # Template for secrets
├── secrets.yaml                  # Your secrets (git-ignored)
├── common/
│   ├── base.yaml                 # Shared base configuration
│   ├── relays_1gang.yaml         # 1-gang relay config
│   ├── relays_3gang.yaml         # 3-gang relay config
│   ├── touch_1gang.yaml          # 1-gang touch mapping
│   └── touch_3gang.yaml          # 3-gang touch mapping
└── components/
    └── tx_ultimate_touch/
        ├── __init__.py           # ESPHome component registration
        ├── tx_ultimate_touch.h   # Component header
        └── tx_ultimate_touch.cpp # UART parsing & touch handling
```

## Configuration

### Multi-Device Setup

Each device has its own YAML file that uses shared configurations via `!include`:

```yaml
# tx-ultimate-1.yaml (example)
substitutions:
  device_name: tx-ultimate-1
  friendly_name: "TX Ultimate 1"
  num_leds: "28"

packages:
  base: !include common/base.yaml
  relays: !include common/relays_1gang.yaml
  touch: !include common/touch_1gang.yaml
```

### Adding More Gang Variants

To add a 2-gang or 4-gang device:

1. Create `common/relays_2gang.yaml` with the relay definitions
2. Create `common/touch_2gang.yaml` with the touch mappings
3. Create a new device YAML that includes them

### Customizing Touch Behavior

The `on_press` automation receives the touch channel as `x`:

```yaml
tx_ultimate_touch:
  uart_id: touch_uart
  on_press:
    - logger.log:
        format: "Touch on channel %d"
        args: ['x']
    - if:
        condition:
          lambda: 'return x == 1;'
        then:
          - switch.toggle: relay_1
          - light.turn_on:
              id: led_strip
              effect: "Touch Feedback"
```

### LED Effects

Add custom effects using `addressable_lambda`:

```yaml
light:
  - platform: neopixelbus
    # ...
    effects:
      - addressable_lambda:
          name: "My Custom Effect"
          update_interval: 16ms
          lambda: |-
            // Your effect code here
            for (int i = 0; i < it.size(); i++) {
              it[i] = Color(255, 0, 0);
            }
```

## Development

### Debugging Touch Events

Enable verbose logging to see raw UART bytes:

```yaml
logger:
  level: VERBOSE
```

### Testing Without Hardware

The component will log all received UART data, making it easy to reverse-engineer the touch MCU protocol.

## Roadmap

- [x] Basic touch → relay mapping
- [x] Addressable LED support
- [x] Bluetooth Proxy
- [ ] Long press detection
- [ ] Swipe gesture support
- [ ] Per-button LED segmentation
- [ ] Touch feedback with state restoration
- [ ] Energy monitoring (if hardware supports)

## Contributing

Contributions welcome! Please:

1. Fork the repository
2. Create a feature branch
3. Test on actual hardware if possible
4. Submit a pull request

## License

MIT License - see [LICENSE](LICENSE) for details.

## Acknowledgments

- [ESPHome](https://esphome.io/) for the excellent framework
- The Home Assistant community for reverse-engineering efforts
