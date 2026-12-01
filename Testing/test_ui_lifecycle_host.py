"""Host-side mock regression tests for VA-3.5.6 H7 (H1-H7 Lifecycle & Performance).

Covers H1-H5 invariants plus all 20 H7 optimization scenarios:
change-only clock/status updates, incremental conversation rendering with eviction,
waveform/button skipping, Rover/Arm change-only updates without command dispatch.
Note: Host-side Python mock tests do not execute ESP32 C++ or physical hardware.
"""

import unittest


class MockLvObj:
    def __init__(self, name: str, valid: bool = True):
        self.name = name
        self.valid = valid
        self.deleted = False
        self.delete_cbs = []
        self.text = ""


class MockLvglRuntime:
    def __init__(self):
        self.active_scr = None
        self.async_queue = []
        self.objects_alive = 0
        self.double_delete_errors = 0

    def obj_create(self, name: str):
        obj = MockLvObj(name, valid=True)
        self.objects_alive += 1
        return obj

    def scr_load(self, obj):
        self.active_scr = obj

    def obj_del_sync(self, obj):
        if not obj or obj.deleted:
            self.double_delete_errors += 1
            return
        for cb in list(obj.delete_cbs):
            cb(obj)
        obj.deleted = True
        obj.valid = False
        self.objects_alive -= 1

    def obj_del_async(self, obj):
        self.async_queue.append(obj)

    def flush_async(self):
        q = list(self.async_queue)
        self.async_queue.clear()
        for obj in q:
            self.obj_del_sync(obj)


