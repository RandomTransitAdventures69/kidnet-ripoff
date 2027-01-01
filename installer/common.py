from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Callable

APP_ID = "kidnet"
DEFAULT_PREFIX_KIOSK = Path("/opt/kidnet")
DEFAULT_DATA_DIR_KIOSK = Path("/var/lib/kidnet")
DEFAULT_CONTENT_DIR_NAME = "content_samples"
USER_SERVICE_NAME = "kidnet-kiosk.service"


class InstallError(RuntimeError):
    pass


@dataclass
class InstallPlan:
    mode: str  # "kiosk" or "standalone"
    source_dir: Path
    prefix: Path
    data_dir: Path
    content_dir: Path
    bin_dir: Path
    desktop_dir: Path
    systemd_user_dir: Path
    create_venv: bool = True
    install_systemd_user_service: bool = False
    force: bool = False
    dry_run: bool = False

    @classmethod
    def kiosk(
        cls,
        source_dir: Path,
        prefix: str | Path | None = None,
        data_dir: str | Path | None = None,
        *,
        install_systemd_user_service: bool = True,
        create_venv: bool = True,
        force: bool = False,
        dry_run: bool = False,
    ) -> "InstallPlan":
        prefix_path = Path(prefix).expanduser() if prefix else DEFAULT_PREFIX_KIOSK
        data_path = Path(data_dir).expanduser() if data_dir else DEFAULT_DATA_DIR_KIOSK
        return cls(
            mode="kiosk",
            source_dir=source_dir.resolve(),
            prefix=prefix_path.resolve(),
            data_dir=data_path.resolve(),
            content_dir=(prefix_path / DEFAULT_CONTENT_DIR_NAME).resolve(),
            bin_dir=(prefix_path / "bin").resolve(),
            desktop_dir=(prefix_path / "share" / "applications").resolve(),
            systemd_user_dir=(Path.home() / ".config" / "systemd" / "user").resolve(),
            create_venv=create_venv,
            install_systemd_user_service=install_systemd_user_service,
            force=force,
            dry_run=dry_run,
        )

    @classmethod
    def standalone(
        cls,
        source_dir: Path,
        prefix: str | Path | None = None,
        data_dir: str | Path | None = None,
        *,
        bin_dir: str | Path | None = None,
        desktop_dir: str | Path | None = None,
        create_venv: bool = True,
        force: bool = False,
        dry_run: bool = False,
    ) -> "InstallPlan":
        # Standalone defaults to a per-user install to avoid sudo in GUI context.
        default_prefix = Path.home() / ".local" / "share" / "kidnet"
        prefix_path = Path(prefix).expanduser() if prefix else default_prefix
        data_path = (
            Path(data_dir).expanduser()
            if data_dir
            else Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share")) / "you-support-sotoa"
        )
        bin_path = Path(bin_dir).expanduser() if bin_dir else (Path.home() / ".local" / "bin")
        desktop_path = Path(desktop_dir).expanduser() if desktop_dir else (Path.home() / ".local" / "share" / "applications")
        return cls(
            mode="standalone",
            source_dir=source_dir.resolve(),
            prefix=prefix_path.resolve(),
            data_dir=data_path.resolve(),
            content_dir=(prefix_path / DEFAULT_CONTENT_DIR_NAME).resolve(),
            bin_dir=bin_path.resolve(),
            desktop_dir=desktop_path.resolve(),
            systemd_user_dir=(Path.home() / ".config" / "systemd" / "user").resolve(),
            create_venv=create_venv,
            install_systemd_user_service=False,
            force=force,
            dry_run=dry_run,
        )

    def to_dict(self) -> dict:
        data = asdict(self)
        for k, v in list(data.items()):
            if isinstance(v, Path):
                data[k] = str(v)
        return data


def _log(message: str, cb: Callable[[str], None] | None = None) -> None:
    if cb:
        cb(message)
    else:
        print(message)


