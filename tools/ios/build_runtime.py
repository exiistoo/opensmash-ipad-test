#!/usr/bin/env python3
"""OpenSmash's runtime as an iPad app, without the game: out/OpenSmash-iPad.ipa, signed ad hoc with its entitlements for a sideloader
to read. Run on a Mac with Xcode. Nothing of the game is needed or used: the game is a library of its own (tools/game_dll.py), which a
player's own computer makes and adds (tools/ios/build_game.py). The source list is tools/mac/build_mac.py's, with runtime/ios's window
and start-up in place of the Mac's.
  build_runtime.py --sdl <SDL3.xcframework> [--out out] [--app app]"""
import concurrent.futures as cf
import os
import re
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import codec_libs  # noqa: E402
import game_dll  # noqa: E402


def arg(name, default):
    return os.path.abspath(sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default)


OUT, APP_FILES, SDL = arg("--out", "out"), arg("--app", "app"), arg("--sdl", "deps/SDL3.xcframework")
RUNTIME, GEN, OBJ = os.path.join(ROOT, "runtime"), os.path.join(OUT, "gen"), os.path.join(OUT, "obj")
SDL_IOS = os.path.join(SDL, "ios-arm64")
APP = os.path.join(OUT, "Payload", "SmashTest.app")


def tell(*cmd):
    return subprocess.run(cmd, check=True, capture_output=True, text=True).stdout.strip()


CLANG, AR = tell("xcrun", "--sdk", "iphoneos", "-f", "clang"), tell("xcrun", "--sdk", "iphoneos", "-f", "ar")
TARGET = ["-target", "arm64-apple-ios17.0", "-isysroot", tell("xcrun", "--sdk", "iphoneos", "--show-sdk-path")]
# as tools/mac/toolchain.py's (-g: a crash log's addresses can be named from ssbu.dSYM's symbols)
CFLAGS = TARGET + ["-mcpu=apple-m1", "-fno-strict-aliasing", "-ffp-contract=off", "-fno-stack-protector", "-fvisibility=hidden", "-w", "-gline-tables-only"]
INCLUDES = [a for d in (os.path.join(RUNTIME, "ios", "include"), os.path.join(RUNTIME, "macos", "include"), os.path.join(RUNTIME, "linux", "include"),
                        RUNTIME, GEN, os.path.join(ROOT, "third_party", "libvpx")) for a in ("-I", d)] + ["-F", SDL_IOS]
DEFINES = ["-DSSBU_HAVE_OPUS", "-DSSBU_HAVE_VPX", "-DSSBU_HAVE_SDL3", "-DSSBU_STORE_MARKS", "-D" + game_dll.DEFINE]
PATTERN = r"(host|kernel|gpu\w*|hle\w*|ipc\w*|net\w*|debug_watchdog|debug_perf_session)\.c"   # (build_mac.py's RUNTIME_PATTERN and RUNTIME_LEFT_OUT)
LEFT_OUT = ("gpu_d3d11.c", "gpu_overlay.c", "gpu_backend.c", "gpu_window.c", "gpu_watch.c")
FRAMEWORKS = ("SDL3", "Metal", "QuartzCore", "UIKit", "Foundation", "CoreFoundation", "CoreGraphics")


def sources():
    own = [os.path.join(RUNTIME, n) for n in sorted(os.listdir(RUNTIME)) if re.fullmatch(PATTERN, n) and n not in LEFT_OUT]
    linux = [os.path.join(RUNTIME, "linux", n) for n in ("win32.c", "upnp.c", "eh.cpp")]
    mac = [os.path.join(RUNTIME, "macos", n) for n in sorted(os.listdir(os.path.join(RUNTIME, "macos")))
           if n.endswith((".c", ".m", ".cpp", ".S")) and n != "window.m"]
    return own + linux + mac + [os.path.join(RUNTIME, "ios", n) for n in ("main.m", "window.m", "stacks.c")]


