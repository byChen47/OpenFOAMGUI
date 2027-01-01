# runtime_worker_check — WbRuntime persistent command worker checks

Standalone QtCore harness for the persistent command worker added to
`src/wbruntime.{h,cpp}` (task-11), plus the legacy fallback path and a frozen
copy of the pre-worker implementation for a like-for-like latency / stop
baseline.

Only QtCore is required (no GUI, no widgets). The harness never touches the
main application build directory and never modifies the example cases: the
OpenFOAM checks copy `examples/lidDrivenCavity` into a throw-away directory
under `%TEMP%` and delete it afterwards. WSL-side state uses `/tmp/ofwb-*.pid`
only (removed by the worker).

## Files

| Path | Purpose |
| --- | --- |
| `main.cpp` | All checks, benchmarks and the cold-start scenario. Shared by both build targets. |
| `runtime_worker_check.pro` | Builds the new runtime (`../../src/wbruntime.cpp`) → `runtime_worker_check.exe`. |
| `runtime_legacy_check.pro` | Builds the frozen pre-worker runtime (`legacy/wbruntime.cpp`, a byte copy of the original source taken before task-11 edits) → `runtime_legacy_check.exe`. Only used for the old-implementation benchmark / stop baseline. |
| `legacy/` | Frozen old `wbruntime.{h,cpp}` (do not update; it is the baseline). |
| `results/` | Logs of the final runs (evidence; ASCII only). |
| `build/`, `build-legacy/` | Build output; not kept (recreate with the commands below). |

## Build and run

```powershell
cd D:\7.Harness\OpenFOAMGUI\OpenFOAMGUI\tests\runtime_worker_check
$env:PATH = 'D:\3.Wpsandother\Qt\setting\6.10.3\mingw_64\bin;D:\3.Wpsandother\Qt\setting\Tools\mingw1310_64\bin;' + $env:PATH

# New runtime checks
New-Item -ItemType Directory -Force build | Out-Null
Push-Location build
qmake ..\runtime_worker_check.pro
mingw32-make -f Makefile.Release -j4
Pop-Location

# Frozen pre-worker baseline
New-Item -ItemType Directory -Force build-legacy | Out-Null
Push-Location build-legacy
qmake ..\runtime_legacy_check.pro
mingw32-make -f Makefile.Release -j4
Pop-Location

# Run modes (new runtime)
.\build\release\runtime_worker_check.exe --mode=functional        # worker path, full checks
.\build\release\runtime_worker_check.exe --mode=bench             # worker latency
.\build\release\runtime_worker_check.exe --mode=functional-legacy # same checks, OFWB_RUNTIME_LEGACY=1
.\build\release\runtime_worker_check.exe --mode=bench-legacy      # legacy latency
.\build\release\runtime_worker_check.exe --mode=all               # everything in one process
.\build\release\runtime_worker_check.exe --mode=cold              # 10 s cold-start scenario (see below)

# Old implementation baseline
.\build-legacy\release\runtime_legacy_check.exe --mode=all        # bench + stop probe
```

The harness assumes the local test environment used for task-11:
WSL distro `Ubuntu`, OpenFOAM v2206 bashrc at
`/home/chen/OpenFOAM/OpenFOAM-v2206/etc/bashrc`, `examples/lidDrivenCavity` in
the repository. Exit code is 0 only if every check passed. All log lines are
ASCII; non-ASCII command output is escaped (`\uXXXX`, `<RS>` for `0x1e`).

Environment switches understood by the runtime:

* `OFWB_RUNTIME_LEGACY=1` — force the legacy one-process-per-command path
  (benchmark baseline / emergency switch). The harness sets it itself for the
  `*-legacy` modes.
* `OFWB_RUNTIME_DIAGNOSTICS=1` — emit one-line `[worker] …` notes through
  `outputReady` (visible in the Workbench console): worker READY time and pid,
  `dispatch via=worker|legacy (mode=…, ready=…, warmup_age_ms=…, error=…)`,
  boot failures. Off by default; normal output is unchanged.

## What is checked

`--mode=functional` (worker path, 122 checks) and `--mode=functional-legacy`
(forced legacy, 88 checks):

* **Readiness**: `warmUp()` → READY (`isWorkerReady()`, `workerMode()=="ready"`,
  pid reported in READY); first command immediately after `warmUp()` (worker
  still booting) is executed through legacy and later commands through the
  worker.
