import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from installer.common import InstallError, InstallPlan, build_kiosk_user_service, build_launcher_script_standalone, install, validate_source


class InstallerPlanTests(unittest.TestCase):
    def test_standalone_plan_defaults_are_user_local(self):
        src = Path("/tmp/src")
        plan = InstallPlan.standalone(src)
        self.assertEqual(plan.mode, "standalone")
        self.assertTrue(str(plan.prefix).endswith("/.local/share/kidnet"))
        self.assertTrue(str(plan.bin_dir).endswith("/.local/bin"))
        self.assertFalse(plan.install_systemd_user_service)

    def test_kiosk_plan_defaults(self):
        src = Path("/tmp/src")
        plan = InstallPlan.kiosk(src)
        self.assertEqual(plan.mode, "kiosk")
        self.assertEqual(str(plan.prefix), "/opt/kidnet")
        self.assertEqual(str(plan.data_dir), "/var/lib/kidnet")
        self.assertTrue(plan.install_systemd_user_service)

    def test_validate_source_standalone(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / "kidnet").mkdir()
            (root / "kidnet" / "__main__.py").write_text("#x")
            (root / "backend" / "core").mkdir(parents=True)
            (root / "backend" / "core" / "app.py").write_text("#x")
            (root / "content_samples").mkdir()
            (root / "requirements.txt").write_text("PySide6>=6.7,<7\n")
            validate_source(root, "standalone")

    def test_validate_source_kiosk_missing_makefile(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / "content_samples").mkdir()
            (root / "src").mkdir()
            (root / "src" / "main.c").write_text("int main(){return 0;}")
            with self.assertRaises(InstallError):
                validate_source(root, "kiosk")


class InstallerDryRunTests(unittest.TestCase):
    def _make_standalone_source(self, root: Path) -> None:
        (root / "kidnet").mkdir()
        (root / "kidnet" / "__main__.py").write_text("print('hi')\n")
        (root / "backend" / "core").mkdir(parents=True)
        (root / "backend" / "core" / "app.py").write_text("# app\n")
        (root / "content_samples").mkdir()
        (root / "content_samples" / "sample.json").write_text("{}\n")
        (root / "requirements.txt").write_text("# none\n")

    def test_standalone_dry_run_does_not_write(self):
        with tempfile.TemporaryDirectory() as td:
            td_path = Path(td)
            src = td_path / "src"
            src.mkdir()
            self._make_standalone_source(src)
            prefix = td_path / "prefix"
            data = td_path / "data"
            plan = InstallPlan.standalone(
                src, prefix=prefix, data_dir=data,
                bin_dir=td_path / "bin", desktop_dir=td_path / "apps",
                dry_run=True, create_venv=False,
            )
            logs = []
            manifest = install(plan, log_cb=logs.append)
            self.assertEqual(manifest["mode"], "standalone")
            # dry-run should not create real payload
            self.assertFalse((prefix / "app").exists())
            self.assertTrue(any("dry_run=True" in l for l in logs))

    def test_standalone_install_creates_launcher_and_manifest_without_venv(self):
        with tempfile.TemporaryDirectory() as td:
            td_path = Path(td)
            src = td_path / "src"
            src.mkdir()
            self._make_standalone_source(src)
            prefix = td_path / "prefix"
            data = td_path / "data"
            plan = InstallPlan.standalone(
                src, prefix=prefix, data_dir=data,
                bin_dir=td_path / "bin", desktop_dir=td_path / "apps",
                dry_run=False, create_venv=False,
            )
            manifest = install(plan)
            launcher = Path(manifest["launcher"])
            self.assertTrue(launcher.exists())
            self.assertTrue(os.access(launcher, os.X_OK))
            text = launcher.read_text()
            self.assertIn("-m kidnet", text)
            manifest_path = prefix / "install-manifest.json"
            self.assertTrue(manifest_path.exists())
            loaded = json.loads(manifest_path.read_text())
            self.assertEqual(loaded["mode"], "standalone")
            self.assertTrue((prefix / "app" / "kidnet" / "__main__.py").exists())
            self.assertTrue((prefix / "content_samples" / "sample.json").exists())

    def test_standalone_force_replaces_existing_destination(self):
        with tempfile.TemporaryDirectory() as td:
            td_path = Path(td)
            src = td_path / "src"
            src.mkdir()
            self._make_standalone_source(src)
            prefix = td_path / "prefix"
            data = td_path / "data"
            plan = InstallPlan.standalone(
                src, prefix=prefix, data_dir=data,
                bin_dir=td_path / "bin", desktop_dir=td_path / "apps",
                create_venv=False,
            )
            install(plan)
            # second install without force should fail
            with self.assertRaises(InstallError):
                install(plan)
            # with force should succeed
            plan2 = InstallPlan.standalone(
                src, prefix=prefix, data_dir=data,
                bin_dir=td_path / "bin", desktop_dir=td_path / "apps",
                create_venv=False, force=True,
            )
            manifest = install(plan2)
            self.assertEqual(manifest["mode"], "standalone")

    def test_kiosk_install_uses_make_and_copies_binary(self):
        with tempfile.TemporaryDirectory() as td:
            td_path = Path(td)
            src = td_path / "src"
            src.mkdir()
            (src / "content_samples").mkdir()
            (src / "content_samples" / "x.json").write_text("{}\n")
            (src / "Makefile").write_text("all:\n\t@true\n")
            (src / "src").mkdir()
            (src / "src" / "main.c").write_text("int main(){return 0;}")
            # fake built binary
            build = src / "build"
            build.mkdir()
            built = build / "kidnet"
            built.write_text("#!/bin/sh\necho hi\n")
            built.chmod(0o755)

            prefix = td_path / "opt" / "kidnet"
            data = td_path / "var" / "lib" / "kidnet"
            plan = InstallPlan.kiosk(
                src,
                prefix=prefix,
                data_dir=data,
                install_systemd_user_service=False,
                create_venv=False,
                force=False,
            )
            with mock.patch("installer.common._run") as run_mock:
                manifest = install(plan)
                # make should have been invoked
                self.assertTrue(any(cmd[:2] == [mock.ANY, "-C"] or (len(cmd) >= 3 and cmd[1] == "-C") for cmd in [c.args[0] for c in run_mock.call_args_list]))
            launcher = Path(manifest["launcher"])
            native = Path(manifest["native_binary"])
            self.assertTrue(launcher.exists())
            self.assertTrue(native.exists())
            launcher_text = launcher.read_text()
            self.assertIn("kidnet-bin", launcher_text)
            self.assertIn("--data-dir", launcher_text)
            self.assertTrue((prefix / "content_samples" / "x.json").exists())

    def test_launcher_script_contains_paths(self):
        plan = InstallPlan.standalone(Path("/tmp/src"), prefix=Path("/tmp/pfx"), data_dir=Path("/tmp/data"), create_venv=False)
        script = build_launcher_script_standalone(plan)
        self.assertIn("-m kidnet", script)
        self.assertIn("KIDNET_DATA_DIR", script)

    def test_kiosk_service_mentions_launcher(self):
        plan = InstallPlan.kiosk(Path("/tmp/src"), prefix=Path("/tmp/pfx"), data_dir=Path("/tmp/data"))
        svc = build_kiosk_user_service(plan)
        self.assertIn("ExecStart=/tmp/pfx/bin/kidnet", svc)
        self.assertIn("KIDNET_DATA_DIR=/tmp/data", svc)


if __name__ == "__main__":
    unittest.main()
