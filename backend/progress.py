from dataclasses import dataclass
from datetime import datetime, timezone
from math import isfinite

from .core.errors import ValidationError
from .profiles import ProfileManager
from .storage.database import Database


@dataclass(frozen=True)
class Attempt:
    id: int
    profile_id: str
    lesson_id: str
    score: float
    max_score: float
    completed: bool
    attempted_at: str


class ProgressTracker:
    def __init__(self, database: Database):
        self.database = database

    def record_attempt(
        self,
        profile_id: str,
        lesson_id: str,
        score: float,
        max_score: float,
        *,
        completed: bool = True,
        attempted_at: datetime | None = None,
    ) -> Attempt:
        ProfileManager(self.database).get(profile_id)
        if not isinstance(lesson_id, str) or not lesson_id.strip():
            raise ValidationError("lesson_id cannot be empty")
        if (
            isinstance(score, bool)
            or isinstance(max_score, bool)
            or not isinstance(score, (int, float))
            or not isinstance(max_score, (int, float))
            or not isfinite(score)
            or not isfinite(max_score)
            or max_score <= 0
            or score < 0
            or score > max_score
        ):
            raise ValidationError("Score must be between zero and a positive maximum score")
        if not isinstance(completed, bool):
            raise ValidationError("completed must be a boolean")
        timestamp = attempted_at or datetime.now(timezone.utc)
        if timestamp.tzinfo is None:
            raise ValidationError("attempted_at must include a timezone")
        attempted_at_text = timestamp.astimezone(timezone.utc).isoformat(timespec="seconds")
        with self.database.connection() as connection:
            cursor = connection.execute(
                """INSERT INTO lesson_attempts
                   (profile_id, lesson_id, score, max_score, completed, attempted_at)
                   VALUES (?, ?, ?, ?, ?, ?)""",
                (profile_id, lesson_id, score, max_score, int(completed), attempted_at_text),
            )
            attempt_id = cursor.lastrowid
        return Attempt(
            attempt_id,
            profile_id,
            lesson_id,
            score,
            max_score,
            completed,
            attempted_at_text,
        )

    def list_attempts(self, profile_id: str, lesson_id: str | None = None) -> list[Attempt]:
        ProfileManager(self.database).get(profile_id)
        query = "SELECT * FROM lesson_attempts WHERE profile_id = ?"
        parameters: tuple = (profile_id,)
        if lesson_id is not None:
            query += " AND lesson_id = ?"
            parameters += (lesson_id,)
        query += " ORDER BY attempted_at, id"
        with self.database.connection() as connection:
            rows = connection.execute(query, parameters).fetchall()
        return [
            Attempt(
                row["id"],
                row["profile_id"],
                row["lesson_id"],
                row["score"],
                row["max_score"],
                bool(row["completed"]),
                row["attempted_at"],
            )
            for row in rows
        ]

    def completed_lessons(self, profile_id: str) -> set[str]:
        ProfileManager(self.database).get(profile_id)
        with self.database.connection() as connection:
            rows = connection.execute(
                """SELECT DISTINCT lesson_id FROM lesson_attempts
                   WHERE profile_id = ? AND completed = 1""",
                (profile_id,),
            ).fetchall()
        return {row["lesson_id"] for row in rows}

