# Sonoff TX Ultimate – ESPHome Firmware

Custom ESPHome firmware for the **Sonoff TX Ultimate** smart wall switch featuring:

- ✅ Native addressable LED control (WS2812) via Home Assistant
- ✅ Custom UART-based touchpad driver
- ✅ Bluetooth Proxy for Home Assistant
- ✅ Relay control (1-3 gang support)
- ✅ ESP-IDF framework for stability

## Design Philosophy

This firmware is designed to be a **simple, fast, and reliable light switch**. The primary goal is instant relay response on touch - just like a traditional wall switch.

While the touch hardware supports gestures like swipes and long presses, this firmware intentionally keeps local relay control simple:
- **Tap to toggle** - That's it. Touch a button, the relay toggles immediately.
- **No gesture-based relay control** - Swipes and long presses don't control relays locally.
- **Events for Home Assistant** - All touch events (including swipes and long presses) are sent to Home Assistant as events, so you can build automations if needed.

This approach prioritizes reliability and responsiveness over complexity. A light switch should just work.

The firmware also includes **Bluetooth Proxy** support, extending your Home Assistant BLE coverage throughout your home. The ESP-IDF framework provides rock-solid stability for 24/7 operation.

## Features

### Touch Control
The TX Ultimate uses a separate MCU for touch input, communicating over UART. This firmware includes a custom ESPHome component that:
- Parses UART frames (0xAA 0x55 header protocol)
- Maps touch events to relay toggles with instant response
- Sends all touch events (press, release, long press, multi-touch, swipes) to Home Assistant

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
| Touch UART TX | GPIO19 | To touch MCU |
| Touch UART RX | GPIO22 | From touch MCU |
| Touch Panel Power | GPIO5 | Active LOW |
| WS2812 LEDs | GPIO13 | 28 LEDs |
| Vibration Motor | GPIO21 | Haptic feedback |
| Relay 1 | GPIO18 | |
| Relay 2 | GPIO17 | |
| Relay 3 | GPIO27 | |
| Relay 4 | GPIO23 | Model dependent |

> Pin assignments may vary by model. Verify with your specific hardware.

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

   Repeat for each device (`tx-ultimate-3.yaml`, etc.).

## Project Structure

```text
.
├── README.md
├── tx-ultimate-1.yaml            # 1-gang device config
├── tx-ultimate-3.yaml            # 3-gang device config
├── secrets.yaml.example          # Template for secrets
├── secrets.yaml                  # Your secrets (git-ignored)
├── common/
│   ├── base.yaml                 # Shared base configuration
│   ├── touch.yaml                # 1-gang touch config
│   └── touch_multigang.yaml      # Multi-gang (2/3/4) touch config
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
# tx-ultimate-1.yaml (1-gang example)
substitutions:
  device_name: tx-ultimate
  friendly_name: "TX Ultimate"
  gang_count: "1"

packages:
  base: !include common/base.yaml
  touch: !include common/touch.yaml

# Relay defined inline
switch:
  - platform: gpio
    id: relay_1
    name: "Relay 1"
    pin: 18
    restore_mode: RESTORE_DEFAULT_OFF
```

### Adding More Gang Variants

To add a 2-gang or 4-gang device:

1. Create a new device YAML file (e.g., `tx-ultimate-2.yaml`)
2. Set `gang_count` substitution appropriately
3. Use `touch_multigang.yaml` for multi-gang devices
4. Define the relays inline with the correct GPIO pins

### Customizing Touch Behavior

Touch events provide a `touch` object with button number and position:

```yaml
tx_ultimate_touch:
  uart_id: uart_touch
  gang_count: 1
  vibrator_id: vibrator_output

  on_press:
    - lambda: 'ESP_LOGD("touch", "Press: btn=%d x=%d", touch.button, touch.x);'

  on_release:
    - switch.toggle: relay_1

  on_long_press_release:
    - homeassistant.event:
        event: esphome.tx_ultimate_touch
        data:
          type: long_press
          button: !lambda 'return touch.button;'
```

### LED Effects

Add custom effects using `addressable_lambda`:

```yaml
light:
  - platform: esp32_rmt_led_strip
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
- [x] Long press detection
- [x] Swipe gesture support
- [x] Multi-touch detection
- [x] Haptic feedback (vibration motor)
- [ ] Per-button LED segmentation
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
