# PORT_AUDIT — etalon audit for the UEFI port

Audit of the `FNAF1-Recomp-proj` repository (read-only) for porting game
logic to C. Everything that affects behavior is recorded here: states,
constants, tables, time and randomness sources, platform calls.

Audit date: 7 December 2026. TZ version: 2.

---

## 1. Main loop

### 1.1. Time model

**There is no wall-clock time in the logic.** Everything is frame-based.

`src/main.cpp:1600`:

```cpp
float accumulator = 0.0f;
const float tickDelta = 1.0f / 60.0f; // logic 60Hz
```

The accumulator gains exactly `1.0f/60.0f` per rendered frame
(`main.cpp:2334-2339`), not per real time. Since `tickDelta` and the
increment are the same float constant, the accumulator returns to exactly
`0.0f`: **exactly one logic tick per frame**, deterministically.

`Sleep(16)` at the end of the frame means the real frame period is longer
than 16 ms, so game time flows slower than wall-clock time (approximately
0.93–0.96 of real). This behavior is reproduced in the port: the loop runs
on real time, but the number of ticks is capped, and the logic gets exactly
as many ticks as it can.

### 1.2. Operation order per frame

Order matters and is reproduced in the port:

| # | Operation |
|---|---|
| 1 | `UpdateInput(gi)` — gamepad poll, edge detect |
| 2 | `g_render.SetLookDir(gi.lookDir)` |
| 3 | `g_render.Tick(1.0f/60.0f)` |
| 4 | **`game.TickDoors(1.0f/60.0f)` — visual door slide, OUTSIDE the accumulator** |
| 5 | `g_audio.Tick()` |
| 6 | `TickFade(state, 1/60)` — can change state |
| 7 | `GAME_STATE_PLAYING` block only: phone call, mixer, random events, Golden Freddy |
| 8 | player input in `PLAYING` |
| 9 | **logic tick: accumulator, `game.Tick()`** |
| 10 | render frame |
| 11 | "end of night / game over" block |
| 12 | `Sleep(16)` |

Key details:

- **during fade-out (`g_fade.phase == 1`) `game.Tick()` is not called
  at all** — all game logic is frozen, frames are still drawn;
- `Game::TickDoors(dt)` is called **once per frame**, not per logic tick:
  door slide advances by 1.875·dt per call;
- the accumulator inner loop runs **no more than one tick per frame**.

### 1.3. Order inside `Game::Tick()`

```cpp
switch (m_state) {
    case GAME_STATE_NIGHT_START:    ProcessNightStart();    break;
    case GAME_STATE_PLAYING:        ProcessPlaying();        break;
    case GAME_STATE_POWER_OUT:      ProcessPowerOut();      break;
    case GAME_STATE_JUMPSCARE:       ProcessJumpscare();     break;
    case GAME_STATE_NIGHT_COMPLETE:  ProcessNightComplete(); break;
    default: break;
}
```

`MENU`, `STATIC`, `DISCLAIMER`, `INTRO_AD`, `CUSTOMIZE` and `GAME_OVER`
logic is **not handled by `Game`** — it is owned by `main.cpp`. This is
important: the 6 AM / Game Over / "creepy start" screens are main-loop
code, not `Game`. In the port they are moved to the shell the same way.

### 1.4. Order inside `Game::ProcessPlaying()`

1. `m_timer.Tick()`; on hour change — `ApplyHourDeltas(newHour)`.
2. If `IsNightComplete()` → `NIGHT_COMPLETE`, `return`.
3. `m_power.Tick(cameraUp, leftDoorSettledClosed, rightDoorSettledClosed,
   leftLightOn, rightLightOn)`; if power is out → `POWER_OUT`
   (doors open via animation, lights off, monitor down), `return`.
   **AI is not updated in this tick.**
4. `m_ai.OnTick(...)` and result parsing:
   - `AI_EVENT_ATTACK` → monitor down, `JUMPSCARE`, `return`;
   - `AI_EVENT_FOXY_AT_DOOR` → monitor down, both lights off;
   - `AI_EVENT_FREDDY_IN_OFFICE` → both lights off;
   - `AI_EVENT_MOVED` for Bonnie/Chica whose room is on screen → feed static
     for 300 ticks;
   - `AI_EVENT_MOVED` for Bonnie/Chica → door light edge (snapshot of previous
     tick).

---

## 2. Game states

