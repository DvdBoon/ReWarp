# ReWarp notes

Notes on the sources in this directory. They are kept here instead of as
comments in the sources and headers.

## CPU type (powerlib.s)

`.CPUFromPVR` is used by `GetCPU` and `GetInfo`. It expects IExec in r31 and
returns the CPUF_xx value in r3.

CPUs that WarpOS does not know are reported as the nearest one it does know: a
G4 when there is AltiVec, otherwise a G3. These PVR versions count as a G4:

| PVR version | CPU |
|---|---|
| 0x000c | 7400 |
| 0x800c | 7410 |
| 0x0090 | PA6T |
| 0x8000 to 0x8004 | 744x/745x |

## Tasks (tasks.c, powerlib.s)

### The task structure

`struct WarpTask` is the TaskPPC structure that a WarpOS program sees. The `TASK_OFFSET`
lines stop the build when a field moves. Behind it are fields that only ReWarp uses:

| Field | Contents |
|---|---|
| Process | The OS4 process. 0 while `CreateTaskPPC` is still busy |
| StackFrame | r1 of `NewProc`, used when a task deletes itself |
| Args | What `NewProc` needs. 0 when `FindTaskPPC` made the structure |
| Link | The TaskPtr node that `LockTaskList` shows |

`Target` is where WarpOS has tp_TaskPtr. It is the OS4 task that gets the signals and the
priority, the same task as `Process` once `CreateTaskPPC` is done. Until 18.12 it was the
creating task for `wo2097_mixer` (Wipeout 2097). That task waits in `WaitTime` and ends when it
gets signal 0x1000 from `SignalPPC`, so the signal has to reach the task itself.

18.13 passed `ctest`, `tasktest DELETE` and `warptest` on the X5000, and the sound of Wipeout
2097 plays in a window and in full screen. The game also exits cleanly through its QUIT menu,
although it sends the signal and does not wait for the sound task to end. Three starts in one
session all worked, with sound.

### The two lists

`TaskList` holds the structures, `PseudoTaskList` holds their TaskPtr nodes. Both change
together, with `TaskSem` held and under `Disable()`. `LockTaskList` holds only `TaskSem`, so
multitasking continues while a program reads the list, and no task can come or go.

`LockLists` never queues for `TaskSem`. A process that is deleted while it waits in the
queue of a semaphore would leave the semaphore broken. Nothing is freed under `Disable()`.

### CreateTaskPPC

- All memory is allocated before the process starts, and the task is in the lists before
  the process can run.
- The process may have ended before `CreateNewProc` returns. The structure is then no longer
  touched. The caller gets its address either way, as with WarpOS.
- 64KB is the minimum and the default stack size.
- The NICE value is stored but does not change the OS4 priority, and `SetNiceValue` works the
  same way. In WarpOS it only changes the share of CPU time a task gets. A lower OS4 priority
  would give the task no time at all while another task is busy. Until 18.12 a NICE value above
  0 lowered the priority by one, which could silence the sound task of Wipeout 2097 (NICE 1).
  TASKATTR_MOTHERPRI takes priority and NICE value from
  the calling task.
- TASKATTR_EXITCODE is called after the code of the task returns, with its r3 and r2.
  A task that calls `DeleteTaskPPC` skips it.

### End of a task

- `NewProc` saves r14 to r31, because a task that deletes itself (`WarpLeaveTask`) jumps
  back into it without returning through the code of the task.
- A task that is no longer listed when it ends is about to be removed by `DeleteTaskPPC`, so
  it waits for that.
- The memory from `AllocVecPPC` is freed before the notify message is sent.
- For another task, `DeleteTaskPPC` holds `MemSem` around `DeleteTask`. That task can then not
  hold `MemSem` itself, and a new process at the same address keeps its memory. A task that
  is deleted while it waits for `MemSem` still stays in the queue.
- A task that is not listed has already ended and is left alone.
- A task that OS4 removes itself, such as with Kill in the crash window, never reaches
  `WarpTaskEnd`. dos.library then calls `TaskGone` (`NP_FinalCode`) in the process that removes
  it. It does the same clean-up, so the notify message is still sent and the library is closed.
- `TaskGone` is also called after a normal end and after `DeleteTaskPPC`. The task is then no
  longer listed, so it does nothing. It gets the ID and not the address, because an address can
  be used again. The library is never unloaded, so the call is always safe.
