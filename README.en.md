# Software Redundancy

**Real-Time Software Project** — Department of Telematics · Prof. Paulo Régis
Graded Lab Project — *Software redundancy*

🌐 **Language:** [Português](README.md) · **English**

A concurrent C program that achieves reliability through **software redundancy**: three threads (`TA`, `TB`, `TC`) run periodic functions and back each other up. A thread failure is detected by a **reasonableness test** on the values exchanged over channels, and the system reconfigures itself automatically so that all functions keep running — tolerating the failure of **up to two** threads.

---

## 1. Specification

Each thread has one **active function** that runs periodically and holds its peers' functions as **inactive**, enabled only on failure:

| Thread | Active function | Correct return | Reasonableness window on receipt |
|:------:|:---------------:|:--------------:|:--------------------------------:|
| `TA`   | `fa()`          | `5`            | value received from `TA` ∈ **[5, 10]**   |
| `TB`   | `fb()`          | `50`           | value received from `TB` ∈ **[50, 100]** |
| `TC`   | `fc()`          | `100`          | value received from `TC` ∈ **[50, 100]** |

Implemented rules (from the assignment):

1. **Expected values and windows** — see table above.
2. **Failover coverage** — if `TA` fails, `TB` starts running `fa()` and `fb()`; if `TB` fails, `TC` runs `fb()` and `fc()`; if `TC` fails, `TA` runs `fa()` and `fc()`.
3. **Up to two threads may fail** — the remaining thread runs **all** functions (`fa`, `fb`, `fc`) periodically.
4. **Channel communication** — `send_message`/`receive_message` (equivalent to `send_mess_async`/`receive_mess`).
5. **Clockwise order** — with everyone healthy, communication follows `TA → TB → TC → TA → …`.
6. **Failure isolation** — a thread detected as failed neither sends nor receives messages.
7. **Single notification** — the detector warns its successor **exactly once** with the error code **`-5`**.
8. **Start** — the first send over a channel comes from `TA`.

---

## 2. Architecture

```
main.c        Creates the 6 channels and 3 threads; registers state and joins.
thread.c/.h   Worker logic: token ring, detection, reconfiguration, function inheritance.
channels.c/.h Directional channel (1-slot rendezvous) with mutex + condition variable.
functions.c/.h Active functions fa()/fb()/fc().
validation.c/.h Reasonableness test reasonable(sender_id, value).
Makefile      Build and run.
```

### Channels (block diagram)

There are **six directional channels**, one per arrow in the diagram. Naming is `<source><destination>`:

```
   Clockwise ring (normal):   AB, BC, CA
   Reverse channels (failure): BA, CB, AC
```

Internally the channels live in a matrix `CH[source][destination]` with indices `A=0, B=1, C=2`.

### Execution model (single token)

To honor clockwise order (Rule 5) and the `TA`-initiated start (Rule 8) **without deadlock**, the system uses a **single token** circulating around the ring:

- `TA` injects the first token (sends `fa()` to `TB`).
- From then on, **every** thread does: `receive → test → forward`.
- Since there is always exactly one token in flight, the classic ring deadlock cannot happen.

Each thread **always sends the result of its own function** (its *identity function*: `TA`→`fa`, `TB`→`fb`, `TC`→`fc`). The receiver validates against the **sender's** window (`reasonable(sender_id, value)`), which keeps the test correct even after the ring reconfigures.

### Function inheritance

Each function has an "owner": the first **alive** thread found clockwise from its home (`owner_of`). So when a thread dies, its alive successor takes over the function immediately and the set `{fa, fb, fc}` keeps running in full. If only **one** thread remains, it owns all three (Rule 3).

---

## 3. State machine

| State | Trigger | Behavior |
|:------|:--------|:---------|
| `[INIT]` | start | `TA` sends the first value over `Canal AB` (Rule 8). |
| **Clockwise ring** | all alive | Token circulates `TA→TB→TC→TA`; each runs its function and forwards the result. |
| `[FAULT INJECTED]` | simulated fault | The faulty thread sends an out-of-range value and stops (simulated crash). |
| `[FAILURE DETECTED]` | unreasonable value | The successor detects it, isolates the failure (Rule 6), **inherits** the function (Rule 2) and notifies the next thread with `-5` (Rule 7). |
| `[RECONFIGURE]` | receipt of `-5` | The thread learns who failed and starts communicating **both ways** with the survivor. |
| `[SOLE SURVIVOR]` | 2 failures | The single remaining thread runs `fa`, `fb` and `fc` periodically, with no communication (Rules 3 and 6). |

---

## 4. Error detection

Detection relies on the **reasonableness test** of values received per channel:

```c
int reasonable(char sender_id, int value)
{
    switch (sender_id)
    {
        case 'A': return (value >= 5  && value <= 10);   /* fa() */
        case 'B': return (value >= 50 && value <= 100);  /* fb() */
        case 'C': return (value >= 50 && value <= 100);  /* fc() */
        default:  return 0;
    }
}
```

The test is keyed by the **sender** (not the receiver): after reconfiguration a thread receives from a different predecessor, and the correct window follows whoever produced the value.

---

## 5. Simulated failure (configurable)

Since the functions always return correct values, the failure is **injected** for demonstration. The constants live at the top of `thread.c`:

```c
#define PERIOD_US   250000   /* interval between periodic executions (µs) */
#define FAULTY_ID   'B'      /* which thread fails                         */
#define FAULT_AFTER 4        /* fail on the thread's N-th send             */
#define FAULT_VALUE 999      /* out-of-range value -> detectable           */
```

By default `TB` sends `999` (outside `[50,100]`) on its 4th send and stops — exactly the scenario in the assignment diagram. To demonstrate the `[SOLE SURVIVOR]` state (Rule 3), induce a second failure (e.g., adjust the injection logic to also bring down `TC` after reconfiguration).

---

## 6. Sample output

Real excerpt of a run (normal → failure → reconfiguration):

```
[INIT]  TA sends 5 to TB via Canal AB   (initiates the ring, Rule 8)
   [exec] TA runs fa() -> 5
   [exec] TB runs fb() -> 50
   [exec] TC runs fc() -> 100
TB receives 5 from TA via Canal AB
TB sends 50 to TC via Canal BC
TC receives 50 from TB via Canal BC
TC sends 100 to TA via Canal CA
TA receives 100 from TC via Canal CA
...
** [FAULT INJECTED] TB sends WRONG value 999 to TC via Canal BC, then stops **
TC receives 999 from TB via Canal BC
[FAILURE DETECTED] TC finds value 999 from TB unreasonable -> TB failed
   TC inherits TB's function (will run it from now on)
   TC notifies TA with -5 via Canal CA (single failure notice, Rule 7)
   [exec] TC runs fb() -> 50
   [exec] TC runs fc() -> 100
TA receives -5 from TC via Canal CA
[RECONFIGURE] TA got -5 -> learns TB failed; now communicates both ways with TC
TA sends 5 to TC via Canal AC
TC receives 5 from TA via Canal AC
TC sends 100 to TA via Canal CA
TA receives 100 from TC via Canal CA
...
```

> The program is a real-time service: it runs **indefinitely**. Stop it with **Ctrl+C**.

---

## 7. How to run (per environment)

The project uses only the C standard library and **POSIX threads** (`pthread`).

### Prerequisites

- A C compiler (`gcc` or `clang`)
- `make` (optional, but recommended)
- POSIX threads support (Linux/macOS have it; for Windows see below)

### Linux

```bash
# With the Makefile:
make            # build
make run        # build and run
make clean      # remove the binary

# Or manually:
cc -Wall -Wextra -pthread main.c thread.c channels.c functions.c validation.c -o redundancy
./redundancy
```

If `gcc` is missing (Debian/Ubuntu):

```bash
sudo apt update && sudo apt install -y build-essential
```

### macOS

`clang` ships with the *Command Line Tools*. The command is identical to Linux:

```bash
xcode-select --install      # if you don't have the compiler yet
make run
# or:
cc -Wall -Wextra -pthread main.c thread.c channels.c functions.c validation.c -o redundancy
./redundancy
```

### Windows

The code depends on `pthread`, which is not native to Windows. Two options:

**Option A — WSL (recommended).** Install the *Windows Subsystem for Linux* and follow the **Linux** steps:

```powershell
wsl --install        # PowerShell as administrator; reboot if prompted
```

```bash
# inside WSL:
sudo apt update && sudo apt install -y build-essential
make run
```

**Option B — MSYS2 / MinGW-w64.** Install MSYS2 (https://www.msys2.org), open the *MSYS2 MinGW 64-bit* terminal and:

```bash
pacman -S --needed mingw-w64-x86_64-gcc make
mingw32-make run
# or compiling by hand:
gcc -Wall -Wextra -pthread main.c thread.c channels.c functions.c validation.c -o redundancy.exe
./redundancy.exe
```

### Stopping

Since the system runs continuously, end it with **Ctrl+C** in the terminal.

---

## 8. File layout

```
.
├── main.c            Initialization (channels, threads) and join
├── thread.c / .h     Worker: token ring, detection, reconfiguration, inheritance
├── channels.c / .h   Directional channel (mutex + condition)
├── functions.c / .h  fa() / fb() / fc()
├── validation.c / .h Reasonableness test
├── Makefile          Build (make / make run / make clean)
└── README.en.md      This file (EN) · README.md (PT)
```