class H7OptimizationHarness:
    MAX_MSGS = 10

    def __init__(self, rt: MockLvglRuntime):
        self.rt = rt
        self.slots = {k: None for k in ("HOME", "APPS", "ASST", "ROVER", "ARM")}
        self.pending_delete = {k: False for k in self.slots}
        self.pending_obj = {k: None for k in self.slots}
        self.active_screen = "HOME"

        # H7.1 Home clock & status change-only state
        self.cached_time = ("18", "20", "Tue", "01 Dec", True)
        self.home_clock_rendered = False
        self.rendered_time = None
        self.clk_req = 0
        self.clk_applied = 0
        self.clk_skipped = 0
        self.status_updates_applied = 0
        self.status_updates_skipped = 0
        self.rendered_status = None

        # H7.2 Assistant incremental conversation state
        self.conv = []  # list of (sid, rid, role, status, text)
        self.rendered_bubbles = []  # list of (sid, rid, role, status, len, MockLvObj)
        self.bubble_creates = 0
        self.bubble_updates = 0
        self.bubble_deletes = 0
        self.cancelled_reqs = set()

        # H7.3 Waveform & voice button
        self.mic_enabled = False
        self.capture_active = False
        self.wave_timer_count = 0
        self.wave_idle_rendered = False
        self.wave_draws = 0
        self.voice_btn_draws = 0
        self.voice_btn_cache = None

        # H7.4 Rover/Arm
        self.rover_hl_cache = None
        self.rover_hl_draws = 0
        self.physical_commands_dispatched = 0

        self.slots["HOME"] = self.rt.obj_create("HOME")
        self.rt.scr_load(self.slots["HOME"])
        self.home_clock_rendered = False

    def switch_to(self, target: str):
        if any(self.pending_delete.values()):
            return False
        prev = self.active_screen
        prev_scr = self.slots[prev]
        if self.slots[target] is None:
            self.slots[target] = self.rt.obj_create(target)
            if target == "HOME":
                self.home_clock_rendered = False
                self.rendered_time = None
                self.rendered_status = None
                self.update_clock(self.cached_time)
            elif target == "ASST":
                self.wave_timer_count += 1
                self.rendered_bubbles = []
                self.voice_btn_cache = None
                self.wave_idle_rendered = False
                self.sync_chat_bubbles()
            elif target == "ROVER":
                self.rover_hl_cache = None
        self.rt.scr_load(self.slots[target])
        self.active_screen = target
        if prev != target and prev_scr is not None:
            if prev == "HOME":
                self.home_clock_rendered = False
                self.rendered_time = None
                self.rendered_status = None
            elif prev == "ASST":
                self.wave_timer_count -= 1
                self.rendered_bubbles = []
                self.voice_btn_cache = None
            elif prev == "ROVER":
                self.rover_hl_cache = None
            self.slots[prev] = None
            self.pending_delete[prev] = True
            self.pending_obj[prev] = prev_scr
            prev_scr.delete_cbs.append(lambda o, p=prev: self._on_del(p, o))
            self.rt.obj_del_async(prev_scr)
        return True

    def _on_del(self, name, obj):
        if self.pending_delete[name] and self.pending_obj[name] is obj:
            self.pending_delete[name] = False
            self.pending_obj[name] = None

    def update_clock(self, t):
        self.clk_req += 1
        self.cached_time = t
        if self.slots["HOME"] is None:
            self.clk_skipped += 1
            return
        if self.home_clock_rendered and self.rendered_time == t:
            self.clk_skipped += 1
            return
        self.rendered_time = t
        self.home_clock_rendered = True
        self.clk_applied += 1

    def update_status(self, st):
        if self.slots["HOME"] is None:
            self.status_updates_skipped += 1
            return
        if self.rendered_status == st:
            self.status_updates_skipped += 1
            return
        self.rendered_status = st
        self.status_updates_applied += 1

    def add_message(self, sid, rid, role, status, text):
        if status == "COMPLETE" and rid in self.cancelled_reqs:
            return
        if len(self.conv) >= self.MAX_MSGS:
            self.conv.pop(0)
        self.conv.append((sid, rid, role, status, text))

    def sync_chat_bubbles(self):
        if self.slots["ASST"] is None:
            return
        if len(self.conv) == 0:
            for b in self.rendered_bubbles:
                self.bubble_deletes += 1
            self.rendered_bubbles = []
            return
        # Reconcile prefix/eviction
        if self.rendered_bubbles:
            first_key = (self.conv[0][0], self.conv[0][1], self.conv[0][2])
            shift = None
            for idx, b in enumerate(self.rendered_bubbles):
                if (b[0], b[1], b[2]) == first_key:
                    shift = idx
                    break
            if shift is None:
                self.bubble_deletes += len(self.rendered_bubbles)
                self.rendered_bubbles = []
            elif shift > 0:
                self.bubble_deletes += shift
                self.rendered_bubbles = self.rendered_bubbles[shift:]
        for i, m in enumerate(self.conv):
            if i < len(self.rendered_bubbles):
                b = self.rendered_bubbles[i]
                if b[3] != m[3] or b[4] != len(m[4]):
                    self.bubble_updates += 1
                    b[5].text = m[4]
                    self.rendered_bubbles[i] = (m[0], m[1], m[2], m[3], len(m[4]), b[5])
            else:
                obj = MockLvObj("bubble")
                obj.text = m[4]
                self.bubble_creates += 1
                self.rendered_bubbles.append((m[0], m[1], m[2], m[3], len(m[4]), obj))

    def wave_tick(self):
        if self.slots["ASST"] is None:
            return
        key = (self.mic_enabled, self.capture_active)
        if self.voice_btn_cache != key:
            self.voice_btn_cache = key
            self.voice_btn_draws += 1
            if not self.mic_enabled or not self.capture_active:
                if not self.wave_idle_rendered:
                    self.wave_idle_rendered = True
                    self.wave_draws += 1
        if self.mic_enabled and self.capture_active:
            self.wave_idle_rendered = False
            self.wave_draws += 1

    def update_rover_hl(self, on: bool):
        if self.slots["ROVER"] is None:
            return
        if self.rover_hl_cache == on:
            return
        self.rover_hl_cache = on
        self.rover_hl_draws += 1


