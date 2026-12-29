"""The test grill (custom_components/smoker/test_grill.py, docs/test-grill.md): the simulated 980 inside Home Assistant.

The model is shared with tools/fake_grill.py; the server speaks the 980's protocol only while switched on, turns
itself off, points the controller's Grill IP address at itself and puts it back, keeps test cooks out of the journal,
and every control is admin-only."""

import asyncio
import importlib.util
import json
import socket
import struct
from datetime import timedelta
from pathlib import Path

import pytest
from homeassistant.core import Context, HomeAssistant, ServiceCall
from homeassistant.exceptions import ServiceValidationError, Unauthorized
from homeassistant.setup import async_setup_component
from homeassistant.util import dt as dt_util
from pytest_homeassistant_custom_component.common import MockConfigEntry, async_fire_time_changed

from custom_components.smoker import grill_model, test_grill as tgm

DOMAIN = "smoker"
ROOT = Path(__file__).resolve().parents[2]
FMT = ">HHBBHHHHBB"


def _free_port() -> int:
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


@pytest.fixture
def local_test_grill(monkeypatch, socket_enabled):
    """The test grill on 127.0.0.1 and a free port (a test has no home network); loopback counts as one here."""
    port = _free_port()
    monkeypatch.setattr(tgm, "PORT", port)
    monkeypatch.setattr(tgm, "lan_ok", lambda ip: ip.startswith("127.") or tgm._private(ip))

    async def addr(hass):
        return "127.0.0.1"
    monkeypatch.setattr(tgm, "lan_address", addr)
    return port


async def _setup(hass: HomeAssistant, tmp_path):
    hass.config.media_dirs = {"local": str(tmp_path / "media")}
    assert await async_setup_component(hass, "http", {})
    entry = MockConfigEntry(domain=DOMAIN, data={})
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    return entry


def _run(g: grill_model.Grill, hours: float, step_h: float = 1 / 60):
    out = []
    t = 0.0
    while t < hours:
        g.step(step_h)
        t += step_h
        out.append(g.snapshot())
    return out


# ---- the model (shared with tools/fake_grill.py)

def test_frames_and_commands():
    g = grill_model.Grill(log=None)
    f = g.frame()
    assert len(f) == grill_model.FRAME_LEN == 16
    pit, pit_t, b4, b5, f1, f1t, f2, f2t, fan, flags = struct.unpack(FMT, f)
    assert (pit_t, b4, b5, f1t, f2, f2t, fan, flags) == (225, 0x10, 0, 203, 1000, 4096, 0x10, 0)
    assert 60 <= pit <= 80 and f1 == 40
    assert "set target id 0x00 = 300" in g.command(bytes([0xFF, 0, 0x01, 0x2C]))
    assert "turbo on" in g.command(bytes([0xFF, 4, 0xFF, 0x1F]))
    assert "power off" in g.command(bytes([0xFF, 4, 0x0F, 0xFF]))
    assert "DANGEROUS" in g.command(bytes([0xFF, 4, 0x00, 0x00]))  # more than one flag: never acted on
    assert "DANGEROUS" in g.command(bytes([0xFF, 1, 0, 0])) and "DANGEROUS" in g.command(bytes([0xFF, 5, 0, 0]))
    assert "unknown" in g.command(b"GET ")
    pit, pit_t, *_, fan, flags = struct.unpack(FMT, g.frame())
    assert pit_t == 300 and fan == 0 and flags == 0x10
    g.apply({"idle": True})
    assert "idle" in g.command(bytes([0xFF, 2, 0, 190])) and g.targets[2] == 203
    g.apply({"door": True})
    assert struct.unpack(FMT, g.frame())[-1] & 1


