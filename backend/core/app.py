import logging
from dataclasses import dataclass, field

from .config import AppConfig
from .errors import LifecycleError
from .logging import configure_logging
from ..storage.database import Database


@dataclass
class Application:
    config: AppConfig
    _database: Database | None = field(default=None, init=False, repr=False)
    _started: bool = field(default=False, init=False, repr=False)

    def start(self) -> "Application":
        if self._started:
            return self
        logger = configure_logging(self.config.log_level)
        self.config.data_dir.mkdir(parents=True, exist_ok=True)
        self.config.resolved_content_dir.mkdir(parents=True, exist_ok=True)
        database = Database(self.config.database_path)
        database.initialize()
        self._database = database
        self._started = True
        logger.getChild("core.app").info("Application started")
        return self

    def close(self) -> None:
        if self._started:
            self._database = None
            self._started = False
            logging.getLogger("backend.core.app").info("Application stopped")

    def __enter__(self) -> "Application":
        return self.start()

    def __exit__(self, exc_type, exc_value, traceback) -> None:
        self.close()

    @property
    def database(self) -> Database:
        if not self._started or self._database is None:
            raise LifecycleError("Start the application before accessing its database")
        return self._database

