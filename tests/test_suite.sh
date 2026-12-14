#!/usr/bin/env bash

set -u
set -o pipefail

export LC_ALL=C

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MINISHELL="$PROJECT_ROOT/minishell"

if [[ ! -x "$MINISHELL" ]]; then
    echo "ERROR: minishell not found. Run make first."
    exit 1
fi

WORK_DIR=$(mktemp -d) || exit 1

trap 'rm -rf -- "$WORK_DIR"' EXIT

PASSED=0
FAILED=0
SKIPPED=0

# Execute commands through minishell and capture both streams.
run_shell() {
    printf '%s\n' "$@" | "$MINISHELL" > stdout.txt 2> stderr.txt
}

# Compare a file against exact expected contents.
expect_file() {
    printf '%s\n' "$2" | cmp -s - "$1"
}

# Verify the process exit status.
expect_status() {
    local expected=$1
    shift

    run_shell "$@"
    local actual=$?

    if [[ "$actual" -ne "$expected" ]]; then
        echo "Expected status $expected, received $actual"
        return 1
    fi
}

# Run each scenario inside an independent temporary directory.
run_test() {
    local name="$1"
    local function="$2"
    local case_dir

    case_dir=$(mktemp -d "$WORK_DIR/case.XXXXXX") || exit 1

    if (cd "$case_dir" && "$function"); then
        printf '[PASS] %s\n' "$name"
        PASSED=$((PASSED + 1))
    else
        printf '[FAIL] %s\n' "$name"
        FAILED=$((FAILED + 1))

        if [[ -f "$case_dir/stdout.txt" ]]; then
            echo "--- stdout ---"
            cat "$case_dir/stdout.txt"
        fi

        if [[ -f "$case_dir/stderr.txt" ]]; then
            echo "--- stderr ---"
            cat "$case_dir/stderr.txt"
        fi
    fi
}

# =========================================================
# GROUP 1: MINI-SHELL CORE
# =========================================================

test_external() {
    run_shell 'echo Hello World' &&
    expect_file stdout.txt 'Hello World' &&
    [[ ! -s stderr.txt ]]
}

test_quotes() {
    run_shell \
        '' \
        'printf "[%s]\n" "two words"' \
        "printf '[%s]\n' 'three words'" \
        'echo "literal > text"' &&
    expect_file stdout.txt '[two words]
[three words]
literal > text'
}

test_wait() {
    run_shell \
        "sh -c 'sleep 0.2; echo FIRST'" \
        'echo SECOND' &&
    expect_file stdout.txt 'FIRST
SECOND'
}

test_exec_errors() {
    expect_status 127 'nonexistent_minishell_test_command' &&
    grep -q 'No such file or directory' stderr.txt &&
    printf '#!/bin/sh\necho test\n' > not_executable &&
    chmod 644 not_executable &&
    expect_status 126 './not_executable' &&
    grep -q 'Permission denied' stderr.txt
}

test_eof_exit() {
    run_shell 'echo EOF test' &&
    expect_file stdout.txt 'EOF test' &&
    run_shell 'echo before' 'exit' 'echo after' &&
    expect_file stdout.txt 'before'
}

# =========================================================
# GROUP 2: REDIRECTION
# =========================================================

test_output_append() {
    run_shell \
        'echo test > out.txt' \
        'echo more >> out.txt' &&
    expect_file out.txt 'test
more' &&
    [[ ! -s stdout.txt ]] &&
    run_shell 'echo replacement > out.txt' &&
    expect_file out.txt 'replacement'
}

test_input() {
    printf 'input data\n' > input.txt &&
    run_shell 'cat < input.txt' &&
    expect_file stdout.txt 'input data'
}

test_stderr() {
    run_shell 'ls missing_file 2> error.txt' 'echo survived' &&
    expect_file stdout.txt 'survived' &&
    [[ ! -s stderr.txt ]] &&
    grep -q 'missing_file' error.txt
}

test_order_first() {
    run_shell \
        "sh -c 'echo STDOUT; echo STDERR >&2' > both.txt 2>&1" &&
    expect_file both.txt 'STDOUT
STDERR' &&
    [[ ! -s stdout.txt ]] &&
    [[ ! -s stderr.txt ]]
}