def _run(cmd: list[str], *, cwd: Path | None = None, dry_run: bool = False, cb: Callable[[str], None] | None = None) -> None:
    where = f" (cwd={cwd})" if cwd else ""
    _log("+ " + " ".join(cmd) + where, cb)
    if dry_run:
        return
    proc = subprocess.run(cmd, cwd=str(cwd) if cwd else None)
    if proc.returncode != 0:
        raise InstallError(f"Command failed ({proc.returncode}): {' '.join(cmd)}")


def _ensure_dir(path: Path, *, dry_run: bool = False, cb: Callable[[str], None] | None = None) -> None:
    _log(f"mkdir -p {path}", cb)
    if dry_run:
        return
    path.mkdir(parents=True, exist_ok=True)


def _copytree(src: Path, dst: Path, *, force: bool = False, dry_run: bool = False, cb: Callable[[str], None] | None = None) -> None:
    if not src.exists():
        raise InstallError(f"Missing source directory: {src}")
    if dst.exists():
        if not force:
            raise InstallError(f"Destination already exists: {dst} (use --force to replace)")
        _log(f"rm -rf {dst}", cb)
        if not dry_run:
            shutil.rmtree(dst)
    _log(f"copy {src} -> {dst}", cb)
    if dry_run:
        return
    shutil.copytree(src, dst)


def _copyfile(src: Path, dst: Path, *, executable: bool = False, dry_run: bool = False, cb: Callable[[str], None] | None = None) -> None:
    if not src.exists():
        raise InstallError(f"Missing source file: {src}")
    _log(f"copy {src} -> {dst}", cb)
    if dry_run:
        return
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)
    if executable:
        dst.chmod(0o755)


def _write_text(path: Path, content: str, *, executable: bool = False, dry_run: bool = False, cb: Callable[[str], None] | None = None) -> None:
    _log(f"write {path}", cb)
    if dry_run:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8")
    if executable:
        path.chmod(0o755)


def _detect_python() -> str:
    return sys.executable or "python3"


def build_launcher_script_standalone(plan: InstallPlan) -> str:
    venv_python = plan.prefix / "venv" / "bin" / "python"
    python_exec = str(venv_python) if plan.create_venv else _detect_python()
    return f"""#!/usr/bin/env bash
set -euo pipefail
# Standalone launcher: respects KIDNET_* env vars or app defaults.
if [[ -n "${{KIDNET_DATA_DIR:-}}" || -n "${{KIDNET_CONTENT_DIR:-}}" ]]; then
  exec "{python_exec}" -m kidnet \
    ${{KIDNET_DATA_DIR:+--data-dir "$KIDNET_DATA_DIR"}} \
    ${{KIDNET_CONTENT_DIR:+--content-dir "$KIDNET_CONTENT_DIR"}} "$@"
else
  exec "{python_exec}" -m kidnet "$@"
fi
"""


def build_launcher_script_kiosk(plan: InstallPlan) -> str:
    # Kiosk installs the native C/GTK binary as kidnet-bin.
    native = plan.bin_dir / "kidnet-bin"
    return f"""#!/usr/bin/env bash
set -euo pipefail
export KIDNET_DATA_DIR="${{KIDNET_DATA_DIR:-{plan.data_dir}}}"
export KIDNET_CONTENT_DIR="${{KIDNET_CONTENT_DIR:-{plan.content_dir}}}"
exec "{native}" --data-dir "$KIDNET_DATA_DIR" --content-dir "$KIDNET_CONTENT_DIR" "$@"
"""


def build_desktop_entry(plan: InstallPlan, *, name: str = "KidNet") -> str:
    exec_path = plan.bin_dir / "kidnet"
    return f"""[Desktop Entry]
Type=Application
Name={name}
Comment=Offline learning for kids
Exec={exec_path}
Terminal=false
Categories=Education;
"""


