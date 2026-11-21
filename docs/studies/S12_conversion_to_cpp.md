# S12: the code under `qnx/` converted from C to C++17 for MISRA C++:2023

Status: **runs on the Pi 4 (2026-11-19), cluster frame rate not distinguishable from the C version; compliance with MISRA C++:2023 is not claimed: no checker with the MISRA C++ rules has been run (only the free general checks of Cppcheck).**
Risk register: none directly; a change of language under the code of S06 to S11, which keeps its behaviour.

## Decision

The author decided (2026-11-19) that what goes in `qnx/` should follow MISRA C or C++, with C++ preferred, because C++ is object oriented, fits the
growth of the project better and C is procedural ("we won't be doing a simple thing"). The Linux guest's part (not safety related, QM) was converted first, then
the programs of the QNX host. The author deals with the MISRA documentation (licensed text, the compliance record); this study records what was done in the code.

## What was found out first

- MISRA C++:2023 (C++17) is sold by MISRA; it is not free. A vendor's reference page lists every rule and directive with its short statement and
  was used to write and review the code (<https://www.mathworks.com/help/bugfinder/misra-cpp-2023-rules-and-directives.html>, read 2026-11-19). It gives titles only, so it is not a substitute for the standard.
- No free tool checks the whole of MISRA C++:2023 (sources disagree on what open-source Cppcheck covers). **No MISRA C++ checker was run** (see "Cppcheck" below for what was). What is enforced instead: the code is built with
  `-std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror` (`-std=gnu++17` for the host programs, because the QNX headers hide `PROT_NOCACHE` and other
  system definitions in the strict mode), which catches many implicit conversions and C-style casts.
- The Linux guest needs a C++ cross compiler (`g++-aarch64-linux-gnu`). The QNX host's C++ library (libc++ 18 of SDP 8.0) is on the Pi's image already; it has no floating-point `std::from_chars`,
  so numbers are read with `ui/common/parse.hpp` (a stream for floating point).

## Structure

```
ui/common/    canvas, font, text buffer, number parsing, util (portable; used by both sides)   + stb_impl.c (the third-party rasteriser, compiled as C on its own)
ui/guest/     the Linux guest: infotainment (shell), music, attitude, placeholders, audio player, shared-memory access, lx_ui.cpp, selftest.cpp
ui/cluster/   the cluster scene (portable), cluster_selftest.cpp
host/         the QNX host: cluster_app, shm_show (viewer), shm_latest, audio_sink, mapped_region, screen_window, screen_touch
tests/        shm_guest, shm_host, touch_probe (the S04 and S06 experiments), converted too
```

Conventions chosen with the conversion (not asked for; to be changed if the author prefers others): namespaces `sdv::ui`, `sdv::guest`, `sdv::cluster`, `sdv::host`; `.hpp` and `.cpp`; types in UpperCamelCase,
functions and variables in lowerCamelCase, constants `kName`, members with a trailing underscore; classes own their resources (RAII); no raw `new` or `delete`, no exceptions, no `printf` or `snprintf`
(rule 30.0.1: streams and `std::to_chars` instead), no `getenv` (options are given on the command line), `override` and `final` where they apply.
The applications of the infotainment implement an interface (`Application`); the shell (`Infotainment`) owns the constant column, the bar and the list of open applications.

## How the conversion was checked

- **The pictures are identical.** The C version's scenes were drawn before the conversion (13 infotainment scenes and the cluster) and compared byte for byte (`cmp`) with the C++ version's: all identical,
  including the scenes that run touch sequences (the text they log has the same values).
- Linux guest, on the Pi: the C++ `lx_ui` runs at 30 fps, draw about 6 ms and copy about 5 to 7 ms (the same as before), `verify` read back 18 frames with 0 mismatches; touch, music and the knob used by the author ("seems ok").
- QNX host, on the Pi: the C++ cluster, viewer and audio sink run. The author used touch and sound after the conversion ("it seems ok").
- The whole `build.sh` was run from the converted tree and produced the host image and the guest images.

## Changes of behaviour made together with the conversion

- Closing an application from the list of open applications now stops it: the music stops (found in use; it was the same in the C version). Going home or back does not stop it.
- `lx_ui`: the `u64` copy option is gone (only `memcpy` has been used since S09); options are `full`, `verify`, `wav=<file>` (later `track=<file>`, S11: a WAV or MP3 file) and `autoplay` instead of environment variables.
- The viewer (`shm_show`) checks that the frame size the guest announces fits the region (and is at most 4096 pixels a side) before it reads the frames; the C version trusted the guest's header.
- The cluster's random data uses a different random generator (the values differ, the behaviour does not).

## Deviations from MISRA C++:2023 known in the code (for the author's compliance record)

| Where | Rule (as listed by the reference page) | Why |
|---|---|---|
| `ui/guest/shared_memory.hpp`, `host/mapped_region.hpp` (`Region::at`, `MappedRegion::at`), `host/shm_show.cpp`, `tests/*.cpp`, `ui/guest/lx_ui.cpp`, `ui/guest/audio_player.cpp` | 8.2.5 `reinterpret_cast` shall not be used | a shared-memory region or a mapped device is only bytes; the structure is laid over it. Isolated in the two classes where it can be, a few other places remain |
| the same classes | 21.6.1 dynamic memory should not be used (`std::vector` and friends, at start-up only, never in the draw loop except the frame copy buffers) | fonts, frame buffers and the track are made once |
| `ui/common/stb_impl.c` | the third-party rasteriser is C, not held to the rules | MIT licensed single header, not modified (`third_party/README.md`) |
| the QNX Screen and POSIX calls (`host/`, `tests/`) | the C interfaces of the platform | no alternative |
| `host/audio_sink.cpp` | `const_cast` to call `posix_spawnp` | its argument vector is not const in the C interface |

## The cluster, C against C++, on the Pi (2026-11-19)

The cluster is the part that matters most for the frame rate (S07), so the C and the C++ versions were run in turn on the Pi, each started by the supervisor in the same way (same priority and CPU),
with the Linux guest and the viewer running and nothing touched. Render time per frame was the same in both (about 2.7 ms); the copy and post time follows Screen.

| Run | Phases | Result |
|---|---|---|
| 1 | C++, C, C++ (4 min each) | C++ 56.4 fps mean (13 of 121 samples at or under 50), C 58.8 (5 of 121), C++ 49.6 (52 of 119) |
| 2 | C, C++, C, C++, C, C++ (3 min each) | per phase: C 60.0, C++ 51.9, C 58.9, C++ 60.0, C 51.8, C++ 57.8; together C 56.9 fps (24 of 273 samples at or under 50), C++ 56.6 (34 of 271) |

The 30 fps dips of S07 (mechanism unknown) show up in phases of both versions, and both versions have phases at a steady 60.0. The two versions are **not distinguishable** in these runs; the variation between
phases of the same version is larger than the difference between the versions. The cause of the dips is still not known and is not touched by the conversion.

## Cppcheck (open source, 2.22.0, built from source on the laptop, 2026-11-19)

- **The general checks** (`--enable=warning,style,performance,portability`, C++17) were run on every C++ file of `qnx/` (the third-party rasteriser and the generated font header excluded).
  17 findings: ten parameters that hide a member function of the same name (renamed), three members without initialiser in a small local structure, two conditions that are always true (the track list is
  longer than its area: now a constant with a `static_assert`), one function that can be static, one assigned value never used. All were fixed; the second run finds nothing, and the pictures are still byte for byte the same.
- **The MISRA addon** of the open-source edition was tried on two files: it only produced `misra-config` messages ("missing configuration, misra checking is incomplete"). It is written for C (MISRA C:2012), needs the licensed rule
  texts, and the maintainers say it does not handle C++ well. It gives no information about MISRA C++:2023. MISRA C++:2023 checking is a feature of the commercial Cppcheck Premium and of other commercial tools.

## Not done, and open

- No MISRA checker was run, and the deviation list above comes from reading the code, not from a tool. The conversion cannot be called compliant until a checker with the licensed rules has been run.
- `tests/shm_guest` (runs in the QNX guest) and the other test programs were compiled and linked into the images, but not run after the conversion. The guest BSP's build file names `libc++.so` where the
  loader looks for `libc++.so.2`: not checked whether the guest finds it.
- The host supervisor (`host/demo.sh`) is a shell script and was not converted. It was changed afterwards to start `io-snd` and `audio_sink` at boot (S11).
