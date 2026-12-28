import json
import logging
import math
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from datetime import date, datetime, timezone
from io import StringIO
from pathlib import Path

from backend.cli import main
from backend.content.templates import ContentStore, validate_template
from backend.core.app import Application
from backend.core.config import AppConfig
from backend.core.errors import (
    ConfigurationError,
    LifecycleError,
    NotFoundError,
    ValidationError,
)
from backend.core.logging import configure_logging
from backend.dealerfuckingsucksaswacs import EventBus, ParentControls
from backend.games import GameManager, GameMetadata, GameRegistry
from backend.profiles import GRADE_BANDS, ProfileManager
from backend.progress import ProgressTracker
from backend.settings import SettingsStore


def example_template():
    return {
        "schema_version": 1,
        "template_id": "counting",
        "grade_band": "VPK",
        "subject": "Mathematics",
        "title": "Counting",
        "lessons": [
            {
                "id": "count-to-three",
                "title": "Count to three",
                "difficulty": "easy",
                "metadata": {"estimated_minutes": 5},
                "questions": [
                    {
                        "id": "q1",
                        "prompt": "How many stars?",
                        "answers": ["2", "3"],
                        "correct_answer": "3",
                        "explanation": "There are three stars.",
                    }
                ],
            }
        ],
    }


class BackendTestCase(unittest.TestCase):
    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp_dir.cleanup)
        self.data_dir = Path(self.temp_dir.name)
        self.app = Application(AppConfig.from_env(data_dir=self.data_dir)).start()
        self.addCleanup(self.app.close)
        self.profiles = ProfileManager(self.app.database)

    def create_profile(self, name="Learner"):
        return self.profiles.create(name, "Grade 1", {"reading_support": True})


class CoreAndProfileTests(BackendTestCase):
    def test_logging_configuration(self):
        logger = logging.getLogger("backend")
        previous_level = logger.level
        try:
            self.assertIs(configure_logging(logging.INFO), logger)
            self.assertEqual(logger.level, logging.INFO)
        finally:
            logger.setLevel(previous_level)

    def test_application_lifecycle_and_profile_crud(self):
        app = Application(AppConfig.from_env(data_dir=self.data_dir / "other"))
        with self.assertRaises(LifecycleError):
            _ = app.database
        with app:
            self.assertTrue(app.config.database_path.exists())
        with self.assertRaises(LifecycleError):
            _ = app.database

        profile = self.profiles.create("  Ada  ", "Grade 2", {"audio": True})
        self.assertEqual(profile.name, "Ada")
        self.assertEqual(self.profiles.get(profile.id).preferences, {"audio": True})
        updated = self.profiles.update(profile.id, grade_band="Grades 6-8")
        self.assertEqual(updated.grade_band, "Grades 6-8")
        self.assertEqual(len(self.profiles.list()), 1)
        self.profiles.delete(profile.id)
        with self.assertRaises(NotFoundError):
            self.profiles.get(profile.id)

    def test_profiles_validate_grade_band_and_name(self):
        self.assertEqual(len(GRADE_BANDS), 9)
        with self.assertRaises(ValidationError):
            self.profiles.create(" ", "Grade 1")
        with self.assertRaises(ValidationError):
            self.profiles.create("Learner", "Grade 9")


class ContentTests(BackendTestCase):
    def test_template_validation_and_lazy_load(self):
        template = validate_template(example_template())
        self.assertEqual(template.lessons[0].questions[0].correct_answer, "3")
        content = self.data_dir / "content"
        content.mkdir(exist_ok=True)
        (content / "counting.json").write_text(json.dumps(example_template()), encoding="utf-8")
        loaded = ContentStore(content).load_template("counting")
        self.assertEqual(loaded.subject, "Mathematics")
        with self.assertRaises(NotFoundError):
            ContentStore(content).load_template("missing")

    def test_invalid_templates_are_rejected(self):
        malformed = example_template()
        malformed["lessons"][0]["questions"][0]["correct_answer"] = "4"
        with self.assertRaises(ValidationError):
            validate_template(malformed)
        malformed = example_template()
        malformed["grade_band"] = "Grade 9"
        with self.assertRaises(ValidationError):
            validate_template(malformed)


class PersistenceTests(BackendTestCase):
    def test_settings_and_progress_persist(self):
        profile = self.create_profile()
        settings = SettingsStore(self.app.config.settings_path, self.app.database)
        settings.set_system("language", "en")
        settings.set_profile(profile.id, "font_scale", 1.25)
        self.assertEqual(settings.get_system("language"), "en")
        self.assertEqual(settings.get_profile(profile.id, "font_scale"), 1.25)

        tracker = ProgressTracker(self.app.database)
        tracker.record_attempt(profile.id, "lesson-1", 2, 3, completed=False)
        tracker.record_attempt(profile.id, "lesson-1", 3, 3, completed=True)
        self.assertEqual(len(tracker.list_attempts(profile.id, "lesson-1")), 2)
        self.assertEqual(tracker.completed_lessons(profile.id), {"lesson-1"})

        self.app.close()
        self.app.start()
        self.assertEqual(
            SettingsStore(self.app.config.settings_path, self.app.database).get_system("language"),
            "en",
        )
        self.assertEqual(ProgressTracker(self.app.database).completed_lessons(profile.id), {"lesson-1"})

    def test_settings_report_corrupt_json(self):
        path = self.app.config.settings_path
        path.write_text("{broken", encoding="utf-8")
        settings = SettingsStore(path, self.app.database)
        with self.assertRaises(ConfigurationError):
            settings.get_system("anything")

    def test_progress_rejects_invalid_scores(self):
        profile = self.create_profile()
        tracker = ProgressTracker(self.app.database)
        with self.assertRaises(ValidationError):
            tracker.record_attempt(profile.id, "lesson", math.nan, 10)
        with self.assertRaises(ValidationError):
            tracker.record_attempt(profile.id, "lesson", 1, 0)


