import argparse
import sys
from pathlib import Path

from PySide6.QtWidgets import QApplication

from backend.core.app import Application
from backend.core.config import AppConfig
from .window import KidNetWindow


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="kidnet")
    parser.add_argument("--data-dir", help="Local application data directory")
    parser.add_argument("--content-dir", help="Directory containing lesson template JSON")
    parser.add_argument(
        "--windowed",
        action="store_true",
        help="Open in a normal window instead of full screen",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    project_content = Path(__file__).resolve().parents[1] / "content_samples"
    config = AppConfig.from_env(
        data_dir=args.data_dir,
        content_dir=args.content_dir or project_content,
    )
    qt_app = QApplication.instance() or QApplication(sys.argv[:1])
    qt_app.setApplicationName("KidNet")
    qt_app.setOrganizationName("KidNet")

    with Application(config) as backend_app:
        window = KidNetWindow(backend_app)
        if args.windowed:
            window.resize(1180, 780)
            window.show()
        else:
            window.showFullScreen()
        return qt_app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
