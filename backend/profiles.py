import json
import uuid
from dataclasses import dataclass
from datetime import datetime, timezone
from typing import Any

from .core.errors import NotFoundError, ValidationError
from .storage.database import Database


GRADE_BANDS = (
    "VPK",
    "Pre-K",
    "Kindergarten",
    "Grade 1",
    "Grade 2",
    "Grade 3",
    "Grade 4",
    "Grade 5",
    "Grades 6-8",
)


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


@dataclass(frozen=True)
class Profile:
    id: str
    name: str
    grade_band: str
    preferences: dict[str, Any]
    created_at: str
    updated_at: str


class ProfileManager:
    def __init__(self, database: Database):
        self.database = database

    @staticmethod
    def _from_row(row) -> Profile:
        return Profile(
            id=row["id"],
            name=row["name"],
            grade_band=row["grade_band"],
            preferences=json.loads(row["preferences_json"]),
            created_at=row["created_at"],
            updated_at=row["updated_at"],
        )

    def create(
        self,
        name: str,
        grade_band: str,
        preferences: dict[str, Any] | None = None,
    ) -> Profile:
        if not isinstance(name, str):
            raise ValidationError("Profile name must be a string")
        name = name.strip()
        if not name:
            raise ValidationError("Profile name cannot be empty")
        if grade_band not in GRADE_BANDS:
            raise ValidationError(f"Unsupported grade band: {grade_band}")
        preferences = {} if preferences is None else preferences
        if not isinstance(preferences, dict):
            raise ValidationError("Profile preferences must be a JSON object")
        try:
            preferences_json = json.dumps(preferences, ensure_ascii=False, allow_nan=False)
        except (TypeError, ValueError) as exc:
            raise ValidationError(f"Profile preferences must be JSON-serializable: {exc}") from exc

        profile_id = str(uuid.uuid4())
        now = utc_now()
        with self.database.connection() as connection:
            connection.execute(
                """INSERT INTO profiles
                   (id, name, grade_band, preferences_json, created_at, updated_at)
                   VALUES (?, ?, ?, ?, ?, ?)""",
                (profile_id, name, grade_band, preferences_json, now, now),
            )
        return Profile(profile_id, name, grade_band, preferences, now, now)

    def get(self, profile_id: str) -> Profile:
        with self.database.connection() as connection:
            row = connection.execute("SELECT * FROM profiles WHERE id = ?", (profile_id,)).fetchone()
        if row is None:
            raise NotFoundError(f"Profile not found: {profile_id}")
        return self._from_row(row)

    def list(self) -> list[Profile]:
        with self.database.connection() as connection:
            rows = connection.execute("SELECT * FROM profiles ORDER BY name, id").fetchall()
        return [self._from_row(row) for row in rows]

    def update(
        self,
        profile_id: str,
        *,
        name: str | None = None,
        grade_band: str | None = None,
        preferences: dict[str, Any] | None = None,
    ) -> Profile:
        profile = self.get(profile_id)
        if name is not None and not isinstance(name, str):
            raise ValidationError("Profile name must be a string")
        new_name = profile.name if name is None else name.strip()
        new_grade_band = profile.grade_band if grade_band is None else grade_band
        new_preferences = profile.preferences if preferences is None else preferences
        if not new_name:
            raise ValidationError("Profile name cannot be empty")
        if new_grade_band not in GRADE_BANDS:
            raise ValidationError(f"Unsupported grade band: {new_grade_band}")
        if not isinstance(new_preferences, dict):
            raise ValidationError("Profile preferences must be a JSON object")
        try:
            preferences_json = json.dumps(new_preferences, ensure_ascii=False, allow_nan=False)
        except (TypeError, ValueError) as exc:
            raise ValidationError(f"Profile preferences must be JSON-serializable: {exc}") from exc
        now = utc_now()
        with self.database.connection() as connection:
            cursor = connection.execute(
                """UPDATE profiles
                   SET name = ?, grade_band = ?, preferences_json = ?, updated_at = ?
                   WHERE id = ?""",
                (new_name, new_grade_band, preferences_json, now, profile_id),
            )
            if cursor.rowcount == 0:
                raise NotFoundError(f"Profile not found: {profile_id}")
        return Profile(
            profile_id,
            new_name,
            new_grade_band,
            new_preferences,
            profile.created_at,
            now,
        )

    def delete(self, profile_id: str) -> None:
        with self.database.connection() as connection:
            cursor = connection.execute("DELETE FROM profiles WHERE id = ?", (profile_id,))
            if cursor.rowcount == 0:
                raise NotFoundError(f"Profile not found: {profile_id}")

