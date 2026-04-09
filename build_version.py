Import("env")
import os
import shutil

VERSION_FILE = os.path.join(env["PROJECT_DIR"], "version.txt")
BUILDS_DIR   = os.path.join(env["PROJECT_DIR"], "builds")
VERSION_H    = os.path.join(env["PROJECT_DIR"], "src", "version.h")

# ── Increment build number and write version.h at script-load time ────────────
# This runs before SCons evaluates any build targets, so version.h is always
# present when the compiler starts.
build_num = 0
if os.path.exists(VERSION_FILE):
    with open(VERSION_FILE, "r") as f:
        try:
            build_num = int(f.read().strip())
        except ValueError:
            build_num = 0

build_num += 1

with open(VERSION_FILE, "w") as f:
    f.write(str(build_num) + "\n")

with open(VERSION_H, "w") as f:
    f.write("#pragma once\n")
    f.write("#define BUILD_NUMBER {}\n".format(build_num))
    f.write('#define BUILD_VERSION "build {}"\n'.format(build_num))

print("*** Build number: {} ***".format(build_num))

# ── Copy the finished .bin to builds/ after linking ───────────────────────────
def post_build(source, target, env):
    bin_src = os.path.join(env["PROJECT_BUILD_DIR"], env["PIOENV"], "firmware.bin")
    if not os.path.exists(bin_src):
        print("WARNING: firmware.bin not found, skipping copy to builds/")
        return
    os.makedirs(BUILDS_DIR, exist_ok=True)
    bin_dst = os.path.join(BUILDS_DIR, "firmware-build{}.bin".format(build_num))
    shutil.copy2(bin_src, bin_dst)
    print("*** Copied firmware to: {} ***".format(bin_dst))

env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", post_build)