- In the old exec source a crashed task is linked in a list of Reaper.task through its own
  `tc_Node`. A kill frees the task but does not take it out of that list, so the next crash
  writes into the freed memory. `UnlinkCrashed` takes our tasks out first, in `TaskGone` and
  before `DeleteTask`. It only does that when both neighbours are mapped and point back to the
  task. The links of the task then point to itself, so a `Remove` by OS4 after it does no harm.
- It is a suspected cause of the hang described in "Hang after several crashes", not a proven one.
- When the killed task holds `TaskSem` or `MemSem`, `TaskGone` leaves everything as it is.
  Waiting for a semaphore of a task that is gone would stop the system.
- If the program that waits for the notify message was killed first, its port no longer has a
  task. ReWarp can not see that and still sends the message.

### FindTaskPPC

- With a NULL name it looks for the calling task itself and not for its name, because names
  are not unique. It makes a structure for a program that was not started by
  `CreateTaskPPC`. These are freed when the library is closed for the last time.

## RunPPC and WaitForPPC (runppc.c, powerlib.s)

- A normal call runs in the process of the caller, through `WarpRunCode`.
- `WarpRunCode` gives the PowerPC code a stack frame of its own, aligned to 32 bytes. The
  stack arguments are copied to offset 24 in it, as WarpOS does, and rounded up to 4 bytes.
  PowerPC code built for the PowerOpen ABI finds its ninth argument at offset 56, so the
  area starts with room for the eight arguments that are in registers.
- An asynchronous call (PPF_ASYNC) runs in a new process with at least 512KB of stack, at the
  priority of the caller. The PP structure and the stack arguments are copied first, so the
  caller may reuse them. WarpOS warns against stack arguments with PPF_ASYNC; here they work.
- `struct AsyncCall` exists from `RunPPC` until `WaitForPPC`. While it exists, every other
  `RunPPC` of the same caller returns PPERR_ASYNCERR. `WaitForPPC` without one returns
  PPERR_WAITERR.
- Memory that the asynchronous code allocates with `AllocVecPPC` goes to the caller when the
  code ends, because in WarpOS both are the same PowerPC task.
- Difference with WarpOS: the asynchronous code has its own task. `FindTaskPPC(NULL)` gives
  another task there than in normal calls, signals are not shared with the caller, and a
  message port made in a normal call cannot be waited for in asynchronous code.
- A program must call `WaitForPPC` before it ends. WarpOS asks for this too.
- PPF_THROW is refused with error 3, because ReWarp has no exception handlers.

- A task that ends or is deleted before it has waited for its call gives the call up. The call
  is then freed when its code ends, and nobody is signalled. Calls that nobody waited for are
  also freed when the library is closed for the last time. A program that was not started by
  `CreateTaskPPC` is not noticed when it ends, so there the rule above still counts.

## ChangeStack (stack.c, powerlib.s)

- `ChangeStack` gives the calling PowerPC code a larger stack and returns CHSTACK_SUCCESS (-1)
  or CHSTACK_NOMEM (0). A size that is not larger than the present stack succeeds and changes
  nothing.
- The frames from the caller up to the frame of `WarpRunCode` are copied and linked again. The
  last one keeps its link to `WarpRunCode`, so when the PowerPC code ends it is back on the old
  stack by itself. `WarpEndRun` then puts the old bounds back in the task and frees the block.
- `WarpRunCode` marks its frame with RUN_MARK and RUN_SELF, so that `ChangeStack` can find it.
- The old stack is not freed or cleared, because pointers to local variables still point into
  it. WarpOS has the same limit.
- The distance between the old and the new frames is a multiple of 32, so alignment is kept.
- The old bounds must be back in the task before it ends or is deleted, because OS4 may free
  the stack by `tc_SPLower`.
- Difference with WarpOS: the larger stack lasts until the `RunPPC` call ends. WarpOS keeps it
  for the next calls, because there the PowerPC task stays alive.
- A program that was not started by `CreateTaskPPC` and calls `DeleteTaskPPC(NULL)` after
  `ChangeStack` does not get the new block freed.

## Run68K and WaitFor68K (run68k.c, runppc.c)

- The 68k registers are written to and read from the emulator workspace (`EmuWS` in ExecBase).
  Its old contents are put back afterwards. Only D0 comes back as the result of `EmulateTags`.
- Stack arguments start at offset 24 from PP_StackPtr. The size is rounded up to 4 bytes.
  The 68k function finds the first one at 4(sp).
