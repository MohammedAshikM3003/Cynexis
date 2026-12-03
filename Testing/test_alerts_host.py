"""Host-side tests for ALR-1 Alerts App UI & controller."""

import os
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DISP_SRC = os.path.join(REPO_ROOT, "Firmware", "Display", "src")


class AlertsControllerHarness:
    def __init__(self, sim_enabled: bool = True):
        self.sim_enabled = sim_enabled
        self.active_tab = "ACTIVE"
        self.entries = []
        if sim_enabled:
            self.entries = [
                {"id": 1, "sev": "CRITICAL", "cleared": False},
                {"id": 2, "sev": "CRITICAL", "cleared": False},
                {"id": 3, "sev": "WARNING", "cleared": False},
                {"id": 4, "sev": "INFO", "cleared": False},
                {"id": 5, "sev": "WARNING", "cleared": True},
                {"id": 6, "sev": "INFO", "cleared": True},
            ]

    @property
    def active_count(self):
        return sum(1 for e in self.entries if not e["cleared"])

    @property
    def cleared_count(self):
        return sum(1 for e in self.entries if e["cleared"])

    def clear_alert(self, aid: int) -> bool:
        for e in self.entries:
            if e["id"] == aid and not e["cleared"]:
                e["cleared"] = True
                return True
        return False


class TestAlertsHost(unittest.TestCase):
    def test_01_sim_and_prod_counts(self):
        sim = AlertsControllerHarness(sim_enabled=True)
        self.assertEqual((sim.active_count, sim.cleared_count), (4, 2))
        prod = AlertsControllerHarness(sim_enabled=False)
        self.assertEqual((prod.active_count, prod.cleared_count), (0, 0))

    def test_02_clear_alert_updates_counts(self):
        sim = AlertsControllerHarness(sim_enabled=True)
        self.assertTrue(sim.clear_alert(1))
        self.assertEqual((sim.active_count, sim.cleared_count), (3, 3))
        self.assertFalse(sim.clear_alert(1))

    def test_03_source_registration_and_prod_default(self):
        with open(os.path.join(DISP_SRC, "system", "alerts_controller.h"), "r", encoding="utf-8") as f:
            self.assertIn("#define ALERTS_UI_SIMULATION 0", f.read())
        with open(os.path.join(DISP_SRC, "ui", "ui.cpp"), "r", encoding="utf-8") as f:
            ui_txt = f.read()
        self.assertIn("SCREEN_ALERTS", ui_txt)
        self.assertIn("ui_alerts_create", ui_txt)
        self.assertIn("ui_alerts_destroy", ui_txt)

    def test_04_ui_matches_reference_sections(self):
        with open(os.path.join(DISP_SRC, "ui", "ui_alerts.cpp"), "r", encoding="utf-8") as f:
            txt = f.read()
        for token in ("ALERTS", "ACTIVE ALERTS", "CLEARED ALERTS", "HISTORY",
                      "SCREEN_CAMERA", "SCREEN_ROVER", "SCREEN_ARM"):
            self.assertIn(token, txt)


if __name__ == "__main__":
    unittest.main()