| Value | State |
|---|---|
| 0 | `MENU` |
| 1 | `NIGHT_START` — "12 AM" card |
| 2 | `PLAYING` |
| 3 | `POWER_OUT` — power outage, Freddy's music box |
| 4 | `JUMPSCARE` |
| 5 | `NIGHT_COMPLETE` — "6 AM" |
| 6 | `GAME_OVER` |
| 7 | `STATIC` — declared but unused |
| 8 | `DISCLAIMER` — warning at load |
| 9 | `INTRO_AD` — "HELP WANTED" newspaper |
| 10 | `CUSTOMIZE` — night 7 setup |

Transition graph:

```
DISCLAIMER(8) -> MENU(0) -> CUSTOMIZE(10) -> NIGHT_START(1) -> PLAYING(2)
                   |                            |                   |
                   |                            |          power <= 0
                   |                            |                   v
                   |                            |            POWER_OUT(3)
                   |                            |                   | 6 AM
                   |                            |                   v
                   |                            |           NIGHT_COMPLETE(5)
                   |                            |                   |
                   |                            v                   v
                   |                       JUMPSCARE(4) ---> GAME_OVER(6)
                   |                            |                   |
                   +----------------------------+-------------------+
```

`NIGHT_START -> PLAYING` happens after 3.0 s (`m_nightStartTimer`).

---

## 3. Game timer

Constants (`Types.h`):

```cpp
TICK_RATE          = 60.0
HOUR_DURATION_SEC  = 90.0
NIGHT_DURATION_SEC = 535.0
TICK_INTERVAL_SEC  = 1.0 / 60.0
```

**An hour does not last exactly 90 s.** The original's minute counter
resets to 1, not 0, at 90 → the first hour lasts 90 s, all subsequent ones
89 s. Night = `90 + 89*5 = 535` s = **32100 ticks**.

`GameTimer::Update`:

```cpp
m_elapsedSeconds += deltaTimeSec;
m_tickCounter++;
static const i64 kHourEdges[7] = { 0, 5400, 10740, 16080, 21420, 26760, 32100 };
i32 newHour = 0;
while (newHour < 6 && m_tickCounter >= kHourEdges[newHour + 1]) ++newHour;
```

| Hour | Boundary (tick) | Boundary (s) | Hour duration |
|---|---|---|---|
| 12 AM | 0 | 0.0 | 90.0 s |
| 1 AM | 5400 | 90.0 | 89.0 s |
| 2 AM | 10740 | 179.0 | 89.0 s |
| 3 AM | 16080 | 268.0 | 89.0 s |
| 4 AM | 21420 | 357.0 | 89.0 s |
| 5 AM | 26760 | 446.0 | 89.0 s |
| 6 AM | 32100 | 535.0 | — night end |

Night ends when `m_currentHour >= 6`. Checked **twice per tick**: in
`ProcessPlaying` (before power drain and before AI) and in
`ProcessPowerOut` (6 AM saves even in total darkness).

---

## 4. Animatronic AI

### 4.1. Generator

`AnimatronicAI::m_rngState` — LCG `state = state*1664525 + 1013904223`.
Reset to **12345** in `AnimatronicAI::Reset()`, i.e. at the start of each
night. `SeedRNG()` exists but is **never called**.

### 4.2. Generator consumption order

Order is part of the behavior:

| # | Location | Call | Condition |
|---|---|---|---|
| 1 | Foxy cooldown | `RandomRange(0, 999)` | monitor up and counter ≥ 6 (every 0.1 s) |
| 2 | Bonnie opportunity | `RandomRange(1, 20)` | accumulator ≥ 4.97 s, AI ∈ [1,19] |
| 3 | Chica opportunity | `RandomRange(1, 20)` | accumulator ≥ 4.98 s, AI ∈ [1,19] |
| 4 | Freddy opportunity | `RandomRange(1, 20)` | accumulator ≥ 3.02 s, monitor down, AI ∈ [1,19] |
| 5 | Foxy opportunity | `RandomRange(1, 20)` | accumulator ≥ 5.01 s, stage < 3, cooldown == 0, not watching cove, AI ∈ [1,19] |
| 6 | MoveBonnie | `RandomRange(1, 2)` | channel == 1 and not at door |
| 7 | MoveChica | `RandomRange(1, 2)` | channel == 2 and not at door |
| 8 | UpdateFreddy | `RandomRange(0, 3)` | Freddy in door zone, Foxy < 5, monitor down, right door open, 60 ticks accumulated |
| 9 | UpdateFoxy | `RandomRange(0, 1)` | Foxy at left door, left door closed (bang) |

