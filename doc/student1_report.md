# Technical report contribution — mini-shell, redirection and directory analysis

**Scope:** Student 1 and directory portion of Student 2; pre-integration baseline, 14 December 2026. This is an editable contribution to the final team report, not a standalone submission. Insert teammate sections and update numbering in the final PDF.

## 1. Objective and architecture

The application implements a C11/POSIX mini-shell with external command execution, descriptor redirection and file-system inspection. The shell reads input with `getline()`, parses quoted arguments into a NULL-terminated `argv` array and stores redirections separately in input order. `fork()` creates a child, where `open()` and `dup2()` apply redirections before either `execvp()` or built-in dispatch. The parent calls `waitpid()` before reading the next command. This isolates descriptor changes from the parent shell. Temporary descriptors are closed after duplication unless `open()` already returned the target descriptor. Built-ins flush stdout before `_exit()` to avoid loss of buffered output.

The directory module uses `opendir()`, `readdir()` and `lstat()`. `myls -F` copies names into a dynamically resized array and classifies directories, links and executable regular files; it releases the stream, sorts names with `strcmp()` and frees the allocated entries after printing. Dot-prefixed names are omitted. Using `lstat()` prevents classification of a symbolic link as its target.

The directory walker uses a dynamically allocated LIFO path stack. It scans one directory, queues discovered subdirectories, then closes the current `DIR*` before opening another. It skips `.` and `..`, includes hidden regular files, excludes symbolic links and special files, and adds regular-file `st_size` values rather than disk block counts. It reports recoverable errors and continues where possible. An optional callback accepts, skips or rejects file/directory entries; this is the extension point for inode tracking. At the recorded baseline, `mydu -n` used a NULL callback, and default tracked `mydu` was deliberately unavailable. The inode tracker is assigned to the teammate.

## 2. Experimental method

Experiments used Ubuntu 24.04.3 LTS on WSL2, Linux 6.18.58.1, an Intel Core i5-1035G1 (4 cores, 8 logical CPUs), 11 GiB of memory reported by the environment, ext4 and GCC 13.3.0. The runner used Python 3.12.3. The recorded code revision was `387941b1cc2812ba676fbba61a014e451a7862e4` (experiment files were then untracked). Measurements were collected on 14 December 2026.

**E1 (RQ1/H4):** The independent variable was the redirection configuration, especially operator order. Each of five configurations used the same external command, `sh -c 'echo STDOUT; echo STDERR >&2'`, three times in independent temporary directories. Python captured the original stdout and stderr separately and compared their exact contents, output file creation/content and exit status with predetermined expectations. H4 predicts different destinations when `> out.txt` and `2>&1` are reversed.

**E2 (RQ2):** File count (100, 1,000, 5,000) and maximum depth (1, 10, 40, with root at depth 0) varied in a 3 × 3 design. Every tree contained 41 directories and 1,024-byte regular sparse files distributed across the directories. A directory chain controlled maximum depth; remaining directories were added at root. All fixtures were located on the same ext4 filesystem; no hard links were generated. One warm-up per configuration preceded five measured runs, interleaved in a reproducibly shuffled order. No forced cache clearing was performed. `python3 experiments/run_student1.py` measured elapsed time via `time.perf_counter_ns()` around `subprocess.run()` invoking the complete noninteractive `mydu -n` command. Timing includes startup, parsing, fork/wait, traversal, output capture and Python subprocess overhead. Expected size, file count, directory count, error count and exit status were checked on every run. Mean and sample standard deviation (SD) summarize repetitions.

## 3. Results and interpretation

**Table 1. E1 output destinations and correctness (three repetitions each).**

| Configuration | Original stdout capture | Original stderr capture | Output file | Passed |
|---|---|---|---|---:|
| Baseline | STDOUT | STDERR | Not created | 3/3 |
| `> out.txt` | Empty | STDERR | STDOUT | 3/3 |
| `2> out.txt` | STDOUT | Empty | STDERR | 3/3 |
| `> out.txt 2>&1` | Empty | Empty | STDOUT, STDERR | 3/3 |
| `2>&1 > out.txt` | STDERR | Empty | STDOUT | 3/3 |

