"""Run the MicroPython QSTR steps without passing large lists through cmd.exe."""

from pathlib import Path
import re
import runpy
import subprocess
import sys


def main():
    action, compiler, flags_file, output, *inputs = sys.argv[1:]
    flags = Path(flags_file).read_text(encoding="utf-8").splitlines()
    # GCC response files interpret quotes and backslashes as escapes.
    response = Path(flags_file).with_suffix(".rsp")
    response.write_text(
        "\n".join('"' + flag.replace("\\", "\\\\").replace('"', '\\"') + '"' for flag in flags),
        encoding="utf-8",
    )
    flags_arg = "@" + str(response)
    if action == "collect":
        script, sources_file = inputs
        sources = Path(sources_file).read_text(encoding="utf-8").splitlines()
        sys.argv = [script, "pp", compiler, "-E", "output", output,
                    "cflags", flags_arg, "-DNO_QSTR", "cxxflags", flags_arg, "-DNO_QSTR",
                    "sources", *sources]
        runpy.run_path(script, run_name="__main__")
    else:
        headers = b"\n".join(Path(name).read_bytes().replace(b"\r\n", b"\n") for name in inputs)
        quoted = re.sub(rb"^(Q\(.*\))$", rb'"\1"', headers, flags=re.MULTILINE)
        result = subprocess.run([compiler, "-E", flags_arg, "-"], input=quoted,
                                stdout=subprocess.PIPE, check=True)
        Path(output).write_bytes(re.sub(rb'^"(Q\(.*\))"', rb"\1", result.stdout, flags=re.MULTILINE))


if __name__ == "__main__":
    main()
