# SysProg Project 2 — Custom Mini-Shell and File System Analysis Tool

C11 / Linux POSIX project for the System Programming course. This repository is at the Student 1 + directory traversal handover milestone, not yet the full team submission.

## Build and run

Use Linux or WSL2, preferably in the Linux filesystem rather than a Windows-mounted path. Required: GCC, GNU Make and Bash. Python 3 is used for experiments, not for the C application.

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
| `mydu -n [directory]` | Preliminary, untracked directory traversal |
| `exit` | Exit the mini-shell |

Examples involving output files should be run in a disposable working directory. Never use the same file as both copy source and append target.

`myls` defaults to the current directory, omits dot-prefixed names and prints one name per line sorted using `strcmp()`. Suffixes: `/` directory, `@` symbolic link (including broken links), `*` executable regular file. Other entries are printed without suffix. Metadata is obtained using `lstat()`.

`mydu -n` defaults to the current directory. It sums `st_size` for regular files, including hidden files; skips `.` and `..`, symbolic links and special files. It prints bytes and KiB/MiB, regular-file count, successfully opened directory count and error count. It returns a nonzero status and identifies partial results on traversal errors. The untracked mode may count multiple hard links separately and does not yet track repeated directory inodes. Default `mydu` deliberately reports pending inode integration.

## Architecture

- `src/main.c`: application entry point.
- `src/shell.c`, `include/shell.h`: command parsing, ordered redirection list, process execution and built-in dispatch.
- `src/redirection.c`, `include/redirection.h`: `open()`, `dup2()`, `close()`; redirections applied in the child, left to right.
- `src/dir_manager.c`, `include/dir_manager.h`: `myls`, iterative path-stack traversal, statistics, optional inode visitor hook.
- `tests/test_suite.sh`: automated regression tests with isolated temporary directories.
- `experiments/run_student1.py`: reproducible E1/E2 experiments.
- `doc/`: verified test log, individual report contribution and handover instructions.

## Tests and experiments

```sh
make test
python3 experiments/run_student1.py
```

The recorded Student 1 suite passed 25/25 scenarios on a non-root WSL2 account. E1 passed 15/15 measured trials and E2 passed 45/45 measured trials. These counts apply only to the implemented modules, not to the full assignment. The script clearly identifies pending teammate groups; a root run skips the permission-recovery test.

See `experiments/E1_redirection/results.csv`, `experiments/E2_traversal/raw_results.csv`, `experiments/E2_traversal/summary.csv`, `experiments/environment.txt` and `experiments/student1_experiment_log.txt`. E2 figures are included as PNG and SVG. Optional regeneration (Python with matplotlib installed):

```sh
python3 experiments/plot_student1.py
```

Experiments regenerate their CSVs and create temporary fixtures under the project directory. Preserve the recorded results separately before rerunning if needed. The supplied report contribution describes the original 14 December 2026 measurements.

## Remaining work and known limitations

The shell is deliberately a subset of POSIX shell syntax: pipes, background execution, job control, variable expansion and full shell compatibility are outside scope. Redirection on `exit` is not supported. Directory traversal assumes a stable tree, with no protection against concurrent path replacement; path lengths are subject to OS limits. The directory walker uses an explicit stack to bound open directory streams to one, with memory proportional to pending paths.

Pending teammate work: inode tracking for regular files and directories, final tracked `mydu` and directory tracking even in `-n`, file/link commands, unlink demonstration, copy benchmark, RQ3/RQ4 and E3/E4, associated tests and report sections. See `doc/HANDOVER.md`. The final integrated report must be a single PDF of at most 10 pages. Final integration, full regression tests, README updates and submission packaging are joint responsibilities.
