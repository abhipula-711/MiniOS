#!/bin/sh
# MiniOS automated tests: feeds scripted input to ./build/minios and checks the
# output against values calculated by hand. Run with `make test`.
cd "$(dirname "$0")/.." || exit 1
BIN=${BIN:-./build/minios}
[ -x "$BIN" ] || { echo "Build first: make"; exit 1; }

export MINIOS_FAST=1
MINIOS_HOME=$(mktemp -d)
export MINIOS_HOME
PASS=0
FAIL=0

check() { # check <description> <output> <expected fixed string>
    if printf '%s\n' "$2" | grep -Fq -- "$3"; then
        PASS=$((PASS + 1)); printf '  PASS  %s\n' "$1"
    else
        FAIL=$((FAIL + 1)); printf '  FAIL  %s   (expected: %s)\n' "$1" "$3"
    fi
}
run() { printf '%s\n' "$1" | $BIN 2>&1; }

echo "== Startup / navigation / command interpreter =="
OUT=$(run "99

foo
status
version
help
clear
shell
bogus
status
menu
10")
check "main menu displayed" "$OUT" "10. Shutdown"
check "invalid menu number rejected" "$OUT" "Invalid choice"
check "empty input rejected" "$OUT" "Input cannot be empty"
check "unknown command rejected" "$OUT" "Unknown command 'foo'"
check "status command" "$OUT" "MiniOS status"
check "version command" "$OUT" "MiniOS 1.0 - Operating System Simulator"
check "help command" "$OUT" "Command interpreter"
check "shell: unknown command" "$OUT" "Unknown command 'bogus'"
check "shell: menu returns to main menu" "$OUT" "Shutdown"
check "shutdown message" "$OUT" "MiniOS has shut down"

OUT=$(run "9
n
7
10")
check "help menu option 9" "$OUT" "HELP / COMMANDS"
check "system information option 7" "$OUT" "Host system (REAL values"
check "simulated vs host separated" "$OUT" "Simulated statistics (MiniOS internal, NOT host values)"

OUT=$(run "process
6
exit")
check "typed command 'process' opens module" "$OUT" "PROCESS MANAGEMENT"
check "exit command shuts down" "$OUT" "MiniOS has shut down"

OUT=$(printf '' | $BIN 2>&1)
check "EOF on stdin shuts down cleanly" "$OUT" "MiniOS has shut down"

echo "== Process management =="
OUT=$(run "1
1
init
0
5
1
1
worker
2
3
2
1
daemon
1
4
3
2
3
work
4
2
4
2
4
99
5
7
1
2
7
3
2
1
bad name!
verylongprocessname1
x
abc
0
0
5
1
6
10")
check "create multiple processes (PID 3)" "$OUT" "Process created: PID 3 (daemon)"
check "process table lists worker" "$OUT" "worker"
check "search by name finds worker" "$OUT" "1 process(es) found"
check "terminate process" "$OUT" "PID 2 (worker) terminated"
check "terminating twice is refused" "$OUT" "already terminated"
check "unknown PID refused" "$OUT" "No process with PID 99"
check "statistics: terminated count" "$OUT" "Terminated          : 1"
check "change state to RUNNING" "$OUT" "PID 1: READY -> RUNNING"
check "single CPU: other RUNNING demoted" "$OUT" "moved RUNNING -> READY"
check "invalid name rejected" "$OUT" "Use only letters"
check "non-numeric arrival rejected" "$OUT" "'abc' is not a valid integer"
check "too-long name rejected" "$OUT" "Name too long"
check "out-of-range burst rejected" "$OUT" "Value must be between 1 and 10000"
check "unique PID 4 after retries" "$OUT" "Process created: PID 4 (x)"

echo "== CPU scheduling (P1 0/8, P2 1/4, P3 2/9, P4 3/5) =="
DATA="4
0
8
1
4
2
9
3
5"
OUT=$(run "2
1
n
$DATA
5
10")
check "FCFS average waiting time" "$OUT" "Average Waiting Time    : 8.75"
check "FCFS average turnaround time" "$OUT" "Average Turnaround Time : 15.25"
check "FCFS Gantt chart" "$OUT" "|  P1  |  P2  |  P3  |  P4  |"
OUT=$(run "2
2
n
$DATA
5
10")
check "SJF average waiting time" "$OUT" "Average Waiting Time    : 7.75"
check "SJF average turnaround time" "$OUT" "Average Turnaround Time : 14.25"
OUT=$(run "2
3
n
$DATA
3
5
10")
check "RR(q=3) average waiting time" "$OUT" "Average Waiting Time    : 13.50"
check "RR(q=3) average turnaround time" "$OUT" "Average Turnaround Time : 20.00"
OUT=$(run "2
4
n
4
0
8
2
1
4
3
2
9
1
3
5
4
5
10")
check "Priority average waiting time" "$OUT" "Average Waiting Time    : 10.00"
check "Priority average turnaround time" "$OUT" "Average Turnaround Time : 16.50"
OUT=$(run "2
1
n
1
5
3
5
10")
check "idle CPU period shown in Gantt" "$OUT" "IDLE"
check "idle handled: CT 8, TAT 3, WT 0" "$OUT" " P1    5      3      0      8      3      0"
OUT=$(run "2
3
n
2
0
5
2
3
0
2
5
10")
check "RR rejects quantum 0" "$OUT" "Value must be between 1 and 1000"

echo "== Memory management (blocks 100 500 200 300 600) =="
OUT=$(run "3
2
3
P1
212
1
3
P2
417
2
3
P3
5000
3
5
6
4
1
4
42
4
1
3
Big
4000
1
3
P3
130
1
6
8
10")
check "First Fit: 212 KB -> Block 2" "$OUT" "'P1' (212 KB) -> Block 2 (500 KB) using First Fit"
check "Best Fit: 417 KB -> Block 5" "$OUT" "'P2' (417 KB) -> Block 5 (600 KB) using Best Fit"
check "insufficient memory detected" "$OUT" "Insufficient memory: no free block can hold 5000 KB"
check "allocation table shown" "$OUT" "ALLOCATED"
check "deallocation succeeds" "$OUT" "Freed Block 2 (500 KB) held by 'P1'"
check "unknown allocation ID refused" "$OUT" "No active allocation with ID 42"
check "freed block reused (First Fit -> Block 2)" "$OUT" "Block 2 (500 KB) using First Fit"
check "utilization percentage printed" "$OUT" "Utilization"
OUT=$(run "3
2
7
4
212
417
112
426
8
10")
check "compare: all four fit with Best Fit" "$OUT" "Allocated 4 of 4 requests"
check "compare: First Fit leaves one unallocated" "$OUT" "NOT ALLOCATED"
OUT=$(run "3
3
P1
10
1
5
8
10")
check "allocation before configuration refused" "$OUT" "Memory is not configured yet"
OUT=$(run "3
1
1000
3
400
500
200
60
8
10")
check "manual configuration + 40 KB unpartitioned" "$OUT" "Memory configured: 1000 KB total, 3 block(s), 40 KB unpartitioned"
check "block size cannot exceed remaining memory" "$OUT" "Value must be between 1 and"

echo "== File management =="
OUT=$(run "4
1
notes.txt
y
hello
world
.
2
notes.txt
4
notes.txt
more text
.
2
notes.txt
1
notes.txt
n
6
notes.txt
renamed.txt
7
8
rename
3
renamed.txt
fresh
.
2
renamed.txt
5
renamed.txt
y
2
renamed.txt
9
10")
check "file created" "$OUT" "File 'notes.txt' created"
check "file written" "$OUT" "2 line(s) written"
check "file read shows content" "$OUT" "world"
check "append works" "$OUT" "1 line(s) appended to 'notes.txt'"
check "duplicate create refused" "$OUT" "'notes.txt' already exists"
check "rename works" "$OUT" "Renamed 'notes.txt' to 'renamed.txt'"
check "list files" "$OUT" "SIZE(B)"
check "search finds renamed file" "$OUT" "1 file(s)"
check "overwrite works" "$OUT" "1 line(s) written to 'renamed.txt'"
check "delete works" "$OUT" "File 'renamed.txt' deleted"
check "read deleted file refused" "$OUT" "File 'renamed.txt' does not exist"
OUT=$(run "4
1
../evil
1
/etc/passwd
1
a/b
1
..
1
.hidden
1

2
../../etc/passwd
5
x/../y
9
10")
check "path traversal ../evil blocked" "$OUT" "Invalid file name '../evil'"
check "absolute path blocked" "$OUT" "Invalid file name '/etc/passwd'"
check "subdirectory path blocked" "$OUT" "Invalid file name 'a/b'"
check "dot-dot blocked" "$OUT" "Invalid file name '..'"
check "hidden file blocked" "$OUT" "Invalid file name '.hidden'"
check "empty file name rejected" "$OUT" "File name cannot be empty"
if [ ! -e "$MINIOS_HOME/evil" ] && [ ! -e "$MINIOS_HOME/../evil" ]; then
    PASS=$((PASS + 1)); echo "  PASS  no file was created outside storage/"
else
    FAIL=$((FAIL + 1)); echo "  FAIL  a file escaped storage/"
fi

echo "== Disk scheduling (200 cyl, queue 98 183 37 122 14 124 65 67, head 53) =="
Q="200
8
98 183 37 122 14 124 65 67
53"
OUT=$(run "5
1
$Q
6
10")
check "FCFS total head movement = 640" "$OUT" "Total head movement  : 640 cylinders"
check "FCFS average = 80.00" "$OUT" "80.00 cylinders per request"
check "FCFS seek sequence" "$OUT" "53 -> 98 -> 183 -> 37 -> 122 -> 14 -> 124 -> 65 -> 67"
OUT=$(run "5
2
$Q
2
6
10")
check "SCAN (right) total = 331" "$OUT" "Total head movement  : 331 cylinders"
check "SCAN visualization drawn" "$OUT" "Head movement (H = start"
OUT=$(run "5
3
$Q
2
6
10")
check "C-SCAN (right) total = 382" "$OUT" "Total head movement  : 382 cylinders"
OUT=$(run "5
4
$Q
2
6
10")
check "LOOK (right) total = 299" "$OUT" "Total head movement  : 299 cylinders"
OUT=$(run "5
2
$Q
1
6
10")
check "SCAN (left) total = 236" "$OUT" "Total head movement  : 236 cylinders"
OUT=$(run "5
3
$Q
1
6
10")
check "C-SCAN (left) total = 386" "$OUT" "Total head movement  : 386 cylinders"
OUT=$(run "5
4
$Q
1
6
10")
check "LOOK (left) total = 208" "$OUT" "Total head movement  : 208 cylinders"
OUT=$(run "5
1
200
2
500 5
10 20
53
6
10")
check "out-of-range request rejected" "$OUT" "Enter exactly 2 integers between 0 and 199"
OUT=$(run "5
5
$Q
2
6
10")
check "comparison table" "$OUT" "Lowest head movement: LOOK (299 cylinders)"

echo "== Banker's algorithm =="
OUT=$(run "6
2
8
10")
check "safe example: safe state" "$OUT" "[SAFE STATE]"
check "safe example: safe sequence" "$OUT" "P1 -> P3 -> P4 -> P0 -> P2"
OUT=$(run "6
3
8
10")
check "unsafe example: unsafe state" "$OUT" "[UNSAFE STATE]"
OUT=$(run "6
1
3
3
3 3 2
0 1 0
2 0 0
3 0 2
7 5 3
3 2 2
9 0 2
8
10")
check "manual entry: Need matrix computed" "$OUT" "[ 7 4 3 ]"
check "manual entry: correctly detected UNSAFE" "$OUT" "[UNSAFE STATE]"
check "manual entry: blocked process reported" "$OUT" "Blocked: P0 needs [ 7 4 3 ]"
OUT=$(run "6
1
2
2
1 1
0 1
1 0
0 0
2 2
8
10")
check "Max < Allocation rejected" "$OUT" "Maximum cannot be smaller than the current Allocation"
OUT=$(run "6
2
5
1
1 0 2
5
0
0 2 0
5
4
3 3 0
5
1
5 5 5
7
8
10")
check "request P1 (1 0 2) granted" "$OUT" "Request GRANTED"
check "request beyond Available must wait" "$OUT" "must WAIT"
check "request beyond Need refused" "$OUT" "exceeds its declared maximum claim"
check "unsafe request denied" "$OUT" "Request DENIED"
check "explanation shown" "$OUT" "Safe and unsafe states"
OUT=$(run "6
4
8
10")
check "check before data refused" "$OUT" "No data loaded yet"

echo "== Activity log =="
LOG="$MINIOS_HOME/logs/system.log"
for token in "MiniOS 1.0 startup" "Created PID=" "Terminated PID=" "Allocated process=" "Deallocated process=" \
             "Created file" "Deleted file" "Renamed file" "FCFS executed" "RR executed" "SCAN" "Banker" "MiniOS shutdown"; do
    if grep -Fq -- "$token" "$LOG"; then PASS=$((PASS + 1)); echo "  PASS  log contains: $token"
    else FAIL=$((FAIL + 1)); echo "  FAIL  log missing: $token"; fi
done
if grep -Eq '^\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]' "$LOG"; then
    PASS=$((PASS + 1)); echo "  PASS  log entries carry timestamps"
else FAIL=$((FAIL + 1)); echo "  FAIL  log timestamps"; fi
OUT=$(run "8
1
3
10")
check "logs menu shows entries" "$OUT" "Showing"

rm -rf "$MINIOS_HOME"
echo
echo "Result: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
