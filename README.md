# xxdpp

A C++20 port of the core of [`xxd`](https://github.com/vim/vim/blob/master/src/xxd/xxd.c),
the hex dump tool by Juergen Weigert that ships with Vim. It prints files as
hex, binary or C source, and turns such dumps back into bytes.

```sh
xxdpp file.bin                   # hex dump
xxdpp -s 0x100 -l 64 file.bin    # 64 bytes from offset 256
xxdpp -b file.bin                # binary digits
xxdpp -i logo.png logo.h         # C array
xxdpp file.bin | xxdpp -r > copy.bin
echo "10: ff" | xxdpp -r - file.bin    # patch one byte in place
```

## Scope

For the supported options, standard output, output files and exit status are
meant to be identical to the original's.

| | Options |
|---|---|
| Supported | default dump, `-a -b -C -c -d -e -g -h -i -l -n -o -p -r -s -u -v` |
| Rejected with an error | `-R` (color), `-E` (EBCDIC), `-t` (terminating zero) |

Differences from the original:

- Output is never colored. The original colors its output when writing to a
  terminal.
- The usage and version texts are different, and error messages may be.
- Only Windows and Unix-like systems are supported.

Quirks are kept on purpose. For example, options are recognized by their first
letter, so `-plain` means `-p`, and numbers are parsed leniently, so `-l junk`
means `-l 0`. Offsets use the platform's `long`, which is 32 bits on Windows.

## Build and test

Requires CMake 3.20+, a C++20 compiler and Python 3.9+ for the tests.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release -j4 --output-on-failure
```

Add `-DENABLE_ASAN=ON` with GCC or Clang to test under AddressSanitizer. On
Windows, use `-G Ninja` with Clang and a build type other than `Debug`.

The tests also build the unmodified original from `third_party/xxd` and run both
programs on the same inputs: every style over a range of files, column and group
combinations, option spellings, errors, and intact or damaged dumps to reverse.
`tests/compare.py` reports any difference in standard output, exit status or
output file.

## Credits and license

xxd is Copyright (c) 1990-1998 by Juergen Weigert, with contributions by Bram
Moolenaar et al. Its author permits use under the MIT license or GPL-2.0. This
port is a modified, restructured version distributed under the MIT license; see
[LICENSE](LICENSE). The exact version ported is recorded in
[third_party/xxd](third_party/xxd/README.md).
