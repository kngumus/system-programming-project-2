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
#
# Add inode tracking, file operations and benchmark tests
# here before printing the final summary.
# =========================================================

echo
echo "============================================"
echo " TEST SUMMARY"
echo "============================================"
echo "Passed:  $PASSED"
echo "Failed:  $FAILED"
echo "Skipped: $SKIPPED"
echo "Total:   $((PASSED + FAILED + SKIPPED))"

echo
echo "Pending teammate test groups:"
echo " - Inode tracking and hard-link deduplication"
echo " - File and link operations"
echo " - I/O buffering benchmark"

if [[ "$FAILED" -ne 0 ]]; then
    echo "RESULT: FAIL"
    exit 1
fi

echo "RESULT: PASS"
exit 0
