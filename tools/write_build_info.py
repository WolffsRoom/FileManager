"""Write stable version metadata from the actual packaged build inputs."""
import datetime
import hashlib
import pathlib
import sys

version, destination, *inputs = sys.argv[1:]
paths = sorted((pathlib.Path(p) for p in inputs), key=lambda p: p.name)
digest = hashlib.sha1()
for path in paths:
    digest.update(path.name.encode() + b"\0")
    digest.update(hashlib.sha1(path.read_bytes()).digest())
build = datetime.datetime.fromtimestamp(
    max(p.stat().st_mtime for p in paths), datetime.timezone.utc
).strftime("%Y%m%d%H%M%S")
text = f"format=1\nversion={version}\nbuild={build}\nfingerprint={digest.hexdigest()}\n"
output = pathlib.Path(destination)
output.parent.mkdir(parents=True, exist_ok=True)
if not output.exists() or output.read_text() != text:
    output.write_text(text, encoding="ascii")
