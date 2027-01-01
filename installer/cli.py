from __future__ import annotations

import argparse
import sys
from pathlib import Path

from .common import InstallError, InstallPlan, install


def _default_source() -> Path:
    # repo root (installer/ is at repo root)
    return Path(__file__).resolve().parents[1]


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        prog="kidnet-install",
        description="Install KidNet (CLI). Supports kiosk (system-style) and standalone (per-user) modes.",
    )
    p.add_argument(
        "--mode",
        choices=["kiosk", "standalone"],
        default="standalone",
        help="Install mode. 'kiosk' uses /opt/kidnet + /var/lib/kidnet defaults and can install a user systemd service. 'standalone' installs per-user (default).",
    )
    p.add_argument("--source", default=str(_default_source()), help="Path to KidNet source checkout (default: repo root).")
    p.add_argument("--prefix", help="Install prefix (default depends on mode).")
    p.add_argument("--data-dir", help="Data directory (default depends on mode).")
    p.add_argument("--bin-dir", help="Launcher directory (standalone mode; default: ~/.local/bin).")
    p.add_argument("--desktop-dir", help="Desktop entry directory (standalone mode; default: ~/.local/share/applications).")
    p.add_argument("--no-venv", action="store_true", help="Do not create a virtualenv; use the current Python environment.")
    p.add_argument(
        "--kiosk-user-service",
        action="store_true",
        help="Install a user-level systemd service for kiosk mode (default for kiosk mode).",
    )
    p.add_argument(
        "--no-kiosk-user-service",
        action="store_true",
        help="Do not install the user-level systemd service in kiosk mode.",
    )
    p.add_argument("--force", action="store_true", help="Replace existing install destination.")
    p.add_argument("--dry-run", action="store_true", help="Show what would be done without making changes.")
    p.add_argument("--print-plan", action="store_true", help="Print the resolved install plan as JSON and exit.")
    return p


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    source = Path(args.source).expanduser().resolve()

    if args.mode == "kiosk":
        install_service = True
        if args.no_kiosk_user_service:
            install_service = False
        elif args.kiosk_user_service:
            install_service = True
        plan = InstallPlan.kiosk(
            source_dir=source,
            prefix=args.prefix,
            data_dir=args.data_dir,
            install_systemd_user_service=install_service,
            create_venv=not args.no_venv,
            force=args.force,
            dry_run=args.dry_run,
        )
    else:
        plan = InstallPlan.standalone(
            source_dir=source,
            prefix=args.prefix,
            data_dir=args.data_dir,
            bin_dir=args.bin_dir,
            desktop_dir=args.desktop_dir,
            create_venv=not args.no_venv,
            force=args.force,
            dry_run=args.dry_run,
        )

    if args.print_plan:
        import json

        print(json.dumps(plan.to_dict(), indent=2))
        return 0

    try:
        install(plan)
    except InstallError as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        print("cancelled", file=sys.stderr)
        return 130
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