test_order_second() {
    run_shell \
        "sh -c 'echo STDOUT; echo STDERR >&2' 2>&1 > only.txt" &&
    expect_file only.txt 'STDOUT' &&
    expect_file stdout.txt 'STDERR' &&
    [[ ! -s stderr.txt ]]
}

test_arbitrary_fd() {
    run_shell \
        "sh -c 'echo FD3 >&3; echo FD9 >&9' 3> fd3.txt 9> fd9.txt" &&
    expect_file fd3.txt 'FD3' &&
    expect_file fd9.txt 'FD9' &&
    [[ ! -s stdout.txt ]] &&
    [[ ! -s stderr.txt ]]
}

test_compact_redirection() {
    run_shell \
        'echo compact>compact.txt' \
        'echo quoted > "file with spaces.txt"' &&
    expect_file compact.txt 'compact' &&
    expect_file 'file with spaces.txt' 'quoted'
}

test_parent_descriptors() {
    run_shell \
        'echo redirected > saved.txt' \
        'echo terminal' &&
    expect_file saved.txt 'redirected' &&
    expect_file stdout.txt 'terminal'
}

test_syntax_recovery() {
    run_shell \
        'echo hello >' \
        'echo hello > > output.txt' \
        'echo "unclosed quote' \
        'echo hello |' \
        'echo survived' &&
    expect_file stdout.txt 'survived' &&
    grep -q 'missing redirection filename' stderr.txt &&
    grep -q 'unmatched quote' stderr.txt &&
    grep -q 'unsupported operator' stderr.txt &&
    [[ ! -e output.txt ]]
}

test_open_failure() {
    expect_status 1 'cat < missing.txt' &&
    grep -q 'missing.txt' stderr.txt &&
    run_shell \
        'echo hi > nonexistent_directory/out.txt' \
        'echo survived' &&
    expect_file stdout.txt 'survived' &&
    grep -q 'nonexistent_directory' stderr.txt
}

# =========================================================
# GROUP 3: DIRECTORY LISTING
# =========================================================

test_myls_classification() {
    mkdir -p sample/documents || return 1

    touch sample/alpha.txt sample/notes.txt sample/.hidden || return 1

    printf '#!/bin/sh\n' > sample/program.sh || return 1
    chmod +x sample/program.sh || return 1

    ln -s notes.txt sample/shortcut || return 1
    ln -s documents sample/dirlink || return 1
    ln -s missing.txt sample/brokenlink || return 1

    run_shell 'myls -F sample > listing.txt' &&
    expect_file listing.txt 'alpha.txt
brokenlink@
dirlink@
documents/
notes.txt
program.sh*
shortcut@' &&
    [[ ! -s stdout.txt ]] &&
    [[ ! -s stderr.txt ]] &&
    ls -1F sample > linux_ls.txt &&
    cmp -s listing.txt linux_ls.txt
}

test_myls_default() {
    mkdir sample || return 1

    # Capture output outside the directory being listed.
    (
        cd sample || exit 1
        mkdir documents || exit 1
        touch notes.txt || exit 1
        printf 'myls -F\n' | "$MINISHELL"
    ) > stdout.txt 2> stderr.txt &&
    expect_file stdout.txt 'documents/
notes.txt' &&
    [[ ! -s stderr.txt ]]
}

test_myls_errors() {
    touch regular.txt || return 1

    expect_status 2 'myls' &&
    grep -q 'Usage:' stderr.txt &&
    expect_status 2 'myls -X' &&
    expect_status 1 'myls -F missing' &&
    grep -q 'No such file or directory' stderr.txt &&
    expect_status 1 'myls -F regular.txt' &&
    grep -q 'Not a directory' stderr.txt
}

# =========================================================
# GROUP 4: DIRECTORY TRAVERSAL
# Tests use -n because inode tracking belongs to the teammate.
# =========================================================

