# LocalVerdict
[![License](https://img.shields.io/github/license/minhanhiscool/localverdict)](LICENSE)
![Build](https://img.shields.io/github/actions/workflow/status/minhanhiscool/localverdict/ci.yml)
![Release](https://img.shields.io/github/v/release/minhanhiscool/localverdict)
<p align="center">
  <em>A lightweight, cross-platform, and local-first competitive programming judge.</em>
</p>

LocalVerdict provides a simple way to judge competitive programming programs locally, without relying on an online judging platform.

## Features 
- **Lightweight**: Distributed as a single executable with minimal resource overhead.
- **CLI-based**: Judge programs directly from your terminal with easily customizable options.
- **Local-first**: Run everything locally on your machine, without relying on external judging services.
- **Cross-platform**: Supports Windows, Linux, and macOS.

### Supported Languages
- C++
> [!NOTE]
> Support for additional languages is planned

## Installation
You can either **download from Releases** or **build it yourself**.
### Downloading from Releases
1. Visit the [latest release](https://github.com/minhanhiscool/LocalVerdict/releases).
2. Download the archive corresponding to your operating system.
3. Extract the downloaded archive.
### Building from Source
#### Prerequisites
Make sure the following dependencies are installed:
- A C/C++ compiler with C++23 support
  - gcc ≥ 15
  - clang ≥ 20
  - MSVC ≥ 14.52
- Meson ≥ 1.10.0
- CMake ≥ 3.12
- [Catch2](https://github.com/catchorg/catch2) **(optional)** 
- [nlohmann/json](https://github.com/nlohmann/json) **(optional)** 

#### Build Instructions
1. Clone the repository:
``` bash
git clone https://github.com/minhanhiscool/LocalVerdict
cd LocalVerdict
```
2. Configure the build
``` bash
meson setup build -Dbuildtype=release -Dtests=true
```
>[!NOTE]
> If you want to disable tests change -Dtests=true with -Dtests=false.
3. Start the build
``` bash
meson compile -C build -v
```
4. Verify the build by running tests **(optional, highly recommended)** 
``` bash
meson test -C build -v
```
## Usage
### Basic usage
LocalVerdict provides a command-line interface for judging competitive programming solutions, which can be invoked from the terminal:

```bash
localverdict [OPTIONS] [FILE...]
```
#### Command line options

| Option | Description |
|---|---|
| `-t, --time-limit <int>` | Set the time limit in milliseconds. (Default: 1000ms) |
| `-m, --memory-limit <int>` | Set the memory limit in MiB. (Default: 128 MiB)|
| `-O, --output-limit <int>` | Set the output limit in bytes. (Default: 50,000 bytes) |
| `-i, --testcase-input <path>` | Specify a testcase input file. |
| `-o, --testcase-output <path>` | Specify a testcase output file. |
| `-d, --testcase-dir <path>` | Specify a directory containing testcases. (Default: test/)|
| `-c, --compile-flags <flags>` | Specify compiler flags. (Default: -Wall -O2 -s -march=native -lm)|
| `--config-file <path>` | Specify the configuration file to use. (Default: config.json)|
| `--compiler <compiler>` | Specify the compiler to use. (Default: auto-detected) |
| `-v, --verbose` | Enable verbose logging. (Default: false)|
| `-p, --partial` | Enable partial marking. (Default: false)|
| `-h, --help` | Display the help message. |
| `-V, --version` | Display version information. |

The `-i` and `-o` options are used together to specify individual testcase files and are incompatible with `-d`, which specifies a testcase directory.

### Configuration file
LocalVerdict can also use a JSON configuration file to specify compiler settings, execution limits, testcase locations, and subtask definitions.

If no configuration file is present, LocalVerdict proceeds with its default settings.

By default, LocalVerdict looks for a file named `config.json` in the current working directory. You can specify a different configuration file using `--config-file`.

```sh
localverdict --config-file path/to/config.json
```

#### Configuration file options

| Option | Type | Description | Default |
|---|---|---|---|
| `compiler` | String | Compiler to use. If omitted, LocalVerdict automatically detects one. | Auto-detected |
| `time_limit` | Integer | Execution time limit in milliseconds. | `1000` |
| `memory_limit` | Integer | Memory limit in MiB. | `128` |
| `output_limit` | Integer | Maximum output size in bytes. | `50000` |
| `compile_flags` | Array of strings | Additional compiler flags. | `["-Wall", "-O2", "-s", "-march=native", "-lm"]` |
| `testcase_dir` | String | Directory containing testcases. | `"test/"` |
| `testcase_input` | String | Path to an explicit testcase input file. | None |
| `testcase_output` | String | Path to an explicit testcase output file. | None |
| `verbose` | Boolean | Enable verbose logging. | `false` |
| `partial` | Boolean | Enable partial marking. | `false` |
| `subtasks` | Array | Subtask definitions for partial marking. | `[]` |

#### Subtasks

Subtasks allow you to assign portions of the total score to groups of testcases.

Each subtask contains:

| Field | Type | Description |
|---|---|---|
| `dirs` | Array of strings | Directories containing the subtask's testcases. <br> Each subtask specifies one or more directories containing its testcases. <br> These directories must be located within the directory specified by `testcase_dir`.|
| `percentage` | Integer | Percentage of the total score allocated to the subtask. |



#### Configuration precedence

Command-line arguments take precedence over values specified in the configuration file.

For example:

```sh
localverdict --config-file config.json --time-limit 2000
```

Even if `config.json` specifies a time limit of `1000` milliseconds, the command-line argument overrides it with `2000` milliseconds.

### Testcase Structure

*(For directory-mode testcases)*

Testcases can be placed anywhere within the directory specified by `testcase_dir` or within directories specified in subtask configurations. Nested directories are supported.

Each testcase consists of an input file and its corresponding expected output file. Files are matched by their parent directory and filename, excluding the extension.

#### Accepted file extensions

| Type | Accepted extensions |
|---|---|
| Input | `.in`, `.inp` |
| Output | `.out` |

#### Example directory structure

```text
project/
├── config.json
├── solution.cpp
└── test/
    ├── 01.in
    ├── 01.out
    ├── 02.inp
    ├── 02.out
    ├── subtask1/
    │   ├── 01.in
    │   ├── 01.out
    │   ├── 02.in
    │   └── 02.out
    └── subtask2/
        ├── 01.inp
        ├── 01.out
        ├── 02.in
        └── 02.out
```

In this example:
- `01.in` and `01.out` form a testcase.
- `02.inp` and `02.out` also form a testcase.
- Testcases inside nested directories are discovered recursively.
- Each input file must have exactly one corresponding output file, and vice versa.

Missing or duplicate input/output files will result in an error.

## Example
```
❯ localverdict main.cpp -d tests/q1 -p

Note: g++ is found. Using g++.
Compilation done in 1.179s.
Verdict: Wrong Answer  |  Score: 40.00  |  Time Taken: 6ms  |  Peak Memory: 4120.00KiB
-----------------------------------------------------------------------------------------------------------
Testcase 1: 01sacd  |  Verdict: Accepted     |  Exit Code: 0  |  Time Taken: 3ms  |  Peak Memory: 480.00KiB
Testcase 2: 02sbcd  |  Verdict: Accepted     |  Exit Code: 0  |  Time Taken: 4ms  |  Peak Memory: 596.00KiB
Testcase 3: 03scd   |  Verdict: Wrong Answer |  Exit Code: 0  |  Time Taken: 3ms  |  Peak Memory: 732.00KiB
...
Testcase 65: 65cde  |  Verdict: Accepted     |  Exit Code: 0  |  Time Taken: 4ms  |  Peak Memory: 460.00KiB
```
## Contributing
Contributions are welcome!

If you encounter a bug or have a feature request, please open an issue on the [GitHub Issues page](https://github.com/minhanhiscool/LocalVerdict/issues).

If you'd like to contribute code, feel free to submit a pull request. All contributions are appreciated!
## Acknowledgements

LocalVerdict is built with the help of the following open-source projects:

- [reproc](https://github.com/daandemeyer/reproc): A cross-platform C/C++ library for starting, stopping, and communicating with external processes.
- [spinnercpp](https://github.com/trumae/spinnercpp): A lightweight, header-only library for displaying terminal spinners and progress indicators.
- [nlohmann/json](https://github.com/nlohmann/json): A JSON library for parsing and serialization.
## License

This project is licensed under the [MIT License](LICENSE).

