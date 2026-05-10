"""Display platform for Noritake-itron GU-7000 series VFD modules.

Async-serial interface (default 38400 8N1). Wire layout:
    SIN     — UART TX from MCU into the VFD
    SBUSY   — VFD's busy-out, polled before each chunk
    /RESET  — MCU output, pulled low briefly at boot to hard-reset the panel
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components import display, uart
from esphome.const import (
    CONF_BRIGHTNESS,
    CONF_HEIGHT,
    CONF_ID,
    CONF_LAMBDA,
    CONF_PAGES,
    CONF_RESET_PIN,
    CONF_WIDTH,
)

CODEOWNERS = ["@hinoserm"]
DEPENDENCIES = ["uart"]

CONF_BUSY_PIN = "busy_pin"

noritake_gu7000_ns = cg.esphome_ns.namespace("noritake_gu7000")
NoritakeGU7000 = noritake_gu7000_ns.class_(
    "NoritakeGU7000",
    cg.PollingComponent,
    display.DisplayBuffer,
    uart.UARTDevice,
)


def _validate(config):
    if config[CONF_HEIGHT] % 8 != 0:
        raise cv.Invalid("height must be a multiple of 8")
    return config


CONFIG_SCHEMA = cv.All(
    display.FULL_DISPLAY_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(NoritakeGU7000),
            cv.Required(CONF_BUSY_PIN): pins.gpio_input_pin_schema,
            cv.Required(CONF_RESET_PIN): pins.gpio_output_pin_schema,
            cv.Optional(CONF_WIDTH, default=128): cv.int_range(min=8, max=512),
            cv.Optional(CONF_HEIGHT, default=32): cv.int_range(min=8, max=256),
            cv.Optional(CONF_BRIGHTNESS, default=8): cv.int_range(min=1, max=8),
        }
    )
    .extend(cv.polling_component_schema("1s"))
    .extend(uart.UART_DEVICE_SCHEMA),
    _validate,
    cv.has_at_most_one_key(CONF_PAGES, CONF_LAMBDA),
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await display.register_display(var, config)   # also calls register_component
    await uart.register_uart_device(var, config)  # only sets the UART parent

    busy = await cg.gpio_pin_expression(config[CONF_BUSY_PIN])
    cg.add(var.set_busy_pin(busy))
    reset = await cg.gpio_pin_expression(config[CONF_RESET_PIN])
    cg.add(var.set_reset_pin(reset))
    cg.add(var.set_dimensions(config[CONF_WIDTH], config[CONF_HEIGHT]))
    cg.add(var.set_brightness(config[CONF_BRIGHTNESS]))

    if CONF_LAMBDA in config:
        lambda_ = await cg.process_lambda(
            config[CONF_LAMBDA],
            [(display.DisplayRef, "it")],
            return_type=cg.void,
        )
        cg.add(var.set_writer(lambda_))
