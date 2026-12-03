"""Host-side executable state-machine and source-inspection tests for GLV-1 Control Glove App.

Covers all 30 GLV-1G test scenarios, clearly distinguishing:
- Executable behavior tests (GloveControllerHarness mirroring glove_controller.cpp)
- Source-inspection checks (UI, lifecycle registration, and build configuration)
"""

import os
import unittest


REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DISP_SRC = os.path.join(REPO_ROOT, "Firmware", "Display", "src")


class GloveControllerHarness:
    """Executable Python mirror of glove_controller.cpp for host-side verification."""

    MAX_ALERTS = 8
    STALE_MS = 2000

    GEST_NONE = 0x00
    GEST_FIST = 0x01
    GEST_OPEN_HAND = 0x02
    GEST_POINT_UP = 0x03
    GEST_POINT_DOWN = 0x04
    GEST_THUMBS_UP = 0x05
    GEST_EMERGENCY_STOP = 0xFF

    SEV_RANK = {"CRITICAL": 3, "WARN": 2, "INFO": 1}

    def __init__(self, sim_enabled: bool = True, wifi_connected: bool = True):
        self.sim_enabled = sim_enabled
        self.wifi_connected = wifi_connected
        self.glove_connected = sim_enabled
        self.link_stale = False
        self.simulated = sim_enabled
        self.state = "IDLE" if sim_enabled else "OFFLINE"
        self.target = "ROVER"
        self.gesture_id = self.GEST_NONE
        self.rover_dir = "STOP"
        self.flex_pct = [5, 5, 5, 5, 5] if sim_enabled else [0, 0, 0, 0, 0]
        self.pitch_deg = 0.0
        self.roll_deg = 0.0
        self.battery_pct = 86 if sim_enabled else -1
        self.battery_valid = sim_enabled
        self.mpu_ok = sim_enabled
        self.flex_ok = sim_enabled
        self.software_stop_latched = False
        self.neutral_required = False
        self.control_inhibited = False
        self.calib_stage = "NONE"
        self.calib_progress_pct = 0
        self.last_rx_ms = 0
        self.sim_step = 0
        self.fault_reason = ""
        self.alerts = []

    def _is_supported(self) -> bool:
        return self.gesture_id in (
            self.GEST_NONE, self.GEST_FIST, self.GEST_OPEN_HAND,
            self.GEST_POINT_UP, self.GEST_POINT_DOWN, self.GEST_THUMBS_UP,
            self.GEST_EMERGENCY_STOP,
        )

    def _is_neutral(self) -> bool:
        if self.gesture_id == self.GEST_EMERGENCY_STOP or not self._is_supported():
            return False
        if self.rover_dir != "STOP":
            return False
        if self.target == "ROVER":
            return True
        # Neither FIST (gripper close) nor OPEN_HAND (gripper open) is neutral in ARM mode
        return self.gesture_id == self.GEST_NONE

    def _recompute_inhibition(self):
        self.control_inhibited = (
            self.software_stop_latched or
            not self.glove_connected or
            not self._is_supported() or
            self.state != "ACTIVE" or
            self.neutral_required
        )

    def _upsert_alert(self, severity: str, atype: str, title: str, detail: str):
        for a in self.alerts:
            if a["type"] == atype:
                a["severity"] = severity
                a["title"] = title
                a["detail"] = detail
                a["acknowledged"] = False
                self._sort_alerts()
                return
        if len(self.alerts) >= self.MAX_ALERTS:
            self.alerts.pop()
        self.alerts.append({
            "severity": severity,
            "type": atype,
            "title": title,
            "detail": detail,
            "acknowledged": False,
        })
        self._sort_alerts()

    def _clear_alert(self, atype: str):
        self.alerts = [a for a in self.alerts if a["type"] != atype]

    def _sort_alerts(self):
        self.alerts.sort(key=lambda a: (self.SEV_RANK[a["severity"]], not a["acknowledged"]), reverse=True)

    def acknowledge_alert(self, atype: str) -> bool:
        for a in self.alerts:
            if a["type"] == atype:
                a["acknowledged"] = True
                self._sort_alerts()
                return True
        return False

    def select_target(self, target: str) -> bool:
        if self.state in ("CALIBRATING", "SOFTWARE_STOP", "FAULT"):
            return False
        self.target = target
        self.neutral_required = not self._is_neutral()
        if self.state == "ACTIVE" and self.neutral_required:
            self.state = "PAUSED"
        return True

    def activate(self) -> bool:
        if self.software_stop_latched or self.state == "FAULT":
            return False
        if not self.glove_connected or self.link_stale:
            return False
        if not self._is_neutral():
            self.neutral_required = True
            return False
        self.neutral_required = False
        self.state = "ACTIVE"
        return True

    def pause(self) -> bool:
        if self.state == "ACTIVE":
            self.state = "PAUSED"
            return True
        return False

    def resume(self) -> bool:
        if self.state != "PAUSED" or self.software_stop_latched or not self.glove_connected or self.link_stale:
            return False
        if not self._is_neutral():
            self.neutral_required = True
            return False
        self.neutral_required = False
        self.state = "ACTIVE"
        return True

    def software_stop(self):
        self.software_stop_latched = True
        self.state = "SOFTWARE_STOP"
        self.rover_dir = "STOP"
        self._upsert_alert("CRITICAL", "SW_STOP", "SOFTWARE STOP", "Latched emergency stop active")

    def recover_stop(self) -> bool:
        if not self.software_stop_latched:
            return False
        if not self._is_neutral():
            self.neutral_required = True
            return False
        self.software_stop_latched = False
        self.neutral_required = False
        self._clear_alert("SW_STOP")
        self.state = "IDLE" if (self.glove_connected and not self.link_stale) else "OFFLINE"
        return True

    def on_ui_exit(self):
        # Latched SW STOP must persist across UI exit
        if self.state == "ACTIVE":
            self.state = "PAUSED"
        if self.state == "CALIBRATING":
            self.calib_stage = "NONE"
            self.calib_progress_pct = 0
            self.state = "IDLE" if self.glove_connected else "OFFLINE"

    def set_telemetry(self, gest: int, rover_dir: str, flex: list, pitch: float, roll: float, batt: int, now_ms: int):
        self.gesture_id = gest
        self.rover_dir = rover_dir
        self.flex_pct = list(flex)
        self.pitch_deg = pitch
        self.roll_deg = roll
        self.last_rx_ms = now_ms
        self.link_stale = False
        self.glove_connected = True
        if batt >= 0:
            self.battery_pct = batt
            self.battery_valid = True
            if batt <= 15:
                self._upsert_alert("CRITICAL", "LOW_BATT", "LOW BATTERY", f"Glove battery {batt}%")
            elif batt <= 30:
                self._upsert_alert("WARN", "LOW_BATT", "BATTERY WARN", f"Glove battery {batt}%")
            else:
                self._clear_alert("LOW_BATT")
        else:
            self.battery_pct = -1
            self.battery_valid = False
        if self._is_neutral():
            self.neutral_required = False

    def tick(self, now_ms: int):
        if self.glove_connected and (now_ms - self.last_rx_ms) > self.STALE_MS:
            self.link_stale = True
            self._upsert_alert("CRITICAL", "LINK_STALE", "LINK STALE", "Glove telemetry timeout")
            if self.state == "ACTIVE":
                self.state = "PAUSED"
        elif self.link_stale and (now_ms - self.last_rx_ms) <= self.STALE_MS:
            self.link_stale = False
            self._clear_alert("LINK_STALE")

    def inject_mpu_fault(self, faulted: bool):
        self.mpu_ok = not faulted
        if faulted:
            self.state = "FAULT"
            self.fault_reason = "MPU6050 I2C fault"
            self._upsert_alert("CRITICAL", "MPU_FAULT", "MPU6050 FAULT", self.fault_reason)
        else:
            self._clear_alert("MPU_FAULT")
            if self.flex_ok and not self.software_stop_latched:
                self.fault_reason = ""
                self.state = "IDLE" if self.glove_connected else "OFFLINE"

    def inject_flex_fault(self, faulted: bool):
        self.flex_ok = not faulted
        if faulted:
            self.state = "FAULT"
            self.fault_reason = "Flex ADC out of range"
            self._upsert_alert("CRITICAL", "FLEX_FAULT", "FLEX FAULT", self.fault_reason)
        else:
            self._clear_alert("FLEX_FAULT")
            if self.mpu_ok and not self.software_stop_latched:
                self.fault_reason = ""
                self.state = "IDLE" if self.glove_connected else "OFFLINE"

    def calib_start(self) -> bool:
        if self.state in ("SOFTWARE_STOP", "FAULT") or not self.glove_connected:
            return False
        self.state = "CALIBRATING"
        self.calib_stage = "PREP"
        self.calib_progress_pct = 15
        return True

    def calib_next(self):
        order = [("PREP", 15), ("OPEN_HAND", 40), ("FIST", 65), ("MPU_LEVEL", 85), ("DONE", 100)]
        names = [o[0] for o in order]
        if self.calib_stage in names:
            idx = names.index(self.calib_stage)
            if idx + 1 < len(order):
                self.calib_stage, self.calib_progress_pct = order[idx + 1]

    def calib_fail(self, reason: str):
        self.calib_stage = "FAILED"
        self.fault_reason = reason
        self._upsert_alert("WARN", "CALIB_FAIL", "CALIBRATION FAILED", reason)

    def calib_cancel(self):
        self.calib_stage = "NONE"
        self.calib_progress_pct = 0
        if self.state == "CALIBRATING":
            self.state = "IDLE" if self.glove_connected else "OFFLINE"

    def step_sim_fixture(self, now_ms: int):
        fixtures = [
            (self.GEST_FIST, "STOP", [80, 82, 85, 84, 81], 0.0, 0.0, 86),
            (self.GEST_OPEN_HAND, "FORWARD", [5, 5, 5, 5, 5], 28.0, 1.0, 85),
            (self.GEST_OPEN_HAND, "BACKWARD", [8, 6, 7, 6, 5], -26.0, -1.0, 84),
            (self.GEST_OPEN_HAND, "LEFT", [6, 5, 6, 5, 6], 2.0, -29.0, 83),
            (self.GEST_OPEN_HAND, "RIGHT", [5, 6, 5, 6, 5], 1.0, 30.0, 82),
            (self.GEST_POINT_UP, "STOP", [80, 10, 82, 84, 83], 3.0, 2.0, 81),
            (self.GEST_POINT_DOWN, "STOP", [78, 8, 10, 85, 86], -2.0, 4.0, 80),
            (self.GEST_THUMBS_UP, "STOP", [10, 82, 84, 85, 84], 0.0, 0.0, 79),
        ]
        g, d, fl, p, r, b = fixtures[self.sim_step % len(fixtures)]
        self.sim_step += 1
        self.set_telemetry(g, d, fl, p, r, b, now_ms)


