#!/usr/bin/env python3
"""Copy Qt runtime libraries and plugins next to the packaged client.

Usage:
    python3 scripts/bundle-qt-runtime.py --dist <dist-dir> --qt-prefix <qt-prefix>

Used when Qt comes from a non-system prefix (e.g. a user-level conda env),
so the packaged client does not depend on system Qt6 packages.
"""
import argparse
import os
import pathlib
import re
import shutil
import subprocess

NEEDED = re.compile(r"\[([^\]]+)\]")


def needed(path):
    result = subprocess.run(["readelf", "-d", str(path)],
                            capture_output=True, text=True)
    return [name
            for line in result.stdout.splitlines()
            if "(NEEDED)" in line
            for name in NEEDED.findall(line)]


def copy_path(src, dst):
    if dst.is_symlink() or dst.exists():
        dst.unlink()
    if src.is_symlink():
        dst.symlink_to(os.readlink(src))
    else:
        shutil.copyfile(src, dst)


def symlink_chain(candidate):
    """Yield (source, output-name) for a lib and every symlink target it uses.

    A SONAME such as libQt6Network.so.6 is usually a symlink to the real file
    libQt6Network.so.6.12.1.  Copying only the symlink leaves a broken link in
    the bundle, so follow the chain and copy the real file as well.
    """
    current = candidate
    names = set()
    while True:
        name = current.name
        if name in names:
            return
        names.add(name)
        if current.is_symlink():
            yield current, name
            target = pathlib.Path(os.readlink(current))
            nxt = target if target.is_absolute() else current.parent / target
            if not nxt.exists():
                return
            current = nxt
        else:
            yield current, name
            return


def copy_tree(src, dst):
    dst.mkdir(parents=True, exist_ok=True)
    for item in src.rglob("*"):
        rel = item.relative_to(src)
        target = dst / rel
        if item.is_dir():
            target.mkdir(parents=True, exist_ok=True)
        else:
            target.parent.mkdir(parents=True, exist_ok=True)
            copy_path(item, target)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dist", required=True, type=pathlib.Path)
    parser.add_argument("--qt-prefix", required=True, type=pathlib.Path)
    args = parser.parse_args()

    dist = args.dist
    qt = args.qt_prefix
    lib = qt / "lib"
    ui = dist / "wechat-ui"
    if not ui.exists():
        raise SystemExit(f"missing client binary: {ui}")

    plugins_src = lib / "qt6" / "plugins"
    if not plugins_src.exists():
        plugins_src = qt / "plugins"
    qxcb = plugins_src / "platforms" / "libqxcb.so"

    queue = [ui] + ([qxcb] if qxcb.exists() else [])
    seen = set()
    libraries = []
    while queue:
        current = queue.pop(0)
        for name in needed(current):
            if name in seen:
                continue
            seen.add(name)
            candidate = lib / name
            if candidate.exists() or candidate.is_symlink():
                libraries.append(candidate)
                queue.append(candidate)

    # QML modules used by the Qt Quick UI (Controls Basic, Dialogs, Window,
    # Layouts, Templates, QtQml models). Copy them next to the binary before
    # collecting shared-library dependencies so the bundled runtime can load
    # every QML plugin without system Qt packages.
    qml_src = qt / "qml"
    if not qml_src.exists():
        qml_src = lib / "qml"
    qml_dest = dist / "qml"
    if qml_src.exists():
        for sub in ("QtQuick", "QtQml", "QML"):
            if (qml_src / sub).exists():
                copy_tree(qml_src / sub, qml_dest / sub)
        for so in qml_dest.rglob("*.so*"):
            queue.append(so)
    (dist / "qt.conf").write_text(
        "[Paths]\nPrefix = .\nPlugins = plugins\nQmlImports = qml\nLibraries = lib\n",
        encoding="utf-8",
    )

    (dist / "lib").mkdir(parents=True, exist_ok=True)
    copied = set()
    for candidate in libraries:
        for src, name in symlink_chain(candidate):
            if name in copied:
                continue
            copied.add(name)
            copy_path(src, dist / "lib" / name)

    if plugins_src.exists():
        copy_tree(plugins_src, dist / "plugins")

    # Extra plugins vendored in the repo (e.g. fcitx Qt6 input method plugin;
    # the conda Qt build only ships ibus/compose).
    extra_plugins = pathlib.Path(__file__).resolve().parent.parent / "deploy" / "plugins"
    if extra_plugins.is_dir():
        copy_tree(extra_plugins, dist / "plugins")

    launcher = dist / "start-lanwechat.sh"
    launcher.write_text(
        "#!/bin/sh\n"
        'DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\n'
        'export QT_PLUGIN_PATH="$DIR/plugins"\n'
        'export LD_LIBRARY_PATH="$DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\n'
        'exec "$DIR/wechat-ui" "$@"\n'
    )
    launcher.chmod(0o755)
    print(f"bundled Qt runtime: {len(libraries)} libraries")


if __name__ == "__main__":
    main()