class ParentControlsTests(BackendTestCase):
    def test_policy_activity_and_event_delivery(self):
        profile = self.create_profile()
        bus = EventBus()
        received = []
        bus.subscribe(received.append)
        controls = ParentControls(self.app.database, bus)
        controls.set_policy(profile.id, daily_limit_minutes=1)
        controls.record_activity(
            profile.id,
            "lesson_completed",
            duration_seconds=45,
            occurred_at=datetime(2025, 1, 2, 12, tzinfo=timezone.utc),
        )
        controls.record_activity(
            profile.id,
            "game_started",
            duration_seconds=20,
            occurred_at=datetime(2025, 1, 2, 13, tzinfo=timezone.utc),
        )
        status = controls.screen_time_status(profile.id, on_date=date(2025, 1, 2))
        self.assertFalse(status.allowed)
        self.assertEqual(status.used_seconds, 65)
        self.assertEqual(len(received), 2)
        self.assertEqual(len(controls.list_activity(profile.id)), 2)

    def test_policy_can_be_unlimited_and_activity_is_validated(self):
        profile = self.create_profile()
        controls = ParentControls(self.app.database)
        controls.set_policy(profile.id, enabled=False)
        self.assertTrue(controls.screen_time_status(profile.id).allowed)
        with self.assertRaises(ValidationError):
            controls.record_activity(profile.id, "keystrokes")


class GameTests(unittest.TestCase):
    def test_registry_and_launch_lifecycle(self):
        class Session:
            def __init__(self):
                self.closed = False

            def close(self):
                self.closed = True

        class Launcher:
            def __init__(self):
                self.session = Session()

            def launch(self):
                return self.session

        registry = GameRegistry()
        launcher = Launcher()
        registry.register(GameMetadata("sample", "Sample game"), launcher)
        manager = GameManager(registry)
        session = manager.launch("sample")
        self.assertEqual(manager.running_games(), ("sample",))
        manager.close("sample")
        self.assertTrue(session.closed)
        self.assertEqual(manager.running_games(), ())

    def test_metadata_without_game_implementation_does_not_fake_launch(self):
        registry = GameRegistry()
        registry.register(GameMetadata("planned", "Planned game"))
        with self.assertRaises(NotFoundError):
            GameManager(registry).launch("planned")


class CliTests(BackendTestCase):
    def test_cli_profile_progress_and_error_output(self):
        stdout = StringIO()
        with redirect_stdout(stdout):
            self.assertEqual(
                main(["--data-dir", str(self.data_dir), "profile", "add", "CLI learner", "--grade-band", "VPK"]),
                0,
            )
        profile = json.loads(stdout.getvalue())
        stdout = StringIO()
        with redirect_stdout(stdout):
            self.assertEqual(
                main(
                    [
                        "--data-dir",
                        str(self.data_dir),
                        "progress",
                        "record",
                        profile["id"],
                        "intro",
                        "--score",
                        "1",
                        "--max-score",
                        "1",
                    ]
                ),
                0,
            )
        self.assertIn("intro", stdout.getvalue())

        stderr = StringIO()
        with redirect_stderr(stderr):
            self.assertEqual(
                main(
                    [
                        "--data-dir",
                        str(self.data_dir),
                        "progress",
                        "list",
                        "missing-profile",
                    ]
                ),
                2,
            )
        self.assertIn("Profile not found", stderr.getvalue())

    def test_cli_content_settings_and_parent_commands(self):
        sample = Path(__file__).parents[1] / "content_samples" / "counting.json"
        stdout = StringIO()
        with redirect_stdout(stdout):
            self.assertEqual(
                main(
                    [
                        "--data-dir",
                        str(self.data_dir),
                        "content",
                        "validate",
                        str(sample),
                    ]
                ),
                0,
            )
        self.assertIn("Valid template: counting", stdout.getvalue())

        profile = self.create_profile()
        stderr = StringIO()
        with redirect_stderr(stderr):
            self.assertEqual(
                main(
                    [
                        "--data-dir",
                        str(self.data_dir),
                        "settings",
                        "system-set",
                        "bad",
                        "not-json",
                    ]
                ),
                2,
            )
        self.assertIn("Expected a JSON value", stderr.getvalue())

        stdout = StringIO()
        with redirect_stdout(stdout):
            self.assertEqual(
                main(
                    [
                        "--data-dir",
                        str(self.data_dir),
                        "parent",
                        "policy",
                        profile.id,
                        "--limit-minutes",
                        "10",
                    ]
                ),
                0,
            )
        self.assertIn('"daily_limit_minutes": 10', stdout.getvalue())


if __name__ == "__main__":
    unittest.main()

