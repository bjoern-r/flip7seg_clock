from esphome import pins
import esphome.codegen as cg
from esphome.components import display
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_LAMBDA

from . import flip7seg_ns

CONF_DATA_PIN = "data_pin"
CONF_CLOCK_PIN = "clock_pin"
CONF_LATCH_PIN = "latch_pin"
CONF_NUM_DIGITS = "num_digits"
CONF_PULSE_LENGTH = "pulse_length"
CONF_PULSE_GAP = "pulse_gap"

Flip7SegDisplay = flip7seg_ns.class_("Flip7SegDisplay", cg.PollingComponent)
Flip7SegDisplayRef = Flip7SegDisplay.operator("ref")

CONFIG_SCHEMA = display.BASIC_DISPLAY_SCHEMA.extend(
    {
        cv.GenerateID(): cv.declare_id(Flip7SegDisplay),
        cv.Required(CONF_DATA_PIN): pins.gpio_output_pin_schema,
        cv.Required(CONF_CLOCK_PIN): pins.gpio_output_pin_schema,
        cv.Required(CONF_LATCH_PIN): pins.gpio_output_pin_schema,
        # Column address is 3 bits; column 0 is unused, digit columns are 1..7.
        cv.Optional(CONF_NUM_DIGITS, default=4): cv.int_range(min=1, max=7),
        cv.Optional(CONF_PULSE_LENGTH, default="5ms"): cv.All(
            cv.positive_time_period_milliseconds,
            cv.Range(
                min=cv.TimePeriod(milliseconds=1), max=cv.TimePeriod(milliseconds=50)
            ),
        ),
        cv.Optional(CONF_PULSE_GAP, default="2ms"): cv.All(
            cv.positive_time_period_milliseconds,
            cv.Range(max=cv.TimePeriod(milliseconds=100)),
        ),
    }
).extend(cv.polling_component_schema("2s"))


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await display.register_display(var, config)

    cg.add(var.set_data_pin(await cg.gpio_pin_expression(config[CONF_DATA_PIN])))
    cg.add(var.set_clock_pin(await cg.gpio_pin_expression(config[CONF_CLOCK_PIN])))
    cg.add(var.set_latch_pin(await cg.gpio_pin_expression(config[CONF_LATCH_PIN])))
    cg.add(var.set_num_digits(config[CONF_NUM_DIGITS]))
    cg.add(var.set_pulse_length(config[CONF_PULSE_LENGTH].total_milliseconds))
    cg.add(var.set_pulse_gap(config[CONF_PULSE_GAP].total_milliseconds))

    if CONF_LAMBDA in config:
        lambda_ = await cg.process_lambda(
            config[CONF_LAMBDA], [(Flip7SegDisplayRef, "it")], return_type=cg.void
        )
        cg.add(var.set_writer(lambda_))
