"""Host-side executable state-machine and lifecycle tests for DEM-1 Demo App.

Covers all 20 DEM-1G test requirements:
1. All six demo modes, 2. Default selection, 3. Description updates,
4. Step definitions, 5. Start behavior, 6. Duplicate start prevention,
7. Pause & resume, 8. Frozen progress while paused, 9. Stop during init,
10. Stop during running, 11. Stop during pause, 12. Completion at 100%,
13. Restart after completion, 14. Mode locking, 15. Simulated error handling,
16. Recovery after error, 17. Navigation during execution,
18. Timer & object cleanup, 19. Repeated entry/exit,
20. Production simulation-disabled behavior.
"""

import os
import unittest


class DemoControllerHarness:
    MODES = {
        "FULL_SYSTEM": [
            ("System initialization (sim)", 900),
            ("Rover demonstration (sim)", 1100),
            ("Arm demonstration (sim)", 1100),
            ("Camera demonstration (sim)", 1000),
            ("Glove demonstration (sim)", 1000),
            ("Assistant demonstration (sim)", 1100),
        ],
        "ROVER": [
            ("Readiness check (sim)", 700),
            ("Forward movement (sim)", 1000),
            ("Reverse movement (sim)", 1000),
            ("Turning simulation (sim)", 1000),
            ("Stop simulation (sim)", 700),
        ],
        "ARM": [
            ("Readiness check (sim)", 700),
            ("Joint movement (sim)", 1100),
            ("Gripper simulation (sim)", 1000),
            ("Safe position (sim)", 800),
        ],
        "CAMERA": [
            ("Readiness check (sim)", 700),
            ("Pan simulation (sim)", 1000),
            ("Tilt simulation (sim)", 1000),
            ("Center position (sim)", 800),
        ],
        "GLOVE": [
            ("Connection check (sim)", 800),
            ("Gesture recognition (sim)", 1100),
            ("Control verification (sim)", 900),
        ],
        "ASSISTANT": [
            ("Microphone readiness (sim)", 800),
            ("Speech recognition (sim)", 1000),
            ("Intent processing (sim)", 900),
            ("AI response (sim)", 1000),
        ],
    }

    DESCS = {
        "FULL_SYSTEM": "Simulated end-to-end showcase across all subsystems.",
        "ROVER": "Simulated drive, turn, and safe stop sequence.",
        "ARM": "Simulated multi-joint, gripper, and home sequence.",
        "CAMERA": "Simulated pan, tilt, and center alignment sequence.",
        "GLOVE": "Simulated glove link and gesture control sequence.",
        "ASSISTANT": "Simulated mic readiness, STT, intent, and reply.",
    }

    def __init__(self, sim_enabled: bool = True):
        self.sim_enabled = sim_enabled
        self.mode = "FULL_SYSTEM"
        self.state = "IDLE"
        self.current_step = 0
        self.completed_steps = 0
        self.total_steps = len(self.MODES[self.mode])
        self.progress_pct = 0
        self.step_elapsed_ms = 0
        self.init_elapsed_ms = 0
        self.last_tick_ms = 0
        self.timer_active = False
        self.screen_alive = True

    def is_locked(self) -> bool:
        return self.state in ("INITIALIZING", "RUNNING", "PAUSED", "STOPPING")

    def select_mode(self, mode: str) -> bool:
        if mode not in self.MODES or self.is_locked():
            return False
        self.mode = mode
        self.state = "IDLE"
        self.current_step = 0
        self.completed_steps = 0
        self.total_steps = len(self.MODES[mode])
        self.progress_pct = 0
        self.step_elapsed_ms = 0
        return True

    def start(self, now_ms: int) -> bool:
        if self.state not in ("IDLE", "STOPPED", "COMPLETED") or not self.sim_enabled:
            return False
        self.state = "INITIALIZING"
        self.current_step = 0
        self.completed_steps = 0
        self.total_steps = len(self.MODES[self.mode])
        self.progress_pct = 0
        self.step_elapsed_ms = 0
        self.init_elapsed_ms = 0
        self.last_tick_ms = now_ms
        self.timer_active = True
        return True

    def pause(self) -> bool:
        if self.state != "RUNNING":
            return False
        self.state = "PAUSED"
        self.timer_active = False
        return True

    def resume(self, now_ms: int) -> bool:
        if self.state != "PAUSED":
            return False
        self.last_tick_ms = now_ms
        self.state = "RUNNING"
        self.timer_active = True
        return True

    def stop(self) -> bool:
        if self.state not in ("INITIALIZING", "RUNNING", "PAUSED"):
            return False
        self.state = "STOPPED"
        self.current_step = 0
        self.completed_steps = 0
        self.progress_pct = 0
        self.step_elapsed_ms = 0
        self.timer_active = False
        return True

    def inject_fault(self):
        self.state = "ERROR"
        self.timer_active = False

    def recover(self) -> bool:
        if self.state != "ERROR":
            return False
        self.state = "IDLE"
        self.current_step = 0
        self.completed_steps = 0
        self.progress_pct = 0
        return True

    def tick(self, now_ms: int):
        if not self.sim_enabled or self.state not in ("INITIALIZING", "RUNNING"):
            return
        dt = min(500, (now_ms - self.last_tick_ms) & 0xFFFFFFFF)
        self.last_tick_ms = now_ms
        steps = self.MODES[self.mode]
        if self.state == "INITIALIZING":
            self.init_elapsed_ms += dt
            if self.init_elapsed_ms >= 400:
                self.state = "RUNNING"
                self.current_step = 1
                self.step_elapsed_ms = 0
            return
        self.step_elapsed_ms += dt
        dur = steps[self.current_step - 1][1]
        if self.step_elapsed_ms >= dur:
            self.completed_steps = self.current_step
            self.progress_pct = (self.completed_steps * 100 + self.total_steps // 2) // self.total_steps
            if self.completed_steps >= self.total_steps:
                self.state = "COMPLETED"
                self.progress_pct = 100
                self.timer_active = False
            else:
                self.current_step += 1
                self.step_elapsed_ms = 0

    def destroy(self):
        if self.is_locked():
            self.stop()
        self.timer_active = False
        self.screen_alive = False


class TestDemoUiHost(unittest.TestCase):
    def test_01_to_04_modes_default_descriptions_steps(self):
        d = DemoControllerHarness(sim_enabled=True)
        self.assertEqual(d.mode, "FULL_SYSTEM")
        expected_counts = {"FULL_SYSTEM": 6, "ROVER": 5, "ARM": 4, "CAMERA": 4, "GLOVE": 3, "ASSISTANT": 4}
        for m, cnt in expected_counts.items():
            self.assertTrue(d.select_mode(m))
            self.assertEqual(d.total_steps, cnt)
            self.assertIn("Simulated", d.DESCS[m])

    def test_05_to_08_start_duplicate_pause_resume_frozen_progress(self):
        d = DemoControllerHarness(sim_enabled=True)
        self.assertTrue(d.start(0))
        self.assertFalse(d.start(10))  # duplicate start prevented
        d.tick(400)  # finish init -> step 1 running
        self.assertEqual(d.state, "RUNNING")
        self.assertEqual(d.current_step, 1)
        self.assertEqual(d.progress_pct, 0)
        d.tick(900)  # step 1 (900ms) -> 1300 total, 900 in step 1 -> completed step 1 = 17%
        d.tick(1300)
        self.assertEqual(d.completed_steps, 1)
        self.assertEqual(d.progress_pct, 17)

        self.assertTrue(d.pause())
        pct_before = d.progress_pct
        step_before = d.current_step
        d.tick(5000)  # frozen while paused
        self.assertEqual(d.progress_pct, pct_before)
        self.assertEqual(d.current_step, step_before)
        self.assertTrue(d.resume(5000))
        self.assertEqual(d.state, "RUNNING")

    def test_09_to_11_stop_during_init_running_pause(self):
        d = DemoControllerHarness(sim_enabled=True)
        d.start(0)
        self.assertEqual(d.state, "INITIALIZING")
        self.assertTrue(d.stop())
        self.assertEqual(d.state, "STOPPED")
        self.assertEqual(d.progress_pct, 0)

        d.start(100)
        d.tick(500)
        self.assertEqual(d.state, "RUNNING")
        self.assertTrue(d.stop())
        self.assertEqual(d.state, "STOPPED")

        d.start(200)
        d.tick(600)
        d.pause()
        self.assertTrue(d.stop())
        self.assertEqual(d.state, "STOPPED")

    def test_12_to_14_completion_restart_and_mode_locking(self):
        d = DemoControllerHarness(sim_enabled=True)
        d.select_mode("GLOVE")  # 3 steps: 800, 1100, 900
        d.start(0)
        self.assertFalse(d.select_mode("ROVER"))  # locked
        t = 0
        while d.state != "COMPLETED":
            t += 400
            d.tick(t)
        self.assertEqual(d.progress_pct, 100)
        self.assertFalse(d.timer_active)
        self.assertTrue(d.select_mode("ROVER"))
        self.assertTrue(d.start(t))

    def test_15_to_16_fault_and_recovery(self):
        d = DemoControllerHarness(sim_enabled=True)
        d.start(0)
        d.tick(400)
        d.inject_fault()
        self.assertEqual(d.state, "ERROR")
        self.assertFalse(d.start(500))  # blocked until recovery
        self.assertTrue(d.recover())
        self.assertEqual(d.state, "IDLE")
        self.assertTrue(d.start(600))

    def test_17_to_19_navigation_cleanup_and_repeated_entry_exit(self):
        for _ in range(10):
            d = DemoControllerHarness(sim_enabled=True)
            d.start(0)
            d.tick(400)
            d.destroy()
            self.assertEqual(d.state, "STOPPED")
            self.assertFalse(d.timer_active)
            self.assertFalse(d.screen_alive)

    def test_20_production_simulation_disabled_and_source_check(self):
        d = DemoControllerHarness(sim_enabled=False)
        self.assertFalse(d.start(0))
        self.assertEqual(d.state, "IDLE")
        # Source inspection (explicitly distinguished from executable behavior tests above)
        root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        hdr = open(os.path.join(root, "Firmware/Display/src/system/demo_controller.h"), encoding="utf-8").read()
        self.assertIn("#define DEMO_UI_SIMULATION 0", hdr)


if __name__ == "__main__":
    unittest.main()