expect_stats() {
    local output="$1"
    local bytes="$2"
    local files="$3"
    local directories="$4"
    local errors="$5"

    grep -q "^Total logical size: $bytes bytes " "$output" &&
    grep -qx "Regular files: $files" "$output" &&
    grep -qx "Directories: $directories" "$output" &&
    grep -qx "Errors: $errors" "$output"
}

test_nested_tree() {
    mkdir -p tree/sub/nested tree/empty || return 1

    truncate -s 10 tree/a.bin || return 1
    truncate -s 20 tree/sub/b.bin || return 1
    truncate -s 5 tree/sub/nested/c.bin || return 1
    truncate -s 3 tree/.hidden || return 1

    ln -s .. tree/sub/back || return 1
    ln -s ../a.bin tree/sub/filelink || return 1
    ln -s missing.txt tree/brokenlink || return 1

    mkfifo tree/test_fifo || return 1

    run_shell 'mydu -n tree' &&
    expect_stats stdout.txt 38 4 4 0 &&
    [[ ! -s stderr.txt ]]
}

test_empty_directory() {
    mkdir empty || return 1

    run_shell 'mydu -n empty' &&
    expect_stats stdout.txt 0 0 1 0 &&
    [[ ! -s stderr.txt ]]
}

test_mydu_default() {
    mkdir tree || return 1
    truncate -s 50 tree/file.bin || return 1

    (
        cd tree || exit 1
        printf 'mydu -n\n' | "$MINISHELL"
    ) > stdout.txt 2> stderr.txt &&
    expect_stats stdout.txt 50 1 1 0 &&
    [[ ! -s stderr.txt ]]
}

test_size_and_redirection() {
    mkdir sizes || return 1
    truncate -s 2097152 sizes/large.bin || return 1

    run_shell 'mydu -n sizes > analysis.txt' &&
    expect_stats analysis.txt 2097152 1 1 0 &&
    grep -q '(2.00 MiB)' analysis.txt &&
    [[ ! -s stdout.txt ]] &&
    [[ ! -s stderr.txt ]]
}

test_deep_directory() {
    local path="deep"
    local i

    mkdir "$path" || return 1

    for ((i=1; i<=80; i++)); do
        path="$path/d$i"
        mkdir "$path" || return 1
    done

    truncate -s 7 "$path/file.bin" || return 1

    (
        ulimit -n 16 || exit 1
        run_shell 'mydu -n deep'
    ) &&
    expect_stats stdout.txt 7 1 81 0 &&
    [[ ! -s stderr.txt ]]
}

test_invalid_paths() {
    mkdir tree || return 1
    touch regular.txt || return 1
    ln -s tree linkroot || return 1

    expect_status 1 'mydu -n missing' &&
    expect_stats stdout.txt 0 0 0 1 &&
    expect_status 1 'mydu -n regular.txt' &&
    expect_status 1 'mydu -n linkroot' &&
    expect_status 1 'mydu -n linkroot/' &&
    expect_status 2 'mydu -x tree' &&
    grep -q 'Usage:' stderr.txt
}

test_permission_recovery() {
    mkdir -p tree/blocked tree/accessible || return 1

    truncate -s 100 tree/blocked/secret.bin || return 1
    truncate -s 12 tree/accessible/public.bin || return 1

    chmod 000 tree/blocked || return 1

    run_shell 'mydu -n tree'
    local status=$?

    # Restore permissions before temporary directory cleanup.
    chmod 700 tree/blocked || return 1

    [[ "$status" -eq 1 ]] &&
    expect_stats stdout.txt 12 1 2 1 &&
    grep -q 'Permission denied' stderr.txt &&
    grep -q 'traversal incomplete' stderr.txt
}

# =========================================================
# EXECUTE ALL IMPLEMENTED TEST GROUPS
# =========================================================

echo "============================================"
echo " SysProg Project 2 - Automated Test Suite"
echo "============================================"

echo
echo "=== MINI-SHELL CORE ==="

run_test "External command execution" test_external
run_test "Quotes, escapes and empty input" test_quotes
run_test "Parent waits for child completion" test_wait
run_test "External command error handling" test_exec_errors
run_test "EOF and exit handling" test_eof_exit