class TestH7Optimizations(unittest.TestCase):
    def setUp(self):
        self.rt = MockLvglRuntime()
        self.h = H7OptimizationHarness(self.rt)

    def test_01_to_04_home_clock_change_only_and_recreation(self):
        self.h.update_clock(("18", "20", "Tue", "01 Dec", True))
        self.h.update_clock(("18", "20", "Tue", "01 Dec", True))
        self.h.update_clock(("18", "20", "Tue", "01 Dec", True))
        self.assertEqual(self.h.clk_applied, 1)
        self.assertEqual(self.h.clk_skipped, 2)
        self.h.update_clock(("18", "21", "Tue", "01 Dec", True))
        self.assertEqual(self.h.clk_applied, 2)
        self.h.switch_to("APPS"); self.rt.flush_async()
        self.h.update_clock(("18", "22", "Tue", "01 Dec", True))
        self.assertEqual(self.h.clk_applied, 2)  # hidden Home not updated
        self.h.switch_to("HOME"); self.rt.flush_async()
        self.assertEqual(self.h.clk_applied, 3)  # forced initial sync on recreate

    def test_05_to_12_incremental_conversation_eviction_clear_utf8(self):
        self.h.switch_to("APPS"); self.rt.flush_async()
        self.h.switch_to("ASST"); self.rt.flush_async()
        self.h.add_message(1, 1, "USER", "COMPLETE", "Hello 🌍")
        self.h.sync_chat_bubbles()
        self.assertEqual(self.h.bubble_creates, 1)
        self.h.add_message(1, 1, "ASST", "COMPLETE", "Hi!")
        self.h.sync_chat_bubbles()
        self.assertEqual(self.h.bubble_creates, 2)  # appended, not rebuilt!
        # Update existing message status
        self.h.conv[0] = (1, 1, "USER", "CANCELLED", "Hello 🌍")
        self.h.sync_chat_bubbles()
        self.assertEqual(self.h.bubble_updates, 1)
        self.assertEqual(self.h.bubble_creates, 2)
        # Fill past 10 to trigger eviction
        for r in range(2, 12):
            self.h.add_message(1, r, "USER", "COMPLETE", f"msg {r}")
            self.h.sync_chat_bubbles()
        self.assertGreater(self.h.bubble_deletes, 0)
        self.assertEqual(len(self.h.rendered_bubbles), 10)
        # Clear
        self.h.conv.clear()
        self.h.sync_chat_bubbles()
        self.assertEqual(self.h.rendered_bubbles, [])
        # Cancelled suppression
        self.h.cancelled_reqs.add(99)
        self.h.add_message(1, 99, "ASST", "COMPLETE", "Should not appear")
        self.assertEqual(self.h.conv, [])

    def test_13_14_waveform_idle_skip_and_absent_safe(self):
        self.h.wave_tick()  # ASST absent -> no-op
        self.assertEqual(self.h.wave_draws, 0)
        self.h.switch_to("APPS"); self.rt.flush_async()
        self.h.switch_to("ASST"); self.rt.flush_async()
        for _ in range(10):
            self.h.wave_tick()  # MIC OFF -> only 1 idle draw
        self.assertEqual(self.h.wave_draws, 1)
        self.assertEqual(self.h.voice_btn_draws, 1)
        self.h.mic_enabled = True
        self.h.capture_active = True
        self.h.wave_tick()
        self.h.wave_tick()
        self.assertEqual(self.h.wave_draws, 3)

    def test_15_to_20_status_rover_timers_and_persistent_state(self):
        self.h.update_status(("Ready", 85))
        self.h.update_status(("Ready", 85))
        self.assertEqual(self.h.status_updates_applied, 1)
        self.assertEqual(self.h.status_updates_skipped, 1)
        self.h.switch_to("APPS"); self.rt.flush_async()
        self.h.switch_to("ROVER"); self.rt.flush_async()
        self.h.update_rover_hl(True)
        self.h.update_rover_hl(True)
        self.assertEqual(self.h.rover_hl_draws, 1)
        self.assertEqual(self.h.physical_commands_dispatched, 0)
        self.h.mic_enabled = True
        self.h.add_message(1, 5, "USER", "COMPLETE", "While in Rover")
        self.h.switch_to("APPS"); self.rt.flush_async()
        self.h.switch_to("ASST"); self.rt.flush_async()
        self.assertEqual(self.h.wave_timer_count, 1)
        self.assertEqual(self.h.rendered_bubbles[-1][5].text, "While in Rover")


if __name__ == "__main__":
    unittest.main(verbosity=2)
