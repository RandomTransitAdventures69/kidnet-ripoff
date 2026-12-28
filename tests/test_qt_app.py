import os
import tempfile
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PySide6.QtWidgets import (
    QApplication,
    QButtonGroup,
    QCheckBox,
    QComboBox,
    QLabel,
    QLineEdit,
    QListWidget,
    QPushButton,
)
from PySide6.QtCore import Qt

from backend.core.app import Application
from backend.core.config import AppConfig
from backend.profiles import ProfileManager
from backend.progress import ProgressTracker
from backend.settings import SettingsStore
from kidnet.window import KidNetWindow, SkyBanner


class NativeAppTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt_app = QApplication.instance() or QApplication([])
        cls.content_dir = Path(__file__).parents[1] / "content_samples"

    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp_dir.cleanup)
        config = AppConfig.from_env(
            data_dir=self.temp_dir.name,
            content_dir=self.content_dir,
        )
        self.backend = Application(config).start()
        self.addCleanup(self.backend.close)
        self.window = KidNetWindow(self.backend)
        self.addCleanup(self.window.close)

    def test_first_run_onboarding_creates_profile_and_enters_home(self):
        self.assertEqual(self.window.current_route, "oobe")
        name = self.window.findChild(QLineEdit, "oobeName")
        grade = self.window.findChild(QComboBox, "oobeGrade")
        self.assertIsNotNone(name)
        self.assertIsNotNone(grade)
        name.setText("Learner")
        grade.setCurrentText("Grade 2")
        create = next(button for button in self.window.findChildren(QPushButton) if button.text() == "Create learner profile")
        create.click()
        self.assertEqual(self.window.current_route, "home")
        self.assertEqual(self.window.active_profile.name, "Learner")
        self.assertEqual(self.window.active_profile.grade_band, "Grade 2")

    def test_native_lesson_flow_records_progress(self):
        profile = ProfileManager(self.backend.database).create("Ada", "VPK")
        self.window.active_profile = profile
        self.window.navigate("lessons")
        listing = self.window.findChild(QListWidget)
        self.assertEqual(listing.count(), 9)

        listing.setCurrentRow(0)
        template_id, lesson_id = listing.currentItem().data(Qt.ItemDataRole.UserRole)
        template = self.window.content.load_template(template_id)
        lesson = next(lesson for lesson in template.lessons if lesson.id == lesson_id)
        self.window._open_selected_lesson(listing)
        groups = self.window.findChildren(QButtonGroup)
        self.assertEqual(len(groups), len(lesson.questions))
        for question, group in zip(lesson.questions, groups):
            next(
                button for button in group.buttons()
                if button.property("answer") == question.correct_answer
            ).click()
        submit = next(button for button in self.window.findChildren(QPushButton) if button.text() == "Check my answers")
        submit.click()

        tracker = ProgressTracker(self.backend.database)
        self.assertIn(lesson_id, tracker.completed_lessons(profile.id))
        self.assertEqual(tracker.list_attempts(profile.id, lesson_id)[0].score, len(lesson.questions))
        self.assertTrue(any("Progress saved" in label.text() for label in self.window.findChildren(QLabel)))

    def test_settings_and_parent_policy_use_existing_stores(self):
        profile = ProfileManager(self.backend.database).create("Sam", "Grade 1")
        self.window.active_profile = profile
        self.window._save_parent_policy(True, 35, QLabel())
        self.assertEqual(self.window.parents.get_policy(profile.id).daily_limit_minutes, 35)

        self.window.navigate("settings")
        checkboxes = self.window.findChildren(QCheckBox)
        checkboxes[0].setChecked(True)
        labels = self.window.findChildren(QLabel)
        notice = next(label for label in labels if label.text() == "")
        self.window._save_settings(*checkboxes[:4], notice)
        store = SettingsStore(self.backend.config.settings_path, self.backend.database)
        self.assertTrue(store.get_system("audio_enabled"))
        self.assertIsNotNone(store.get_profile(profile.id, "large_text"))

    def test_profile_selection_persists_active_learner(self):
        first = ProfileManager(self.backend.database).create("Alex", "Grade 1")
        second = ProfileManager(self.backend.database).create("Casey", "Grade 4")
        self.window.active_profile = first
        self.window.navigate("profiles")
        listing = self.window.findChild(QListWidget)
        listing.setCurrentRow(1)
        self.window._select_listed_profile(listing)
        self.assertEqual(self.window.active_profile.id, second.id)
        self.assertEqual(
            SettingsStore(self.backend.config.settings_path, self.backend.database).get_system("active_profile_id"),
            second.id,
        )

    def test_native_window_shows_and_all_primary_routes_open(self):
        profile = ProfileManager(self.backend.database).create("Riley", "Grade 3")
        self.window.active_profile = profile
        self.window.navigate("home")
        self.window.show()
        self.qt_app.processEvents()
        self.assertTrue(self.window.isVisible())
        first_tile = next(
            button for button in self.window.findChildren(QPushButton)
            if button.text().startswith("📚")
        )
        banner = self.window.findChild(SkyBanner)
        self.assertIsNotNone(banner)
        self.assertFalse(banner.pixmap.isNull())
        first_tile.setFocus()
        self.assertTrue(self.window._move_button_focus(first_tile, (1, 0)))
        self.assertNotEqual(self.window.focusWidget(), first_tile)
        for route in ("home", "lessons", "profiles", "parents", "games", "settings"):
            self.window.navigate(route)
            self.qt_app.processEvents()
            self.assertEqual(self.window.current_route, route)
            self.assertIsNotNone(self.window.stack.currentWidget())

    def test_home_shortcuts_fit_common_window_sizes(self):
        profile = ProfileManager(self.backend.database).create("Jordan", "Grade 2")
        self.window.active_profile = profile
        self.window.navigate("home")
        self.window.show()

        for width, height in ((820, 600), (1024, 768)):
            self.window.resize(width, height)
            self.qt_app.processEvents()
            page = self.window.stack.currentWidget()
            tiles = sorted(
                self.window.findChildren(QPushButton, "homeTile"),
                key=lambda tile: tile.x(),
            )
            self.assertEqual(len(tiles), 3)
            self.assertTrue(all(tile.y() == tiles[0].y() for tile in tiles))
            self.assertTrue(all(tile.height() == tiles[0].height() for tile in tiles))
            self.assertLessEqual(tiles[-1].geometry().right(), page.width())
            self.assertTrue(all(
                right.x() - left.geometry().right() - 1 >= 8
                for left, right in zip(tiles, tiles[1:])
            ))

        self.window.resize(820, 600)
        self.window.navigate("profiles")
        self.qt_app.processEvents()
        page = self.window.stack.currentWidget()
        action_labels = {"Add learner", "Edit selected", "Use selected", "Delete selected"}
        actions = [
            button for button in self.window.findChildren(QPushButton)
            if button.text() in action_labels
        ]
        self.assertTrue(all(button is not None for button in actions))
        self.assertTrue(all(button.geometry().right() < page.width() for button in actions))


if __name__ == "__main__":
    unittest.main()