echo
echo "=== REDIRECTION ==="

run_test "Output, append and truncation" test_output_append
run_test "Standard input redirection" test_input
run_test "Standard error redirection" test_stderr
run_test "Order: > file 2>&1" test_order_first
run_test "Order: 2>&1 > file" test_order_second
run_test "Arbitrary descriptors 3 and 9" test_arbitrary_fd
run_test "Compact syntax and quoted filenames" test_compact_redirection
run_test "Parent descriptors remain unchanged" test_parent_descriptors
run_test "Invalid syntax and recovery" test_syntax_recovery
run_test "File opening failures and recovery" test_open_failure

echo
echo "=== DIRECTORY LISTING ==="

run_test "Classification, sorting and Linux comparison" test_myls_classification
run_test "Default directory listing" test_myls_default
run_test "Directory listing errors" test_myls_errors

echo
echo "=== DIRECTORY TRAVERSAL ==="

run_test "Nested tree, hidden files and symlink exclusion" test_nested_tree
run_test "Empty directory" test_empty_directory
run_test "Default traversal directory" test_mydu_default
run_test "Logical size conversion and redirection" test_size_and_redirection
run_test "81 directories under 16-descriptor limit" test_deep_directory
run_test "Invalid paths and symbolic root links" test_invalid_paths

if [[ "$(id -u)" -eq 0 ]]; then
    echo "[SKIP] Permission recovery requires a non-root user"
    SKIPPED=$((SKIPPED + 1))
else
    run_test "Permission error and continued traversal" test_permission_recovery
fi

# =========================================================
# TEAMMATE INTEGRATION POINT

# =========================================================
# INODE TRACKING AND HARD-LINK DEDUPLICATION
# =========================================================

test_inode_tracking() {
    mkdir data || return 1

    printf 'Hello' > data/a.txt
    printf 'World!!!' > data/b.txt

    ln data/a.txt data/c.txt || return 1

    run_shell "mydu data" || return 1

    grep -q '^Total logical size: 13 bytes ' stdout.txt &&
    grep -qx 'Regular files: 2' stdout.txt &&
    grep -qx 'Directories: 1' stdout.txt &&
    grep -qx 'Errors: 0' stdout.txt
}

test_disabled_tracking() {
    mkdir data || return 1

    printf 'Hello' > data/a.txt
    printf 'World!!!' > data/b.txt

    ln data/a.txt data/c.txt || return 1

    run_shell "mydu -n data" || return 1

    grep -q '^Total logical size: 18 bytes ' stdout.txt &&
    grep -qx 'Regular files: 3' stdout.txt &&
    grep -qx 'Errors: 0' stdout.txt
}

test_nested_hardlinks() {
    mkdir -p data/sub/deep || return 1

    printf '1234567890' > data/original.txt

    ln data/original.txt data/sub/link1.txt || return 1
    ln data/original.txt data/sub/deep/link2.txt || return 1

    run_shell "mydu data" || return 1

    grep -q '^Total logical size: 10 bytes ' stdout.txt &&
    grep -qx 'Regular files: 1' stdout.txt &&
    grep -qx 'Directories: 3' stdout.txt &&
    grep -qx 'Errors: 0' stdout.txt
}

test_inode_symlink_exclusion() {
    mkdir data || return 1

    printf 'Hello' > data/original.txt

    ln -s original.txt data/soft.txt || return 1
    ln -s missing.txt data/broken.txt || return 1

    run_shell "mydu data" || return 1

    grep -q '^Total logical size: 5 bytes ' stdout.txt &&
    grep -qx 'Regular files: 1' stdout.txt &&
    grep -qx 'Errors: 0' stdout.txt
}

test_inode_resize() {
    mkdir data || return 1

    for i in {1..1000}; do
        printf 'X' > "data/file_$i" || return 1
    done

    ln data/file_1 data/duplicate || return 1

    run_shell "mydu data" || return 1

    grep -q '^Total logical size: 1000 bytes ' stdout.txt &&
    grep -qx 'Regular files: 1000' stdout.txt &&
    grep -qx 'Errors: 0' stdout.txt
}

