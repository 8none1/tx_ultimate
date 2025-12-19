````markdown
# Sonoff TX Ultimate – ESPHome Touch + LEDs + Bluetooth Proxy

## Goal

Build an **ESPHome-based firmware for the Sonoff TX Ultimate** that:

- Uses **ESPHome-native addressable LED support** to expose the built-in RGB LEDs as a **single light entity** in Home Assistant
- Implements a **custom touchpad driver** (UART-based) to toggle relays when the touchpad is pressed
- Uses **ESPHome addressable LED effects** (not custom animation loops) for visual feedback
- Supports **Bluetooth Proxy** for Home Assistant
- Avoids third-party ESPHome packages (e.g. *smarthome-yourself*), favouring code we own and understand

This repository will contain **ESPHome YAML + custom C++ components**.

---

## Key Decisions (Already Made)

### Touchpad Integration
- The TX Ultimate touchpad is controlled by a **separate MCU over UART**
- There is **no built-in or community ESPHome driver** for this device
- We will implement a **custom ESPHome C++ component** using:
  - `uart:`
  - `UARTDevice`
  - `custom_component`
- Touch events are parsed from frames beginning with `0xAA 0x55`
- We only care about **short press events** initially
- Touch channels are mapped to relays (1–4) using a deterministic split

### LED Integration
- Built-in LEDs are **WS2812 addressable LEDs**
- Exposed to Home Assistant as **a single ESPHome `light` entity**
- Implemented using:
  - `platform: neopixelbus`
- ESPHome’s **addressable LED pipeline** is authoritative
- Lighting effects must use:
  - Built-in addressable effects (`addressable_rainbow`, etc.)
  - Or `addressable_lambda` for custom animations
- **No custom LED animation loops** in C++
- Touch feedback must:
  - Temporarily display a visual effect
  - Restore the previous HA-controlled state

### Bluetooth
- Enable **Home Assistant Bluetooth Proxy**
- Use **ESP-IDF** framework for stability and memory usage

### Architecture
- YAML defines hardware, lights, relays, and effects
- Custom C++ handles:
  - UART parsing
  - Touch → relay mapping
  - Requesting LED effects
- Home Assistant remains in control of:
  - LED colour
  - Brightness
  - Effects
  - Automations

---

## Planned Repository Structure

```text
.
├── README.md
├── tx_ultimate.yaml        # Main ESPHome config
└── components/
    └── tx_ultimate_touch/
        ├── tx_ultimate_touch.h
        └── tx_ultimate_touch.cpp
````

(ESPHome will reference the component via `includes:` or `external_components:`.)

---

## Initial ESPHome Assumptions

These may be adjusted once hardware is confirmed.

### Hardware (EU 86-style models, typical)

* UART (touch MCU):

  * RX: GPIO19
  * TX: GPIO22
* WS2812 LEDs:

  * GPIO13
  * ~28 LEDs
* Relays:

  * Relay 1: GPIO18
  * Relay 2: GPIO17
  * Relay 3: GPIO27
  * Relay 4: TBD (model-dependent)

---

## Development Principles

* Prefer **ESPHome-native features** over custom code
* Keep custom C++:
  * Minimal
  * Well-documented
  * Focused on UART + touch semantics
* Avoid “magic” behaviour hidden in YAML packages
* Make behaviour explicit and debuggable
* Treat this as a potential **upstream-quality driver**, even if it never gets upstreamed

We are using the IDF framework only.

---

## Next Steps

1. Create the base ESPHome YAML:

   * Wi-Fi
   * API
   * OTA
   * Bluetooth Proxy
   * Addressable LED light
   * Relay GPIO switches
2. Stub out the custom touch component
3. Implement UART frame parsing
4. Map short press → relay toggle
5. Add addressable LED touch feedback via `addressable_lambda`
6. Iterate on touch/LED UX

---

## Non-Goals (for now)

* Long-press or swipe gestures
* Per-button LED segmentation (will come later)
* Energy monitoring
* Matter support

---

## Summary

This project intentionally:

* Uses **ESPHome’s addressable LED system**
* Uses **custom UART touch parsing**
* Avoids opaque community packages
* Produces a clean, maintainable firmware suitable for long-term use

The end result should feel like a **first-class ESPHome device** rather than a hack.

```

This is designed to be dropped straight into a new repo and used as the “north star” for the work.

If you want, I can next:
- Generate the **initial `tx_ultimate.yaml` skeleton**
- Write the **empty touch component with TODOs**
- Or turn this into a polished `README.md` with flashing instructions
```
