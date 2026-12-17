# Writes src/local_files.h from local/falloff.glb and local/falloff.png (GPL-3.0-or-later).
from pathlib import Path
root = Path(__file__).resolve().parent.parent
def arr(name, path):
    b = path.read_bytes()
    lines = [', '.join(str(x) for x in b[i:i + 24]) for i in range(0, len(b), 24)]
    return f"static const uint8_t {name}[{len(b)}] = {{\n    " + ",\n    ".join(lines) + "};\n"
head = ("// SPDX-License-Identifier: GPL-3.0-or-later\n"
        "// Port: RACRL's local/falloff.glb and local/falloff.png (made by billboard.py), as bytes.\n"
        "// The SDK packager leaves loose folders out of the archive, so assets.h writes them out.\n"
        "// Regenerate with tools/embed_local.py if those files change.\n")
(root / "src" / "local_files.h").write_text(head + arr("falloff_glb", root / "local" / "falloff.glb")
                                           + arr("falloff_png", root / "local" / "falloff.png"))
