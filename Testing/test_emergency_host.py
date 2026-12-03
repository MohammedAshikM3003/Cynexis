"""Host-side tests for EMG-1 Emergency App UI & controller."""

import os
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DISP_SRC = os.path.join(REPO_ROOT, "Firmware", "Display", "src")


class EmergencyControllerHarness:
    def __init__(self, sim_enabled: bool = True):
        self.sim_enabled = sim_enabled
        self.stop_latched = False
        self.sos_sent = False
        self.sos_count = 0
        self.subsys = ["READY" if sim_enabled else "OFFLINE"] * 5

    def trigger_stop(self):
        self.stop_latched = True
        self.subsys = ["STOPPED"] * 5

    def send_sos(self):
        self.sos_sent = True
        self.sos_count += 1

    def reset(self) -> bool:
        if not self.stop_latched and not self.sos_sent:
            return False
        self.stop_latched = False
        self.sos_sent = False
        self.subsys = ["READY" if self.sim_enabled else "OFFLINE"] * 5
        return True


class TestEmergencyHost(unittest.TestCase):
    def test_01_sim_and_prod_defaults(self):
        sim = EmergencyControllerHarness(sim_enabled=True)
        self.assertEqual(sim.subsys, ["READY"] * 5)
        prod = EmergencyControllerHarness(sim_enabled=False)
        self.assertEqual(prod.subsys, ["OFFLINE"] * 5)

    def test_02_estop_sos_and_reset(self):
        c = EmergencyControllerHarness(sim_enabled=True)
        self.assertFalse(c.reset())
        c.trigger_stop()
        self.assertTrue(c.stop_latched)
        self.assertEqual(c.subsys, ["STOPPED"] * 5)
        c.send_sos()
        self.assertEqual(c.sos_count, 1)
        self.assertTrue(c.reset())
        self.assertFalse(c.stop_latched)
        self.assertEqual(c.subsys, ["READY"] * 5)

    def test_03_source_registration_and_prod_default(self):
        with open(os.path.join(DISP_SRC, "system", "emergency_controller.h"), "r", encoding="utf-8") as f:
            self.assertIn("#define EMERGENCY_UI_SIMULATION 0", f.read())
        with open(os.path.join(DISP_SRC, "ui", "ui.cpp"), "r", encoding="utf-8") as f:
            ui_txt = f.read()
        self.assertIn("SCREEN_EMERGENCY", ui_txt)
        self.assertIn("ui_emergency_create", ui_txt)
        self.assertIn("ui_emergency_destroy", ui_txt)

    def test_04_ui_matches_reference_sections(self):
        with open(os.path.join(DISP_SRC, "ui", "ui_emergency.cpp"), "r", encoding="utf-8") as f:
            txt = f.read()
        for token in ("EMERGENCY", "EMERGENCY STOP", "SYSTEM STATUS", "SEND SOS",
                      "RESET EMERGENCY", "SCREEN_CAMERA", "SCREEN_ROVER", "SCREEN_ARM"):
            self.assertIn(token, txt)


if __name__ == "__main__":
    unittest.main()

