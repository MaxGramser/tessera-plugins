"""Samsung washer: the ESPHome side. The three sensors the top bar and the popup follow and the popup's switch are
entities of plugin.yaml; smart_display.register_plugin() reads the id, version, tile memory and the screen's texts from
the manifest and translations/ beside this folder."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import smart_display, switch, text_sensor
from esphome.const import CONF_ID

DEPENDENCIES = ["smart_display"]

CONF_MACHINE = "machine"
CONF_JOB = "job"
CONF_COMPLETION = "completion"
CONF_POPUP = "popup"
CONF_JOB_ENTITY = "job_entity"

samsung_washer_ns = cg.esphome_ns.namespace("samsung_washer")
SamsungWasher = samsung_washer_ns.class_("SamsungWasher", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(SamsungWasher),
        cv.Required(CONF_MACHINE): cv.use_id(text_sensor.TextSensor),
        cv.Required(CONF_JOB): cv.use_id(text_sensor.TextSensor),
        cv.Required(CONF_COMPLETION): cv.use_id(text_sensor.TextSensor),
        cv.Required(CONF_POPUP): cv.use_id(switch.Switch),
        cv.Required(CONF_JOB_ENTITY): cv.entity_id,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await smart_display.register_plugin(var, __file__)
    cg.add(var.set_machine(await cg.get_variable(config[CONF_MACHINE])))
    cg.add(var.set_job(await cg.get_variable(config[CONF_JOB])))
    cg.add(var.set_completion(await cg.get_variable(config[CONF_COMPLETION])))
    cg.add(var.set_popup(await cg.get_variable(config[CONF_POPUP])))
    cg.add(var.set_job_entity(config[CONF_JOB_ENTITY]))
