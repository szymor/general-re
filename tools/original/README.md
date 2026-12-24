# Checking rules against the original program

`harness.c` loads the user's own copy of `general.exe` (4.5h) into memory, replaces its
interface calls with stubs and calls single game functions. `compare.py` is a separate
implementation of the same rules. Both must agree.

Needs mingw-w64, Wine, Python 3 and numpy with 80-bit `longdouble` (x86 Linux).

```sh
i686-w64-mingw32-gcc -O0 -g0 -fno-omit-frame-pointer -o harness.exe harness.c -static \
  -Wl,--image-base,0x400000 -Wl,-Ttext=0x5c0000 -Wl,--disable-dynamicbase
wine harness.exe general.exe dim.dat battle 300 1 battle.bin
python3 compare.py battle battle.bin dim.dat
```

Arguments: `MODE COUNT SEED [OUTPUT]`. Modes `price` and `capture` print to standard output
instead of a file; `econ` and `battle` write state before and after each case.
`game COUNT SEED nul WIDTH COUNTRIES ADVANCED` plays whole games between computer players.
`trace COUNT SEED OUTPUT WIDTH COUNTRIES ADVANCED [EVERY]` records whole games: the state before the
computer players decide, after their decisions, after the generals and after the economy, for every
year or every EVERY years. The tests replay such files, which must be named `*.trace`:
`GENERAL_TRACES=folder ctest --test-dir build -R Original`. A small sample is in `tests/data`.
`INI0=1` turns the option *die after move* off and `GIVEPOP=1` turns *give population* on; put
`at-once` and `population` in the file name so that the tests know.
Setting `NO_TROOPS=1` in `battle` mode sends attacks without soldiers.

`ghidra/` holds the scripts used to name globals and export decompiled code. They expect a
Ghidra project of `general.exe`; the decompiled output is not stored here.