- `EmulateTags` puts its own data between the PowerPC stack and the 68k stack, so the arguments
  cannot be placed from C. `StackStubs` holds a small piece of 68k code that copies them on the
  68k stack, loads D0 to A6 and calls the function:

        lea     -size(sp),sp
        movea.l sp,a1
        movea.l 4(a6),a0
        move.l  8(a6),d0
  loop: move.l  (a0)+,(a1)+
        subq.l  #1,d0
        bne.s   loop
        pea     back(pc)
        move.l  (a6),-(sp)
        movem.l 12(a6),d0-a5
        movea.l 68(a6),a6
        rts
  back: lea     size(sp),sp
        rts

- After the function no register is free, so the stub must know the size it removes. That is why
  there are four copies, for up to 64, 512, 4096 and 32752 bytes. A larger area gives error 3.
  ET_StackPtr of `EmulateTags` was not used: it needs a separate stack for each call.
- An asynchronous call uses the same code as an asynchronous `RunPPC`: a new process, a copy of
  the arguments, one call at a time for each caller. `RunPPC` and `Run68K` are counted
  separately (`Side` in `struct AsyncCall`). A 68k function that is called asynchronously and
  then calls `RunPPC` runs that at once. WarpOS waits with it until `WaitFor68K`.
- Flags other than PPF_ASYNC are ignored, as in WarpOS. Before 18.7 they gave error 3.
- PP_Code 0 gives error 3.
- `OpenLibrary`, `OldOpenLibrary`, `LoadSeg`, `InternalLoadSeg` and `NewLoadSeg` may load
  PowerPC code, so the caches are cleared after them.
- `SetJoyPortAttrsA` is refused when the longword at offset 664 of lowlevel.library is 0.
  This check is older than the C version.
- The entry in `powerlib.s` reads the instruction at the return address before it returns, so
  that its address translation is loaded.

## Exceptions (traps.c, powerlib.s)

`WarpRunCode` installs `ExceptionHandler` as task trap, so only for tasks that run
PowerPC code of a WarpOS program. The handler runs in supervisor mode, like an interrupt.

### Alignment

- `WarpAlignmentTrap` runs the instruction that failed and continues behind it. It does all
  float loads and stores (`lfs`, `lfd`, `stfs`, `stfd` with their update and indexed forms),
  `stfiwx` and `dcbz`. Any other instruction goes back to OS4, which then stops the program.
- `dcbz` fails on memory that is not cached. It then clears 32 bytes, as WarpOS programs expect.
- The registers are only used from the context when `ECF_FULL_GPRS` is set, and the float
  registers when `ECF_FPU` is set too. In the exec 53.98 source these two together mean that
  all float registers were saved. `ECF_FULL_FPU` is not set there, so it is not tested.
- The conversion between single and double is done with integers, so the handler does not
  change a float register of the CPU.
- Addresses that are not a multiple of 4 are read and written in bytes.
- `GetHALInfo` gives the number of alignment exceptions that were handled.

### Code in memory that is not executable

- On the 4xx and 5xx CPUs the handler sets the execute bits in the TLB entry of the page.
- When the page is not in the TLB, the handler lets the instruction run once more, so that the
  CPU or OS4 loads the entry. `LastMiss` holds that address. If the same address is missing
  again, the handler refuses it and OS4 reports the crash of the program.
- The handler makes no OS4 calls. Version 18.9 and 18.10 called `GetMemoryAttrs` here. In the
  old exec source that takes a lock and changes the supervisor state, which is not safe inside
  an exception.
- PID1 and PID2 exist only on the e500v1 and e500v2 (PVR 0x8020 and 0x8021, A1222). The e5500
  of the X5000 does not have them, so there only PID0 is used.

### Hang after several crashes

An X5000 hangs when a few programs crash and are killed in one session. This also happens
without ReWarp, so the cause is most likely in OS4. Results of 2 January 2027:

| Test | Uses ReWarp | Result in one session |
| --- | --- | --- |
| `crashtest` | no | hangs at the third crash |
| `crashtest TRAP` | no, but it has a task trap of its own | survives two kills, hangs at the third |
| `aligntest BADJUMP`, 18.11 | yes | first run passes, hangs at the second while the crash window opens |
| `aligntest BADJUMP`, 18.12 | yes, with `UnlinkCrashed` | four runs with a kill, no hang |

To repeat it: restart, run `crashtest`, choose Kill in the crash window, and do this again
without a restart. `crashtest` starts a child process with `NP_Child` that jumps to 0x0badc0d0.
ReWarp 18.11 was installed, but `crashtest` does not open powerpc.library.

