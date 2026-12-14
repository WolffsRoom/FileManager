"""Verify the actual paired development artifacts, including ZIP CRC and SFO."""
import argparse
import hashlib
import json
import struct
import zipfile
import configparser
from pathlib import Path

if not __debug__:
    raise RuntimeError("Package verification requires Python assertions enabled")


def sfo_strings(data):
    magic, _, keys, values, count = struct.unpack_from("<4sIIII", data)
    assert magic == b"\0PSF" and count < 256
    result = {}
    for i in range(count):
        key, kind, size, capacity, offset = struct.unpack_from("<HHIII", data, 20 + i * 16)
        assert keys + key < values <= len(data)
        end = data.index(0, keys + key, values)
        name = data[keys + key:end].decode("utf-8")
        assert name not in result and size <= capacity and values + offset + capacity <= len(data)
        raw = data[values + offset:values + offset + size]
        result[name] = raw.rstrip(b"\0").decode("utf-8") if kind == 0x204 else raw.hex()
    return result


def verify(vpk, plugin, probe=None):
    plugin_bytes = plugin.read_bytes()
    assert plugin_bytes[:4] == b"SCE\0", "Plugin is not a Vita SELF"
    digest = hashlib.sha256(plugin_bytes).hexdigest()
    with zipfile.ZipFile(vpk) as archive:
        names = archive.namelist()
        assert len(names) == len(set(names)), "Duplicate package path"
        assert archive.testzip() is None, "Bad package CRC"
        assert all(not n.startswith(("/", "\\")) and ".." not in n.replace("\\", "/").split("/") for n in names)
        identity = sfo_strings(archive.read("sce_sys/param.sfo"))
        assert identity["TITLE_ID"] == "FILEMGR01"
        assert identity["APP_VER"] == "01.06"
        assert hashlib.sha256(archive.read("resource/cacert.pem")).hexdigest() == "e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12"
        for license_name in ("mozilla-ca", "curl", "mbedtls"):
            assert archive.read("resource/licenses/" + license_name + ".txt")
        assert archive.read("resource/licenses/libatrac9.txt") == (Path(__file__).resolve().parents[1] / "third_party/libatrac9/LICENSE").read_bytes()
        assert identity["CATEGORY"] == "gdc"
        assert identity["CONTENT_ID"] == "EP9000-FILEMGR01_00-0000000000000000"
        assert archive.read("eboot.bin")[:4] == b"SCE\0"
        helper = vpk.parent / "modules/bginstaller/bginstaller.suprx"
        assert archive.read("module/bginstaller_v9.suprx") == helper.read_bytes(), "Bundled offline helper differs"
        assert "module/bginstaller_v7.suprx" not in names and "module/bginstaller_v8.suprx" not in names, "Legacy helper bundled"
        assert archive.read("module/liveareaplus.suprx") == plugin_bytes, "Bundled plugin differs"
        if probe is not None:
            probe_bytes = probe.read_bytes()
            assert probe_bytes[:4] == b"SCE\0", "Diagnostic is not a Vita SELF"
            assert archive.read("module/liveareaplus-probe.suprx") == probe_bytes, "Bundled diagnostic differs"
        profile = configparser.ConfigParser()
        profile.read_string(archive.read("sce_sys/liveareaplus.ini").decode("utf-8-sig"))
        assert profile["LiveAreaPlus"]["title_id"] == identity["TITLE_ID"]
        assert profile["Search"]["url"] == "https://wolffsroom.github.io/WolffsStore/WolffsRoom/FileManager/"
        assert profile["Updates"]["manifest_url"].startswith("https://")
        assert "resource/build-info.txt" in names
    return {"result": "PASS", "app_ver": identity["APP_VER"], "vpk_sha256": hashlib.sha256(vpk.read_bytes()).hexdigest(), "plugin_sha256": digest}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("vpk", type=Path)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("--probe", type=Path)
    args = parser.parse_args()
    print(json.dumps(verify(args.vpk, args.plugin, args.probe), indent=2))
