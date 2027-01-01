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

## Tasks (powerlib.s, ppcdefines.i)

### Pseudo tasks

A pseudo task is the TaskPPC structure that a WarpOS program sees. They are kept
in `libwarp_TaskList`, which is only read or changed between `Disable()` and
`Enable()`.

The private part is in the TASKPTR_SIZE bytes behind the pseudo task:

| Field | Offset | Contents |
|---|---|---|
| PSEUDO_PROCESS | 248 | The OS4 process. 0 while `CreateTaskPPC` is still busy |
| PSEUDO_STACK | 252 | r1 of `NewProc`, used when a task deletes itself |
| PSEUDO_PARAMS | 256 | Memory given to `NewProc`. Only set by `CreateTaskPPC`, otherwise 0 |

`NEWPROC_PSEUDO` (148) is the pseudo task's address, behind the PP struct that is
given to `NewProc`.

### Helper routines

| Routine | Input | What it does |
|---|---|---|
| `.FindPseudo` | r4 = pseudo task, or r4 = 0 and r5 = process | Returns the pseudo task in r3, or 0 when it is not in the list. Call it between `Disable()` and `Enable()` |
| `.FillPseudo` | r4 = pseudo task, r5 = OS4 task | Copies the task data to the pseudo task |
| `.SweepPseudo` | r4 = process | Frees what `FindTaskPPC` made for this process |
| `.FreePseudoTask` | r4 = pseudo task, already removed from the list | Frees it and sends the notify message to its reply port |

### CreateTaskPPC

- r17 is the notify message, r25 the pseudo task and r22 the PP struct.
- All memory is allocated before the process is started, and the pseudo task is
  in the list before the process can run.
- At `.CorrectCreate` the process can already have ended. The pseudo task is
  only touched when it is still in the list. The caller gets its address either
  way, as with WarpOS.
- 64KB is the minimum and the default stack size.

### NewProc

- When PSEUDO_PROCESS is already set at the start, `CreateTaskPPC` was first and
  the pseudo task is already filled in.
- At `.EndProc` r29 is the pseudo task. When it is no longer in the list,
  `DeleteTaskPPC` is about to remove this process, so the process waits.

### DeleteTaskPPC

- Address 0 means the calling task.
- A task that is not in the list has already ended and is left alone.
- PSEUDO_PROCESS is 0 when `CreateTaskPPC` is still busy with the task.
- PSEUDO_PARAMS is 0 when the task was not made by `CreateTaskPPC`.
- `.DeleteSelf` goes back to the end of `NewProc`. The 32 that is subtracted
  from r13 is 16 bytes for the prolog and 16 for the 4 registers `NewProc` saves.

### FindTaskPPC

With a NULL name it looks for the calling task itself and not for its name,
because names are not unique.

## Other functions (powerlib.s)

- `SPrintF` and `SPrintF68K`: the text is printed through `StringFormat`, because
  the text itself may contain a %.
- `AllocXMsg68K`: the length is header plus body, rounded up to 32.
- `WaitTime`: tv_micro must be below 1000000.
- `RawDoFmtPPC`: PutChProc returns the new PutChData, which is passed on to the
  next call.
