import hashlib
import pathlib
import subprocess
import sys
import tempfile

tool = pathlib.Path(__file__).resolve().parents[1] / "tools/write_build_info.py"
with tempfile.TemporaryDirectory(dir="build") as folder:
    folder = pathlib.Path(folder)
    eboot, resource, output = (folder / n for n in ("eboot.bin", "ui.rco", "build-info.txt"))
    eboot.write_bytes(b"executable")
    resource.write_bytes(b"interface")
    command = [sys.executable, str(tool), "01.00", str(output), str(eboot), str(resource)]
    subprocess.run(command, check=True)
    first = output.read_text()
    timestamp = output.stat().st_mtime_ns
    subprocess.run(command, check=True)
    assert output.read_text() == first and output.stat().st_mtime_ns == timestamp
    subprocess.run(command[:-2] + [str(resource), str(eboot)], check=True)
    assert output.read_text() == first
    resource.write_bytes(b"changed interface")
    subprocess.run(command, check=True)
    assert output.read_text() != first
    digest = hashlib.sha1()
    for path in (eboot, resource):
        digest.update(path.name.encode() + b"\0")
        digest.update(hashlib.sha1(path.read_bytes()).digest())
    assert "fingerprint=" + digest.hexdigest() in output.read_text()
    print("PASS: build fingerprint includes packaged resources and remains stable for unchanged inputs")
