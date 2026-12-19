#!/usr/bin/env python3
"""Copy Qt runtime libraries, QML modules and plugins next to the packaged client.

Usage:
    python3 scripts/bundle-qt-runtime.py --dist <dist-dir> --qt-prefix <qt-prefix>

Used when Qt comes from a non-system prefix (e.g. a user-level conda env or a
cross-compilation target sysroot), so the packaged client does not depend on
system Qt6 packages.

Environment:
    READELF   readelf binary to use (default: readelf); set to a cross-readelf
              when bundling for another architecture.
"""
import argparse
import os
import pathlib
import re
import shutil
import subprocess

NEEDED = re.compile(r"\[([^\]]+)\]")
READELF = os.environ.get("READELF", "readelf")


def needed(path):
    result = subprocess.run([READELF, "-d", str(path)],
                            capture_output=True, text=True)
    return [name
            for line in result.stdout.splitlines()
            if "(NEEDED)" in line
            for name in NEEDED.findall(line)]


def elf_machine(path):
    """Return the ELF e_machine value (0x3e x86_64, 0xb7 aarch64), or None."""
    try:
        with open(path, "rb") as f:
            head = f.read(20)
    except OSError:
        return None
    if len(head) < 20 or head[:4] != b"\x7fELF":
        return None
    return int.from_bytes(head[18:20], "little")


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


def first_existing(candidates):
    for c in candidates:
        if c.exists():
            return c
    return None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dist", required=True, type=pathlib.Path)
    parser.add_argument("--qt-prefix", required=True, type=pathlib.Path)
    parser.add_argument("--extra-plugins", type=pathlib.Path, default=None,
                        help="extra plugin tree to merge (default: deploy/plugins)")
    args = parser.parse_args()

    dist = args.dist
    qt = args.qt_prefix
    lib = qt / "lib"
    for cand in (qt / "lib64", qt / "lib"):
        if (cand / "libQt6Core.so.6").exists() or (cand / "libQt6Core.so.6").is_symlink():
            lib = cand
            break
    ui = dist / "wechat-ui"
    if not ui.exists():
        raise SystemExit(f"missing client binary: {ui}")

    plugins_src = first_existing([lib / "qt6" / "plugins", qt / "plugins"])
    qml_src = first_existing([qt / "qml", lib / "qml", lib / "qt6" / "qml"])

    dist_plugins = dist / "plugins"
    if plugins_src is not None:
        copy_tree(plugins_src, dist_plugins)

    if qml_src is not None:
        copy_tree(qml_src, dist / "qml")

    # Extra plugins vendored in the repo or supplied explicitly (e.g. fcitx
    # Qt6 input method plugin; the conda Qt build only ships ibus/compose).
    # Plugins built for a different ELF machine are skipped.
    extra_plugins = args.extra_plugins
    if extra_plugins is None:
        extra_plugins = pathlib.Path(__file__).resolve().parent.parent / "deploy" / "plugins"
    ui_machine = elf_machine(ui)
    if extra_plugins.is_dir():
        for item in sorted(extra_plugins.rglob("*")):
            if not item.is_file():
                continue
            machine = elf_machine(item)
            if ui_machine is not None and machine is not None and machine != ui_machine:
                print(f"skip extra plugin for other arch: {item.name}")
                continue
            rel = item.relative_to(extra_plugins)
            target = dist_plugins / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            copy_path(item, target)

    (dist / "qt.conf").write_text(
        "[Paths]\nPrefix = .\nPlugins = plugins\nQmlImports = qml\nLibraries = lib\n",
        encoding="utf-8",
    )

    # Collect shared-library dependencies from the client, every bundled plugin
    # and every QML module, resolving only libraries present in the Qt prefix.
    queue = [ui]
    for tree in (dist_plugins, dist / "qml"):
        if tree.exists():
            queue += [p for p in tree.rglob("*")
                      if p.is_file() and ".so" in p.name]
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

    (dist / "lib").mkdir(parents=True, exist_ok=True)
    copied = set()
    for candidate in libraries:
        for src, name in symlink_chain(candidate):
            if name in copied:
                continue
            copied.add(name)
            copy_path(src, dist / "lib" / name)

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
