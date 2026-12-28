from dataclasses import dataclass
from datetime import date, datetime, time, timedelta, timezone
from typing import Callable

from ..core.errors import NotFoundError, ValidationError
from ..profiles import ProfileManager, utc_now
from ..storage.database import Database


ACTIVITY_TYPES = frozenset(
    {"lesson_started", "lesson_completed", "game_started", "session_ended"}
)


@dataclass(frozen=True)
class ActivityEvent:
    profile_id: str
    event_type: str
    duration_seconds: int
    occurred_at: str


@dataclass(frozen=True)
class ScreenTimePolicy:
    profile_id: str
    enabled: bool
    daily_limit_minutes: int | None
    updated_at: str


@dataclass(frozen=True)
class ScreenTimeStatus:
    allowed: bool
    used_seconds: int
    limit_seconds: int | None
    remaining_seconds: int | None


class EventBus:
    def __init__(self):
        self._subscribers: list[Callable[[ActivityEvent], None]] = []

    def subscribe(self, callback: Callable[[ActivityEvent], None]) -> Callable[[], None]:
        self._subscribers.append(callback)

        def unsubscribe() -> None:
            if callback in self._subscribers:
                self._subscribers.remove(callback)

        return unsubscribe

    def publish(self, event: ActivityEvent) -> None:
        for callback in tuple(self._subscribers):
            callback(event)


class ParentControls:
    def __init__(self, database: Database, events: EventBus | None = None):
        self.database = database
        self.events = events or EventBus()

    def set_policy(
        self,
        profile_id: str,
        *,
        enabled: bool = True,
        daily_limit_minutes: int | None = None,
    ) -> ScreenTimePolicy:
        ProfileManager(self.database).get(profile_id)
        if not isinstance(enabled, bool):
            raise ValidationError("enabled must be a boolean")
        if daily_limit_minutes is not None and (
            isinstance(daily_limit_minutes, bool)
            or not isinstance(daily_limit_minutes, int)
            or daily_limit_minutes < 0
        ):
            raise ValidationError("daily_limit_minutes must be a non-negative integer or None")
        updated_at = utc_now()
        with self.database.connection() as connection:
            connection.execute(
                """INSERT INTO screen_time_policies
                   (profile_id, enabled, daily_limit_minutes, updated_at)
                   VALUES (?, ?, ?, ?)
                   ON CONFLICT(profile_id) DO UPDATE SET
                       enabled = excluded.enabled,
                       daily_limit_minutes = excluded.daily_limit_minutes,
                       updated_at = excluded.updated_at""",
                (profile_id, int(enabled), daily_limit_minutes, updated_at),
            )
        return ScreenTimePolicy(profile_id, enabled, daily_limit_minutes, updated_at)

    def get_policy(self, profile_id: str) -> ScreenTimePolicy:
        with self.database.connection() as connection:
            row = connection.execute(
                "SELECT * FROM screen_time_policies WHERE profile_id = ?",
                (profile_id,),
            ).fetchone()
        if row is None:
            ProfileManager(self.database).get(profile_id)
            return ScreenTimePolicy(profile_id, False, None, "")
        return ScreenTimePolicy(
            row["profile_id"],
            bool(row["enabled"]),
            row["daily_limit_minutes"],
            row["updated_at"],
        )

    def record_activity(
        self,
        profile_id: str,
        event_type: str,
        *,
        duration_seconds: int = 0,
        occurred_at: datetime | None = None,
    ) -> ActivityEvent:
        ProfileManager(self.database).get(profile_id)
        if not isinstance(event_type, str) or event_type not in ACTIVITY_TYPES:
            raise ValidationError(f"Unsupported activity type: {event_type}")
        if (
            isinstance(duration_seconds, bool)
            or not isinstance(duration_seconds, int)
            or duration_seconds < 0
        ):
            raise ValidationError("duration_seconds must be a non-negative integer")
        timestamp = occurred_at or datetime.now(timezone.utc)
        if timestamp.tzinfo is None:
            raise ValidationError("occurred_at must include a timezone")
        timestamp_text = timestamp.astimezone(timezone.utc).isoformat(timespec="seconds")
        with self.database.connection() as connection:
            connection.execute(
                """INSERT INTO activity_events
                   (profile_id, event_type, duration_seconds, occurred_at)
                   VALUES (?, ?, ?, ?)""",
                (profile_id, event_type, duration_seconds, timestamp_text),
            )
        event = ActivityEvent(profile_id, event_type, duration_seconds, timestamp_text)
        self.events.publish(event)
        return event

    def screen_time_status(self, profile_id: str, *, on_date: date | None = None) -> ScreenTimeStatus:
        policy = self.get_policy(profile_id)
        day = on_date or datetime.now(timezone.utc).date()
        start = datetime.combine(day, time.min, tzinfo=timezone.utc)
        end = start + timedelta(days=1)
        with self.database.connection() as connection:
            row = connection.execute(
                """SELECT COALESCE(SUM(duration_seconds), 0) AS used
                   FROM activity_events
                   WHERE profile_id = ? AND occurred_at >= ? AND occurred_at < ?""",
                (
                    profile_id,
                    start.isoformat(timespec="seconds"),
                    end.isoformat(timespec="seconds"),
                ),
            ).fetchone()
        used = row["used"]
        limit = (
            policy.daily_limit_minutes * 60
            if policy.enabled and policy.daily_limit_minutes is not None
            else None
        )
        remaining = None if limit is None else max(0, limit - used)
        return ScreenTimeStatus(limit is None or used < limit, used, limit, remaining)

    def list_activity(self, profile_id: str, *, limit: int = 100) -> list[ActivityEvent]:
        ProfileManager(self.database).get(profile_id)
        if isinstance(limit, bool) or not isinstance(limit, int) or limit < 1:
            raise ValidationError("limit must be a positive integer")
        with self.database.connection() as connection:
            rows = connection.execute(
                """SELECT profile_id, event_type, duration_seconds, occurred_at
                   FROM activity_events WHERE profile_id = ?
                   ORDER BY occurred_at DESC, id DESC LIMIT ?""",
                (profile_id, limit),
            ).fetchall()
        return [
            ActivityEvent(
                row["profile_id"],
                row["event_type"],
                row["duration_seconds"],
                row["occurred_at"],
            )
            for row in rows
        ]

