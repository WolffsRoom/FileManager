"""Check the published native feed against the exact built VPK."""
import hashlib
import copy
import importlib.util
import pathlib
import tempfile
import xml.etree.ElementTree as ET
import zipfile

root = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("feed", root / "tools/make_livearea_feed.py")
feed = importlib.util.module_from_spec(spec)
spec.loader.exec_module(feed)
vpk = root / "build/FileManager.vpk"
with tempfile.TemporaryDirectory(dir=root / "build") as folder:
    folder = pathlib.Path(folder)
    name = feed.generate(vpk, "v1.01-test-20261206", folder)
    xml = ET.parse(folder / "FILEMGR01-ver.xml").getroot()
    package = xml.find("tag/package")
    data = vpk.read_bytes()
    assert xml.attrib["titleid"] == "FILEMGR01"
    assert package.attrib["version"] == "01.01"
    assert int(package.attrib["size"]) == len(data)
    assert package.attrib["sha1sum"] == hashlib.sha1(data).hexdigest()
    assert package.attrib["url"].endswith("/v1.01-test-20261206/" + name)
    assert package.attrib["content_id"] == feed.CONTENT_ID
    for bad in ("../latest", "v1?bad", "latest"):
        try:
            feed.generate(vpk, bad, folder)
        except ValueError:
            pass
        else:
            raise AssertionError("Invalid release tag accepted")
    with zipfile.ZipFile(vpk) as archive:
        original = archive.read("sce_sys/param.sfo")
        assert feed.sfo_fields(original)["CATEGORY"] == "gda"
        for before, after in ((b"FILEMGR01", b"WRONG0001"), (b"gda\0", b"gd\0\0")):
            changed = folder / "wrong.vpk"
            with zipfile.ZipFile(changed, "w") as target:
                for entry in archive.infolist():
                    payload = archive.read(entry.filename)
                    if entry.filename == "sce_sys/param.sfo":
                        payload = payload.replace(before, after)
                    target.writestr(copy.copy(entry), payload)
            try:
                feed.generate(changed, "v1.01-test-20261206", folder)
            except ValueError:
                pass
            else:
                raise AssertionError("Incorrect app identity/category accepted")
    for invalid in (b"", original[:19], b"FAIL" + original[4:]):
        try:
            feed.sfo_fields(invalid)
        except ValueError:
            pass
        else:
            raise AssertionError("Invalid SFO accepted")
print("PASS: native feed identity, version, release URL, size, SHA-1 and invalid package rejection")
