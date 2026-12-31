"""Exercise the resident Home timer and save hook without a device."""

import os
import re
import struct
import unittest

from unicorn import UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2

if __package__:
    from .test_stock_volume_emulator import BASE, Machine
else:
    from test_stock_volume_emulator import BASE, Machine


@unittest.skipUnless(os.environ.get("NANOAPPS"), "set NANOAPPS to the built compatible checkout")
class HomeSnapshotTests(unittest.TestCase):
    ORIGINAL_SAVE = 0x08499380

    def setUp(self):
        m = self.m = Machine()
        self.state = BASE + m.syms["s_home_snapshot"]
        m.word(BASE + m.syms["s_snapshot_state"], self.state)
        m.uc.mem_write(BASE + m.syms["s_refresh_timer_initialized"], b"\1")
        m.uc.mem_write(BASE + m.syms["s_home_plist_probes_ready"], b"\1")
        m.word(BASE + m.syms["s_home_plist_save_original"], self.ORIGINAL_SAVE | 1)
        m.word(BASE + m.syms["s_postpone_release"], m.addr("hb_postpone_snapshot_release") | 1)
        m.word(m.FRAME + 4, 16)
        m.word(m.FRAME + 8, BASE + m.syms["s_refresh_timer"])
        self.delays = []
        self.view_ready = False
        self.loads = self.refreshes = self.writes = self.saves = 0
        m.uc.hook_add(UC_HOOK_CODE, self.service)

    def service(self, uc, address, size, data):
        m = self.m
        result = 0
        if address == m.addr("hb_silver_home_reload_checked"):
            self.refreshes += 1
            result = 2 if self.view_ready else 0
        elif address == 0x0841CD7A:  # timer_set
            self.delays.append(uc.reg_read(UC_ARM_REG_R2))
        elif address == m.addr("hb_fs_size"):
            self.loads += 1  # No snapshot is available on disk.
        elif address == m.addr("hb_fs_write"):
            self.writes += 1  # Simulate failure to acknowledge the request.
        elif address == self.ORIGINAL_SAVE:
            self.saves += 1
            result = 1
        elif address != 0x0842484C:  # timer_start
            return
        uc.reg_write(UC_ARM_REG_R0, result)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))

    def arm(self, *, applied=1, request=0, pending=1):
        # home_snapshot_state_t after startup, before the first refresh timer.
        self.m.uc.mem_write(self.state, struct.pack(
            "<I8BI", 2, 1, 1, 1, applied, request, 1, pending, 0, self.m.now))

    def tick(self):
        self.m.now += 500
        self.m.call("hb_home_message_hook", self.m.DEVICE, self.m.FRAME)

    def assert_can_save(self):
        self.assertEqual(self.m.call("hb_home_plist_save_probe", self.m.DEVICE), 1)
        self.assertEqual(self.saves, 1)

    def test_missing_view_stops_at_twenty_without_reapplying_layout(self):
        self.arm()
        for _ in range(23):
            self.tick()
        self.assertEqual((self.loads, self.writes, self.refreshes), (0, 0, 20))
        self.assertEqual(self.delays, [500] * 19)
        self.assert_can_save()

    def test_view_recovers_and_failed_acknowledgment_releases_saves(self):
        self.arm(request=1)
        self.tick()
        self.view_ready = True
        self.tick()
        self.m.now += 30000
        self.tick()
        self.assertEqual(self.delays, [500, 30000])
        self.assertEqual((self.loads, self.writes, self.refreshes), (0, 1, 2))
        self.assert_can_save()

    def test_missing_initial_snapshot_releases_saves(self):
        self.arm(applied=0, pending=0)
        self.m.call("hb_home_apply_pending_snapshot")
        self.assertGreater(self.loads, 0)
        self.assert_can_save()

    def test_saves_resume_even_if_timer_never_fires_across_uptime_wrap(self):
        self.m.now = 0xFFFFFF00
        self.arm(pending=0)
        self.m.now = (self.m.now + 39000) & 0xFFFFFFFF
        self.m.call("hb_home_plist_save_probe", self.m.DEVICE)
        self.assertEqual(self.saves, 0)
        self.assertEqual(self.delays, [1000])
        self.m.now += 1000
        self.assert_can_save()