test_inode_unit() {
    gcc -I"$PROJECT_ROOT/include" \
        -D_POSIX_C_SOURCE=200809L \
        -std=c11 -Wall -Wextra -Wpedantic \
        "$PROJECT_ROOT/tests/test_inode_tracker.c" \
        "$PROJECT_ROOT/src/inode_tracker.c" \
        -o test_inode || return 1

    ./test_inode > stdout.txt 2> stderr.txt
}

echo
echo "=== INODE TRACKING ==="

run_test "Hard-link deduplication" test_inode_tracking
run_test "Disabled inode tracking" test_disabled_tracking
run_test "Nested hard links" test_nested_hardlinks
run_test "Symbolic link exclusion" test_inode_symlink_exclusion
run_test "Hash table resizing with 1000 files" test_inode_resize
run_test "Inode tracker unit tests" test_inode_unit
# =========================================================
# FILE AND LINK OPERATIONS
# =========================================================

test_hard_link() {
    printf 'Hello' > original.txt

    run_shell "mylink original.txt hard.txt" || return 1

    [[ -f hard.txt ]] &&
    [[ "$(stat -c %i original.txt)" == "$(stat -c %i hard.txt)" ]] &&
    [[ "$(stat -c %h original.txt)" == "2" ]] &&
    cmp -s original.txt hard.txt
}

test_symbolic_link() {
    printf 'Hello' > original.txt

    run_shell "mysymlink original.txt soft.txt" || return 1

    [[ -L soft.txt ]] &&
    [[ "$(readlink soft.txt)" == "original.txt" ]] &&
    cmp -s original.txt soft.txt
}

test_read_link() {
    printf 'Hello' > original.txt

    ln -s original.txt soft.txt || return 1

    run_shell "myreadlink soft.txt" || return 1

    expect_file stdout.txt "original.txt"
}

test_chmod_command() {
    touch test.txt || return 1

    run_shell "mychmod 755 test.txt" || return 1

    [[ "$(stat -c %a test.txt)" == "755" ]] || return 1

    run_shell "mychmod 644 test.txt" || return 1

    [[ "$(stat -c %a test.txt)" == "644" ]]
}

test_umask_command() {
    run_shell "myumask 0027" || return 1
    grep -qx 'Resulting mode: 0640' stdout.txt || return 1

    run_shell "myumask 0022" || return 1
    grep -qx 'Resulting mode: 0644' stdout.txt || return 1

    run_shell "myumask 0077" || return 1
    grep -qx 'Resulting mode: 0600' stdout.txt
}

test_unlink_command() {
    printf 'Hello' > test.txt

    run_shell "myunlink test.txt" || return 1

    [[ ! -e test.txt ]]
}

test_unlink_open_descriptor() {
    gcc -D_POSIX_C_SOURCE=200809L \
        -std=c11 -Wall -Wextra -Wpedantic \
        "$PROJECT_ROOT/tests/test_unlink.c" \
        -o test_unlink || return 1

    ./test_unlink > stdout.txt 2> stderr.txt || return 1

    grep -q "Unlink demonstration PASSED" stdout.txt
}

test_invalid_permissions() {
    touch test.txt || return 1

    expect_status 2 "mychmod 999 test.txt" || return 1
    grep -q "invalid mode" stderr.txt || return 1

    expect_status 2 "myumask 888" || return 1
    grep -q "invalid mask" stderr.txt
}

test_file_operation_errors() {
    printf 'Hello' > regular.txt

    expect_status 1 "mylink missing.txt hard.txt" || return 1

    expect_status 1 "myreadlink regular.txt" || return 1

    expect_status 1 "myunlink missing.txt" || return 1

    expect_status 2 "mysymlink" || return 1

    expect_status 2 "mychmod" || return 1

    expect_status 2 "myumask"
}

echo
echo "=== FILE AND LINK OPERATIONS ==="

