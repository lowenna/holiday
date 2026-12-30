Import("env")
import os
import shutil
import json
from datetime import datetime

REPO_RAW_BASE = "https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/firmware"

def get_board_key(env):
    pio_env = env.subst("$PIOENV").lower()
    if "waveshare" in pio_env:
        return "waveshare-43c"
    return "aztouch"

def after_build(source, target, env):
    bin_path = str(next(iter(target)))
    if not os.path.exists(bin_path):
        return

    project_dir = env.subst("$PROJECT_DIR")
    fw_dir = os.path.join(project_dir, "firmware")
    os.makedirs(fw_dir, exist_ok=True)

    ver_header = os.path.join(project_dir, "include", "fw_version.h")
    version_str = datetime.now().strftime("%Y.%m.%d.%H%M")
    if os.path.exists(ver_header):
        with open(ver_header, "r", encoding="utf-8") as f:
            for line in f:
                if "#define FW_VERSION" in line:
                    parts = line.split('"')
                    if len(parts) >= 2:
                        it = iter(parts)
                        next(it)
                        version_str = next(it)
                    break

    board_key = get_board_key(env)
    bin_filename = f"firmware-{board_key}.bin"
    dest_bin = os.path.join(fw_dir, bin_filename)
    shutil.copy2(bin_path, dest_bin)

    build_dir = os.path.dirname(bin_path)
    for part_name in ("bootloader.bin", "partitions.bin"):
        src_part = os.path.join(build_dir, part_name)
        if os.path.exists(src_part):
            shutil.copy2(src_part, os.path.join(fw_dir, f"{board_key}-{part_name}"))

    pio_pkg_dir = env.subst("$PROJECT_PACKAGES_DIR")
    if pio_pkg_dir:
        boot_app0 = os.path.join(pio_pkg_dir, "framework-arduinoespressif32", "tools", "partitions", "boot_app0.bin")
        if os.path.exists(boot_app0):
            shutil.copy2(boot_app0, os.path.join(fw_dir, "boot_app0.bin"))

        esptool_exe = os.path.join(pio_pkg_dir, "tool-esptoolpy", "esptool.exe")
        tools_dir = os.path.join(project_dir, "tools")
        if os.path.exists(esptool_exe) and os.path.isdir(tools_dir):
            dest_esp = os.path.join(tools_dir, "esptool.exe")
            if not os.path.exists(dest_esp) or os.path.getsize(dest_esp) != os.path.getsize(esptool_exe):
                shutil.copy2(esptool_exe, dest_esp)

    dest_json = os.path.join(fw_dir, "version.json")
    urls_map = {
        "aztouch": f"{REPO_RAW_BASE}/firmware-aztouch.bin",
        "waveshare-43c": f"{REPO_RAW_BASE}/firmware-waveshare-43c.bin"
    }
    versions_map = {}
    if os.path.exists(dest_json):
        try:
            with open(dest_json, "r", encoding="utf-8") as f:
                existing = json.load(f)
                if isinstance(existing.get("urls"), dict):
                    urls_map.update(existing["urls"])
                if isinstance(existing.get("versions"), dict):
                    versions_map.update(existing["versions"])
                elif isinstance(existing.get("version"), str):
                    versions_map["aztouch"] = existing["version"]
                    versions_map["waveshare-43c"] = existing["version"]
        except Exception:
            pass

    urls_map[board_key] = f"{REPO_RAW_BASE}/{bin_filename}"
    versions_map[board_key] = version_str

    version_data = {
        "version": version_str,
        "versions": versions_map,
        "url": urls_map["aztouch"],
        "urls": urls_map
    }
    with open(dest_json, "w", encoding="utf-8") as f:
        json.dump(version_data, f, indent=2)

    print(f"[OTA] Published v{version_str} ({board_key}) -> {dest_bin}")

def stamp_version_before_build():
    project_dir = env.subst("$PROJECT_DIR")
    inc_dir = os.path.join(project_dir, "include")
    os.makedirs(inc_dir, exist_ok=True)
    ver_header = os.path.join(inc_dir, "fw_version.h")

    version_str = os.environ.get("FW_VERSION_OVERRIDE", "").strip() or datetime.now().strftime("%Y.%m.%d.%H%M")
    with open(ver_header, "w", encoding="utf-8") as f:
        f.write("#pragma once\n")
        f.write(f'#define FW_VERSION "{version_str}"\n')

    print(f"[OTA] Stamped FW_VERSION = {version_str}")

stamp_version_before_build()
env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", after_build)