**Do not consume the generator:** AI roll at `aiLevel <= 0` and at
`aiLevel >= 20`; MoveBonnie/MoveChica in "at door" state; UpdateFreddy
outside the door zone.

### 4.3. Movement opportunity intervals

Each animatronic has its **own** interval. The accumulator keeps the remainder:

| Animatronic | Seconds | Ticks @60 |
|---|---|---|
| Bonnie | 4.97 | 298.2 |
| Chica | 4.98 | 298.8 |
| Freddy | 3.02 | 181.2 |
| Foxy | 5.01 | 300.6 |

### 4.4. AI roll

```cpp
bool AnimatronicAI::CheckAIRoll(i32 aiLevel) {
    if (aiLevel <= 0) return false;      // no generator consumption
    if (aiLevel >= 20) return true;       // AI 20 = always, WITHOUT consumption
    i32 roll = RandomRange(1, 20);
    return roll <= aiLevel;
}
```

Probability = `aiLevel / 20` for 1..19. Value 20 does not shift the stream.

### 4.5. Bonnie graph

Plate — shared channel `move who? == 1`.

Door checks **settled** state: if `0 < amount < 1`, the check is deferred,
the channel stays busy. Door fully open → office (kill), fully closed →
retreat to `1B Dining`.

| Room | choice == 1 | choice == 2 |
|---|---|---|
| 1A Show Stage | 5 Backstage | 1B Dining |
| 5 Backstage | 1B Dining | 2A West Hall |
| 1B Dining | 5 Backstage | 2A West Hall |
| 2A West Hall | 3 Closet | 2B WHall Corner |
| 2B WHall Corner | 3 Closet | 11 Left Door |
| 3 Closet | 11 Left Door | 2A West Hall |

### 4.6. Chica graph

Plate — channel `move who? == 2`.

| Room | choice == 1 | choice == 2 |
|---|---|---|
| 1A Show Stage | 1B Dining (only exit) | — |
| 1B Dining | 7 Restrooms | 6 Kitchen |
| 6 Kitchen | 7 Restrooms | 4A East Hall |
| 7 Restrooms | 6 Kitchen | 4A East Hall |
| 4A East Hall | 1B Dining | 4B EHall Corner |
| 4B EHall Corner | 4A East Hall | 12 Right Door |

**Important:** when exiting 1A, Chica **still** calls `RandomRange(1, 2)` —
the value is consumed and ignored. This shifts the generator stream.

Right door — same settled rule: fully open → kill, fully closed → retreat to
4A.

### 4.7. Freddy

Path of 7 elements:

```
1A -> 1B -> 7 Restrooms -> 6 Kitchen -> 4A -> 4B -> 12 Right Door
```

Block order in `UpdateFreddy` **matters**:

1. **Door zone** (if `m_freddyAtDoorZone`): 25 % per second at
   monitor down and right door open; at `m_foxyStage >= 5` Freddy does not
   jump. `return`.
2. **4B decision** (if room == 4B and `m_freddyGo` was already true):
   - monitor up and camera != 4B → right door open: step into door zone +
     `AI_EVENT_FREDDY_IN_OFFICE`; door closed and camera != 4A: retreat to 4A;
   - otherwise Freddy stands. `return`.
3. **Delay counter** (`m_freddyPending`): grows every tick; if looking at
   Freddy's room camera — resets to 0. When
   `ticks >= 1000 - AI*100` and monitor down → `m_freddyGo = true`.
4. **Path step**: index increases, room changes. Step 1A → 1B is blocked
   while someone is on stage; step 4A → 4B is blocked by right light on.

Since the 4B decision block comes **before** the delay counter, it sees only
the "go" that was already set at the start of the tick. Therefore at monitor
down Freddy calmly leaves 4B via a normal path step.

### 4.8. Foxy

Six stages: 0 behind curtain, 1 peeking, 2 gone, 3 lurking, 4 running,
5 at door.

- **Stage growth:** every 5.01 s, at stage < 3, cooldown == 0, and not
  watching the cove.
- **Tablet cooldown:** while monitor is up, updates every 6 ticks
  (0.1 s) to `50 + RandomRange(0, 999)`; otherwise decreases by 1 per tick.
  This is the "cameras hold Foxy" rule.