def test_the_tool_runs_the_same_model():
    """tools/fake_grill.py loads the integration's grill_model.py (one copy of the model): same frames, same
    commands."""
    spec = importlib.util.spec_from_file_location("fake_grill_tool", ROOT / "tools" / "fake_grill.py")
    tool = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(tool)
    assert Path(tool.grill_model.__file__).resolve() == (ROOT / "custom_components/smoker/grill_model.py").resolve()

    class Args:
        pit_bias, idle = 0.0, False
    a, b = tool.Grill(Args()), grill_model.Grill(log=None)
    a.log = None
    for g in (a, b):
        g.command(bytes([0xFF, 0, 0x01, 0x04]))  # pit 260
        g.apply({"food1_f": 120})
        _run(g, 2)
    assert a.frame() == b.frame()


def test_scenarios():
    g = grill_model.Grill(log=None)
    # Brisket: the food climbs, then stalls (a long flat stretch in the 150s-160s), then finishes.
    grill_model.load_scenario(g, "brisket")
    snaps = _run(g, 16)
    f1 = [s["food1_f"] for s in snaps]
    stall = [s for s in snaps if s["food1_stalling"]]
    assert stall, "no stall"
    hours_in_band = sum(1 for v in f1 if 145 <= v <= 175) / 60
    assert hours_in_band >= 3, hours_in_band
    assert max(f1) > 190
    # Hot and fast: the pit climbs to 325 and two small pieces reach 165 within two hours.
    sc = grill_model.load_scenario(g, "hot_and_fast")
    assert sc["speed"] == 30
    snaps = _run(g, 2)
    assert snaps[-1]["pit_f"] > 300
    assert snaps[-1]["food1_f"] >= 165 and snaps[-1]["food2_f"] >= 165
    # Fire out: 15 minutes in, the pit starts falling and keeps falling whatever its target.
    grill_model.load_scenario(g, "fire_out")
    snaps = _run(g, 1.25)
    assert snaps[10]["pit_f"] > 240 and snaps[-1]["fire_out"] and snaps[-1]["pit_f"] < 150
    # Out of charcoal falls more slowly; the pit held at a value stays there.
    g.reset()
    g.apply({"pit_f": None, "targets": {0: 250}})
    g.pit_c = grill_model.f2c(250)
    g.apply({"fuel_out": True})
    s1 = _run(g, 0.5)[-1]["pit_f"]
    assert 150 < s1 < 245
    g.apply({"pit_f": 400})
    assert _run(g, 0.2)[-1]["pit_f"] == 400


# ---- in Home Assistant

async def _read_frame(reader) -> tuple:
    return struct.unpack(FMT, await asyncio.wait_for(reader.readexactly(16), 5))


