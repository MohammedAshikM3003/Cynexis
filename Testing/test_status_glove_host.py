"""Host-side tests for SH-1 Status Glove App UI & controller."""

import os
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DISP_SRC = os.path.join(REPO_ROOT, "Firmware", "Display", "src")


class StatusControllerHarness:
    def __init__(self, sim_enabled: bool = True):
        self.sim_enabled = sim_enabled
        self.glove_connected = sim_enabled
        self.battery_pct = 78 if sim_enabled else -1
        self.brightness = "MED"
        self.vibrator = "MED"
        self.mic_enabled = True
        self.calibrated = sim_enabled
        self.calib_stage = "NONE"
        self.alerts = []
        if sim_enabled:
            self.alerts.append({"type": "VIBRATOR_DISC", "ack": False})
        else:
            self.alerts.append({"type": "WIRELESS_LOST", "ack": False})

    def set_brightness(self, lvl: str) -> bool:
        if not self.glove_connected:
            return False
        self.brightness = lvl
        return True

    def set_vibrator(self, lvl: str) -> bool:
        if not self.glove_connected:
            return False
        self.vibrator = lvl
        return True

    def set_mic(self, enabled: bool) -> bool:
        if not self.glove_connected:
            return False
        self.mic_enabled = enabled
        return True

    def ack_alert(self, atype: str):
        for a in self.alerts:
            if a["type"] == atype:
                a["ack"] = True


class TestStatusGloveHost(unittest.TestCase):
    def test_01_sim_defaults(self):
        c = StatusControllerHarness(sim_enabled=True)
        self.assertEqual(c.battery_pct, 78)
        self.assertEqual(c.brightness, "MED")
        self.assertEqual(c.vibrator, "MED")
        self.assertTrue(c.mic_enabled)
        self.assertEqual(len(c.alerts), 1)

    def test_02_prod_offline_defaults(self):
        c = StatusControllerHarness(sim_enabled=False)
        self.assertFalse(c.glove_connected)
        self.assertEqual(c.battery_pct, -1)
        self.assertFalse(c.set_brightness("HIGH"))
        self.assertFalse(c.set_vibrator("LOW"))
        self.assertFalse(c.set_mic(False))

    def test_03_controls_and_ack(self):
        c = StatusControllerHarness(sim_enabled=True)
        self.assertTrue(c.set_brightness("HIGH"))
        self.assertTrue(c.set_vibrator("LOW"))
        self.assertTrue(c.set_mic(False))
        self.assertEqual((c.brightness, c.vibrator, c.mic_enabled), ("HIGH", "LOW", False))
        c.ack_alert("VIBRATOR_DISC")
        self.assertTrue(c.alerts[0]["ack"])

    def test_04_source_registration_and_prod_default(self):
        with open(os.path.join(DISP_SRC, "system", "status_controller.h"), "r", encoding="utf-8") as f:
            self.assertIn("#define STATUS_UI_SIMULATION 0", f.read())
        with open(os.path.join(DISP_SRC, "ui", "ui.cpp"), "r", encoding="utf-8") as f:
            ui_txt = f.read()
        self.assertIn("SCREEN_STATUS", ui_txt)
        self.assertIn("ui_status_glove_create", ui_txt)
        self.assertIn("ui_status_glove_destroy", ui_txt)

    def test_05_ui_matches_reference_sections(self):
        with open(os.path.join(DISP_SRC, "ui", "ui_status_glove.cpp"), "r", encoding="utf-8") as f:
            txt = f.read()
        for token in ("STATUS GLOVE", r"DISPLAY\nBRIGHTNESS", r"VIBRATOR\nMOTOR", "MICROPHONE",
                      r"CALIBRATE\nGLOVE", "SCREEN_CAMERA", "SCREEN_ROVER", "SCREEN_ARM"):
            self.assertIn(token, txt)


if __name__ == "__main__":
    unittest.main()