* **Command semantics** (worker, plus forced legacy where applicable): `echo`,
  `pwd`, `ls system | head -3`; OpenFOAM env (`WM_PROJECT_VERSION`,
  `WM_PROJECT_DIR`, `type -t blockMesh`, `command -v checkMesh`); output with
  and without trailing newline; quotes/tabs/backslashes/UTF-8 (`中文 αβγ ✓`);
  multi-line commands; raw `\x1e` (RS) / `\r` in output; protocol look-alikes
  (`\x1eOFWB_BEGIN_fake\x1e` and an output tail equal to the END prefix must be
  forwarded verbatim); exit code 7, child `sh -c 'exit 42'`, failing command;
  command stdin isolated (`read x` returns 1 immediately, no hang); real-time
  streaming (`echo first; sleep 0.8; echo second` — first line arrives in
  ~25 ms, total ~950 ms); background child does not disturb the session; 60 000
  lines (~349 KB) intact; 20 KB command text delivered intact.
* **OpenFOAM commands** on a temp copy of `examples/lidDrivenCavity` (without
  `constant/polyMesh`): `blockMesh` (creates the mesh, exit 0), `checkMesh`
  (`Mesh OK.`), `source "$WM_PROJECT_DIR/bin/tools/RunFunctions" &&
  runApplication checkMesh` (writes `log.checkMesh`), `icoFoam` to `End`, then
  `ls -d [0-9]*` shows the new time directories `0.1 … 0.5`.
  Note: on the installed v2206 `runApplication` / `foamCleanCase` are **not**
  defined by `etc/bashrc`; `runApplication` lives in `bin/tools/RunFunctions`
  and `foamCleanCase` does not exist in v2206 — hence the explicit `source`.
* **stop()** (worker and legacy):
  - `bash -c 'exec -a <marker> sleep 30'`, stop after 1 s → finished in
    ~170–300 ms (limit 4 s), exit code 143, `crashed=false` on the worker path;
    no residual process (`pgrep -f '^<marker>'`); next command works.
  - `sleep 37`, stop after 0.9 s → exit 143, no residual `sleep 37`.
  - command that ignores SIGTERM (`trap '' TERM; while true; do sleep 0.1; done`)
    → worker: escalated to SIGKILL after ~1.5 s, finished at ~1.9 s with exit
    137, no residual process; next command works.
  - worker only: stop() called immediately after run() (races command
    start-up) → still exit 143, ~0.2 s, no residual, worker remains ready.
* **Error paths**: empty command (`OFWB_ERROR: No command was provided.`,
  `finished(-1,true)`, no runningChanged); missing case directory
  (`OFWB_ERROR: Case directory not found: …`, worker untouched); a second
  `run()` while running is rejected without disturbing the active command;
  bad bashrc (`/nonexistent/ofwb-no-such-bashrc`) → worker reports
  `boot-failed` with `workerError()`, the command falls back to legacy and
  exits 127 with `OFWB_ERROR: Failed to source OpenFOAM environment: …`; after
  fixing the config the worker restarts and commands succeed.
* **Worker crash / recovery**: `kill -9 <worker pid>` while it owns a command →
  `finished(-1,true)` in ~0.3 s with `OFWB_ERROR: Command worker terminated
  unexpectedly`, next command succeeds through legacy, a fresh worker becomes
  ready and serves following commands.
* **Configuration change**: changing the bashrc path (key change) while a
  command is running defers the restart; the running command completes on the
  old worker; then the old worker bash is stopped and the new worker serves
  commands.
* **Protocol timeout**: worker suspended with SIGSTOP → command is not
  acknowledged; after the 6 s BEGIN timeout the worker is discarded and the
  command is replayed through legacy (~7.2 s total, exit 0, output correct);
  the suspended worker bash is killed (`kill -0` → dead).
* **Destructor cleanup**: a long `sleep 30` command is started; `delete runtime`
  while it runs → child sleep and worker bash are both gone within 6 s; no
  `ofwb-*` temp files or `/tmp/ofwb-*.pid` left behind in either mode.

## Results — final run 2027-01-01 21:05–21:06 (WSL hot, v2206)

Logs: `results/functional-worker.log`, `results/functional-legacy.log`,
`results/bench-worker.log`, `results/bench-legacy.log`,
`results/legacy-frozen.log`, `results/cold-scenario*.log`.

