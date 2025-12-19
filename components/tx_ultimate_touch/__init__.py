import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import uart, output
from esphome.const import CONF_ID

CODEOWNERS = ["@8none1"]
DEPENDENCIES = ["uart"]

# Component namespace
tx_ultimate_touch_ns = cg.esphome_ns.namespace("tx_ultimate_touch")

# Classes
TxUltimateTouchComponent = tx_ultimate_touch_ns.class_(
    "TxUltimateTouchComponent", cg.Component, uart.UARTDevice
)

# TouchPoint struct for triggers
TouchPoint = tx_ultimate_touch_ns.struct("TouchPoint")

# Configuration keys
CONF_GANG_COUNT = "gang_count"
CONF_VIBRATOR_ID = "vibrator_id"
CONF_ON_PRESS = "on_press"
CONF_ON_RELEASE = "on_release"
CONF_ON_LONG_PRESS_RELEASE = "on_long_press_release"
CONF_ON_MULTI_TOUCH = "on_multi_touch"
CONF_ON_SWIPE_LEFT = "on_swipe_left"
CONF_ON_SWIPE_RIGHT = "on_swipe_right"

# Schema
CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(TxUltimateTouchComponent),
        cv.Optional(CONF_GANG_COUNT, default=1): cv.int_range(min=1, max=4),
        cv.Optional(CONF_VIBRATOR_ID): cv.use_id(output.BinaryOutput),
        cv.Optional(CONF_ON_PRESS): automation.validate_automation(single=True),
        cv.Optional(CONF_ON_RELEASE): automation.validate_automation(single=True),
        cv.Optional(CONF_ON_LONG_PRESS_RELEASE): automation.validate_automation(single=True),
        cv.Optional(CONF_ON_MULTI_TOUCH): automation.validate_automation(single=True),
        cv.Optional(CONF_ON_SWIPE_LEFT): automation.validate_automation(single=True),
        cv.Optional(CONF_ON_SWIPE_RIGHT): automation.validate_automation(single=True),
    }
).extend(uart.UART_DEVICE_SCHEMA).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)

    # Set gang count
    cg.add(var.set_gang_count(config[CONF_GANG_COUNT]))

    # Set vibrator output if configured
    if CONF_VIBRATOR_ID in config:
        vibrator = await cg.get_variable(config[CONF_VIBRATOR_ID])
        cg.add(var.set_vibrator_output(vibrator))

    # Register automation triggers
    if CONF_ON_PRESS in config:
        await automation.build_automation(
            var.get_press_trigger(),
            [(TouchPoint, "touch")],
            config[CONF_ON_PRESS],
        )

    if CONF_ON_RELEASE in config:
        await automation.build_automation(
            var.get_release_trigger(),
            [(TouchPoint, "touch")],
            config[CONF_ON_RELEASE],
        )

    if CONF_ON_LONG_PRESS_RELEASE in config:
        await automation.build_automation(
            var.get_long_press_trigger(),
            [(TouchPoint, "touch")],
            config[CONF_ON_LONG_PRESS_RELEASE],
        )

    if CONF_ON_MULTI_TOUCH in config:
        await automation.build_automation(
            var.get_multi_touch_trigger(),
            [(TouchPoint, "touch")],
            config[CONF_ON_MULTI_TOUCH],
        )

    if CONF_ON_SWIPE_LEFT in config:
        await automation.build_automation(
            var.get_swipe_left_trigger(),
            [(TouchPoint, "touch")],
            config[CONF_ON_SWIPE_LEFT],
        )

    if CONF_ON_SWIPE_RIGHT in config:
        await automation.build_automation(
            var.get_swipe_right_trigger(),
            [(TouchPoint, "touch")],
            config[CONF_ON_SWIPE_RIGHT],
        )