A possible cause, from the exec 53.98 source: Reaper.task links a crashed task in a local list
through its `tc_Node`. A kill does not take it out, and `RemTask` skips its own `Remove` for
`TS_CRASHED`. The next crash then writes into the freed task. It is not known if the current
OS4 still does this. A serial debug log would show how far OS4 gets.

`UnlinkCrashed` in 18.12 seems to help, which fits this cause. Four runs are a small sample, so
it is no proof. It only helps for ReWarp's own tasks. It relies on how OS4 links a crashed task:
through `tc_Node`, in a normal exec list. If a later OS4 changes that, check it again.

### Not tested yet

- The handler on a real Sam440, Sam460 or A1222. It was only tested in an emulator, where
  341,028 random accesses gave the same result as the CPU. `aligntest` does the test on a real
  machine.
- `dcbz` on a CPU with 64-byte cache lines. If it clears 64 bytes there, WarpOS programs that
  use it damage the memory next to the block. ReWarp does not change that. `aligntest` shows
  the size.

## Signals (signals.c)

- `SignalPPC` and `Signal68K` accept both a TaskPPC and an OS4 or 68k task.
- `WaitTime` keeps the CTR register, as WarpOS does.
- `WaitTime` with a time of 0 returns at once with the signals that are already set. It does
  the same when there is no memory for the timer request.

## Other functions (powerlib.s)

- `SPrintF` and `SPrintF68K`: the text is printed through `StringFormat`, because
  the text itself may contain a %.
- `RawDoFmtPPC`: PutChProc returns the new PutChData, which is passed on to the
  next call.

- `GetInfo`: tags below `PPCINFO_CPU` are skipped, like the ones it does not know.
- `INITFUNC` returns 0 when something failed to open or the machine is not known, so
  that `OpenLibrary` fails. r22 is the return value and is only set in the three setup
  parts. What was opened before the failure is not closed again.

## C functions

### Library base (`warpbase.h`)

`struct WarpBase` is the library base as the assembly in `powerlib.s` uses it. The offsets must stay equal to the `libwarp_` values in `ppcdefines.i`. The `WARP_OFFSET` lines stop the build when a field in the C struct moves.

### Entry from WarpOS programs (`CFUNC` in `ppcmacros-std.i`)

- WarpOS programs do not call the C functions directly. Each one has a `CFUNC` entry in `powerlib.s`.
- `prolog` and `epilog` keep LR, CR, r2 and r13 in ReWarp's own stack frame. The C code therefore never touches the frame of the WarpOS program, where it could write in a way WarpOS does not expect.

### Memory (`memory.c`)

- WarpOS gives at least 32-byte alignment. `AllocVecPPC` also takes a larger one. An alignment that is not a multiple of 32 counts as 32, others are rounded up to a power of two.
- Memory comes from `AllocVecTagList` as `MEMF_SHARED`, because WarpOS programs share it between tasks. `MEMF_CHIP` is ignored, as in WarpOS.
- `struct TaskMemory` is the 32 bytes in front of an `AllocVecPPC` block. It holds the owner and the address to give to `FreeVec`.
- `AllocVec32` has no header, so `FreeVec32` is a plain `FreeVec`.
- `WarpFreeTaskMemory` frees everything that one process allocated with `AllocVecPPC`. `tasks.c` uses it when a task ends.
- `FreeAllMem` only marks the blocks of the calling task as left (`Left`). They are freed when `RunPPC` returns in that task, when the task ends, or at its next `FreeAllMem`. The C library that GCC programs for WarpOS are linked with calls `FreeAllMem` in its exit code and after that still reads the list of open files, which it allocated with `AllocVecPPC`. On WarpOS freed memory stays readable. OS4 can unmap it, and then the program crashes when it quits (`quake2.dll` of Heretic II, section 2 + 0x6D654). `FreeVecPPC` of a left block works as usual.
- `AllocPooledPPC` returns 0 without a pool or a size, as WarpOS does. Pool memory has the alignment of OS4's `AllocPooled`, not WarpOS's 32 bytes.

### Semaphores (`semaphores.c`)

- `TrySemaphorePPC` tries again every 5 milliseconds until the timeout, which is in microseconds. It does not queue, so other tasks can go first when the semaphore is busy.
- It does not use OS4's `AttemptSemaphoreWithSignal`. In the exec 53 source that function leaves the queue count one too high after a timeout, and the semaphore would then never be free again.