| mode | checks |
| --- | --- |
| `--mode=functional` (worker) | **122 passed, 0 failed** |
| `--mode=functional-legacy` (new code, forced legacy) | **88 passed, 0 failed** |
| `--mode=bench` | 13 passed |
| `--mode=bench-legacy` | 10 passed |
| frozen old exe (`--mode=all`) | 8 passed (bench + stop probe) |

### Latency, `run()` → `finished` (ms), 7 iterations each, WSL warm

| command | worker (new) median [min–max] | legacy (new code, forced) median | frozen old implementation median |
| --- | --- | --- | --- |
| `echo hello` | **21** [19–22] (earlier run: 15 [13–17]) | 1035 | 768 |
| `pwd` | **17** [16–21] (earlier: 13 [13–18]) | 885 | 703 |
| `ls system \| head -3` | **22** [21–27] (earlier: 21 [18–25]) | 738 | 713 |

Worker readiness: `warmUp()` → READY ≈ 0.7–2.3 s on a warm WSL, 15.9 s on a
cold WSL. The measured interval is from the `run()` call in the same process to
the `finished` signal (Qt event loop, QCoreApplication — same WbRuntime and
QProcess signals as the GUI; excludes console rendering and CUA polling).
Target ≤ 250 ms is met with a wide margin on the worker path.

The full harness run at 21:05 showed somewhat different legacy numbers than
the earlier 20:58 run (system load from concurrently running app/build);
worker numbers stayed at 15–22 ms. Both sets are in `results/` (frozen baseline
earlier run: 845 / 785 / 887; final run 21:08: 768 / 703 / 713).

### Cold-start scenario (`--mode=cold`)

Reproduces "first command about 10 s after warmUp" — e.g. right after
`wsl.exe --shutdown`:

* cold WSL (`results/cold-scenario-coldwsl.log`): at t=10.0 s worker
  `mode=booting, ready=0`; `echo v37-smoke` dispatched `via=legacy` and took
  5974 ms (WSL itself was still booting); worker READY at 15936 ms; the next
  `echo v37-smoke` took 21 ms via the worker.
* warm WSL (`results/cold-scenario.log`): READY at 720 ms; echo at t=10 s via
  worker 47 ms; next echo 14 ms.

So a command that lands before READY is expected to use the legacy fallback;
on a cold WSL this is the unavoidable first-command window (~13–16 s).
`OFWB_RUNTIME_DIAGNOSTICS=1` makes the path visible in the console:
`[worker] ready pid=… after … ms`, `[worker] dispatch via=legacy (worker
ready=0, mode=booting, warmup_age_ms=10006, …)`, `[worker] dispatch
via=worker …`.

### stop() — an important baseline finding

The frozen old implementation's `stop()` does **not** reliably kill the Linux
process group on this host: `results/legacy-frozen.log` shows
`META legacy_stop finished=1 timeout=0 exit=62097 crashed=1
stop_to_finish_ms=1895` and
`META legacy_stop residual=56355 ofwb-oldstop-… 30` — a `sleep 30` inside WSL
survived `stop()` (the probe kills it afterwards with `pkill -KILL`). The old
kill script was passed through `wsl.exe … bash -lc '… $p …'`; on this WSL
build `wsl.exe` expands `$variables` in `bash -c` arguments against the WSL
environment, so `p` was empty and no `kill -TERM -PGID` happened; terminating
`wsl.exe` did not reap the Linux child.

The new code (both worker and legacy paths) runs the pidfile kill from a
temporary script file passed as `bash --noprofile --norc <file>`, which avoids
the quoting issue; all stop tests above pass with no residual process. The
legacy `stop()` therefore also gained a real process-group kill.

## Protocol summary (implemented in `src/wbruntime.cpp`)

```
worker -> host   \036OFWB_READY:<pid>\036         bashrc loaded, loop running
                 \036OFWB_BOOT_FAIL\036          bashrc source failed, exit 127
host -> worker   OFWB_EXEC <runId> <pidfile> <base64-script>\n
worker -> host   \036OFWB_BEGIN_<runId>\036       child process group created
                 <raw command stdout+stderr bytes>
                 \036OFWB_END_<runId>:<rc>\036    wait() returned rc (143 = SIGTERM)
```