async def test_server_frames_commands_and_auto_off(hass: HomeAssistant, tmp_path, local_test_grill, hass_admin_user):
    await _setup(hass, tmp_path)
    admin = Context(user_id=hass_admin_user.id)
    st = hass.states.get(tgm.SWITCH_ID)
    assert st is not None and st.state == "off"  # off until switched on
    with pytest.raises(OSError):
        await asyncio.open_connection("127.0.0.1", local_test_grill)  # not listening while off
    with pytest.raises(ServiceValidationError):
        await hass.services.async_call(DOMAIN, "test_grill", {"action": "set", "pit_f": 300}, blocking=True, context=admin)

    await hass.services.async_call(DOMAIN, "test_grill", {"action": "start", "minutes": 5}, blocking=True, context=admin)
    await hass.async_block_till_done()
    assert hass.states.get(tgm.SWITCH_ID).state == "on"
    reader, writer = await asyncio.open_connection("127.0.0.1", local_test_grill)
    f = await _read_frame(reader)
    assert f[1] == 225 and f[5] == 203 and f[6] == 1000
    writer.write(bytes([0xFF, 0, 0x01, 0x2C]))  # pit target 300
    await writer.drain()
    for _ in range(30):
        await asyncio.sleep(0.1)
        if hass.data[tgm.DATA].model.targets[0] == 300:
            break
    f = await _read_frame(reader)
    f = await _read_frame(reader)
    assert f[1] == 300
    a = hass.states.get(tgm.SWITCH_ID).attributes
    assert a["client"] == "127.0.0.1" and a["commands"][0]["hex"] == "ff 00 01 2c" and a["address"] == "127.0.0.1"

    # Controls: pit held, food set, lid, silent, speed.
    await hass.services.async_call(DOMAIN, "test_grill", {"action": "set", "pit_f": 412, "food1_f": 150, "lid_open": True,
                                                          "speed": 60}, blocking=True, context=admin)
    await asyncio.sleep(1.2)
    f = await _read_frame(reader)
    assert f[0] == 412 and 145 <= f[4] <= 155 and f[9] & 1
    tg = hass.data[tgm.DATA]
    assert tg.speed == 60
    # A scenario sets its own speed and start.
    await hass.services.async_call(DOMAIN, "test_grill", {"action": "scenario", "scenario": "fire_out"}, blocking=True,
                                   context=admin)
    assert tg.speed == 30 and tg.scenario == "fire_out" and tg.model.targets[0] == 250

    # Anything that isn't the 980's protocol closes the connection.
    writer.write(b"GET / HTTP/1.1\r\n\r\n")
    await writer.drain()
    with pytest.raises((asyncio.IncompleteReadError, ConnectionError)):
        for _ in range(5):
            await asyncio.wait_for(reader.readexactly(16), 3)
    writer.close()

    # Off by itself after its time.
    async_fire_time_changed(hass, dt_util.utcnow() + timedelta(minutes=6))
    await hass.async_block_till_done()
    assert hass.states.get(tgm.SWITCH_ID).state == "off" and not tg.running
    with pytest.raises(OSError):
        await asyncio.open_connection("127.0.0.1", local_test_grill)


async def test_admin_only(hass: HomeAssistant, tmp_path, local_test_grill, hass_admin_user, hass_read_only_user):
    await _setup(hass, tmp_path)
    user = Context(user_id=hass_read_only_user.id)
    with pytest.raises(Unauthorized):
        await hass.services.async_call(DOMAIN, "test_grill", {"action": "start"}, blocking=True, context=user)
    with pytest.raises(Unauthorized):
        await hass.services.async_call("switch", "turn_on", {"entity_id": tgm.SWITCH_ID}, blocking=True, context=user)
    assert hass.states.get(tgm.SWITCH_ID).state == "off"
    await hass.services.async_call("switch", "turn_on", {"entity_id": tgm.SWITCH_ID}, blocking=True,
                                   context=Context(user_id=hass_admin_user.id))
    assert hass.states.get(tgm.SWITCH_ID).state == "on"
    assert hass.states.get(tgm.SWITCH_ID).attributes["minutes"] == tgm.DEFAULT_MINUTES
    with pytest.raises(Unauthorized):
        await hass.services.async_call("button", "press", {"entity_id": tgm.BUTTON_ID}, blocking=True, context=user)
    with pytest.raises(Unauthorized):
        await hass.services.async_call("switch", "turn_off", {"entity_id": tgm.SWITCH_ID}, blocking=True, context=user)
    await hass.services.async_call("switch", "turn_off", {"entity_id": tgm.SWITCH_ID}, blocking=True,
                                   context=Context(user_id=hass_admin_user.id))
    assert hass.states.get(tgm.SWITCH_ID).state == "off"


def _controller_text(hass, device_id, value):
    from homeassistant.helpers import entity_registry as er

    er.async_get(hass).async_get_or_create("text", "esphome", "grill_host-smoker", suggested_object_id="smoker_grill_ip_address",
                                           device_id=device_id, original_name="Grill IP address")
    hass.states.async_set("text.smoker_grill_ip_address", value)
    calls = []

    async def set_value(call: ServiceCall):
        calls.append(call.data["value"])
        hass.states.async_set(call.data["entity_id"], call.data["value"])
    return calls, set_value