class TestControlGloveExecutableBehavior(unittest.TestCase):
    """Executable tests (Scenarios 1-24) for GLV-1 state machine & safety."""

    def test_01_sim_init_defaults(self):
        c = GloveControllerHarness(sim_enabled=True)
        self.assertEqual(c.state, "IDLE")
        self.assertTrue(c.glove_connected)
        self.assertTrue(c.simulated)
        self.assertEqual(c.battery_pct, 86)

    def test_02_prod_init_unavailable_battery(self):
        c = GloveControllerHarness(sim_enabled=False)
        self.assertEqual(c.state, "OFFLINE")
        self.assertFalse(c.glove_connected)
        self.assertFalse(c.battery_valid)
        self.assertEqual(c.battery_pct, -1)

    def test_03_activate_from_neutral_rover(self):
        c = GloveControllerHarness(sim_enabled=True)
        self.assertTrue(c.activate())
        self.assertEqual(c.state, "ACTIVE")

    def test_04_activate_blocked_when_non_neutral_rover(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.set_telemetry(c.GEST_OPEN_HAND, "FORWARD", [5, 5, 5, 5, 5], 25.0, 0.0, 80, 100)
        self.assertFalse(c.activate())
        self.assertTrue(c.neutral_required)
        self.assertEqual(c.state, "IDLE")

    def test_05_open_hand_is_not_neutral_in_arm_mode(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.select_target("ARM")
        c.set_telemetry(c.GEST_OPEN_HAND, "STOP", [5, 5, 5, 5, 5], 0.0, 0.0, 80, 100)
        self.assertFalse(c.activate())
        self.assertTrue(c.neutral_required)

    def test_06_fist_is_not_neutral_and_none_is_neutral_in_arm_mode(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.select_target("ARM")
        c.set_telemetry(c.GEST_FIST, "STOP", [85, 85, 85, 85, 85], 0.0, 0.0, 80, 100)
        self.assertFalse(c.activate())
        c.set_telemetry(c.GEST_NONE, "STOP", [5, 5, 5, 5, 5], 0.0, 0.0, 80, 110)
        self.assertTrue(c.activate())
        self.assertEqual(c.state, "ACTIVE")

    def test_07_pause_and_resume_cycle(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.activate()
        self.assertTrue(c.pause())
        self.assertEqual(c.state, "PAUSED")
        self.assertTrue(c.resume())
        self.assertEqual(c.state, "ACTIVE")

    def test_08_software_stop_latches_and_blocks_activate(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.activate()
        c.software_stop()
        self.assertEqual(c.state, "SOFTWARE_STOP")
        self.assertTrue(c.software_stop_latched)
        self.assertFalse(c.activate())

    def test_09_software_stop_persists_across_ui_exit(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.software_stop()
        c.on_ui_exit()
        self.assertTrue(c.software_stop_latched)
        self.assertEqual(c.state, "SOFTWARE_STOP")

    def test_10_recover_stop_requires_neutral(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.software_stop()
        c.set_telemetry(c.GEST_OPEN_HAND, "FORWARD", [5, 5, 5, 5, 5], 25.0, 0.0, 80, 200)
        self.assertFalse(c.recover_stop())
        c.set_telemetry(c.GEST_NONE, "STOP", [5, 5, 5, 5, 5], 0.0, 0.0, 80, 250)
        self.assertTrue(c.recover_stop())
        self.assertEqual(c.state, "IDLE")

    def test_11_target_locked_during_stop_fault_calib(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.software_stop()
        self.assertFalse(c.select_target("ARM"))
        c.recover_stop()
        c.calib_start()
        self.assertFalse(c.select_target("ARM"))

    def test_12_switching_to_arm_pauses_active_non_fist(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.activate()
        c.set_telemetry(c.GEST_OPEN_HAND, "STOP", [5, 5, 5, 5, 5], 0.0, 0.0, 80, 100)
        self.assertTrue(c.select_target("ARM"))
        self.assertEqual(c.state, "PAUSED")
        self.assertTrue(c.neutral_required)

    def test_13_link_stale_timeout_pauses_active(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.activate()
        c.tick(2500)
        self.assertTrue(c.link_stale)
        self.assertEqual(c.state, "PAUSED")
        self.assertTrue(any(a["type"] == "LINK_STALE" for a in c.alerts))

    def test_14_mpu_fault_and_clear(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.inject_mpu_fault(True)
        self.assertEqual(c.state, "FAULT")
        self.assertFalse(c.activate())
        c.inject_mpu_fault(False)
        self.assertEqual(c.state, "IDLE")

    def test_15_flex_fault_and_clear(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.inject_flex_fault(True)
        self.assertEqual(c.state, "FAULT")
        c.inject_flex_fault(False)
        self.assertEqual(c.state, "IDLE")

    def test_16_alert_deduplication_and_priority_sort(self):
        c = GloveControllerHarness(sim_enabled=True)
        c._upsert_alert("WARN", "LOW_BATT", "LOW", "25%")
        c._upsert_alert("CRITICAL", "SW_STOP", "STOP", "Latched")
        c._upsert_alert("CRITICAL", "SW_STOP", "STOP", "Latched again")
        self.assertEqual(len(c.alerts), 2)
        self.assertEqual(c.alerts[0]["type"], "SW_STOP")

    def test_17_alert_acknowledge_reorders(self):
        c = GloveControllerHarness(sim_enabled=True)
        c._upsert_alert("CRITICAL", "MPU_FAULT", "MPU", "Err")
        c._upsert_alert("CRITICAL", "FLEX_FAULT", "FLEX", "Err")
        c.acknowledge_alert("MPU_FAULT")
        self.assertEqual(c.alerts[0]["type"], "FLEX_FAULT")
        self.assertTrue(c.alerts[1]["acknowledged"])

    def test_18_alert_capacity_bounded(self):
        c = GloveControllerHarness(sim_enabled=True)
        for i in range(12):
            c._upsert_alert("INFO", f"T{i}", f"Title {i}", "Detail")
        self.assertEqual(len(c.alerts), c.MAX_ALERTS)

    def test_19_calibration_full_wizard_sequence(self):
        c = GloveControllerHarness(sim_enabled=True)
        self.assertTrue(c.calib_start())
        self.assertEqual(c.calib_stage, "PREP")
        for expected in ("OPEN_HAND", "FIST", "MPU_LEVEL", "DONE"):
            c.calib_next()
            self.assertEqual(c.calib_stage, expected)
        self.assertEqual(c.calib_progress_pct, 100)
        c.calib_cancel()
        self.assertEqual(c.state, "IDLE")

    def test_20_calibration_failure_and_cancel(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.calib_start()
        c.calib_fail("Sample variance too high")
        self.assertEqual(c.calib_stage, "FAILED")
        self.assertTrue(any(a["type"] == "CALIB_FAIL" for a in c.alerts))
        c.calib_cancel()
        self.assertEqual(c.state, "IDLE")

    def test_21_deterministic_sim_fixture_8_steps(self):
        c = GloveControllerHarness(sim_enabled=True)
        dirs = []
        for i in range(8):
            c.step_sim_fixture(100 * (i + 1))
            dirs.append(c.rover_dir)
        self.assertEqual(dirs[:5], ["STOP", "FORWARD", "BACKWARD", "LEFT", "RIGHT"])

    def test_22_low_battery_alert_thresholds(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.set_telemetry(c.GEST_FIST, "STOP", [80]*5, 0, 0, 25, 100)
        self.assertEqual(c.alerts[0]["severity"], "WARN")
        c.set_telemetry(c.GEST_FIST, "STOP", [80]*5, 0, 0, 12, 200)
        self.assertEqual(c.alerts[0]["severity"], "CRITICAL")
        c.set_telemetry(c.GEST_FIST, "STOP", [80]*5, 0, 0, 85, 300)
        self.assertEqual(len(c.alerts), 0)

    def test_23_ui_exit_pauses_active_control(self):
        c = GloveControllerHarness(sim_enabled=True)
        c.activate()
        c.on_ui_exit()
        self.assertEqual(c.state, "PAUSED")

    def test_24_offline_blocks_calibration_and_activate(self):
        c = GloveControllerHarness(sim_enabled=False)
        self.assertFalse(c.activate())
        self.assertFalse(c.calib_start())


class TestControlGloveSourceInspection(unittest.TestCase):
    """Source-inspection checks (Scenarios 25-30) for UI, lifecycle, and build flags."""

    def test_25_ui_files_exist(self):
        self.assertTrue(os.path.isfile(os.path.join(DISP_SRC, "ui", "ui_control_glove.h")))
        self.assertTrue(os.path.isfile(os.path.join(DISP_SRC, "ui", "ui_control_glove.cpp")))
        self.assertTrue(os.path.isfile(os.path.join(DISP_SRC, "system", "glove_controller.h")))
        self.assertTrue(os.path.isfile(os.path.join(DISP_SRC, "system", "glove_controller.cpp")))

    def test_26_screen_control_registered_policy_lazy(self):
        with open(os.path.join(DISP_SRC, "ui", "ui.cpp"), "r", encoding="utf-8") as f:
            txt = f.read()
        self.assertIn("SCREEN_CONTROL", txt)
        self.assertIn("POLICY_LAZY", txt)
        self.assertIn("ui_control_glove_create", txt)
        self.assertIn("ui_control_glove_destroy", txt)

    def test_27_production_default_sim_zero(self):
        with open(os.path.join(DISP_SRC, "system", "glove_controller.h"), "r", encoding="utf-8") as f:
            txt = f.read()
        self.assertIn("#define GLOVE_UI_SIMULATION 0", txt)

    def test_28_platformio_glv_sim_env_present(self):
        ini_path = os.path.join(REPO_ROOT, "Firmware", "Display", "platformio.ini")
        with open(ini_path, "r", encoding="utf-8") as f:
            txt = f.read()
        self.assertIn("[env:esp32dev_glv_1h_sim]", txt)
        self.assertIn("-D GLOVE_UI_SIMULATION=1", txt)

    def test_29_ui_destroy_cleans_timer_and_pointers(self):
        with open(os.path.join(DISP_SRC, "ui", "ui_control_glove.cpp"), "r", encoding="utf-8") as f:
            txt = f.read()
        self.assertIn("stop_glove_timer()", txt)
        self.assertIn("lv_timer_del(glove_tick_timer)", txt)
        self.assertIn("modal_alerts = NULL;", txt)
        self.assertIn("modal_calib = NULL;", txt)
        self.assertIn("lv_async_call(glove_async_switch_cb", txt)

    def test_30_ui_contains_modals_and_bottom_nav(self):
        with open(os.path.join(DISP_SRC, "ui", "ui_control_glove.cpp"), "r", encoding="utf-8") as f:
            txt = f.read()
        self.assertIn("CONTROL GLOVE ALERTS", txt)
        self.assertIn("CALIBRATE GLOVE", txt)
        self.assertIn("SCREEN_CAMERA", txt)
        self.assertIn("SCREEN_ROVER", txt)
        self.assertIn("SCREEN_ARM", txt)


if __name__ == "__main__":
    unittest.main()

