"""Regenerate the small executable fixtures with Clang and LLD, without a platform SDK."""

import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile


PROVIDER = """
int supplied_data = 7;
int supplied(int input) { return input + 1; }
int ordinal_only(int input) { return input - 1; }
int delayed(int input) { return input + 2; }
"""

CONSUMER = """
#ifdef _WIN32
extern int supplied(int);
extern int ordinal_only(int);
extern __declspec(dllimport) int delayed(int);
void* __delayLoadHelper2(const void* descriptor, void* thunk) {
    (void)descriptor;
    return thunk;
}
#else
extern int supplied_data;
#endif

int initialized_data = 11;
int zero_fill[4096];

int cy_entry(int input) {
#ifdef _WIN32
    return supplied(input) + ordinal_only(input) + delayed(input) + initialized_data + zero_fill[2];
#else
    return supplied_data + input + initialized_data + zero_fill[2];
#endif
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("llvm_bin", type=Path, help="directory containing clang and the LLD linkers")
    args = parser.parse_args()
    destination = Path(__file__).resolve().parent

    with tempfile.TemporaryDirectory() as scratch:
        work = Path(scratch)

        def run(tool, *params):
            executable = shutil.which(tool, path=str(args.llvm_bin.resolve()))
            if not executable:
                raise FileNotFoundError(tool)
            subprocess.run([executable, *params], cwd=work, check=True)

        (work / "provider.c").write_text(PROVIDER, encoding="ascii")
        (work / "consumer.c").write_text(CONSUMER, encoding="ascii")
        (work / "provider.def").write_text(
            "LIBRARY cyexample.dll\nEXPORTS\n    supplied\n    ordinal_only @7 NONAME\n", encoding="ascii"
        )
        (work / "exports.map").write_text(
            "CYEXAMPLE_1 { global: supplied_data; local: *; };\n", encoding="ascii"
        )

        for source in ("provider", "consumer"):
            run("clang", "-target", "x86_64-pc-windows-msvc", "-ffreestanding", "-fno-stack-protector",
                "-c", source + ".c", "-o", source + ".obj")
        run("lld-link", "/dll", "/noentry", "/nodefaultlib", "/Brepro", "/def:provider.def",
            "/out:cyexample.dll", "/implib:cyexample.lib", "provider.obj")
        run("lld-link", "/dll", "/noentry", "/nodefaultlib", "/Brepro", "/export:delayed",
            "/out:cyexample-delay.dll", "/implib:cyexample-delay.lib", "provider.obj")
        run("lld-link", "/dll", "/noentry", "/nodefaultlib", "/Brepro", "/debug:symtab", "/export:cy_entry",
            "/delayload:cyexample-delay.dll", "/out:sample-pe.bin", "consumer.obj", "cyexample.lib", "cyexample-delay.lib")

        for source in ("provider", "consumer"):
            run("clang", "-target", "x86_64-unknown-linux-gnu", "-ffreestanding", "-fPIC", "-c",
                source + ".c", "-o", source + ".o")
        run("ld.lld", "-shared", "--version-script=exports.map", "-soname", "libcyexample.so",
            "-o", "libcyexample.so", "provider.o")
        run("ld.lld", "-shared", "--no-undefined", "-o", "sample-elf.bin", "consumer.o", "libcyexample.so")
        shutil.copyfile(work / "consumer.o", destination / "sample-elf-rel.bin")

        for architecture in ("x86_64", "arm64"):
            for source in ("provider", "consumer"):
                run("clang", "-target", architecture + "-apple-macos11.0", "-ffreestanding", "-fPIC",
                    "-c", source + ".c", "-o", source + ".o")
            common = ("-arch", architecture, "-platform_version", "macos", "11.0", "11.0")
            run("ld64.lld", *common, "-dylib", "-install_name", "@rpath/libcyexample.dylib",
                "-o", "libcyexample.dylib", "provider.o")
            run("ld64.lld", *common, "-export_dynamic", "-e", "_cy_entry",
                "-o", "sample-macho-" + architecture + ".bin", "consumer.o", "libcyexample.dylib")

        for name in ("sample-pe.bin", "sample-elf.bin", "sample-macho-x86_64.bin", "sample-macho-arm64.bin"):
            shutil.copyfile(work / name, destination / name)


if __name__ == "__main__":
    main()