async def test_point_and_restore(hass: HomeAssistant, tmp_path, local_test_grill, hass_admin_user, smoker_device_id,
                                 other_device_id, hass_storage):
    from homeassistant.helpers import entity_registry as er

    calls, set_value = _controller_text(hass, smoker_device_id, "192.0.2.50")
    # Another device's text with the same name is never touched.
    er.async_get(hass).async_get_or_create("text", "esphome", "grill_host-other", suggested_object_id="other_grill_ip_address",
                                           device_id=other_device_id, original_name="Grill IP address")
    hass.states.async_set("text.other_grill_ip_address", "192.0.2.77")
    # Nor the Smoker Companion's (it ignores it: it reads the grill through its paired controller).
    from homeassistant.helpers import device_registry as dr
    centry = MockConfigEntry(domain="esphome", data={"host": "192.0.2.12"})
    centry.add_to_hass(hass)
    comp = dr.async_get(hass).async_get_or_create(config_entry_id=centry.entry_id, identifiers={("esphome", "companion")},
                                                  manufacturer="Espressif", model="legal-copy7045.smoker-onebox-companion")
    er.async_get(hass).async_get_or_create("text", "esphome", "grill_host-companion", suggested_object_id="companion_grill_ip_address",
                                           device_id=comp.id, original_name="Grill IP address")
    hass.states.async_set("text.companion_grill_ip_address", "")
    await _setup(hass, tmp_path)
    hass.services.async_register("text", "set_value", set_value)
    admin = Context(user_id=hass_admin_user.id)
    assert hass.states.get(tgm.BUTTON_ID).state == "unavailable"  # nothing to point at while it's off
    with pytest.raises(ServiceValidationError):
        await hass.services.async_call(DOMAIN, "test_grill", {"action": "point"}, blocking=True, context=admin)
    await hass.services.async_call(DOMAIN, "test_grill", {"action": "start", "point": True}, blocking=True, context=admin)
    assert calls == ["127.0.0.1"] and hass.states.get("text.smoker_grill_ip_address").state == "127.0.0.1"
    assert hass.states.get("text.other_grill_ip_address").state == "192.0.2.77"
    assert hass.states.get("text.companion_grill_ip_address").state == ""
    assert hass.states.get(tgm.SWITCH_ID).attributes["pointed"] == ["text.smoker_grill_ip_address"]
    # Pointing again keeps the first recorded address (not its own).
    await hass.services.async_call("button", "press", {"entity_id": tgm.BUTTON_ID}, blocking=True, context=admin)
    assert hass.data[tgm.DATA].data["restore"] == {"text.smoker_grill_ip_address": "192.0.2.50"}
    # Saved before the change, so a restart mid-test still puts it back.
    await hass.async_block_till_done()
    assert hass_storage[tgm.STORE_KEY]["data"]["restore"] == {"text.smoker_grill_ip_address": "192.0.2.50"}
    await hass.services.async_call("switch", "turn_off", {"entity_id": tgm.SWITCH_ID}, blocking=True, context=admin)
    assert calls[-1] == "192.0.2.50" and hass.states.get("text.smoker_grill_ip_address").state == "192.0.2.50"
    assert hass.data[tgm.DATA].data["restore"] == {}

    # Changed by hand during a test: left alone.
    await hass.services.async_call(DOMAIN, "test_grill", {"action": "start", "point": True}, blocking=True, context=admin)
    hass.states.async_set("text.smoker_grill_ip_address", "192.0.2.60")
    n = len(calls)
    await hass.services.async_call(DOMAIN, "test_grill", {"action": "stop"}, blocking=True, context=admin)
    assert len(calls) == n and hass.states.get("text.smoker_grill_ip_address").state == "192.0.2.60"


