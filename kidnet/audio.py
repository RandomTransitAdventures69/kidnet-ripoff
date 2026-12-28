from pathlib import Path

from PySide6.QtCore import QObject, QUrl
from PySide6.QtMultimedia import QAudioOutput, QMediaPlayer, QSoundEffect


class AudioService(QObject):
    """Local-only Qt Multimedia playback for optional music and sound cues."""

    def __init__(self, parent: QObject | None = None):
        super().__init__(parent)
        self._enabled = False
        self.music = QMediaPlayer(self)
        self.output = QAudioOutput(self)
        self.music.setAudioOutput(self.output)
        self.effects: dict[str, QSoundEffect] = {}

    def set_enabled(self, enabled: bool) -> None:
        self._enabled = bool(enabled)
        self.output.setMuted(not self._enabled)
        for effect in self.effects.values():
            effect.setMuted(not self._enabled)

    def play_music(self, path: str | Path) -> None:
        source = Path(path).expanduser()
        if not source.is_file():
            raise FileNotFoundError(f"Audio file not found: {source}")
        self.music.setSource(QUrl.fromLocalFile(str(source.resolve())))
        if self._enabled:
            self.music.play()

    def stop_music(self) -> None:
        self.music.stop()

    def play_effect(self, name: str, path: str | Path) -> None:
        source = Path(path).expanduser()
        if not source.is_file():
            raise FileNotFoundError(f"Sound effect not found: {source}")
        effect = self.effects.get(name)
        if effect is None:
            effect = QSoundEffect(self)
            effect.setSource(QUrl.fromLocalFile(str(source.resolve())))
            effect.setMuted(not self._enabled)
            self.effects[name] = effect
        if self._enabled:
            effect.play()
