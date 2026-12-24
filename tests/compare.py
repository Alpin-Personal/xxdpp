"""Runs the original xxd and the port on the same inputs and compares them.

usage: compare.py SUITE ORIGINAL PORT

Standard output, exit status and any output file must be identical. Standard
error is only checked for being empty or not, since program names differ.
"""
import itertools
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ORIGINAL, PORT = (os.path.abspath(p) for p in sys.argv[2:4])
RNG = random.Random(20261223)  # fixed seed: failures are reproducible

INPUTS = {
    "empty": b"",
    "one": b"A",
    "text": b"The quick brown fox\njumps over\tthe lazy dog.\r\n\x1a after",
    "all_bytes": bytes(range(256)),
    "zeros": bytes(16 * 9),
    "zero_runs": b"".join(bytes(16 * n) + b"x" * 16 for n in range(1, 6)),
    "zeros_partial": b"a" * 16 + bytes(16 * 5 + 3),
    "random": RNG.randbytes(1000),
}

STYLES = ([], ["-p"], ["-b"], ["-i"], ["-e"], ["-b", "-i"])


def run(tool, args, data=None, existing=None):
    if "out" not in args:
        return execute(tool, args, data, SHARED)
    # Cases that write a file get their own directory.
    with tempfile.TemporaryDirectory() as work:
        write_inputs(work)
        if existing is not None:
            Path(work, "out").write_bytes(existing)
        return execute(tool, args, data, work)


def execute(tool, args, data, work):
    command = [tool, *args]
    options = {"cwd": work, "capture_output": True, "timeout": 30}
    # Seeking on a Windows pipe depends on how much has arrived, so the original
    # itself is not repeatable there. Use a file for those cases.
    if os.name == "nt" and data and any(a.startswith("-s") for a in args):
        with tempfile.TemporaryFile() as stdin:
            stdin.write(data)
            stdin.seek(0)
            result = subprocess.run(command, stdin=stdin, **options)
    else:
        result = subprocess.run(command, input=data or b"", **options)
    out = Path(work, "out")
    written = out.read_bytes() if out.exists() else None
    return (result.returncode, result.stdout, written, bool(result.stderr))


def write_inputs(directory):
    for name, content in INPUTS.items():
        Path(directory, name).write_bytes(content)


def compare(case):
    args = case[0]
    expected, actual = run(ORIGINAL, *case), run(PORT, *case)
    if expected == actual:
        return None
    return f"{args}\n  original: {str(expected)[:600]}\n  port:     {str(actual)[:600]}"


def style_cases():
    extras = ([], ["-u"], ["-a"], ["-d", "-o", "100"], ["-l", "20"],
              ["-s", "5"], ["-s", "-7"])
    for name, style, extra in itertools.product(INPUTS, STYLES, extras):
        yield (style + extra + [name],)


def layout_cases():
    # Column and group arithmetic, including groups wider than the line.
    for style in (["-b"], ["-e"], []):
        for cols, group in itertools.product((1, 3, 7, 16, 255, 256),
                                             (0, 1, 2, 3, 4, 8, 300)):
            yield (style + ["-c", str(cols), "-g", str(group), "random"],)
    for cols in ("0", "1", "13", "1000"):
        for style in ("-p", "-i"):
            yield ([style, "-c", cols, "random"],)


def mixed_cases():
    for _ in range(150):
        args = list(RNG.choice(STYLES))
        for option, values in (("-c", (1, 2, 5, 8, 20, 64)), ("-g", (1, 2, 4, 8)),
                               ("-l", (0, 1, 17, 500)), ("-s", (0, 3, 100, "-9")),
                               ("-o", (1, 0xFFFF, "-1"))):
            if RNG.random() < 0.5:
                args += [option, str(RNG.choice(values))]
        args += [flag for flag in ("-a", "-u", "-d") if RNG.random() < 0.3]
        yield (args + [RNG.choice(list(INPUTS))],)


