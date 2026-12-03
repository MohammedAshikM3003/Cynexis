"""Host-side mock regression tests for GAL-1 Gallery App state & lifecycle.

Covers all 16 GAL-1G test scenarios:
empty list, ALL/PHOTOS/VIDEOS filters, invalid selection, first/last boundaries,
preview open/close, fullscreen open/close, photo<->video transitions, playback timer
cleanup, seek boundaries, delete cancellation, simulated deletion, repeated
entry/exit, and navigation to Camera/Rover/Arm.
"""

import unittest


class GalleryModelHarness:
    MAX_ITEMS = 12

    def __init__(self, simulation: bool = True):
        self.simulation = simulation
        self.filter_mode = "ALL"
        self.view_mode = "GRID"
        self.selected_id = 0
        self.selected_index = -1
        self.playback_state = "UNAVAILABLE"
        self.playback_pos_s = 0
        self.playback_dur_s = 0
        self.play_timer_active = False
        self.delete_confirm_open = False
        self.active_screen = "GALLERY"
        self.screen_created = True
        self.items = []
        if simulation:
            for i in range(self.MAX_ITEMS):
                is_vid = (i % 3 == 1)
                self.items.append({
                    "id": 101 + i,
                    "is_video": is_vid,
                    "duration_s": 20 if is_vid else 0,
                    "deleted": False,
                })
        self.rebuild_visible()

    def rebuild_visible(self):
        self.visible = []
        for idx, it in enumerate(self.items):
            if it["deleted"]:
                continue
            if self.filter_mode == "PHOTOS" and it["is_video"]:
                continue
            if self.filter_mode == "VIDEOS" and not it["is_video"]:
                continue
            self.visible.append(idx)

        found = -1
        for v, raw in enumerate(self.visible):
            if self.items[raw]["id"] == self.selected_id:
                found = v
                break
        if found < 0 and self.visible and self.view_mode != "GRID":
            found = 0
            self.selected_id = self.items[self.visible[0]]["id"]
        elif not self.visible:
            self.selected_id = 0
            found = -1
        self.selected_index = found

    def set_filter(self, mode: str):
        self.filter_mode = mode
        self.selected_id = 0
        self.selected_index = -1
        self.rebuild_visible()

    def select_card(self, vis_idx: int):
        if vis_idx < 0 or vis_idx >= len(self.visible):
            return False
        self.selected_index = vis_idx
        self.selected_id = self.items[self.visible[vis_idx]]["id"]
        self.view_mode = "PREVIEW"
        return True

    def close_preview(self):
        self.view_mode = "GRID"
        self.delete_confirm_open = False

    def open_fullscreen(self):
        if self.selected_index < 0 or self.selected_index >= len(self.visible):
            return
        it = self.items[self.visible[self.selected_index]]
        self.view_mode = "FULLSCREEN_VIDEO" if it["is_video"] else "FULLSCREEN_PHOTO"
        self.playback_dur_s = it["duration_s"]
        self.playback_pos_s = 0
        self.playback_state = "READY" if (self.simulation and it["is_video"]) else "IDLE"

    def close_fullscreen(self):
        self.play_timer_active = False
        self.view_mode = "PREVIEW"

    def step(self, delta: int):
        nxt = self.selected_index + delta
        if nxt < 0 or nxt >= len(self.visible):
            return
        self.selected_index = nxt
        it = self.items[self.visible[nxt]]
        self.selected_id = it["id"]
        self.play_timer_active = False
        if self.view_mode in ("FULLSCREEN_PHOTO", "FULLSCREEN_VIDEO"):
            self.view_mode = "FULLSCREEN_VIDEO" if it["is_video"] else "FULLSCREEN_PHOTO"
            self.playback_dur_s = it["duration_s"]
            self.playback_pos_s = 0

    def play(self):
        if self.simulation and self.view_mode == "FULLSCREEN_VIDEO":
            self.playback_state = "PLAYING"
            self.play_timer_active = True

    def seek(self, sec: int):
        self.playback_pos_s = max(0, min(self.playback_dur_s, sec))

    def request_delete(self):
        if self.selected_index >= 0:
            self.delete_confirm_open = True

    def cancel_delete(self):
        self.delete_confirm_open = False

    def confirm_delete(self):
        self.delete_confirm_open = False
        if self.simulation and 0 <= self.selected_index < len(self.visible):
            raw = self.visible[self.selected_index]
            self.items[raw]["deleted"] = True
            self.play_timer_active = False
            self.rebuild_visible()
            if not self.visible:
                self.view_mode = "GRID"

    def destroy(self):
        self.play_timer_active = False
        self.screen_created = False

    def switch_to(self, target: str):
        self.destroy()
        self.active_screen = target