def generated():
    os.makedirs(GEN, exist_ok=True)
    names = set()
    for n in os.listdir(RUNTIME):
        if n.endswith(".c"):
            with open(os.path.join(RUNTIME, n), encoding="utf-8") as f:
                names |= set(re.findall(r"^HLE\((\w+)\)", f.read(), re.M))
    names = sorted(names)
    table = ('#include "host.h"\n\n' + "".join(f"GuestFn hle_{n};\n" for n in names) + "const HleEntry hle_table[] = {\n"   # (build_mac.py's hle_table_text)
             + "".join(f'    {{"{n}", hle_{n}}},\n' for n in names) + f"    {{0, 0}}\n}};\nconst u32 hle_count = {len(names)};\n")
    made = []
    for name, text in (("hle_table.c", table), (game_dll.FUNCS, game_dll.funcs_text(RUNTIME))):
        path = os.path.join(GEN, name)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        made.append(path)
    tool = os.path.join(GEN, "make_overlay_font")   # (runs on this Mac)
    subprocess.run(["xcrun", "--sdk", "macosx", "clang", "-O1", "-fobjc-arc", "-w", os.path.join(ROOT, "tools", "mac", "make_overlay_font.m"), "-o", tool,
                    "-framework", "CoreText", "-framework", "CoreGraphics", "-framework", "Foundation"], check=True)
    subprocess.run([tool, os.path.join(GEN, "overlay_font.h")], check=True)
    return made


def compile_one(src):
    obj = os.path.join(OBJ, os.path.relpath(src, ROOT if src.startswith(RUNTIME) else OUT).replace(os.sep, "_") + ".o")
    flags = ["-fobjc-arc"] if src.endswith(".m") else ["-x", "c++", "-std=gnu++20", "-fexceptions", "-fvisibility-ms-compat"] if src.endswith(".cpp") else []
    if os.path.basename(src) == "host.c":
        flags.append("-Dmain=ssbu_main")   # (runtime/ios/main.m has the program's)
    r = subprocess.run([CLANG, "-c", "-O2", *CFLAGS, *flags, *INCLUDES, *DEFINES, src, "-o", obj], capture_output=True, text=True)
    return src, obj, r.returncode, r.stderr


def say(text):
    """An error, printed; on GitHub as annotations too, which can be read without its log (ten a step at most, 4 KB each here)."""
    print(text)
    if os.environ.get("GITHUB_ACTIONS"):
        for i in range(0, min(len(text), 36000), 4000):
            print("::error::" + text[i:i + 4000].replace("%", "%25").replace("\n", "%0A"))


FRAMEWORK_PLIST = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>org.opensmash.ipadtest.runtime</string>
<key>CFBundleName</key><string>OpenSmashRuntime</string>
<key>CFBundleExecutable</key><string>OpenSmashRuntime</string>
<key>CFBundlePackageType</key><string>FMWK</string>
<key>CFBundleShortVersionString</key><string>0.1</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>
<key>MinimumOSVersion</key><string>17.0</string>
</dict></plist>
"""


def play_parts(objects, libs):
    """The same runtime for the launcher's app, out/play: ssbu_runtime.dylib and the framework that the launcher links with (ios/play.m)."""
    play = os.path.join(OUT, "play")
    frame = os.path.join(play, "OpenSmashRuntime.framework")
    os.makedirs(frame)
    lib = os.path.join(play, "ssbu_runtime.dylib")
    for cmd in ([CLANG, *TARGET, "-dynamiclib", *objects, *libs, "-F", SDL_IOS, *[a for f in FRAMEWORKS for a in ("-framework", f)], "-lc++",
                 "-install_name", "@rpath/ssbu_runtime.dylib", "-Wl,-rpath,@executable_path/Frameworks", "-Wl,-no_deduplicate", "-o", lib],
                [CLANG, *CFLAGS, "-O2", "-fobjc-arc", "-dynamiclib", "-I", os.path.join(RUNTIME, "ios", "include"), os.path.join(RUNTIME, "ios", "play.m"), "-framework", "Foundation",
                 "-framework", "CoreFoundation", "-install_name", "@rpath/OpenSmashRuntime.framework/OpenSmashRuntime", "-o", os.path.join(frame, "OpenSmashRuntime")]):
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode:
            say(r.stderr)
            raise SystemExit("the launcher's parts did not link")
    with open(os.path.join(OUT, "play.syms"), "w") as f:
        subprocess.run(["xcrun", "nm", "-n", "--defined-only", lib], stdout=f, check=True)
    subprocess.run(["xcrun", "strip", "-x", lib], check=True)
    with open(os.path.join(frame, "Info.plist"), "w") as f:
        f.write(FRAMEWORK_PLIST)
    for what in (lib, frame):
        subprocess.run(["codesign", "-f", "-s", "-", what], check=True)
    subprocess.run(["zip", "-qry", os.path.join(OUT, "play.zip"), "."], cwd=play, check=True)


