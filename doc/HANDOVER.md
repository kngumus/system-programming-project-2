# Student 1 / directory analysis — handover

## Completed scope

- Mini-shell, command parsing, process management and six required redirection operators (sections 4.1–4.2).
- `myls -F` with metadata classification (4.3).
- Iterative directory traversal, regular-file logical size, statistics, error recovery and an inode visitor interface (directory portion of 4.4).
- 25 automated scenarios, all passed in two runs; warning-free build.
- RQ1/H4/E1 and RQ2/E2, recorded results, charts and report contribution.

## Next owner: inode analysis and file/benchmark modules

### Inode integration (4.4, RQ3/H3/E3)

The walker is implemented in `src/dir_manager.c`, with its public declarations in `include/dir_manager.h`:

```c
int walk_directory(const char *root, WalkStats *stats,
                   EntryVisitor visitor, void *context);
```

`EntryVisitor` takes the path, `const struct stat *metadata`, and caller-owned context. Return 0 to accept, 1 to skip, or -1 to abort on a fatal error. The callback is invoked for regular files and directories, before counting an accepted file and before opening an accepted directory. Symlinks and other non-regular, non-directory entries do not reach it. The metadata/path pointers are borrowed for the call; copy values that must persist.

Implement a tracker keyed by `(st_dev, st_ino)`. Track directories in both modes; track regular-file inodes only when hard-link deduplication is enabled. Allocate a fresh tracker per invocation, free it on all paths, and connect it to `mydu()` in `src/dir_manager.c` for both default and `-n` modes. Default `mydu [directory]` must work and count unique regular-file inodes. `mydu -n [directory]` must count all regular-file entries while still preventing repeated directory visits. Retain existing statistics labels and error/status semantics so E2 and regression tests remain usable. The current NULL visitor is a deliberate development-only boundary, not final assignment compliance.

The directory visitor currently marks/decides before `opendir()`; document whether an unsuccessful directory open is considered visited, and preserve error reporting. The existing walker assumes a stable tree and does not defend against concurrent path replacement. Do not remove stream bounding or resource cleanup.

Add hard-link fixtures with independently known byte totals and compare tracked and untracked modes (including nested directories and a tree without hard links). Confirm directories are tracked in both modes. Record E3 results and evaluate H3.

### File operations and I/O benchmark (4.5–4.6, RQ4/H1/H2/E4)

Implement `mylink`, `mysymlink`, `myreadlink`, `mychmod`, `myumask`, `myunlink`, plus a separate demonstration of continued access through an open descriptor after `unlink()`. Use descriptive path-associated errors and correct resource cleanup. Add built-in dispatch in the child after redirections; `myumask` needs an explicit design decision about whether it only demonstrates the mask in a child or changes persistent shell state. A child-only call cannot change the parent's mask. Demonstrate the required effect and document the scope.

Implement the four copy approaches: byte-level read/write; buffered read/write; fgetc/fputc using an int read value; fread/fwrite. Buffered variants: 128 B, 1 KiB, 8 KiB and 64 KiB. Minimum source 20 MiB; separate recreated targets, verify equal content and size, at least three repetitions, real/user/system time and mean results. Handle short writes and errors, and document flushing and measurement boundaries. Record hardware/OS/filesystem and discuss H1/H2 using the observed data.

Suggested new modules: `include/inode_tracker.h`, `src/inode_tracker.c`, `include/file_ops.h`, `src/file_ops.c`, `src/benchmark.c` (and corresponding header as needed). Add these to `SRC` in the Makefile. Keep C11/POSIX scope and required compiler flags.

## Integration and submission checklist

1. Start from the Student 1 handover commit. Build with `make clean && make`, run `make test`, and retain all existing tests.
2. Add mandatory test scenarios for inode tracking, file/link/permission operations, unlink-after-open and benchmark correctness. Extend the suite at its marked integration point, remove the pending-groups notice only when all groups are implemented. Run as a non-root user; use temporary directories and separate source/target files.
3. Re-run E2 after inode integration if the final `-n` implementation differs, since directory tracking introduces overhead. Keep original measurements labelled as the pre-integration baseline and distinguish any final measurements. Re-run E1 and all regression tests on the final commit.
4. Merge the individual report contribution (`student1_report.md`) with E3/E4 methods, results, charts and discussion. Update section/table/figure numbering, task allocation and architecture, remove provisional language where resolved. Produce a single final PDF (maximum 10 pages), and update README with actual completed command support.
5. Verify the instructor has approved the two-student split: the supplied assignment specifies groups of three. Record actual student identities/responsibilities in the final report.
6. Package the full source, headers, Makefile at the top level, README, required tests/data and final PDF as `student_numbers_SysProg_Project2.zip` (or allowed archive format). Submit through SABIS before 22 December 2026. Both students must be able to explain their modules and the overall architecture in the live demonstration.

Do not treat the Student 1 test PASS or this handover as evidence that the entire project is complete.
