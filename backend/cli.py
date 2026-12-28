import argparse
import json
import sys
from pathlib import Path

from .core.app import Application
from .core.config import AppConfig
from .core.errors import BackendError, ValidationError


def _parse_json(value: str):
    try:
        return json.loads(value)
    except json.JSONDecodeError as exc:
        raise ValidationError(f"Expected a JSON value: {exc}") from exc


def build_parser() -> argparse.ArgumentParser:
    from .profiles import GRADE_BANDS

    parser = argparse.ArgumentParser(prog="you-support-sotoa")
    parser.add_argument("--data-dir", help="Local application data directory")
    subparsers = parser.add_subparsers(dest="command", required=True)

    subparsers.add_parser("init", help="Initialize local storage")

    profile_parser = subparsers.add_parser("profile", help="Manage local learner profiles")
    profile_commands = profile_parser.add_subparsers(dest="profile_command", required=True)
    add_profile = profile_commands.add_parser("add", help="Create a profile")
    add_profile.add_argument("name")
    add_profile.add_argument("--grade-band", choices=GRADE_BANDS, required=True)
    profile_commands.add_parser("list", help="List profiles")
    delete_profile = profile_commands.add_parser("delete", help="Delete a profile")
    delete_profile.add_argument("profile_id")

    content_parser = subparsers.add_parser("content", help="Validate or load lesson content")
    content_commands = content_parser.add_subparsers(dest="content_command", required=True)
    validate_parser = content_commands.add_parser("validate", help="Validate one template JSON file")
    validate_parser.add_argument("path")
    load_parser = content_commands.add_parser("load", help="Load a template by id from the content directory")
    load_parser.add_argument("template_id")

    progress_parser = subparsers.add_parser("progress", help="Record or inspect lesson progress")
    progress_commands = progress_parser.add_subparsers(dest="progress_command", required=True)
    record = progress_commands.add_parser("record", help="Record a lesson attempt")
    record.add_argument("profile_id")
    record.add_argument("lesson_id")
    record.add_argument("--score", type=float, required=True)
    record.add_argument("--max-score", type=float, required=True)
    record.add_argument("--incomplete", action="store_true")
    attempts = progress_commands.add_parser("list", help="List completed lessons")
    attempts.add_argument("profile_id")

    settings_parser = subparsers.add_parser("settings", help="Read and update persistent settings")
    settings_commands = settings_parser.add_subparsers(dest="settings_command", required=True)
    system_get = settings_commands.add_parser("system-get")
    system_get.add_argument("key")
    system_set = settings_commands.add_parser("system-set")
    system_set.add_argument("key")
    system_set.add_argument("value", help="JSON value")
    profile_get = settings_commands.add_parser("profile-get")
    profile_get.add_argument("profile_id")
    profile_get.add_argument("key")
    profile_set = settings_commands.add_parser("profile-set")
    profile_set.add_argument("profile_id")
    profile_set.add_argument("key")
    profile_set.add_argument("value", help="JSON value")

    parent_parser = subparsers.add_parser("parent", help="Manage screen-time policy and activity")
    parent_commands = parent_parser.add_subparsers(dest="parent_command", required=True)
    policy = parent_commands.add_parser("policy")
    policy.add_argument("profile_id")
    policy.add_argument("--limit-minutes", type=int)
    policy.add_argument("--disabled", action="store_true")
    activity = parent_commands.add_parser("activity")
    activity.add_argument("profile_id")
    activity.add_argument("event_type")
    activity.add_argument("--duration-seconds", type=int, default=0)
    status = parent_commands.add_parser("status")
    status.add_argument("profile_id")

    game_parser = subparsers.add_parser("game", help="Inspect registered game metadata")
    game_parser.add_subparsers(dest="game_command", required=True).add_parser("list")
    return parser


def _run(args: argparse.Namespace) -> int:
    config = AppConfig.from_env(data_dir=args.data_dir)
    with Application(config) as app:
        if args.command == "init":
            print(f"Initialized local data at {config.data_dir}")
        elif args.command == "profile":
            from .profiles import ProfileManager

            profiles = ProfileManager(app.database)
            if args.profile_command == "add":
                profile = profiles.create(args.name, args.grade_band)
                print(json.dumps(profile.__dict__, ensure_ascii=False))
            elif args.profile_command == "list":
                print(json.dumps([profile.__dict__ for profile in profiles.list()], ensure_ascii=False))
            else:
                profiles.delete(args.profile_id)
                print(f"Deleted profile {args.profile_id}")
        elif args.command == "content":
            from .content.templates import ContentStore, validate_template

            if args.content_command == "validate":
                try:
                    with Path(args.path).open(encoding="utf-8") as stream:
                        template = validate_template(json.load(stream))
                except json.JSONDecodeError as exc:
                    raise BackendError(f"Invalid template JSON: {exc}") from exc
                except (OSError, UnicodeError) as exc:
                    raise BackendError(f"Unable to read template {args.path}: {exc}") from exc
                print(f"Valid template: {template.template_id} ({len(template.lessons)} lessons)")
            else:
                template = ContentStore(config.resolved_content_dir).load_template(args.template_id)
                print(f"Loaded template: {template.template_id} ({len(template.lessons)} lessons)")
        elif args.command == "progress":
            from .progress import ProgressTracker

            tracker = ProgressTracker(app.database)
            if args.progress_command == "record":
                attempt = tracker.record_attempt(
                    args.profile_id,
                    args.lesson_id,
                    args.score,
                    args.max_score,
                    completed=not args.incomplete,
                )
                print(json.dumps(attempt.__dict__, ensure_ascii=False))
            else:
                print(json.dumps(sorted(tracker.completed_lessons(args.profile_id))))
        elif args.command == "settings":
            from .settings import SettingsStore

            settings = SettingsStore(config.settings_path, app.database)
            if args.settings_command == "system-get":
                print(json.dumps(settings.get_system(args.key)))
            elif args.settings_command == "system-set":
                settings.set_system(args.key, _parse_json(args.value))
                print("System setting saved")
            elif args.settings_command == "profile-get":
                print(json.dumps(settings.get_profile(args.profile_id, args.key)))
            else:
                settings.set_profile(args.profile_id, args.key, _parse_json(args.value))
                print("Profile setting saved")
        elif args.command == "parent":
            from .dealerfuckingsucksaswacs import ParentControls

            controls = ParentControls(app.database)
            if args.parent_command == "policy":
                policy = controls.set_policy(
                    args.profile_id,
                    enabled=not args.disabled,
                    daily_limit_minutes=args.limit_minutes,
                )
                print(json.dumps(policy.__dict__))
            elif args.parent_command == "activity":
                event = controls.record_activity(
                    args.profile_id,
                    args.event_type,
                    duration_seconds=args.duration_seconds,
                )
                print(json.dumps(event.__dict__))
            else:
                print(json.dumps(controls.screen_time_status(args.profile_id).__dict__))
        elif args.command == "game":
            from .games import GameRegistry

            print(json.dumps([game.__dict__ for game in GameRegistry().list()]))
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return _run(args)
    except BackendError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