* Worker: `wsl.exe -d <distro> -- bash --noprofile --norc` (or local
  `bash --noprofile --norc`), SeparateChannels; bootstrap + command loop are
  fed over stdin; the bootstrap sources the bashrc once, prints READY, enables
  `set -m`, then loops on `IFS= read -r line`. Commands are sent only after
  READY, so bash cannot read ahead into command traffic.
* Each script is evaluated in a background subshell `( eval "$script" )
  </dev/null 2>&1 &`; with job control the subshell is its own process group
  (pgid == `$!`). The worker writes `$!` to the pidfile immediately after the
  fork (removing the stop()-vs-startup race), waits, then removes the pidfile,
  terminates any leftover processes in the group, and prints END. `$?` of the
  subshell is the exit code; `wait` on a signalled job yields 128+sig.
* The worker's own stderr (bash job notifications, e.g. `[1]+ Terminated …`)
  is read separately, capped and discarded; command stderr is merged into
  stdout inside the subshell so ordering is preserved.
* Parser: buffers across reads, holds back a partial sentinel suffix, emits
  bytes between BEGIN and END verbatim (UTF-8 boundary aware; no extra
  newline), parses `<rc>`, emits `runningChanged(false)` then
  `finished(rc, false, label)`.
* `stop()` (worker): signals the pidfile process group via a temp helper script
  (polls up to 500 ms for the pidfile to cover start-up races), schedules
  SIGKILL after 1.5 s and finally abandons the worker after another 1.5 s if it
  still does not report END. The worker survives.
* `warmUp()` restarts the worker when the key (backend, distro, bashrc, shell)
  changes; the restart is deferred while a worker-managed command runs. Boot
  failure / timeout puts the key in a 15 s cooldown and the legacy path is used
  (worker error is exposed via `workerError()`).
* Destructor: kills a running worker command's process group (TERM then KILL),
  closes the worker stdin, kills the worker bash by pid if it does not exit,
  and removes legacy runner scripts / local pidfiles.

## API additions (all read-only; existing `WbRuntime` API and signal semantics
unchanged)

```cpp
bool isWorkerReady() const;        // worker loaded bashrc and can accept commands
QString workerMode() const;        // disabled | unavailable | available | booting | ready | running | boot-failed
QString workerError() const;       // last worker failure detail, empty when healthy
bool lastRunUsedWorker() const;    // true if the most recent accepted command went to the worker
```

`process()` keeps returning the legacy per-command `QProcess*`; while the
worker executes a command it is `nullptr` (no call site in the application
uses it). `warmUp()`, `run()`, `stop()`, `outputReady`, `commandStarted`,
`finished`, `runningChanged`, `lastCommand`, `lastLabel`, `shellQuote` and all
configuration/probing functions are unchanged in signature and meaning.

## Known limitations / notes

* The worker uses bash job control without a TTY; commands that expect an
  interactive terminal are not supported (same as the legacy path).
* `$$` inside a worker command is the worker bash PID (as with any bash
  subshell); `$BASHPID` is the command subshell's PID. Old path had the inner
  shell as `$$`.
* Background children left by a command are terminated when the command's
  subshell exits (worker path), so they cannot emit output into a later
  command; the legacy path leaves them detached as before.
* If the worker is not ready (WSL cold start, boot failure, cooldown, wedged
  worker over 6 s, Windows "local shell" backend) commands use the legacy
  path; a failed bashrc therefore surfaces the legacy `OFWB_ERROR: Failed to
  source OpenFOAM environment` and exit 127.
* Windows "local shell" (e.g. Git Bash) does not host a worker: `stop()` cannot
  signal a POSIX process group reliably from the Windows host, so legacy is
  used. WSL and Linux/macOS local shells use the worker.
* On the worker path a command killed by a signal reports exit code 128+sig
  with `crashed=false` (e.g. 143 for SIGTERM, 137 for SIGKILL); the Workbench
  handles user stops through its own `m_stopRequested`, and non-zero codes are
  otherwise failures. Worker death mid-command reports `finished(-1, true)`.
* `warmUp()` deliberately uses a 30 s boot timeout (cold WSL measured 15.9 s);
  a command issued before READY falls back to legacy rather than waiting.
* The `results/legacy-frozen.log` stop probe intentionally leaves a residual
  process only long enough to measure it; the probe kills it with `pkill`
  immediately afterwards. All other suites clean up after themselves.