def build_kiosk_user_service(plan: InstallPlan) -> str:
    launcher = plan.bin_dir / "kidnet"
    return f"""[Unit]
Description=KidNet kiosk session (user)
After=graphical-session.target

[Service]
Type=simple
ExecStart={launcher}
Restart=on-failure
RestartSec=2
Environment=KIDNET_DATA_DIR={plan.data_dir}
Environment=KIDNET_CONTENT_DIR={plan.content_dir}

[Install]
WantedBy=default.target
"""


def validate_source(source_dir: Path, mode: str) -> None:
    common = [source_dir / "content_samples"]
    if mode == "kiosk":
        required = common + [source_dir / "Makefile", source_dir / "src" / "main.c"]
    else:
        required = common + [
            source_dir / "kidnet" / "__main__.py",
            source_dir / "backend" / "core" / "app.py",
            source_dir / "requirements.txt",
        ]
    missing = [str(p) for p in required if not p.exists()]
    if missing:
        raise InstallError(f"Source directory does not look like a KidNet checkout (mode={mode}). Missing: " + ", ".join(missing))


def _install_standalone(plan: InstallPlan, *, log_cb: Callable[[str], None] | None) -> dict:
    validate_source(plan.source_dir, "standalone")
    _log(f"KidNet installer mode={plan.mode} dry_run={plan.dry_run}", log_cb)
    _log(f"Source:  {plan.source_dir}", log_cb)
    _log(f"Prefix:  {plan.prefix}", log_cb)
    _log(f"Data:    {plan.data_dir}", log_cb)

    for path in [plan.prefix, plan.bin_dir, plan.data_dir, plan.desktop_dir]:
        _ensure_dir(path, dry_run=plan.dry_run, cb=log_cb)

    payload_dst = plan.prefix / "app"
    _copytree(plan.source_dir, payload_dst, force=plan.force, dry_run=plan.dry_run, cb=log_cb)

    if plan.content_dir != (payload_dst / DEFAULT_CONTENT_DIR_NAME):
        _copytree(payload_dst / DEFAULT_CONTENT_DIR_NAME, plan.content_dir, force=plan.force, dry_run=plan.dry_run, cb=log_cb)

    venv_dir = plan.prefix / "venv"
    if plan.create_venv:
        if venv_dir.exists() and plan.force and not plan.dry_run:
            _log(f"rm -rf {venv_dir}", log_cb)
            shutil.rmtree(venv_dir)
        if not venv_dir.exists():
            _run([_detect_python(), "-m", "venv", str(venv_dir)], dry_run=plan.dry_run, cb=log_cb)
        pip = venv_dir / "bin" / "pip"
        _run([str(pip), "install", "--upgrade", "pip"], dry_run=plan.dry_run, cb=log_cb)
        _run([str(pip), "install", "-r", str(payload_dst / "requirements.txt")], dry_run=plan.dry_run, cb=log_cb)
        pth_dir = venv_dir / "lib"
        if not plan.dry_run:
            site_packages = None
            for candidate in pth_dir.glob("python*/site-packages"):
                site_packages = candidate
                break
            if site_packages is None:
                raise InstallError("Could not locate site-packages in venv")
            _write_text(site_packages / "kidnet.pth", str(payload_dst) + "\n", dry_run=False, cb=log_cb)
        else:
            _log(f"write {venv_dir}/lib/python*/site-packages/kidnet.pth -> {payload_dst}", log_cb)

    launcher = plan.bin_dir / "kidnet"
    _write_text(launcher, build_launcher_script_standalone(plan), executable=True, dry_run=plan.dry_run, cb=log_cb)

    desktop_file = plan.desktop_dir / f"{APP_ID}.desktop"
    _write_text(desktop_file, build_desktop_entry(plan), dry_run=plan.dry_run, cb=log_cb)

    manifest = {
        "app": APP_ID,
        "mode": plan.mode,
        "source_dir": str(plan.source_dir),
        "prefix": str(plan.prefix),
        "data_dir": str(plan.data_dir),
        "content_dir": str(plan.content_dir),
        "launcher": str(launcher),
        "desktop_entry": str(desktop_file),
        "service_file": None,
    }
    _write_text(plan.prefix / "install-manifest.json", json.dumps(manifest, indent=2) + "\n", dry_run=plan.dry_run, cb=log_cb)
    _log("Install complete.", log_cb)
    _log(f"Run: {launcher}", log_cb)
    _log(f"If {plan.bin_dir} is not on PATH, add it or run the launcher directly.", log_cb)
    return manifest


