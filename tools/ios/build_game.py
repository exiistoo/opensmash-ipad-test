"""The game's library for an iPad, ssbu_game.dylib, made on a Windows PC from the game's own code (tools/mac/gen_mac.py with SSBU_TARGET=ios).

Nothing made here may be given to anyone: it is the game's code. SSBU_IOS_DEPS: an OpenSmash's deps folder, for its clang and linker.
  build_game.py [--jobs N]      -> build-ios/ssbu_game.dylib, unsigned (the sideloader signs it)"""
import concurrent.futures as cf
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [os.path.join(ROOT, "tools", "mac"), os.path.join(ROOT, "tools")]
import game_dll  # noqa: E402
import ios_cc  # noqa: E402

BUILD, OUT, RUNTIME = (os.path.join(ROOT, n) for n in ("build", "build-ios", "runtime"))
JOBS = int(sys.argv[sys.argv.index("--jobs") + 1]) if "--jobs" in sys.argv else 10
TARGET = "arm64-apple-ios17.0"
CC = [ios_cc.CLANG, "--driver-mode=gcc", f"--target={TARGET}", "-mcpu=apple-m1", "-fno-strict-aliasing", "-ffp-contract=off", "-fno-stack-protector",
      "-fvisibility=hidden", "-w", "-DSSBU_STORE_MARKS", "-isystem", os.path.join(HERE, "sdk"), "-I", RUNTIME, "-c"]
CXX = ["-x", "c++", "-std=gnu++20", "-fexceptions", "-fvisibility-ms-compat"]
SYSTEM = {"libSystem.B": "/usr/lib/libSystem.B.dylib", "libc++.1": "/usr/lib/libc++.1.dylib"}


def compile_one(job):
    src, obj, flags = job
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    r = subprocess.run([*CC, *flags, src, "-o", obj], capture_output=True, text=True, errors="replace")
    return src, r.returncode, r.stderr


