# SysProg Project 2 — Custom Mini-Shell and File System Analysis Tool

C11 mini-shell and filesystem experiments for Linux or WSL2. Build inside the Linux filesystem for POSIX permissions and link tests.

## Build and run

Use Linux or WSL2, preferably in the Linux filesystem rather than a Windows-mounted path. Required: GCC, GNU Make and Bash. Tests also use GNU coreutils, grep, cmp and other standard Linux utilities. Python 3 runs the experiments and Matplotlib renders figures.

```sh
make clean
make
./minishell
make test
```

The build uses `-std=c11 -Wall -Wextra -Wpedantic -g`. `make clean` removes the compiled application, objects and dependency files. To run a command non-interactively:

```sh
printf 'echo Hello\n' | ./minishell
```

## Implemented commands

External commands are resolved through `execvp()`, executed in a child created with `fork()` and awaited with `waitpid()`. Single and double quotes, empty arguments, simple escaping and empty lines are supported. `exit` terminates the shell; EOF also terminates it. The shell returns the last command's status.

| Command / operator | Behaviour |
|---|---|
| `echo "Hello World"` | External command with quoted argument |
| `echo text > out.txt` | Create/truncate stdout destination |
| `echo more >> out.txt` | Append stdout |
| `cat < out.txt` | Read stdin from a file |
| `ls missing 2> error.txt` | Redirect stderr |
| `sh -c 'echo OUT; echo ERR >&2' > both.txt 2>&1` | Both streams to the file |
| `sh -c 'echo OUT; echo ERR >&2' 2>&1 > only.txt` | stderr to previous stdout, stdout to file |
| `sh -c 'echo FD3 >&3' 3> fd3.txt` | Redirect a numeric descriptor |
| `myls -F [directory]` | Sorted directory listing with classification |
| `mydu [directory]` | Count regular files once per device and inode pair |
| `mydu -n [directory]` | Count each regular file name, retaining directory tracking |
| `mylink source target` | Create a hard link |
| `mysymlink target link_name` | Create a symbolic link |
| `myreadlink link_name` | Print the stored target path |
| `mychmod mode file` | Set an octal mode up to 07777 |
| `myumask mask` | Demonstrate an octal mask on a temporary file requested with mode 0666 |
| `myunlink file` | Remove one directory entry |
| `mycat_bench source prefix [method]` | Copy using one method or all ten configurations |
| `exit` | Exit the mini-shell |

Examples involving output files should be run in a disposable working directory. Never use the same file as both copy source and append target.

`myls` defaults to the current directory, omits dot-prefixed names and prints one name per line sorted using `strcmp()`. Suffixes: `/` directory, `@` symbolic link (including broken links), `*` executable regular file. Other entries are printed without suffix. Metadata is obtained using `lstat()`.

Both mydu modes default to the current directory. They include hidden regular files, sum logical bytes from st_size, skip symbolic links and special files, and track visited directories. A traversal error produces a diagnostic and nonzero status. Check for partial totals.

## Reproduce the examples

Run this block in Bash from the project root. It creates an isolated directory and leaves the files there for inspection.

```bash
demo=$(mktemp -d) || exit 1
printf 'Hello' > "$demo/source"
./minishell <<EOF
mylink "$demo/source" "$demo/hard"
mysymlink source "$demo/soft"
myreadlink "$demo/soft"
mydu "$demo"
mydu -n "$demo"
mychmod 640 "$demo/source"
myumask 0027
myunlink "$demo/hard"
mycat_bench "$demo/source" "$demo/out" B_8192
EOF
cmp "$demo/source" "$demo/out_B_8192.bin"
```

Expect 5 bytes with tracking and 10 without. The mask demonstration runs in a child and restores its mask. It does not change later commands.

Use a **fresh output prefix**. Each benchmark replaces existing regular files named `prefix_METHOD.bin`. Keep the input separate. A uses one-byte system calls, C uses character stdio. B and D use block system calls and block stdio respectively. Append `_128`, `_1024`, `_8192` or `_65536` to B or D. Omit the method to run all ten. The copy command reports execution status. The experiment checks size and content separately.

## Code and tests

- `src/main.c`, `src/shell.c`, `src/redirection.c` handle parsing, process execution and ordered redirection.
- `src/dir_manager.c` walks the tree with a path stack. `src/inode_tracker.c` implements the visitor.
- `src/file_ops.c` implements link and permission operations. `src/benchmark.c` implements copying.
- `make test` runs `tests/test_suite.sh` in disposable directories, including the C inode and open-descriptor tests. The recorded non-root run passed 47/47 with no skips. Root skips permission recovery.

## Reproduce experiments

Run from the root on Linux. Preserve recorded CSVs and figures before rerunning because these commands replace them. Allow at least 220 MiB plus overhead for E4. Keep the machine load stable. E4 uses one random 20 MiB file and three shuffled rounds.

```bash
python3 experiments/run_student1.py
python3 experiments/plot_student1.py
python3 experiments/E3_inode/run_e3.py
python3 experiments/E3_inode/plot_e3.py
python3 experiments/E4_benchmark/run_e4.py
python3 experiments/E4_benchmark/plot_e4.py
```

E1 and E2 describe the original shell and traversal baseline. E3 and E4 store raw trials, summaries and figures under their experiment directories. See `experiments/E4_benchmark/environment.txt` for the measured environment. E4 times shell startup through process exit, excluding validation.

## Limitations

The shell omits pipelines, job control, background execution and variable expansion. Redirection on exit is unsupported. Traversal assumes a stable tree. Path lengths are OS-dependent. Benchmark results include cache effects and do not measure durable storage writes. Use a dedicated test directory with no concurrent modifications.