def option_cases():
    for args in (
        # spellings
        ["-c8"], ["-cols", "8"], ["--cols", "8"], ["-c", "0x8"], ["-c", "010"],
        ["-g1"], ["-group", "1"], ["-l5"], ["-len", "5"], ["--len", "5"],
        ["-s3"], ["-s-3"], ["-s+3"], ["-skip", "3"], ["-seek", "3"], ["-s", "+3"],
        ["-s", "+-3"], ["-s", "-0"], ["-s", " 3"], ["-s", "x"], ["-o5"], ["-o-5"],
        ["-offset", "5"], ["-o", "+5"], ["-o", "-5"], ["-o", "+-5"],
        ["-o", "99999999999999999999999"], ["-l", "-5"], ["-l", "junk"],
        ["-postscript"], ["-plain"], ["--plain"], ["-bits"], ["-include"],
        ["-uppercase"], ["-a", "-a"], ["-autoskip"], ["-c", "4", "-c", "9"],
        # C output names
        ["-i", "-C"], ["-i", "-capitalize"], ["-i", "-n", "my-name"],
        ["-i", "-n", "9lives"], ["-i", "-nshort"], ["-i", "-name", "x", "-C"],
        ["-i", "-n", ""], ["-i", "-u"],
        # errors
        ["-h"], ["-z"], ["--unknown"], ["-c", "-1"], ["-c", "257"], ["-pc-1"],
        ["-e", "-g", "3"], ["-p", "-b"], ["-e", "-i"], ["-p", "-b", "-i"],
        ["-s", "5000"], ["-s", "-5000"],
    ):
        yield (args + ["text"],)
        yield (args, INPUTS["text"])  # from standard input
    for args in (["-c"], ["-g"], ["-l"], ["-o"], ["-s"], ["-n"], ["missing"],
                 [""], ["text", "out", "extra"], ["-v"], ["--", "text"],
                 ["--", "-c"], ["-", "out"], ["text", "-"], ["text", "no/dir"],
                 ["-i", "-"], ["-i", "--", "text"]):
        yield (args, b"standard input")
    yield (["text", "out"], None, b"longer existing content" * 100)
    yield (["-i", "text", "out"],)


def revert_cases():
    """Dumps made by the original, intact and damaged, turned back into bytes."""
    dumps = []
    for name in ("empty", "one", "text", "all_bytes", "zero_runs", "random"):
        for flags in ([], ["-c", "7"], ["-g", "1", "-u"], ["-a"], ["-b"],
                      ["-b", "-c", "3"], ["-p"], ["-p", "-c", "0"], ["-o", "64"]):
            dump = run(ORIGINAL, flags + [name])[1]
            style = [f for f in flags if f in ("-b", "-p")]
            if "-c" in flags:
                style += flags[flags.index("-c"):][:2]
            dumps.append((["-r"] + style, dump))
    for args, dump in dumps:
        yield (args, dump)
        yield (args + ["-", "out"], dump)
        # Patching must leave the bytes that the dump does not mention.
        yield (args + ["-", "out"], dump[: len(dump) // 2], b"#" * 1500)

    # Damage the data columns only: a damaged offset could ask for a huge file.
    for _ in range(150):
        args, dump = RNG.choice(dumps)
        lines = dump.splitlines(keepends=True)
        for _ in range(RNG.randint(1, 6)):
            if lines:
                i = RNG.randrange(len(lines))
                line = bytearray(lines[i])
                if len(line) > 14:
                    at = RNG.randrange(10, len(line) - 2)
                    line[at : at + RNG.randint(0, 2)] = RNG.choice(
                        (b" ", b"  ", b"zz", b"g", b"f", b"0", b"1", b"\t", b"\r"))
                    lines[i] = bytes(line)
        yield (args + ["-", "out"], b"".join(lines))

    sample = b"00000000: 6162 6364  abcd\n00000010: 6566  ef\n"
    for args, dump in (
        (["-r", "-s", "16"], sample), (["-r", "-s", "-0"], sample),
        (["-r", "-s", "-1"], sample),
        (["-r"], sample[27:] + sample[:27]),  # offsets out of order
        (["-r", "-c", "1"], sample), (["-r", "-u"], sample),
        (["-r"], b"no hex here, just prose\n"), (["-r"], b"0: 6"), (["-r"], b"0"),
        (["-r"], b"  # note\n  4: 41 42\n"), (["-r", "-p"], b"4 1\n4\n2"),
        (["-r"], b"0e\n41 42\n43 44\n"),  # newline straight after an offset
        (["-r", "-p"], b"41zz42\n43"), (["-r", "-p"], b"41z42\n43"),
        (["-r", "-b"], b"0: 01000001 0100001\n1: 01000010"),
        (["-r", "-i"], sample), (["-r", "-e"], sample), (["-r", "-b", "-i"], sample),
    ):
        yield (args, dump)
        yield (args + ["-", "out"], dump)
        yield (args + ["-", "out"], dump, b"existing content of the file")


def check_unsupported():
    for args in (["-E"], ["-R", "always"], ["-R", "never"], ["-t", "-i"]):
        status, stdout, _, complained = run(PORT, args + ["text"])
        if status != 1 or stdout or not complained:
            yield f"{args}: unsupported option was not rejected"


SUITES = {"styles": style_cases, "layout": layout_cases, "mixed": mixed_cases,
          "options": option_cases, "revert": revert_cases}


def main():
    global SHARED
    with tempfile.TemporaryDirectory() as SHARED:
        write_inputs(SHARED)
        return run_suite(sys.argv[1])


def run_suite(suite):
    cases = list(SUITES[suite]())
    if len(cases) < 100:
        raise SystemExit(f"{suite}: only {len(cases)} cases were generated")
    with ThreadPoolExecutor(4) as pool:
        failures = [f for f in pool.map(compare, cases) if f]
    if suite == "options":
        failures += check_unsupported()
    for failure in failures[:20]:
        print("MISMATCH", failure)
    print(f"{suite}: {len(cases)} cases, {len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
