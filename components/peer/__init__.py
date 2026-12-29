"""Two smoker units on one grill: they find each other on the network, pair (Pair on one, Allow on the other, same code on both) and share the cook.
See docs/two-units.md."""

import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import CONF_ID

DEPENDENCIES = ["gravity980", "network"]
AUTO_LOAD = ["text_sensor"]

peer_ns = cg.esphome_ns.namespace("peer")
PeerLink = peer_ns.class_("PeerLink", cg.Component)
Gravity980 = cg.esphome_ns.namespace("gravity980").class_("Gravity980Component", cg.Component)
Standalone = cg.esphome_ns.namespace("standalone").class_("Standalone", cg.Component)
CookAssistant = cg.esphome_ns.namespace("cook_assistant").class_("CookAssistant", cg.Component)
EntityBase = cg.esphome_ns.class_("EntityBase")


def _host(value):
    value = cv.string_strict(value)
    host, _, port = value.rpartition(":")
    if not host:
        return {"host": value, "port": 6981}
    return {"host": host, "port": cv.port(int(port))}


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(PeerLink),
        cv.Required("grill"): cv.use_id(Gravity980),
        cv.Optional("standalone"): cv.use_id(Standalone),
        # The cook kept in step on both units (programs, foods, settings): see peer_sync.cpp.
        cv.Optional("cook_assistant"): cv.use_id(CookAssistant),
        # Settings that belong to this unit alone (its hardware, its Wi-Fi, the grill's own targets): never copied.
        cv.Optional("sync_exclude", default=[]): cv.ensure_list(cv.use_id(EntityBase)),
        # How the other unit shows this one ("Garage controller", "Screen box").
        cv.Optional("name", default="Smoker"): cv.All(cv.string_strict, cv.Length(min=1, max=31)),
        # The unit that stays by the grill: it gets the grill's connection back when both are up.
        cv.Optional("prefer_grill_link", default=False): cv.boolean,
        cv.Optional("port", default=6981): cv.port,
        # Addresses to try besides what mDNS finds (tests; networks without mDNS).
        cv.Optional("peer_hosts", default=[]): cv.ensure_list(_host),
        # The port an address typed on the page (or remembered from the paired unit) is tried on: the other unit's.
        cv.Optional("address_port", default=6981): cv.port,
        cv.Optional("status"): text_sensor.text_sensor_schema(icon="mdi:link-variant"),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_grill(await cg.get_variable(config["grill"])))
    if "standalone" in config:
        cg.add(var.set_standalone(await cg.get_variable(config["standalone"])))
        cg.add_define("USE_PEER_STANDALONE")
    if "cook_assistant" in config:
        cg.add(var.set_cook_assistant(await cg.get_variable(config["cook_assistant"])))
        cg.add_define("USE_PEER_COOK")
    for e in config["sync_exclude"]:
        cg.add(var.add_sync_exclude(await cg.get_variable(e)))
    cg.add(var.set_unit_name(config["name"]))
    cg.add(var.set_prefer_grill_link(config["prefer_grill_link"]))
    cg.add(var.set_port(config["port"]))
    cg.add(var.set_address_port(config["address_port"]))
    for h in config["peer_hosts"]:
        cg.add(var.add_peer_host(h["host"], h["port"]))
    if "status" in config:
        cg.add(var.set_status_text_sensor(await text_sensor.new_text_sensor(config["status"])))