All 15 runs passed. H4 is supported: `dup2(1, 2)` duplicates the open file description currently referenced by FD 1, not a persistent dependency on that descriptor number. Reversing the operators therefore leaves stderr connected to the previous stdout destination. In interactive use the original destinations are normally the terminal.

**Table 2. E2 elapsed time and correctness (five measured runs per configuration).**

| Files | Depth | Mean (ms) | SD (ms) | Errors | Passed |
|---:|---:|---:|---:|---:|---:|
| 100 | 1 | 2.180 | 0.113 | 0 | 5/5 |
| 100 | 10 | 2.236 | 0.099 | 0 | 5/5 |
| 100 | 40 | 2.292 | 0.066 | 0 | 5/5 |
| 1,000 | 1 | 4.025 | 0.346 | 0 | 5/5 |
| 1,000 | 10 | 4.041 | 0.260 | 0 | 5/5 |
| 1,000 | 40 | 5.009 | 0.453 | 0 | 5/5 |
| 5,000 | 1 | 12.163 | 0.721 | 0 | 5/5 |
| 5,000 | 10 | 12.342 | 1.065 | 0 | 5/5 |
| 5,000 | 40 | 15.786 | 0.506 | 0 | 5/5 |

Each run counted 41 directories and the configured number of regular files. Correct logical sizes were 102,400, 1,024,000 and 5,120,000 bytes, respectively. All 45 measured runs passed; no traversal errors occurred.

![Figure 1. File count and mean elapsed time, by directory depth. Error bars: ±1 sample SD.](../experiments/E2_traversal/figure_1_file_count.png)

Figure 1 shows increasing mean command time as file count rises at every depth. At depth 1, the mean increased from 2.180 to 12.163 ms (5.58×) as file count increased from 100 to 5,000 (50×). More directory entries and metadata requests plausibly explain the trend; startup overhead is included, so the ratio is not a direct complexity measurement.

![Figure 2. Directory depth and mean elapsed time, by file count. Error bars: ±1 sample SD.](../experiments/E2_traversal/figure_2_depth.png)

Figure 2 shows that changing maximum depth from 1 to 40 increased mean time by 5.13%, 24.46% and 29.79% for 100, 1,000 and 5,000 files respectively. Longer path resolution and path construction are plausible contributors. However, the 5,000-file comparison between depth 1 and 10 increased by just 1.47%, which is small relative to the SDs. No statistical significance is claimed. These observations answer RQ2 for the tested workload, not for every filesystem or tree layout.

## 4. Testing, limitations and conclusion

The automated Student 1 regression suite returned 25 passed, 0 failed, 0 skipped in two executions. It covers execution, argument parsing, redirection, directory listing, traversal, invalid paths and resource-related behaviour. The deep-tree scenario traversed 81 directories under a 16-descriptor limit and found one 7-byte file with no errors. The non-root permission scenario reported one inaccessible directory, continued to the accessible branch and returned a partial total of 12 bytes with exit status 1. A nested-tree fixture returned the expected 38 bytes across four regular files and four directories while excluding symlinks and a FIFO. These observations support the design's stream bounding and recoverable-error handling, but do not constitute exhaustive resource-leak or concurrency verification.

The E2 design holds directory count fixed but changes tree shape and path lengths with depth. Measurements are warm-cache-oriented, include shell overhead and were obtained on one WSL2/ext4 environment with five repetitions per configuration. OS scheduling, cache behaviour and CPU frequency may contribute to variability; their individual effects were not measured. The walker assumes a stable tree. No inode deduplication results, E3/E4 results or full-project test claims are made here. Final inode integration may change E2 costs; if rerun, report the final measurements separately or replace the baseline with clearly identified final data.

The mini-shell, redirection and directory traversal modules met the implemented correctness checks. H4 was supported, and RQ2 revealed a consistent file-count effect and a larger observed depth effect on larger datasets. The remaining inode, file-operation and benchmark modules must be integrated and validated before the overall submission.
