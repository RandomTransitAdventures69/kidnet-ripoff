from __future__ import annotations

import sys
import traceback
from pathlib import Path

from .common import InstallError, InstallPlan, install


def _default_source() -> Path:
    return Path(__file__).resolve().parents[1]


def main(argv: list[str] | None = None) -> int:
    try:
        from PySide6.QtCore import QObject, QThread, Signal, Slot
        from PySide6.QtWidgets import (
            QApplication,
            QCheckBox,
            QComboBox,
            QFileDialog,
            QFormLayout,
            QGridLayout,
            QGroupBox,
            QHBoxLayout,
            QLabel,
            QLineEdit,
            QMainWindow,
            QMessageBox,
            QPushButton,
            QPlainTextEdit,
            QVBoxLayout,
            QWidget,
        )
    except Exception as e:
        print("PySide6 is required for the GUI installer.", file=sys.stderr)
        print(f"Import error: {e}", file=sys.stderr)
        print("Install it with: python3 -m pip install PySide6", file=sys.stderr)
        return 2

    class InstallWorker(QObject):
        log = Signal(str)
        finished = Signal(object)  # manifest dict or None
        failed = Signal(str)

        def __init__(self, plan: InstallPlan):
            super().__init__()
            self.plan = plan

        @Slot()
        def run(self) -> None:
            try:
                manifest = install(self.plan, log_cb=self.log.emit)
                self.finished.emit(manifest)
            except Exception as e:
                if isinstance(e, InstallError):
                    self.failed.emit(str(e))
                else:
                    self.failed.emit("Unexpected error:\n" + traceback.format_exc())

    class InstallerWindow(QMainWindow):
        def __init__(self):
            super().__init__()
            self.setWindowTitle("KidNet Installer")
            self.resize(860, 680)
            self._thread: QThread | None = None
            self._worker: InstallWorker | None = None

            root = QWidget()
            self.setCentralWidget(root)
            layout = QVBoxLayout(root)

            title = QLabel("KidNet Installer")
            title.setStyleSheet("font-size: 22px; font-weight: 700;")
            subtitle = QLabel(
                "Install KidNet for a standalone desktop user, or configure a kiosk-style install. "
                "Standalone defaults to a per-user location (no admin rights needed)."
            )
            subtitle.setWordWrap(True)
            layout.addWidget(title)
            layout.addWidget(subtitle)

            form_box = QGroupBox("Install options")
            form = QFormLayout(form_box)

            self.mode = QComboBox()
            self.mode.addItem("Standalone (per-user desktop app)", "standalone")
            self.mode.addItem("Kiosk OS (system-style / kiosk session)", "kiosk")
            self.mode.currentIndexChanged.connect(self._apply_mode_defaults)
            form.addRow("Mode", self.mode)

            self.source = QLineEdit(str(_default_source()))
            self.source_btn = QPushButton("Browse...")
            self.source_btn.clicked.connect(self._browse_source)
            src_row = QHBoxLayout()
            src_row.addWidget(self.source)
            src_row.addWidget(self.source_btn)
            form.addRow("Source folder", src_row)

            self.prefix = QLineEdit()
            self.prefix_btn = QPushButton("Browse...")
            self.prefix_btn.clicked.connect(lambda: self._browse_dir(self.prefix))
            prefix_row = QHBoxLayout()
            prefix_row.addWidget(self.prefix)
            prefix_row.addWidget(self.prefix_btn)
            form.addRow("Install prefix", prefix_row)

            self.data_dir = QLineEdit()
            self.data_btn = QPushButton("Browse...")
            self.data_btn.clicked.connect(lambda: self._browse_dir(self.data_dir))
            data_row = QHBoxLayout()
            data_row.addWidget(self.data_dir)
            data_row.addWidget(self.data_btn)
            form.addRow("Data directory", data_row)

            self.create_venv = QCheckBox("Create a dedicated virtualenv (recommended)")
            self.create_venv.setChecked(True)
            self.kiosk_service = QCheckBox("Install user systemd service for kiosk auto-start")
            self.kiosk_service.setChecked(True)
            self.force = QCheckBox("Replace existing install destination (force)")
            self.dry_run = QCheckBox("Dry run (show actions only)")
            form.addRow("", self.create_venv)
            form.addRow("", self.kiosk_service)
            form.addRow("", self.force)
            form.addRow("", self.dry_run)

            layout.addWidget(form_box)

            # Action buttons
            btn_row = QHBoxLayout()
            self.install_btn = QPushButton("Install")
            self.install_btn.clicked.connect(self._start_install)
            self.quit_btn = QPushButton("Quit")
            self.quit_btn.clicked.connect(self.close)
            btn_row.addWidget(self.install_btn)
            btn_row.addStretch(1)
            btn_row.addWidget(self.quit_btn)
            layout.addLayout(btn_row)

            self.status = QLabel("Ready.")
            self.status.setWordWrap(True)
            layout.addWidget(self.status)

            self.log_view = QPlainTextEdit()
            self.log_view.setReadOnly(True)
            self.log_view.setPlaceholderText("Installer output will appear here...")
            layout.addWidget(self.log_view, 1)

            self._apply_mode_defaults()

        def _browse_source(self) -> None:
            path = QFileDialog.getExistingDirectory(self, "Select KidNet source folder", self.source.text() or str(Path.home()))
            if path:
                self.source.setText(path)

        def _browse_dir(self, field: QLineEdit) -> None:
            path = QFileDialog.getExistingDirectory(self, "Select folder", field.text() or str(Path.home()))
            if path:
                field.setText(path)

        def _apply_mode_defaults(self) -> None:
            mode = self.mode.currentData()
            source = Path(self.source.text()).expanduser() if self.source.text().strip() else _default_source()
            if mode == "kiosk":
                plan = InstallPlan.kiosk(source_dir=source)
                self.kiosk_service.setEnabled(True)
                self.kiosk_service.setChecked(True)
            else:
                plan = InstallPlan.standalone(source_dir=source)
                self.kiosk_service.setEnabled(False)
                self.kiosk_service.setChecked(False)
            # Only fill defaults when the field is empty or looks like the other mode's default.
            if not self.prefix.text().strip() or "kidnet" in self.prefix.text():
                self.prefix.setText(str(plan.prefix))
            if not self.data_dir.text().strip() or "kidnet" in self.data_dir.text().lower() or "you-support-sotoa" in self.data_dir.text():
                self.data_dir.setText(str(plan.data_dir))

        def _make_plan(self) -> InstallPlan:
            source = Path(self.source.text()).expanduser().resolve()
            mode = self.mode.currentData()
            if mode == "kiosk":
                return InstallPlan.kiosk(
                    source_dir=source,
                    prefix=self.prefix.text().strip() or None,
                    data_dir=self.data_dir.text().strip() or None,
                    install_systemd_user_service=self.kiosk_service.isChecked(),
                    create_venv=self.create_venv.isChecked(),
                    force=self.force.isChecked(),
                    dry_run=self.dry_run.isChecked(),
                )
            return InstallPlan.standalone(
                source_dir=source,
                prefix=self.prefix.text().strip() or None,
                data_dir=self.data_dir.text().strip() or None,
                create_venv=self.create_venv.isChecked(),
                force=self.force.isChecked(),
                dry_run=self.dry_run.isChecked(),
            )

        def _append_log(self, msg: str) -> None:
            self.log_view.appendPlainText(msg)

        def _start_install(self) -> None:
            try:
                plan = self._make_plan()
            except Exception as e:
                QMessageBox.critical(self, "Invalid settings", str(e))
                return

            # Basic confirmation for non-dry-run real installs
            if not plan.dry_run:
                r = QMessageBox.question(
                    self,
                    "Confirm install",
                    f"Install KidNet ({plan.mode}) to:\n\n{plan.prefix}\n\nData dir:\n{plan.data_dir}\n\nContinue?",
                )
                if r != QMessageBox.StandardButton.Yes:
                    return

            self.log_view.clear()
            self.status.setText("Installing...")
            self.install_btn.setEnabled(False)

            self._thread = QThread(self)
            self._worker = InstallWorker(plan)
            self._worker.moveToThread(self._thread)
            self._thread.started.connect(self._worker.run)
            self._worker.log.connect(self._append_log)
            self._worker.finished.connect(self._on_finished)
            self._worker.failed.connect(self._on_failed)
            self._worker.finished.connect(self._thread.quit)
            self._worker.failed.connect(self._thread.quit)
            self._thread.finished.connect(self._cleanup_worker)
            self._thread.start()

        def _cleanup_worker(self) -> None:
            if self._worker is not None:
                self._worker.deleteLater()
            if self._thread is not None:
                self._thread.deleteLater()
            self._worker = None
            self._thread = None
            self.install_btn.setEnabled(True)

        def _on_finished(self, manifest: object) -> None:
            self.status.setText("Install complete.")
            launcher = manifest.get("launcher") if isinstance(manifest, dict) else None
            msg = "KidNet was installed successfully."
            if launcher:
                msg += f"\n\nLauncher:\n{launcher}"
            QMessageBox.information(self, "Install complete", msg)

        def _on_failed(self, message: str) -> None:
            self.status.setText("Install failed.")
            self._append_log("")
            self._append_log("ERROR: " + message)
            QMessageBox.critical(self, "Install failed", message)

    app = QApplication.instance() or QApplication(sys.argv[:1])
    app.setApplicationName("KidNet Installer")
    window = InstallerWindow()
    window.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
