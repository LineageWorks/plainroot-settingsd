#!/usr/bin/env python3
"""Check installed activation metadata and auto-start on a private session bus."""
import configparser
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile


def call(method, *args):
    return subprocess.check_output([
        "gdbus", "call", "--session", "--dest", "com.github.ForgeDE.settingsd",
        "--object-path", "/com/github/ForgeDE/settingsd", "--method",
        "org.freedesktop.DBus.Properties." + method, "com.github.ForgeDE.Settingsd",
        *args], text=True, timeout=10)


if sys.argv[1] == "--client":
    assert "Adwaita" in call("Get", "GtkTheme")
    call("Set", "GtkTheme", "<'ActivationTest'>")
    assert "ActivationTest" in call("Get", "GtkTheme")
    with sqlite3.connect(Path(os.environ["XDG_DATA_HOME"]) / "ForgeDE/settingsd/settings.db") as db:
        assert db.execute("SELECT value FROM settings WHERE key='GtkTheme'").fetchone() == ("ActivationTest",)
    print("PASS: D-Bus activation, property update, and persistence")
else:
    build, datadir, bindir, dbus = sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix="forgede-activation-test-") as temporary:
        root = Path(temporary)
        env = os.environ.copy()
        env.update(HOME=temporary, XDG_CONFIG_HOME=str(root / "config"),
                   XDG_DATA_HOME=str(root / "data"), XDG_CACHE_HOME=str(root / "cache"),
                   XDG_RUNTIME_DIR=temporary, GSETTINGS_BACKEND="memory")
        env.pop("DBUS_SESSION_BUS_ADDRESS", None)
        stage = root / "stage"
        subprocess.run(["meson", "install", "-C", build, "--no-rebuild", "--destdir", str(stage)],
                       check=True, env=env, capture_output=True)
        share = stage / datadir.lstrip("/")
        service = share / "dbus-1/services/com.github.ForgeDE.settingsd.service"
        parser = configparser.ConfigParser(interpolation=None)
        parser.read(service)
        expected = str(Path(bindir) / "lattice-settingsd")
        assert parser["D-BUS Service"]["Exec"] == expected
        assert parser["D-BUS Service"]["Name"] == "com.github.ForgeDE.settingsd"
        executable = stage / expected.lstrip("/")
        assert executable.is_file()
        # DESTDIR is a packaging root, not the runtime prefix. Relocate only
        # this test's staged service so the bus launches the staged executable.
        service.write_text(service.read_text().replace("Exec=" + expected,
                                                      "Exec=" + str(executable)))
        env["XDG_DATA_DIRS"] = str(share) + ":/usr/share"
        subprocess.run([dbus, "--", sys.executable, str(Path(__file__).resolve()), "--client"],
                       env=env, check=True, timeout=30)