def play_test():
    """out/PlayTest.ipa: a small app with the launcher's parts in it, which presses Play by itself (tools/ios/playtest.m)."""
    app = os.path.join(OUT, "playtest", "Payload", "SmashTest.app")
    subprocess.run(["ditto", APP, app], check=True)
    subprocess.run(["ditto", os.path.join(OUT, "play"), os.path.join(app, "Frameworks")], check=True)
    subprocess.run([CLANG, *TARGET, "-O1", "-fobjc-arc", os.path.join(ROOT, "tools", "ios", "playtest.m"), "-framework", "UIKit", "-framework", "Foundation",
                    os.path.join(OUT, "play", "OpenSmashRuntime.framework", "OpenSmashRuntime"), "-Wl,-rpath,@executable_path/Frameworks", "-o", os.path.join(app, "SmashTest")], check=True)
    subprocess.run(["plutil", "-replace", "UIApplicationSceneManifest", "-json", '{"UIApplicationSupportsMultipleScenes":false}', os.path.join(app, "Info.plist")], check=True)
    subprocess.run(["codesign", "-f", "-s", "-", "--entitlements", os.path.join(APP_FILES, "entitlements.plist"), "--generate-entitlement-der", app], check=True)
    subprocess.run(["zip", "-qry", os.path.join(OUT, "PlayTest.ipa"), "Payload"], cwd=os.path.join(OUT, "playtest"), check=True)


def main():
    t0 = time.time()
    shutil.rmtree(OUT, ignore_errors=True)
    os.makedirs(OBJ)
    with cf.ThreadPoolExecutor(os.cpu_count()) as pool:
        done = list(pool.map(compile_one, generated() + sources()))
    bad = [(s, e) for s, _o, c, e in done if c]
    if bad:
        say("\n".join(f"FAILED {os.path.relpath(s, ROOT)}\n" + "\n".join([x.replace(ROOT + "/", "") for x in e.splitlines() if "error" in x][:12]) for s, e in bad))
        raise SystemExit(f"{len(bad)} of {len(done)} files did not compile")
    print(f"{len(done)} files in {time.time() - t0:.0f} s")
    libs = codec_libs.build_static(OUT, CLANG, CFLAGS, AR, jobs=os.cpu_count())
    os.makedirs(os.path.join(APP, "Frameworks"))
    exe = os.path.join(APP, "SmashTest")
    r = subprocess.run([CLANG, *TARGET, *[o for _s, o, _c, _e in done], *libs, "-F", SDL_IOS, *[a for f in FRAMEWORKS for a in ("-framework", f)], "-lc++",
                    "-Wl,-rpath,@executable_path/Frameworks", "-Wl,-no_deduplicate", "-o", exe], capture_output=True, text=True)
    if r.returncode:
        say(r.stderr)
        raise SystemExit("the link failed")
    play_parts([o for _s, o, _c, _e in done], libs)
    with open(os.path.join(OUT, "ssbu.syms"), "w") as f:   # (names the addresses of a crash)
        subprocess.run(["xcrun", "nm", "-n", "--defined-only", exe], stdout=f, check=True)
    subprocess.run(["xcrun", "strip", "-S", exe], check=True)
    subprocess.run(["ditto", os.path.join(SDL_IOS, "SDL3.framework"), os.path.join(APP, "Frameworks", "SDL3.framework")], check=True)
    shutil.rmtree(os.path.join(APP, "Frameworks", "SDL3.framework", "Headers"), ignore_errors=True)
    shutil.copy(os.path.join(APP_FILES, "Info.plist"), APP)
    subprocess.run(["codesign", "-f", "-s", "-", os.path.join(APP, "Frameworks", "SDL3.framework")], check=True)
    subprocess.run(["codesign", "-f", "-s", "-", "--entitlements", os.path.join(APP_FILES, "entitlements.plist"), "--generate-entitlement-der", APP], check=True)
    subprocess.run(["zip", "-qry", "SmashTest.ipa", "Payload"], cwd=OUT, check=True)
    play_test()
    print(f"{os.path.getsize(os.path.join(OUT, 'SmashTest.ipa')) / 1e6:.1f} MB in {time.time() - t0:.0f} s")


if __name__ == "__main__":
    main()
