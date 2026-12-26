# MarginX

Margin Calculator and Circuit Optimizer from Yamanashi Lab, YNU.
Developed by Sho Matsuoka (in 2023) and Nakaishi Sotaro (in 2017).

Documentation (currently in production): https://yamanashi-laboratory.github.io/MarginX_docs/

## Build

Linux, WSL or macOS with a C++17 compiler and CMake 3.16 or later.

```
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

`josim_regression` is skipped if JoSIM is not installed.

## Usage

```
build/MarginX check    ex02
build/MarginX margin   ex02 -d
build/MarginX optimize ex02 --score critical=1,bias=2 --seed 1 -o hoge
build/MarginX ex02                # select from the menu
```

| Option | Meaning |
|---|---|
| `-d` | show the details of margins (they are also in the text file) |
| `-f` | show the figure of margins (python3, pandas and matplotlib) |
| `-o NAME` | name of the optimized circuit, without extension |
| `-j NAME` | name of the judgement file, without extension |
| `--simulator josim\|jsim` | simulator to use |
| `--jobs N` | number of parallel simulations |
| `--seed N` | the same seed gives the same result |

`MarginX -h` shows all options and exit codes.

### Simulator command

The default commands are `josim` and `jsim`. To change them, run `MarginX -s`; the setting is saved to
`~/.config/marginx/config` and no rebuild is needed. `MARGINX_JOSIM`, `MARGINX_JSIM` and
`--simulator-command` take precedence over the file.

## Input files

Prepare a circuit file (`ex02.cir` or `ex02.inp`) and a judgement file (`ex02.txt`).

**Circuit file**: suitable for JoSIM, with a `.FILE` line and the phases of Josephson junctions (JJs), for example
`.print phase B1.XI10`. The names of the elements to be measured or optimized start with a **lowercase** letter.
A target voltage or current source must be DC or a PWL with a single nonzero level.

These lines apply to the target element above them:

| Line | Meaning |
|---|---|
| `*FIX` | the optimizer does not change the value |
| `*MIN=x`, `*MAX=x` | limits for the optimizer, in the unit of the element |
| `*SYN=n` | elements with the same `n` have the same value |

`*LMIN=x`, `*LMAX=x` and the same for `K`, `B`, `BI`, `C`, `R`, `V`, `I` set the limits of all elements below them.
Voltage and current sources have no limits by default.

If the line after a JJ is a shunt resistor whose name starts with `RS`, a comment on it tells how to update it
when the optimizer changes the area of the JJ. Otherwise the value in the file is used as it is.

| Comment | Meaning |
|---|---|
| `*Bc=x` | keep the Stewart-McCumber parameter (uses `icrit`, `cap` and `r0` of `.model`) |
| `*SHUNT=x` | keep resistance x area |
| `*calc` | treat the resistor itself as a target element |

**Judgement file**: switching times of the JJs, in the same order as `.print`.
Each line is `begin [ps]  end [ps]  phase [pi]`. If the phase of the JJ passes the given phase between the two times,
it is regarded as correct operation. A fourth value `1` means that the phase must *not* pass.

```
B1
100 200 1
300 400 3
400 500 5
B3
200 300 -1
300 400 -3
```

## Design

See [docs/architecture.md](docs/architecture.md) (Japanese).
