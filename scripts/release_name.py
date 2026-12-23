# "pio run" also creates release/deye-esp32.v<FW_VERSION>.bin, a copy of
# firmware.bin to send to others for the /update page.
import re
from pathlib import Path

from SCons.Script import Copy, Default

Import("env")

root = Path(env.subst("$PROJECT_DIR"))
config = (root / "include" / "config.h").read_text(encoding="utf-8")
match = re.search(r'^#define FW_VERSION "([^"]+)"', config, re.M)
if not match:
    raise RuntimeError("FW_VERSION not found in include/config.h")

release = env.Command(
    str(root / "release" / f"deye-esp32.v{match.group(1)}.bin"),
    "$BUILD_DIR/${PROGNAME}.bin",
    env.VerboseAction(Copy("$TARGET", "$SOURCE"), "Release file: $TARGET"),
)
env.NoClean(release)  # keep released files on "pio run -t clean"
Default(release)