class TestGalleryUiHost(unittest.TestCase):
    def test_01_empty_media_list_production_mode(self):
        g = GalleryModelHarness(simulation=False)
        self.assertEqual(len(g.visible), 0)
        self.assertFalse(g.select_card(0))

    def test_02_to_04_filters_all_photos_videos(self):
        g = GalleryModelHarness(simulation=True)
        self.assertEqual(len(g.visible), 12)
        g.set_filter("PHOTOS")
        self.assertEqual(len(g.visible), 8)
        g.set_filter("VIDEOS")
        self.assertEqual(len(g.visible), 4)
        g.set_filter("ALL")
        self.assertEqual(len(g.visible), 12)

    def test_05_invalid_media_selection(self):
        g = GalleryModelHarness(simulation=True)
        self.assertFalse(g.select_card(-1))
        self.assertFalse(g.select_card(99))
        self.assertEqual(g.view_mode, "GRID")

    def test_06_first_and_last_item_navigation(self):
        g = GalleryModelHarness(simulation=True)
        g.select_card(0)
        g.step(-1)
        self.assertEqual(g.selected_index, 0)
        g.select_card(11)
        g.step(1)
        self.assertEqual(g.selected_index, 11)

    def test_07_to_08_preview_and_fullscreen_open_close(self):
        g = GalleryModelHarness(simulation=True)
        g.select_card(0)
        self.assertEqual(g.view_mode, "PREVIEW")
        g.open_fullscreen()
        self.assertEqual(g.view_mode, "FULLSCREEN_PHOTO")
        g.close_fullscreen()
        self.assertEqual(g.view_mode, "PREVIEW")
        g.close_preview()
        self.assertEqual(g.view_mode, "GRID")

    def test_09_to_10_photo_video_transitions(self):
        g = GalleryModelHarness(simulation=True)
        g.select_card(0)  # photo
        g.open_fullscreen()
        self.assertEqual(g.view_mode, "FULLSCREEN_PHOTO")
        g.step(1)  # video
        self.assertEqual(g.view_mode, "FULLSCREEN_VIDEO")
        g.step(-1)  # back to photo
        self.assertEqual(g.view_mode, "FULLSCREEN_PHOTO")

    def test_11_to_12_playback_timer_cleanup_and_seek_boundaries(self):
        g = GalleryModelHarness(simulation=True)
        g.select_card(1)  # video (20s)
        g.open_fullscreen()
        g.play()
        self.assertTrue(g.play_timer_active)
        g.seek(-10)
        self.assertEqual(g.playback_pos_s, 0)
        g.seek(999)
        self.assertEqual(g.playback_pos_s, 20)
        g.close_fullscreen()
        self.assertFalse(g.play_timer_active)

    def test_13_to_14_delete_cancel_and_simulated_delete(self):
        g = GalleryModelHarness(simulation=True)
        g.select_card(0)
        g.request_delete()
        g.cancel_delete()
        self.assertFalse(g.delete_confirm_open)
        self.assertEqual(len(g.visible), 12)
        g.request_delete()
        g.confirm_delete()
        self.assertEqual(len(g.visible), 11)

    def test_15_to_16_repeated_entry_exit_and_navigation(self):
        for _ in range(5):
            g = GalleryModelHarness(simulation=True)
            g.select_card(1)
            g.open_fullscreen()
            g.play()
            g.destroy()
            self.assertFalse(g.play_timer_active)
            self.assertFalse(g.screen_created)

        for target in ("CAMERA", "ROVER", "ARM"):
            g = GalleryModelHarness(simulation=True)
            g.switch_to(target)
            self.assertEqual(g.active_screen, target)


if __name__ == "__main__":
    unittest.main()

