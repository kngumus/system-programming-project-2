# Inode tracking, file operations and I/O performance

**Zeynep Burhan · System Programming · Project 2 · 14 December 2026**

## Scope and design

The directory walker supplies each entry's metadata to a visitor before counting files or opening directories. I implemented the visitor, integrated both mydu modes, added file and link operations, built the copy benchmark and contributed 22 automated scenarios and experiments E3 and E4.

The visitor stores (st_dev, st_ino) pairs in a chained hash table. The device number distinguishes matching inode numbers on different filesystems. Each command starts with 128 buckets and doubles the table as it fills. Both modes skip repeated directories and ignore symbolic links. Default mydu sums st_size once per unique regular file. The -n mode counts every regular file entry. The command frees the tracker after traversal, including partial traversals.

The link commands use link, symlink and readlink. A growing buffer accommodates long link targets and leaves space for a terminator. The permissions module parses octal values and observes the mode of a temporary file using fstat. With a requested mode of 0666, mask 0027 yielded 0640. In the separate unlink test, the path returned ENOENT and fstat reported zero links. The open descriptor still returned the original bytes after lseek. Closing the last reference permits reclamation. The test did not measure physical block reclamation.

## E3 · How much does counting hard links inflate logical size?

Each tree contained 100 distinct 1 KiB files. Additional hard links were placed in a nested directory. We ran each mode three times per tree using `python3 experiments/E3_inode/run_e3.py`. The expected total was 100 KiB. Excess was calculated as 100 × (observed − expected) / expected.

**Table 3. Mean logical size over three runs per mode. Excess refers to the untracked mode.**

| Extra links | Expected (KiB) | Tracked (KiB) | Untracked (KiB) | Excess |
|---:|---:|---:|---:|---:|
| 0 | 100 | 100 | 100 | 0% |
| 25 | 100 | 100 | 125 | 25% |
| 50 | 100 | 100 | 150 | 50% |
| 100 | 100 | 100 | 200 | 100% |
| 200 | 100 | 100 | 300 | 200% |

![Tracked and untracked logical sizes](../experiments/E3_inode/inode_comparison.png)

**Figure 3. Logical size as additional names refer to existing files.** Each point represents three identical results.

Table 3 and Figure 3 support H3. Both modes agreed in the control tree. At 200 extra links the untracked total tripled while the tracked total remained correct. The exact slope follows from equal file sizes. With unequal sizes, the excess depends on which files have multiple names.

## E4 · How do the copy interface and buffer size affect time?

We ran `python3 experiments/E4_benchmark/run_e4.py` on Linux under WSL. The [environment record](../experiments/E4_benchmark/environment.txt) documents the OS, kernel, processor, memory, filesystem and compiler. Each of three rounds shuffled ten configurations with seed 2026. Each copied the same random 20 MiB source into a separate, freshly created target. The script checked file size and compared bytes outside the timed interval. All 30 records passed.

A uses one-byte read/write calls. B uses block read/write and loops over partial writes. C stores each fgetc result in an int to distinguish EOF from binary data and writes via fputc. D uses fread/fwrite. B and D use the same four application buffer sizes. The stdio paths check stream errors, flush and close the streams.

We timed one `mycat_bench source prefix METHOD` per minishell process. Python perf_counter measured elapsed time from process launch through exit, including shell overhead, file opening, copying, stdio flushing and closing. Differences in getrusage(RUSAGE_CHILDREN) gave user and system CPU times. Source generation, previous target removal and verification were outside the timed interval. The experiment did not force durable writes with fsync or clear the page cache.

**Table 4. E4 copy timings in seconds. Runs 1–3 show elapsed time. The last three columns are arithmetic means. B and D suffixes specify bytes.**

| Method | Run 1 | Run 2 | Run 3 | Real | User | System |
|---|---:|---:|---:|---:|---:|---:|
| A | 22.296893 | 21.522822 | 21.618194 | 21.812636 | 2.043135 | 19.763705 |
| B_128 | 0.193416 | 0.171436 | 0.178496 | 0.181116 | 0.020489 | 0.159250 |
| B_1024 | 0.039044 | 0.033725 | 0.031258 | 0.034676 | 0.006133 | 0.028336 |
| B_8192 | 0.013737 | 0.011674 | 0.011792 | 0.012401 | 0.000808 | 0.009078 |
| B_65536 | 0.010495 | 0.007611 | 0.008575 | 0.008894 | 0.000821 | 0.005488 |
| C | 0.130072 | 0.124687 | 0.117193 | 0.123984 | 0.094890 | 0.028110 |
| D_128 | 0.021717 | 0.027161 | 0.022627 | 0.023835 | 0.008058 | 0.013285 |
| D_1024 | 0.018440 | 0.019518 | 0.016421 | 0.018126 | 0.000759 | 0.016006 |
| D_8192 | 0.016874 | 0.014340 | 0.017068 | 0.016094 | 0.004750 | 0.010504 |
| D_65536 | 0.010144 | 0.009815 | 0.008799 | 0.009586 | 0.000497 | 0.007355 |

![Buffer size versus elapsed time](../experiments/E4_benchmark/buffer_performance.png)

**Figure 4. Mean elapsed time in milliseconds for B and D. Error bars span the minimum and maximum of three runs.**

Table 4 supports H1. A averaged 21.813 s, including 19.764 s of system CPU time. B with 128 B averaged 0.181 s, a 120.4-fold speedup. A full 20 MiB copy in A requires about 41.9 million one-byte data calls. B amortizes call overhead across many bytes. C averaged 0.124 s even though it processes individual characters, consistent with internal stdio buffering.

Figure 4 supports H2. Each eightfold increase in B's buffer size reduced mean time by a smaller factor, first 5.22×, then 2.80× and finally 1.39×. D was faster at 128 B and 1 KiB. B had the lower mean at 8 and 64 KiB. At 64 KiB, B took 7.61–10.50 ms and D took 8.80–10.14 ms. These ranges overlap, so three runs cannot establish a consistent winner at 64 KiB.

## Validation and limits

The integrated suite passed 47 of 47 scenarios without skips. Valgrind reported zero errors in the observed runs and only the three standard descriptors open at exit. Child processes retained reachable shell allocations at exit. No lost blocks were reported.

The tests support tracking file identity and batching system calls for this workload. Cache state, process startup, scheduling and WSL activity may explain some run-to-run variation. Future experiments could separate startup from copying, increase repetitions, vary file size and compare cached writes with explicitly synchronized writes.
