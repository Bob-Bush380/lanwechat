#!/usr/bin/env python3
"""Inject DevEco auto-signing config into a harmonydeployqt-generated HAP project,
and align bundleName with the signing profile so hvigor can sign the HAP.

harmonydeployqt6 regenerates the DevEco project each run and clears signingConfigs,
so this script must be run after every regeneration, before hvigor assembleHap.

Usage:
    python ohos-sign-project.py <hap-project-dir> [--bundle-name <name>]

The signing material is read from ~/.ohos/config/ (DevEco auto-signing). It picks
the newest *.cer/*.p12/*.p7b set there.
"""
import argparse
import glob
import json
import os
import re
import sys

HOME = os.path.expanduser("~")
CONFIG_DIR = os.path.join(HOME, ".ohos", "config")


def find_material():
    cers = sorted(glob.glob(os.path.join(CONFIG_DIR, "*.cer")), key=os.path.getmtime, reverse=True)
    if not cers:
        sys.exit("No .cer found in " + CONFIG_DIR + " — open DevEco and enable auto-signing first.")
    stem = cers[0]
    p12 = stem[:-4] + ".p12"
    p7b = stem[:-4] + ".p7b"
    if not (os.path.exists(p12) and os.path.exists(p7b)):
        sys.exit("Missing .p12/.p7b next to " + stem)
    return stem, p12, p7b


def profile_bundle_name(p7b):
    data = open(p7b, "rb").read()
    m = re.search(rb"(org\.qtproject\.example\.[A-Za-z0-9_.]+|[a-zA-Z][a-zA-Z0-9_]*(\.[a-zA-Z][a-zA-Z0-9_]*){2,})", data)
    return m.group(1).decode() if m else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("project")
    ap.add_argument("--bundle-name", default=None)
    args = ap.parse_args()

    cer, p12, p7b = find_material()
    bundle = args.bundle_name or profile_bundle_name(p7b)
    if not bundle:
        sys.exit("Could not detect bundleName in profile; pass --bundle-name explicitly.")

    def win(p):
        # JSON5/JSON strings treat backslash as escape; use forward slashes,
        # which the Windows APIs used by hvigor accept for these paths.
        return p.replace("\\", "/")

    signing = {
        "name": "default",
        "type": "HarmonyOS",
        "material": {
            "certpath": win(cer),
            "keyAlias": "debugKey",
            # DevEco auto-generated debug key passwords are fixed literals.
            "keyPassword": "0000001B066479F7BAF9442A59D51E7BB324CCEC63B2EEF06EE48D2765CEF49DF73C23189E0FDF179A130A",
            "profile": win(p7b),
            "signAlg": "SHA256withECDSA",
            "storeFile": win(p12),
            "storePassword": "0000001B064D0360467B2B8A7D4D4CA0FFBD7C2CD7C8ADA84008E685F1D7DD9D18272E18A5DCDC4967AAD5",
        },
    }

    bp = os.path.join(args.project, "build-profile.json5")
    text = open(bp, encoding="utf-8").read()
    text = re.sub(r'"signingConfigs"\s*:\s*\[\s*\]',
                  '"signingConfigs": [' + json.dumps(signing, ensure_ascii=False) + ']', text, count=1)
    open(bp, "w", encoding="utf-8").write(text)

    app_json = os.path.join(args.project, "AppScope", "app.json5")
    text = open(app_json, encoding="utf-8").read()
    text = re.sub(r'("bundleName"\s*:\s*")[^"]*(")', lambda m: m.group(1) + bundle + m.group(2), text, count=1)
    open(app_json, "w", encoding="utf-8").write(text)

    print(f"bundleName={bundle}")
    print(f"cer={cer}")
    print("Injected signingConfigs into", bp)


if __name__ == "__main__":
    main()
