import json
import os
import tempfile
from pathlib import Path
from typing import Any

from .core.errors import ConfigurationError, NotFoundError, ValidationError
from .profiles import ProfileManager
from .storage.database import Database


class SettingsStore:
    def __init__(self, settings_path: str | Path, database: Database):
        self.settings_path = Path(settings_path)
        self.database = database

    def _read_system(self) -> dict[str, Any]:
        if not self.settings_path.exists():
            return {}
        try:
            with self.settings_path.open(encoding="utf-8") as stream:
                values = json.load(stream)
        except (OSError, json.JSONDecodeError) as exc:
            raise ConfigurationError(f"Unable to read settings file {self.settings_path}: {exc}") from exc
        if not isinstance(values, dict):
            raise ConfigurationError("System settings must contain a JSON object")
        return values

    def get_system(self, key: str, default: Any = None) -> Any:
        return self._read_system().get(key, default)

    def set_system(self, key: str, value: Any) -> None:
        if not key:
            raise ValidationError("Setting key cannot be empty")
        values = self._read_system()
        values[key] = value
        try:
            serialized = json.dumps(values, ensure_ascii=False, indent=2, allow_nan=False) + "\n"
        except (TypeError, ValueError) as exc:
            raise ValidationError(f"Setting value must be JSON-serializable: {exc}") from exc

        temp_path: str | None = None
        try:
            self.settings_path.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(
                "w",
                encoding="utf-8",
                dir=self.settings_path.parent,
                delete=False,
            ) as stream:
                temp_path = stream.name
                stream.write(serialized)
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(temp_path, self.settings_path)
        except OSError as exc:
            if temp_path is not None:
                Path(temp_path).unlink(missing_ok=True)
            raise ConfigurationError(f"Unable to write settings file {self.settings_path}: {exc}") from exc

    def get_profile(self, profile_id: str, key: str, default: Any = None) -> Any:
        with self.database.connection() as connection:
            row = connection.execute(
                "SELECT value_json FROM profile_settings WHERE profile_id = ? AND key = ?",
                (profile_id, key),
            ).fetchone()
        if row is None:
            ProfileManager(self.database).get(profile_id)
            return default
        return json.loads(row["value_json"])

    def set_profile(self, profile_id: str, key: str, value: Any) -> None:
        if not key:
            raise ValidationError("Setting key cannot be empty")
        ProfileManager(self.database).get(profile_id)
        try:
            value_json = json.dumps(value, ensure_ascii=False, allow_nan=False)
        except (TypeError, ValueError) as exc:
            raise ValidationError(f"Setting value must be JSON-serializable: {exc}") from exc
        with self.database.connection() as connection:
            connection.execute(
                """INSERT INTO profile_settings(profile_id, key, value_json)
                   VALUES (?, ?, ?)
                   ON CONFLICT(profile_id, key) DO UPDATE SET value_json = excluded.value_json""",
                (profile_id, key, value_json),
            )

    def delete_profile(self, profile_id: str, key: str) -> None:
        with self.database.connection() as connection:
            cursor = connection.execute(
                "DELETE FROM profile_settings WHERE profile_id = ? AND key = ?",
                (profile_id, key),
            )
            if cursor.rowcount == 0:
                ProfileManager(self.database).get(profile_id)
                raise NotFoundError(f"Profile setting not found: {key}")

