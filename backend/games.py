from dataclasses import dataclass
from typing import Protocol

from .core.errors import NotFoundError, ValidationError


@dataclass(frozen=True)
class GameMetadata:
    id: str
    name: str
    description: str = ""
    version: str = "1"


class GameSession(Protocol):
    def close(self) -> None: ...


class GameLauncher(Protocol):
    def launch(self) -> GameSession: ...


class GameRegistry:
    def __init__(self):
        self._metadata: dict[str, GameMetadata] = {}
        self._launchers: dict[str, GameLauncher] = {}

    def register(self, metadata: GameMetadata, launcher: GameLauncher | None = None) -> None:
        if (
            not isinstance(metadata.id, str)
            or not metadata.id.strip()
            or not isinstance(metadata.name, str)
            or not metadata.name.strip()
        ):
            raise ValidationError("Game id and name cannot be empty")
        if metadata.id in self._metadata:
            raise ValidationError(f"Game is already registered: {metadata.id}")
        self._metadata[metadata.id] = metadata
        if launcher is not None:
            self._launchers[metadata.id] = launcher

    def get(self, game_id: str) -> GameMetadata:
        try:
            return self._metadata[game_id]
        except KeyError as exc:
            raise NotFoundError(f"Game not registered: {game_id}") from exc

    def list(self) -> list[GameMetadata]:
        return sorted(self._metadata.values(), key=lambda game: game.id)

    def launcher(self, game_id: str) -> GameLauncher:
        self.get(game_id)
        try:
            return self._launchers[game_id]
        except KeyError as exc:
            raise NotFoundError(f"No game implementation is registered for: {game_id}") from exc


class GameManager:
    def __init__(self, registry: GameRegistry):
        self.registry = registry
        self._running: dict[str, GameSession] = {}

    def launch(self, game_id: str) -> GameSession:
        if game_id in self._running:
            raise ValidationError(f"Game is already running: {game_id}")
        session = self.registry.launcher(game_id).launch()
        self._running[game_id] = session
        return session

    def close(self, game_id: str) -> None:
        try:
            session = self._running.pop(game_id)
        except KeyError as exc:
            raise NotFoundError(f"Game is not running: {game_id}") from exc
        session.close()

    def running_games(self) -> tuple[str, ...]:
        return tuple(sorted(self._running))