- **Sprint 3 → 4:** viewing **CAM 2A** (West Hall), not the cove.
- **Stage 3 ambush:** `m_foxyLurkTimer > 1500` (strictly `>`, i.e. on tick
  1501, 25.0167 s) → immediately stage 5, skipping 4.
- **Stage 4 sprint:** `m_foxyRunTimer > 100` (101 ticks, 1.6833 s) → stage 5.
- **At left door:** while monitor is up, Foxy waits. Door open → kill.
  Door closed → bang: drain `10 + 50*n` tenths of a percent, stage resets
  to 0 or 1, Foxy returns to the cove.

### 4.9. Golden Freddy

Implemented **outside** the AI layer, in `main.cpp`. `ANIM_COUNT` (4) —
sentinel: roll once per second `rand() % 100000 == 0` → poster on CAM 2B →
when viewed moves to office → 5 seconds without raising monitor → kill.

---

## 5. Power

Power is stored in **tenths of a percent**, range 0..999, start 999 (99.9 %).

```cpp
i32 usage = 1;
if (cameraUp)        usage++;
if (leftDoorClosed)  usage++;
if (rightDoorClosed) usage++;
if (leftLightOn)     usage++;
if (rightLightOn)    usage++;
```

**No cap**: range 1..6, not 1..5. The comment in `PowerSystem.h` is
outdated — trust the code.

Drain:

```cpp
m_tick++;
if (m_tick % 60 == 0) m_powerTenths -= m_usageLevel;  // once per second
if (m_extraTicks > 0) { ... m_powerTenths -= 1; }      // extra drain
if (m_powerTenths <= 0) { m_powerTenths = 0; m_powerOut = true; return true; }
```

Extra drain by night: night 1 — none, night 2 — every 6 s, night 3 — every
5 s, night 4 — every 4 s, nights 5–7 — every 3 s.

**What is tariffed:** doors — only when the slide has **completed**
(`IsDoorSettledClosed`); lights and monitor — immediately.

Foxy bang: `10 + 50 * bangCount` tenths, i.e. 1 %, 6 %, 11 %, 16 %.

### 5.1. Power-out phases

| Phase | What | Duration | Transition |
|---|---|---|---|
| 0 | dark office | 5 s (20 %) or forced 20 s | → 1, music box |
| 1 | music box + face flicker (25 % / 0.5 s) | 5 s (20 %) or forced 20 s | → 2, footsteps |
| 2 | Freddy footsteps | 1.5 s | → `JUMPSCARE` with `ANIM_FREDDY_DARK` |

Hours keep running during power outage; 6 AM saves in any phase.

---

## 6. Doors, lights, cameras

### 6.1. Doors

`DOOR_SLIDE_SEC = 16.0f / 30.0f` (0.5333 s). Per slide call, position
changes by `dt / DOOR_SLIDE_SEC`.

- `ToggleDoor` during animation is **ignored** (dead zone).
- `IsDoorClosed` — logical flag.
- `IsDoorSettledClosed` — flag and "slide completed"; this is what is
  tariffed.
- `GetDoorAmount` — visual position 0..1; AI uses it to decide if the door
  is settled.

### 6.2. Lights

- `ToggleLight` is **mutually exclusive**: turning one on turns the other
  off.
- `SetLight` — direct setting **without** mutual exclusion; the game uses it
  when turning lights off.

Who turns lights off: monitor raise (both), power outage (both), Foxy at
stage 5 (both), Freddy in office (both), edge "Bonnie/Chica entered or left
door zone" (corresponding side).

### 6.3. Cameras

- `ToggleMonitor()` on raise selects `CAM_1A` by default.
- `SetMonitorUp(true)` **does not select** a default camera — the monitor can
  be raised with `CAM_OFF`. The difference is observable.
- `SwitchCamera` raises the monitor if it was down.

### 6.4. Feed static

`m_feedStaticTicks = 300` (5 s) when Bonnie or Chica moved, monitor is up,
the new room is not a door, and the camera is looking exactly at it. The
counter decreases **at the start** of the AI block.

### 6.5. Rooms

15 rooms, 14 counted (`GetRoomCount()` returns 14). The table of 26
connections is **not used by AI** — animatronics have their own hardcoded
graphs.

---

## 7. Night configuration

Starting levels, order `[Freddy, Bonnie, Chica, Foxy]`:

| Night | Freddy | Bonnie | Chica | Foxy | Special |
|---|---|---|---|---|---|
| 1 | 0 | 0 | 0 | 0 | |
| 2 | 0 | 3 | 1 | 1 | |
| 3 | 1 | 0 | 5 | 2 | |
| 4 | 1 | 2 | 4 | 6 | Freddy = 1 + Random(2) |
| 5 | 3 | 5 | 7 | 5 | |
| 6 | 4 | 10 | 12 | 6 | **not 20/20/20/20** |
| 7 | 20 | 20 | 20 | 20 | custom |

Hourly deltas:

| Hour | Freddy | Bonnie | Chica | Foxy |
|---|---|---|---|---|
| 2 AM | — | +1 | — | — |
| 3 AM | — | +1 | +1 | +1 |
| 4 AM | — | +1 | +1 | +1 |

Freddy's level **never** grows. Deltas are applied for all missed hours
(compensation), levels are clamped to [0, 20].

---

## 8. Randomness

Three independent sources:

| # | Source | Seed | Reset | Used in |
|---|---|---|---|---|
| 1 | `AnimatronicAI::m_rngState` | 12345 | yes, every night | all AI logic |
| 2 | `Game::m_simpleRNG` | 42 | **no**, survives nights | Freddy night 4; power outage |
| 3 | `rand()` (CRT) | not set | — | only `main.cpp` and `GameRender.cpp` |

**There is no `srand` in the project.** `rand()` is used only in the
presentation layer, but it is **platform-dependent** (glibc and MSVC give
different sequences), so in the port it is replaced with an explicit LCG
with separate state.

The second generator (`m_simpleRNG`) is not reset between nights —
therefore Freddy on night 4 is deterministic by process night number: the
first call gives `42*1664525+1013904223 = 1083814373`,
`1083814373 % 2 = 1`, so Freddy = 2 on the first call.

In the C port the generator state is `uint32_t`, not signed `int`: in C++
signed `int` multiplication overflows (undefined behavior), in C the
computation is defined and gives the same sequence.

---

## 9. Platform calls

Logic (`Game`, `AnimatronicAI`, `PowerSystem`, `DoorSystem`,
`CameraSystem`, `GameTimer`, `Room`, `NightConfig`, `MenuSystem`) **does
not call** `rand()`, `srand`, `Sleep`, XInput, or D3D.

The only platform dependency in logic is `SystemDate()` from
`SystemDate.h`, which determines whether the office is dressed for
Halloween (October 31). UEFI has no portable clock, so this flag is
disabled in the port; the owner can enable it.

All other platform calls live in the etalon main loop: input, render,
sound, saves, transitions.

---

## 10. Traps found during porting

1. **No wall-clock time.** Everything is frame-based; `Sleep(16)` makes
   game time slower than real time.
2. **Exactly one logic tick per frame** — `tickDelta` and the accumulator
   increment must be the same constant.
3. **`Game::TickDoors(dt)` — once per frame**, not per logic tick.
4. **6 AM / Game Over / Disclaimer / Intro AD / Customize screens are not
   `Game`** — they are the main loop.
5. **Fade-out freezes logic.**
6. **On the 6 AM screen there are two five-second timers**: the integer
   frame counter in the shell beats the f32 accumulator in `Game` by one
   frame. In the port the 6 AM screen also lives in the shell.
7. **Usage level is 1..6, not 1..5.**
8. **Doors are tariffed by settled state.**
9. **`SetCameraUp(true)` does not set the default camera**, `ToggleMonitor()`
   does.
10. **`ToggleLight` is mutually exclusive**, `SetLight` is not.
11. **AI roll at `aiLevel == 20` does not consume the generator.**
12. **Chica on 1A consumes `RandomRange(1, 2)` pointlessly.**
13. **`m_simpleRNG` is not reset between nights.**
14. **`ANIM_COUNT = 4` — sentinel**, and `m_animatronics[ANIM_COUNT]` is a
    4-element array; `ANIM_FREDDY_DARK = 5` is **not an index**.
15. **Block order in `UpdateFreddy`**: door zone → 4B decision → delay
    counter → path step. Swapping "delay counter before 4B decision"
    incorrectly blocks Freddy on 4B.
16. **`RegisterAttack` moves the animatronic to `ROOM_OFFICE`** — visible in
    the trace.

---

## 11. What golden tests cover

`tests/run_tests.py` compares etalon and port traces line by line for all
seven nights and twenty seeds, 32100 ticks per night.

The trace contains: state, hour, power, each animatronic's room, AI levels,
door and light state, monitor and camera position, Foxy stage, feed static
counter, and tick event.

Result: **all 140 traces out of 140 match**.