async def test_restart_mid_test_restores(hass: HomeAssistant, tmp_path, local_test_grill, smoker_device_id, hass_storage):
    """Home Assistant restarted while the controller pointed at the test grill: the test grill isn't on, and the
    address goes back as soon as the controller is connected again."""
    hass_storage[tgm.STORE_KEY] = {"version": 1, "minor_version": 1, "key": tgm.STORE_KEY,
                                   "data": {"minutes": 60, "host": "127.0.0.1",
                                            "restore": {"text.smoker_grill_ip_address": ""}}}
    calls, set_value = _controller_text(hass, smoker_device_id, "unavailable")
    hass.services.async_register("text", "set_value", set_value)
    await _setup(hass, tmp_path)
    await hass.async_block_till_done()
    assert hass.states.get(tgm.SWITCH_ID).state == "off"  # never on after a start
    assert calls == []  # (not connected yet)
    hass.states.async_set("text.smoker_grill_ip_address", "127.0.0.1")  # the controller is back
    await hass.async_block_till_done()
    assert calls == [""] and hass.data[tgm.DATA].data["restore"] == {}


async def test_test_cooks_stay_out_of_the_journal(hass: HomeAssistant, tmp_path, local_test_grill, hass_admin_user,
                                                  smoker_device_id):
    from custom_components.smoker.journal import DATA as JOURNAL

    await _setup(hass, tmp_path)
    j = hass.data[JOURNAL]
    seen = []
    j.listeners.append(lambda e, ev="new": seen.append(e))  # (what sharing listens to)
    summary = {"probe": "food1", "profile": "Brisket", "total_h": 11.5, "pit_c": 107, "stall_h": 3.2}
    await hass.services.async_call(DOMAIN, "test_grill", {"action": "start"}, blocking=True,
                                   context=Context(user_id=hass_admin_user.id))
    hass.bus.async_fire("esphome.smoker_cook_complete", {"summary": json.dumps(summary), "device_id": smoker_device_id})
    await hass.async_block_till_done()
    assert j.data["entries"] == [] and seen == []
    cooks = hass.states.get(tgm.SWITCH_ID).attributes["test_cooks"]
    assert len(cooks) == 1 and cooks[0]["test"] and cooks[0]["profile"] == "Brisket" and cooks[0]["total_h"] == 11.5
    # Still a test cook just after it stopped (the controller files it a little later)...
    await hass.services.async_call(DOMAIN, "test_grill", {"action": "stop"}, blocking=True,
                                   context=Context(user_id=hass_admin_user.id))
    hass.bus.async_fire("esphome.smoker_cook_complete", {"summary": json.dumps(summary), "device_id": smoker_device_id})
    await hass.async_block_till_done()
    assert j.data["entries"] == []
    # ...but not once it's long off: a real cook goes in the journal.
    hass.data[tgm.DATA].stopped_at -= tgm.TEST_AFTER_S + 1
    hass.bus.async_fire("esphome.smoker_cook_complete", {"summary": json.dumps(summary), "device_id": smoker_device_id})
    await hass.async_block_till_done()
    assert len(j.data["entries"]) == 1 and len(seen) == 1


async def test_unload_stops_it(hass: HomeAssistant, tmp_path, local_test_grill, hass_admin_user):
    entry = await _setup(hass, tmp_path)
    await hass.services.async_call(DOMAIN, "test_grill", {"action": "start"}, blocking=True,
                                   context=Context(user_id=hass_admin_user.id))
    assert await hass.config_entries.async_unload(entry.entry_id)
    await hass.async_block_till_done()
    assert not hass.services.has_service(DOMAIN, "test_grill")
    with pytest.raises(OSError):
        await asyncio.open_connection("127.0.0.1", local_test_grill)


def test_only_home_network_addresses():
    for ip in ("192.168.1.20", "10.0.0.5", "172.16.3.4", "fd00::1"):
        assert tgm.lan_ok(ip), ip
    for ip in ("127.0.0.1", "0.0.0.0", "8.8.8.8", "169.254.1.1", "::1", "", "homeassistant.local"):
        assert not tgm.lan_ok(ip), ip