run_test "Hard link creation and inode verification" test_hard_link
run_test "Symbolic link creation" test_symbolic_link
run_test "Symbolic link target reading" test_read_link
run_test "File permission modification" test_chmod_command
run_test "Umask permission verification" test_umask_command
run_test "File removal with unlink" test_unlink_command
run_test "Open descriptor after unlink" test_unlink_open_descriptor
run_test "Invalid permission values" test_invalid_permissions
run_test "File operation error handling" test_file_operation_errors

# =========================================================
# I/O BUFFERING BENCHMARK
# =========================================================

test_benchmark_all_methods() {
    dd if=/dev/urandom of=source.bin \
        bs=65537 count=1 status=none || return 1

    run_shell "mycat_bench source.bin output" || return 1

    local methods=(
        A B_128 B_1024 B_8192 B_65536
        C D_128 D_1024 D_8192 D_65536
    )

    local method

    for method in "${methods[@]}"; do
        local file="output_${method}.bin"

        [[ -f "$file" ]] || return 1

        [[ "$(stat -c %s source.bin)" == \
           "$(stat -c %s "$file")" ]] || return 1

        cmp -s source.bin "$file" || return 1
    done

    return 0
}

test_benchmark_empty_file() {
    touch empty.bin || return 1

    run_shell "mycat_bench empty.bin output" || return 1

    local files=(output_*.bin)

    [[ ${#files[@]} -eq 10 ]] || return 1

    local file

    for file in "${files[@]}"; do
        [[ -f "$file" && ! -s "$file" ]] || return 1
    done

    return 0
}

test_benchmark_binary_content() {
    printf '\x00\x01\x7f\x80\xfe\xff\x00' > source.bin

    run_shell "mycat_bench source.bin output" || return 1

    local files=(output_*.bin)

    [[ ${#files[@]} -eq 10 ]] || return 1

    local file

    for file in "${files[@]}"; do
        cmp -s source.bin "$file" || return 1
    done

    return 0
}

test_benchmark_single_method() {
    printf 'Benchmark test' > source.bin

    run_shell "mycat_bench source.bin output B_8192" ||
        return 1

    local files=(output_*.bin)

    [[ ${#files[@]} -eq 1 ]] &&
    [[ -f output_B_8192.bin ]] &&
    cmp -s source.bin output_B_8192.bin
}

test_benchmark_recreation() {
    printf 'Previous longer file content' > output_A.bin
    printf 'New' > source.bin

    run_shell "mycat_bench source.bin output A" ||
        return 1

    cmp -s source.bin output_A.bin &&
    [[ "$(stat -c %s output_A.bin)" == "3" ]]
}

test_benchmark_invalid_input() {
    printf 'Hello' > source.bin
    mkdir directory || return 1

    expect_status 1 "mycat_bench missing.bin output" ||
        return 1

    expect_status 2 "mycat_bench source.bin output XYZ" ||
        return 1

    expect_status 1 "mycat_bench directory output" ||
        return 1

    expect_status 2 "mycat_bench"
}

test_benchmark_source_protection() {
    printf 'Protected data' > source.bin

    ln source.bin output_A.bin || return 1

    expect_status 1 "mycat_bench source.bin output A" ||
        return 1

    printf 'Protected data' | cmp -s - source.bin
}

echo
echo "=== I/O BUFFERING BENCHMARK ==="

run_test "All methods and buffer sizes" test_benchmark_all_methods
run_test "Empty source file" test_benchmark_empty_file
run_test "Binary content preservation" test_benchmark_binary_content
run_test "Single method execution" test_benchmark_single_method
run_test "Existing target recreation" test_benchmark_recreation
run_test "Invalid benchmark inputs" test_benchmark_invalid_input
run_test "Source file protection" test_benchmark_source_protection

echo
echo "============================================"
echo " TEST SUMMARY"
echo "============================================"
echo "Passed:  $PASSED"
echo "Failed:  $FAILED"
echo "Skipped: $SKIPPED"
echo "Total:   $((PASSED + FAILED + SKIPPED))"

echo

if [[ "$FAILED" -ne 0 ]]; then
    echo "RESULT: FAIL"
    exit 1
fi

echo "RESULT: PASS"
exit 0