### Messages (`messages.c`)

- Both sides allocate an XMsg in the same way, because one side may free what the other allocated. The length is header plus body, rounded up to 32.
- `PutMsg` overwrites the node type. `PutXMsg` sets the XMsg type again before `Enable()`, so before the receiver can run.
- `Forbid()` keeps a port or semaphore from disappearing between finding it and using it.

### Caches (`cache.c`)

- `SetCache` exists on the PowerPC side and on the 68k side (`SetCache68K`). Both end in OS4's `CacheClearE`. Without an address or a length it works on the whole cache.
- `CACHE_DCACHEINV` writes the data back first. Only throwing it away could lose data of other programs in the same cache line.
- `CACHE_ICACHEINV` also writes the data cache back, so new code is in memory before it is read again.
- Switching caches on or off, locking them and the L2 functions do nothing. They would change the whole OS4 system.

### Build (`Makefile`)

- `HOST=unix` is for the cross-compiler. It was built with the Docker image `walkero/amigagccondocker:os4-gcc11` (GCC 11.5.0).
- `-msoft-float` keeps floating point instructions out of the C code.
- `-mno-strict-align` is there because the library base is packed to 2 bytes. Without it GCC reads each pointer in two halves.
- `-Wno-deprecated-declarations` is there for `CreatePool`.
- `powerlib.s` is assembled with GNU as. For main at 1918679 this gave the same linked code as vasm.

## Test programs (`tests`)

The test programs are stripped with `ppc-amigaos-strip`, not with the linker option
`-Wl,-s`. The linker option also removes the symbol `_start`. elf.library looks up that
symbol by name to find where a program begins, and without it the program ends at once
without any output. The library itself is not started that way, so `-Wl,-s` is safe there.

These are native OS4 programs. They call ReWarp the way a WarpOS program does, through the jump table below the library base.

- `ctest` checks the functions that are written in C, except the five that only 68k programs call: `AllocVec32`, `FreeVec32`, `AllocXMsg`, `FreeXMsg` and `PutXMsg`. For `TrySemaphorePPC` it starts a second process that holds the semaphore for a second.
- `tasktest` starts and stops PPC tasks several times. It checks that they run, end, send their notify message and leave ReWarp's task list. It waits up to five seconds for each notify message.
- `tasktest DELETE` also deletes a task that is still running.

- `aligntest` does every float load and store on addresses that are not aligned, also over the end of a page, and checks the result. Start it without arguments from a shell. It needs version 18.9. The column "handled" is the number of times ReWarp's handler did the work, and "wrong" must be 0 everywhere. When all "handled" numbers are 0, the CPU did everything itself and the handler was not tested. The last lines show what `dcbz` clears.
- `aligntest BADJUMP` lets a task jump to an address without memory. OS4 must report a crash in "aligntest task" and go on working. Kill that task in the crash window within two minutes. ReWarp then cleans up, the program prints "passed" and the prompt comes back. That part needs version 18.11. If the task is not killed, the prompt does not come back: PPC tasks are made with `NP_Child`, and OS4 does not unload a program while such a task exists.

- `crashtest` lets a normal OS4 child process make the same wrong jump, without ReWarp. `crashtest TRAP` first installs a task trap that refuses the exception, like ReWarp's does for such an address. They show if a problem after killing the crashed task comes from OS4 itself.

### WarpOS test program (`tests/warpos`)

`warptest` is a real WarpOS program: a 68k Amiga executable with PowerPC code in it. It opens
`powerpc.library` from the 68k side and calls the five functions that only the 68k side has
(`AllocVec32`, `FreeVec32`, `AllocXMsg`, `FreeXMsg`, `PutXMsg`). It runs PowerPC code through
`RunPPC`, and that code calls the library and calls back with `Run68K`. It needs version 18.7:
older versions fail the checks for stack arguments and asynchronous calls.

- `warptest.c` is the 68k part, `ppcpart.c` the PowerPC part. They are built with vbcc for
  m68k-amigaos and for PowerPC (`-poweropen`), and linked with vlink (`-bamigaehf`).
- The linker writes the PowerPC code as an ordinary code hunk (0x3E9). The hunk loader in the
  old OS4 sources does not know the PowerPC hunk type 0x4E9, so a program that has one may not
  load. This has not been tried on a current OS4.
- Floating point values are written as raw words on the 68k side, so that part needs no
  68k math library.
