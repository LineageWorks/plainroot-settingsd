#!/usr/bin/env python3
"""Exercise cross-process settings persistence with the actual keyfile backend."""
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import time


def command(*args):
    return subprocess.check_output(args, text=True, stderr=subprocess.PIPE, timeout=5).strip()


def bus(method, *args):
    return command('gdbus', 'call', '--session', '--dest', 'org.plainroot.Settingsd',
                   '--object-path', '/org.plainroot.Settingsd', '--method',
                   'org.freedesktop.DBus.Properties.' + method,
                   'org.plainroot.Settingsd', *args)


def wait_for(predicate, description):
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        try:
            if predicate():
                return
        except subprocess.CalledProcessError:
            pass
        time.sleep(0.04)
    raise AssertionError(description)


def owned_by(pid):
    return str(pid) in command('gdbus', 'call', '--session', '--dest',
        'org.freedesktop.DBus', '--object-path', '/org/freedesktop/DBus',
        '--method', 'org.freedesktop.DBus.GetConnectionUnixProcessID',
        'org.plainroot.Settingsd')


def gget(key):
    return command('gsettings', 'get', 'org.gnome.desktop.interface', key)


def gset(key, value):
    command('gsettings', 'set', 'org.gnome.desktop.interface', key, value)


if sys.argv[1] == '--client':
    daemon = None
    stale = None
    with tempfile.TemporaryFile(mode='w+') as log:
        try:
            daemon = subprocess.Popen([sys.argv[2]], stdout=log, stderr=log)
            wait_for(lambda: owned_by(daemon.pid), 'daemon did not start')
            # A short-lived application exits after setting the theme.
            bus('Set', 'GtkTheme', "<'plainroot-appearance-persistence-dark'>")
            wait_for(lambda: gget('gtk-theme') == "'plainroot-appearance-persistence-dark'",
                     'D-Bus theme did not reach the persistent GSettings backend')
            # A new application must not restore its previously cached theme
            # through the compatibility backend, even if it is not Adwaita.
            gset('gtk-theme', 'plainroot-appearance-old-selection-dark')
            wait_for(lambda: gget('gtk-theme') == "'plainroot-appearance-persistence-dark'",
                     'external writer replaced the authoritative GTK theme')
            assert 'plainroot-appearance-persistence-dark' in bus('Get', 'GtkTheme')
            gset('color-scheme', 'prefer-dark')
            wait_for(lambda: 'prefer-dark' in bus('Get', 'ColorScheme'),
                     'GSettings color-scheme change was not imported')
            bus('Set', 'GtkTheme', "<'plainroot-appearance-persistence-dark'>")
            # A long-lived keyfile client caches an older generated theme.
            stale = subprocess.Popen([sys.argv[3]], stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, text=True)
            assert stale.stdout.readline().strip() == 'plainroot-appearance-persistence-dark'
            bus('Set', 'GtkTheme', "<'plainroot-appearance-new-selection-dark'>")
            assert 'plainroot-appearance-new-selection-dark' in bus('Get', 'GtkTheme')
            stale.communicate('write\n', timeout=5)
            assert stale.returncode == 0
            wait_for(lambda: 'StaleClientCursor' in bus('Get', 'CursorTheme'),
                     'stale cursor write was not observed')
            wait_for(lambda: gget('gtk-theme') == "'plainroot-appearance-new-selection-dark'",
                     'unrelated stale keyfile write restored an old GTK theme')
            bus('Set', 'GtkTheme', "<'plainroot-appearance-persistence-dark'>")
            # Simulate a stale client restoring the fallback while closing.
            gset('gtk-theme', 'Adwaita')
            wait_for(lambda: gget('gtk-theme') == "'plainroot-appearance-persistence-dark'",
                     'stale Adwaita reset was not repaired')
            assert 'plainroot-appearance-persistence-dark' in bus('Get', 'GtkTheme')
            daemon.terminate()
            daemon.wait(timeout=5)
            daemon = subprocess.Popen([sys.argv[2]], stdout=log, stderr=log)
            wait_for(lambda: owned_by(daemon.pid), 'restarted daemon did not own the name')
            assert 'plainroot-appearance-persistence-dark' in bus('Get', 'GtkTheme')
            assert gget('gtk-theme') == "'plainroot-appearance-persistence-dark'"
            database = Path(os.environ['XDG_DATA_HOME']) / 'plainroot/settingsd/settings.db'
            with sqlite3.connect(database) as connection:
                assert connection.execute("SELECT value FROM settings WHERE key='GtkTheme'").fetchone() == ('plainroot-appearance-persistence-dark',)
            # D-Bus writes must use the same rollback path as internal updates.
            gtk4 = Path(os.environ['XDG_CONFIG_HOME']) / 'gtk-4.0/settings.ini'
            before = gtk4.read_text()
            gtk4.write_text('invalid configuration\n')
            try:
                bus('Set', 'GtkTheme', "<'ShouldNotBeSaved'>")
                raise AssertionError('invalid compatibility file did not reject D-Bus Set')
            except subprocess.CalledProcessError:
                pass
            assert 'plainroot-appearance-persistence-dark' in bus('Get', 'GtkTheme')
            with sqlite3.connect(database) as connection:
                assert connection.execute("SELECT value FROM settings WHERE key='GtkTheme'").fetchone() == ('plainroot-appearance-persistence-dark',)
            gtk4.write_text(before.replace('plainroot-appearance-persistence-dark', 'OldTheme'))
            bus('Set', 'GtkTheme', "<'plainroot-appearance-persistence-dark'>")
            assert 'plainroot-appearance-persistence-dark' in gtk4.read_text()
            command('gdbus', 'call', '--session', '--dest', 'org.plainroot.Settingsd',
                    '--object-path', '/org.plainroot.Settingsd', '--method',
                    'org.plainroot.Settingsd.Reset', 'GtkTheme')
            assert 'Adwaita' in bus('Get', 'GtkTheme')
            assert gget('gtk-theme') == "'Adwaita'"
            print('PASS: GTK authority, client exit, stale cursor writes, restart, D-Bus rollback, reapply, and explicit reset')
        finally:
            if stale is not None and stale.poll() is None:
                stale.kill()
                stale.wait(timeout=5)
            if daemon is not None and daemon.poll() is None:
                daemon.terminate()
                daemon.wait(timeout=5)
            log.seek(0)
            print(log.read(), end='')
else:
    daemon, dbus, stale_client = sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix='plainroot-gsettings-test-') as temporary:
        root = Path(temporary)
        env = dict(os.environ, HOME=temporary, XDG_CONFIG_HOME=str(root / 'config'),
                   XDG_DATA_HOME=str(root / 'data'), XDG_CACHE_HOME=str(root / 'cache'),
                   XDG_RUNTIME_DIR=temporary, GSETTINGS_BACKEND='keyfile',
                   XDG_DATA_DIRS=str(root / 'share'),
                   GSETTINGS_SCHEMA_DIR='/usr/share/glib-2.0/schemas')
        env.pop('DBUS_SESSION_BUS_ADDRESS', None)
        subprocess.run([dbus, '--', sys.executable, str(Path(__file__).resolve()),
                        '--client', str(Path(daemon).resolve()), str(Path(stale_client).resolve())], env=env, check=True, timeout=25)
