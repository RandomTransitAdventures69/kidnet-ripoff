import logging
import os
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class AppConfig:
    data_dir: Path
    content_dir: Path | None = None
    log_level: int = logging.WARNING

    @classmethod
    def from_env(
        cls,
        data_dir: str | Path | None = None,
        content_dir: str | Path | None = None,
        log_level: int = logging.WARNING,
    ) -> "AppConfig":
        if data_dir is None:
            base = Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share"))
            data_dir = base / "you-support-sotoa"
        return cls(
            data_dir=Path(data_dir).expanduser(),
            content_dir=Path(content_dir).expanduser() if content_dir else None,
            log_level=log_level,
        )

    @property
    def database_path(self) -> Path:
        return self.data_dir / "data.sqlite3"

    @property
    def settings_path(self) -> Path:
        return self.data_dir / "settings.json"

    @property
    def resolved_content_dir(self) -> Path:
        return self.content_dir or self.data_dir / "content"

