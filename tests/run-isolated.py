#!/usr/bin/env python3
"""Run tests without accessing the user's settings, bus, or display."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(prefix="plainroot-settings-test-") as temporary:
    root = Path(temporary)
    env = os.environ.copy()
    env.update(HOME=temporary, XDG_CONFIG_HOME=str(root / "config"),
               XDG_DATA_HOME=str(root / "data"), XDG_CACHE_HOME=str(root / "cache"),
               XDG_RUNTIME_DIR=str(root), GSETTINGS_BACKEND="memory",
               GTK_A11Y="none", GDK_BACKEND="x11")
    env.pop("DBUS_SESSION_BUS_ADDRESS", None)
    env.pop("GTK_THEME", None)
    server = None
    try:
        if sys.argv[1] == "--display":
            read_fd, write_fd = os.pipe()
            server = subprocess.Popen([sys.argv[2], "-displayfd", str(write_fd),
                                       "-screen", "0", "800x600x24", "-nolisten", "tcp"],
                                      pass_fds=(write_fd,), env=env,
                                      stdout=subprocess.DEVNULL)
            os.close(write_fd)
            with os.fdopen(read_fd) as pipe:
                display = pipe.readline().strip()
            if not display:
                raise RuntimeError("Xvfb did not create a display")
            env["DISPLAY"] = ":" + display
            command = [sys.argv[3], "--", sys.argv[4]]
        else:
            command = sys.argv[1:]
        subprocess.run(command, env=env, check=True, timeout=30)
    finally:
        if server is not None:
            server.terminate()
            server.wait(timeout=10)