def _install_kiosk(plan: InstallPlan, *, log_cb: Callable[[str], None] | None) -> dict:
    validate_source(plan.source_dir, "kiosk")
    _log(f"KidNet installer mode={plan.mode} dry_run={plan.dry_run}", log_cb)
    _log(f"Source:  {plan.source_dir}", log_cb)
    _log(f"Prefix:  {plan.prefix}", log_cb)
    _log(f"Data:    {plan.data_dir}", log_cb)

    for path in [plan.prefix, plan.bin_dir, plan.data_dir, plan.desktop_dir]:
        _ensure_dir(path, dry_run=plan.dry_run, cb=log_cb)

    # Build native app
    make = shutil.which("make")
    if make is None:
        raise InstallError("make is required for kiosk/native install but was not found")
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if cc is None:
        _log("warning: no C compiler found in PATH; 'make' may fail", log_cb)
    _run([make, "-C", str(plan.source_dir)], dry_run=plan.dry_run, cb=log_cb)

    built = plan.source_dir / "build" / "kidnet"
    native_dst = plan.bin_dir / "kidnet-bin"
    _copyfile(built, native_dst, executable=True, dry_run=plan.dry_run, cb=log_cb)

    # Install content samples
    _copytree(plan.source_dir / DEFAULT_CONTENT_DIR_NAME, plan.content_dir, force=plan.force, dry_run=plan.dry_run, cb=log_cb)

    # Launcher wrapper (stable name)
    launcher = plan.bin_dir / "kidnet"
    _write_text(launcher, build_launcher_script_kiosk(plan), executable=True, dry_run=plan.dry_run, cb=log_cb)

    # Desktop entry for convenience (optional but harmless)
    desktop_file = plan.desktop_dir / f"{APP_ID}.desktop"
    _write_text(desktop_file, build_desktop_entry(plan, name="KidNet (Kiosk)"), dry_run=plan.dry_run, cb=log_cb)

    service_file = None
    if plan.install_systemd_user_service:
        _ensure_dir(plan.systemd_user_dir, dry_run=plan.dry_run, cb=log_cb)
        service_file = plan.systemd_user_dir / USER_SERVICE_NAME
        _write_text(service_file, build_kiosk_user_service(plan), dry_run=plan.dry_run, cb=log_cb)
        _log("NOTE: enable with: systemctl --user daemon-reload && systemctl --user enable --now " + USER_SERVICE_NAME, log_cb)

    manifest = {
        "app": APP_ID,
        "mode": plan.mode,
        "source_dir": str(plan.source_dir),
        "prefix": str(plan.prefix),
        "data_dir": str(plan.data_dir),
        "content_dir": str(plan.content_dir),
        "launcher": str(launcher),
        "native_binary": str(native_dst),
        "desktop_entry": str(desktop_file),
        "service_file": str(service_file) if service_file else None,
    }
    _write_text(plan.prefix / "install-manifest.json", json.dumps(manifest, indent=2) + "\n", dry_run=plan.dry_run, cb=log_cb)
    _log("Install complete.", log_cb)
    _log(f"Kiosk launcher: {launcher}", log_cb)
    _log(f"Data dir: {plan.data_dir}", log_cb)
    return manifest


def install(plan: InstallPlan, *, log_cb: Callable[[str], None] | None = None) -> dict:
    """Perform installation. Returns a summary dict."""
    if plan.mode == "kiosk":
        return _install_kiosk(plan, log_cb=log_cb)
    if plan.mode == "standalone":
        return _install_standalone(plan, log_cb=log_cb)
    raise InstallError(f"Unknown install mode: {plan.mode}")