@unittest.skipUnless(os.environ.get("NANOAPPS"), "set NANOAPPS to the built compatible checkout")
class AirPodsIconTests(unittest.TestCase):
    """The switch that keeps the AirPods app off the Home Screen, on a small model of the firmware's Home Screen."""
    HOME, MSG, MODEL, PACK, IDS = 0x088F0000, 0x088F0100, 0x088F0200, 0x088F1000, 0x088F3000
    VTABLE, STATE = 0x087E8904, "/iPod_Control/Device/IconState.plist"
    GETTER, PER_PAGE, STRING, DESTROY = 0x084084B4, 0x084B2FE8, 0x0842D8BC, 0x08426AE8
    LOOKUP, REBUILD, SAVE, LOAD = 0x084B3026, 0x0849A258, 0x08499380, 0x084997F4
    AIRPODS = "hb.aap_ctl"

    def setUp(self):
        m = self.m = Machine()
        self.pages = [["SBMusic", "SBPhotos"], [self.AIRPODS, "hb.a"], ["hb.b", "hb.c"], ["hb.d"]]
        self.apps = [self.AIRPODS, "hb.a", "hb.b", "hb.c", "hb.d"]
        self.top, self.heap, self.delay, self.scramble = self.HOME, 0x09D80000, 0, False
        self.log, self.disk = [], {self.STATE: self.xml()}
        word, at = m.word, lambda name: BASE + m.syms[name]
        for slot, value in ((0x90, self.LOOKUP | 1), (0xB8, self.REBUILD | 1)):
            word(self.VTABLE + slot, value)
        word(self.MODEL, self.VTABLE)
        word(self.MSG + 4, 16)
        word(self.MSG + 8, at("s_aap_timer"))
        word(at("s_snapshot_state"), at("s_home_snapshot"))
        word(at("s_registered_id"), m.addr("hb_registered_snapshot_id") | 1)
        word(at("s_home_plist_save_original"), self.SAVE | 1)
        word(at("s_home_plist_load_original"), self.LOAD | 1)
        for name in ("s_home_plist_probes_ready", "s_apps_loaded"):
            m.uc.mem_write(at(name), b"\1")
        word(self.PACK + 8, len(self.apps))
        word(at("s_live_pack"), self.PACK)
        word(at("g_launch_count"), len(self.apps))
        for i, name in enumerate(self.apps):
            m.uc.mem_write(at("g_launch") + 80 * i + 24, name.encode())
        m.uc.hook_add(UC_HOOK_CODE, self.service)

    def xml(self):
        return ("<plist><dict><key>buttonBar</key><array/><key>sbIconList</key><array>" + "".join(
            "<array>" + "".join("<string>%s</string>" % i for i in page) + "</array>" for page in self.pages) +
            "</array></dict></plist>").encode()

    def text(self, address):
        return bytes(self.m.uc.mem_read(address, 64)).split(b"\0", 1)[0].decode()

    def service(self, uc, address, _size, _data):
        m, result = self.m, 0
        r0, r1, r2 = (uc.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2))
        if address == m.addr("hb_fs_size"):
            result = len(self.disk.get(self.text(r0), b""))
        elif address == m.addr("hb_fs_read"):
            data = self.disk[self.text(r0)][:r2]
            uc.mem_write(r1, data)
            result = len(data)
        elif address == m.addr("hb_fs_write"):
            self.disk[self.text(r0)] = bytes(uc.mem_read(r1, r2))
            result = 1
        elif address == m.addr("hb_os_alloc"):
            result, self.heap = self.heap, self.heap + (r0 + 31 & ~31)
        elif address in (m.addr("hb_os_free"), m.addr("hb_silver_home_reload"), self.DESTROY, self.REBUILD,
                         m.addr("hb_silver_home_trim_pages"), m.addr("hb_silver_home_ensure_capacity")):
            pass
        elif address == m.addr("hb_silver_home_reload_checked"):
            result = 2
        elif address == m.addr("hb_silver_history_settled_top"):
            result = self.top
        elif address == m.addr("hb_aap_background_poll"):
            result = 1000
        elif address == 0x0841CD7A:                         # timer_set
            self.delay = r2
        elif address == 0x0842484C:                         # timer_start
            pass
        elif address == self.GETTER:
            result = self.MODEL
        elif address == self.PER_PAGE:
            result = 2
        elif address == self.STRING:
            m.word(r0, r1)
            result = r0
        elif address == self.LOOKUP:                        # an icon that was hidden is still known
            result = int(self.text(m.word(r1)) in self.apps + ["SBMusic", "SBPhotos"])
        elif address == m.addr("hb_silver_home_hide_item"):
            self.log.append("hide")
            self.pages = [[i for i in page if i != self.text(r0)] for page in self.pages]
            self.disk[self.STATE] = self.xml()
        elif address == m.addr("hb_silver_home_add_item"):
            self.log.append("add " + self.text(r0))
        elif address == self.SAVE:
            if self.scramble:
                self.pages[0].reverse()
            self.disk[self.STATE] = self.xml()
            result = 1
        elif address == self.LOAD:
            body = self.disk[self.STATE].decode().split("sbIconList</key>")[1]
            self.pages = [re.findall("<string>(.*?)</string>", page)
                          for page in re.findall("<array>((?:<string>.*?</string>)+)</array>", body)]
            result = 1
        else:
            return
        uc.reg_write(UC_ARM_REG_R0, result)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))

    def switch(self, shown):
        self.m.uc.mem_write(BASE + self.m.syms["s_auto"] + 4, bytes([3 if shown else 7]))

    def tick(self):
        self.log = []
        self.m.call("hb_home_message_hook", self.HOME, self.MSG)
        return self.delay

    def test_nothing_happens_by_itself(self):
        self.switch(True)
        self.assertEqual((self.tick(), self.log), (1000, []))

    def test_off_removes_the_icon_and_closes_the_gap_on_every_page(self):
        self.switch(False)
        self.assertEqual(self.tick(), 1000)
        self.assertEqual(self.pages, [["SBMusic", "SBPhotos"], ["hb.a", "hb.b"], ["hb.c", "hb.d"]])
        self.assertEqual(self.disk[self.STATE], self.xml())
        self.assertEqual((self.tick(), self.log), (1000, []))   # once

    def test_waits_for_home(self):
        self.switch(False)
        self.top = self.HOME + 4                            # the page, or Now Playing, is in front
        self.assertEqual((self.tick(), self.log), (200, []))
        self.top = self.HOME
        self.m.word(BASE + self.m.syms["s_cur_app_id"], 7)
        self.assertEqual((self.tick(), self.log), (200, []))
        self.m.word(BASE + self.m.syms["s_cur_app_id"], 0)
        self.assertEqual((self.tick(), self.log), (1000, ["hide"]))

    def test_a_layout_the_firmware_does_not_keep_is_taken_back(self):
        self.switch(False)
        self.scramble = True
        self.tick()
        self.assertEqual(self.pages, [["SBMusic", "SBPhotos"], ["hb.a"], ["hb.b", "hb.c"], ["hb.d"]])

    def test_saved_layouts_leave_the_hidden_app_out(self):
        self.switch(False)
        self.tick()
        ids = [self.m.call("hb_registered_snapshot_id", i) for i in range(5)]
        self.assertEqual([self.text(i) if i else 0 for i in ids], self.apps[1:] + [0])


if __name__ == "__main__":
    unittest.main()
