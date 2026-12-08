# PlatformIO post-script for ESP32 builds.
#
# The Arduino-ESP32 builder passes the linker map as an absolute path
# (-Wl,-Map="<BUILD_DIR>/firmware.map"). The Windows xtensa ld cannot open a
# map file whose absolute path contains non-ASCII characters (for example a
# checkout under a Cyrillic folder) and the link fails with
# "cannot open map file". SCons runs from the project directory, so the same
# file can be named relative to it; only non-ASCII paths are rewritten.

import os

Import("env")


def _is_ascii(text):
    try:
        text.encode("ascii")
        return True
    except UnicodeEncodeError:
        return False


def _relative_map_flags(flags, project_dir):
    result = []
    changed = False
    for flag in flags:
        text = str(flag)
        if text.startswith("-Wl,-Map="):
            target = env.subst(text[len("-Wl,-Map="):]).strip('"')
            relative = os.path.relpath(target, project_dir)
            if not _is_ascii(target) and _is_ascii(relative):
                flag = "-Wl,-Map=" + relative.replace("\\", "/")
                changed = True
        result.append(flag)
    return result, changed


_project_dir = env.subst("$PROJECT_DIR")
_flags, _changed = _relative_map_flags(env.Flatten(env.get("LINKFLAGS", [])), _project_dir)
if _changed:
    env.Replace(LINKFLAGS=_flags)
