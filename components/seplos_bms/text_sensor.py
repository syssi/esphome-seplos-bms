import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC

from . import CONF_SEPLOS_BMS_ID, SEPLOS_BMS_COMPONENT_SCHEMA

DEPENDENCIES = ["seplos_bms"]

CODEOWNERS = ["@syssi"]

CONF_ERRORS = "errors"
CONF_WARNING = "warning"
CONF_PROTECTION = "protection"
CONF_SYSTEM_FAULT = "system_fault"

# key: text_sensor_schema kwargs
TEXT_SENSOR_DEFS = {
    CONF_ERRORS: {"icon": "mdi:alert-circle-outline"},
    CONF_WARNING: {"icon": "mdi:alert-outline"},
    CONF_PROTECTION: {"icon": "mdi:shield-alert-outline"},
    CONF_SYSTEM_FAULT: {"icon": "mdi:alert-octagon-outline"},
}

TEXT_SENSORS = list(TEXT_SENSOR_DEFS)

CONFIG_SCHEMA = SEPLOS_BMS_COMPONENT_SCHEMA.extend(
    {
        cv.Optional(key): text_sensor.text_sensor_schema(
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC, **kwargs
        )
        for key, kwargs in TEXT_SENSOR_DEFS.items()
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_SEPLOS_BMS_ID])
    for key in TEXT_SENSORS:
        if key in config:
            conf = config[key]
            sens = await text_sensor.new_text_sensor(conf)
            cg.add(getattr(hub, f"set_{key}_text_sensor")(sens))
