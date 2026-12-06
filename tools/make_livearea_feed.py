"""Generate the native update feed from the exact VPK published on test."""
import argparse
import hashlib
import pathlib
import re
import struct
import xml.etree.ElementTree as ET
import zipfile

TITLE_ID = "FILEMGR01"
CONTENT_ID = "EP9000-FILEMGR01_00-0000000000000000"


def sfo_fields(data):
    if len(data) < 20:
        raise ValueError("Truncated SFO")
    magic, _, keys, values, count = struct.unpack_from("<5I", data)
    if magic != 0x46535000 or count > 1024 or 20 + count * 16 > keys or not keys <= values <= len(data):
        raise ValueError("Invalid SFO")
    fields = {}
    for index in range(count):
        key, fmt, size, capacity, offset = struct.unpack_from("<HHIII", data, 20 + index * 16)
        if keys + key >= values or size > capacity or offset + capacity > len(data) - values:
            raise ValueError("SFO field outside data")
        end = data.index(0, keys + key, values)
        name = data[keys + key:end].decode("ascii")
        value = data[values + offset:values + offset + size]
        fields[name] = struct.unpack("<I", value)[0] if fmt == 0x404 else value.rstrip(b"\0").decode("utf-8")
    return fields


def generate(vpk, tag, output):
    if not re.fullmatch(r"v[0-9A-Za-z][0-9A-Za-z._-]{0,100}", tag):
        raise ValueError("Invalid release tag")
    data = vpk.read_bytes()
    with zipfile.ZipFile(vpk) as archive:
        if archive.testzip():
            raise ValueError("Corrupted VPK")
        sfo = sfo_fields(archive.read("sce_sys/param.sfo"))
        if sfo.get("TITLE_ID") != TITLE_ID or sfo.get("CONTENT_ID") != CONTENT_ID:
            raise ValueError("VPK identity does not match File Manager")
        if sfo.get("CATEGORY") != "gdc":
            raise ValueError("File Manager must be packaged as an application")
        version = sfo.get("APP_VER", "")
        if not re.fullmatch(r"\d{2}\.\d{2}", version):
            raise ValueError("Invalid APP_VER")
        if not archive.read("eboot.bin"):
            raise ValueError("Missing executable")
        config = archive.read("sce_sys/homebrew_update.ini").decode("utf-8")
        if "title_id=FILEMGR01" not in config or "/FileManager/test/update/FILEMGR01-ver.xml" not in config:
            raise ValueError("Missing test update configuration")
    filename = f"{TITLE_ID}-{version}-FileManager.vpk"
    base = f"https://github.com/WolffsRoom/FileManager/releases/download/{tag}"
    root = ET.Element("titlepatch", status="alive", titleid=TITLE_ID)
    group = ET.SubElement(root, "tag", name=f"{TITLE_ID}_T0", signoff="true")
    package = ET.SubElement(group, "package", version=version, size=str(len(data)),
                            sha1sum=hashlib.sha1(data).hexdigest(), url=f"{base}/{filename}",
                            psp2_system_ver="56623104", content_id=CONTENT_ID)
    ET.SubElement(ET.SubElement(package, "paramsfo"), "title").text = "File Manager"
    ET.SubElement(package, "changeinfo", url=f"{base}/{TITLE_ID}-changeinfo.xml")
    notes = ET.Element("changeinfo")
    ET.SubElement(notes, "changes").text = (
        "File Manager 1.04 test\n"
        "- Pesquisa nativa direcionada ao site sem ler controladores privados do sistema.\n"
        "- Retoma apenas instalações realmente pendentes, depois de carregar a lista.\n"
        "- Histórico de tarefas concluídas não carrega mais o instalador durante a abertura.\n"
        "- Compatibilidade do atualizador externo depende de teste isolado dos plugins."
    )
    output.mkdir(parents=True, exist_ok=True)
    for name, xml in (("FILEMGR01-ver.xml", root), ("FILEMGR01-changeinfo.xml", notes)):
        ET.indent(xml, space="  ")
        ET.ElementTree(xml).write(output / name, encoding="utf-8", xml_declaration=True)
    return filename


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("vpk", type=pathlib.Path)
    parser.add_argument("tag")
    parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path("update"))
    args = parser.parse_args()
    print(generate(args.vpk, args.tag, args.output))