def jobs_and_objects():
    gen, obj = os.path.join(OUT, "gen"), os.path.join(OUT, "obj")
    os.makedirs(gen, exist_ok=True)
    nros = sorted(n for n in os.listdir(os.path.join(BUILD, "nro")) if os.path.exists(os.path.join(BUILD, "nro", n, "g_module.c")))
    table = ('#include "module.h"\n\n' + "".join(f"extern const RtModule rt_module_{n};\n" for n in nros) + "const RtModule *const rt_nro_modules[] = {"
             + "".join(f"&rt_module_{n}, " for n in nros) + f"0}};\nconst u32 rt_nro_count = {len(nros)};\n")
    jobs, own = [], []
    for name, text in (("game_tables", game_dll.tables_text(RUNTIME)), ("nro_table", table)):
        src = os.path.join(gen, name + ".c")
        with open(src, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        jobs.append((src, os.path.join(obj, name + ".o"), ["-O2"]))
    jobs.append((os.path.join(ROOT, "tools", "mac", "occ_landed.cpp"), os.path.join(obj, "occ_landed.o"), ["-O2", *CXX]))
    for m in ["main", "subsdk0", "sdk", *("nro/" + n for n in nros)]:
        folder = os.path.join(BUILD, m)
        with open(os.path.join(folder, "manifest.tsv")) as f:
            rows = [line.split("\t") for line in f.read().splitlines() if line] + [["g_module.c", "0", "0"]]
        for file, _insns, biggest in rows:
            src = os.path.join(folder, file)
            with open(src, "rb") as f:
                cxx = file != "g_module.c" and b"__try" in f.read()
            level = "-O0" if cxx and int(biggest) > 50000 else "-O1" if int(biggest) > 20000 or file == "g_module.c" else "-O2"
            if cxx:   # (landing sites are C++ try/catch; the functions keep their C names, as in tools/mac/build_mac.py)
                wrapper = os.path.join(obj, m, file[:-2] + "_cxx.cpp")
                os.makedirs(os.path.dirname(wrapper), exist_ok=True)
                with open(wrapper, "w", encoding="utf-8", newline="\n") as f:
                    f.write('#include "recomp.h"\nextern "C" {\n#include "%s"\n}\n' % src.replace("\\", "/"))
                src = wrapper
            jobs.append((src, os.path.join(obj, m, file[:-2] + ".o"), [level, *(CXX if cxx else [])]))
        with open(os.path.join(folder, "occ.tsv")) as f:
            own += [os.path.join(folder, line.split("\t")[0]) for line in f if line.strip()]
    return jobs, own


def link(objects):
    """Against stand-ins for the system's two libraries, which name only what the objects ask for (a first link says what)."""
    lld = os.path.join(OUT, "ld64.lld.exe")
    if not os.path.exists(lld):
        shutil.copy(os.path.join(ios_cc.DEPS, "llvm", "bin", "lld-link.exe"), lld)
    listing, out = os.path.join(OUT, "objects.txt"), os.path.join(OUT, "ssbu_game.dylib")
    with open(listing, "w", newline="\n") as f:
        f.write("\n".join(objects) + "\n")
    args = [lld, "-arch", "arm64", "-platform_version", "ios", "17.0", "26.0", "-dylib", "-filelist", listing, "-o", out, "-no_deduplicate",
            "-install_name", "@rpath/" + game_dll.DYLIB, "-exported_symbol", "_" + game_dll.ENTRY, "-exported_symbol", "_ssbu_store_marks",
            "-exported_symbol", "_rt_game_build_commit", "--error-limit=0"]
    first = subprocess.run(args, capture_output=True, text=True, errors="replace")
    wanted = sorted(set(re.findall(r"undefined symbol: (.+)", first.stderr)))
    raw = {}
    for w in wanted:   # (lld prints C++ names demangled)
        known = {"typeinfo for RtEhSignal": None, "vtable for __cxxabiv1::__class_type_info": "__ZTVN10__cxxabiv117__class_type_infoE", "std::terminate()": "__ZSt9terminatev"}
        raw[w] = known.get(w, w if w.startswith("_") else "_" + w)
    lost = [w for w, r in raw.items() if r is None or r.startswith(("_f_", "_rt_", "_hle_", "_occ_"))]
    print("asked of the system:", " ".join(r for r in raw.values() if r) or "nothing")
    if lost:
        raise SystemExit("not defined anywhere: " + ", ".join(lost[:20]))
    libs = []
    for name, path in SYSTEM.items():
        cxx = name.startswith("libc++")
        names = [r for r in raw.values() if r.startswith(("___cxa", "___gxx", "__ZS", "__ZT", "__Zn", "__Zd")) == cxx] + ([] if cxx else ["dyld_stub_binder"])
        tbd = os.path.join(OUT, name + ".tbd")
        with open(tbd, "w", newline="\n") as f:
            f.write(f"--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-ios ]\ninstall-name: '{path}'\nexports:\n  - targets: [ arm64-ios ]\n"
                    f"    symbols: [ {', '.join(names)} ]\n...\n")
        libs.append(tbd)
    r = subprocess.run([*args, *libs], capture_output=True, text=True, errors="replace")
    if r.returncode:
        raise SystemExit("link failed:\n" + r.stderr[:4000])
    return out


def main():
    t = time.time()
    jobs, own = jobs_and_objects()
    failed = 0
    with cf.ThreadPoolExecutor(JOBS) as pool:
        for src, code, err in pool.map(compile_one, jobs):
            if code:
                failed += 1
                if failed <= 4:
                    print("FAILED", os.path.relpath(src, ROOT), "\n".join(err.splitlines()[:6]))
    print(f"compiled {len(jobs) - failed} of {len(jobs)} files in {time.time() - t:.0f} s")
    if failed:
        raise SystemExit(1)
    t = time.time()
    out = link([j[1] for j in jobs] + own)
    print(f"linked {out}, {os.path.getsize(out) / 1e6:.0f} MB, in {time.time() - t:.0f} s")


if __name__ == "__main__":
    main()
