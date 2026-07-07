# PlatformIO extra_script (loadable-slots project):
# feed tools/pz/core_keep.ld to the firmware link so LTO keeps real,
# ABI-stable out-of-line definitions of the applet-facing core API.
Import("env")
import os

keep = os.path.join(env["PROJECT_DIR"], "tools", "pz", "core_keep.ld")
if os.path.exists(keep):
    env.Append(LINKFLAGS=[keep])
