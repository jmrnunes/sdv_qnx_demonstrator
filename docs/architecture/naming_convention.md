# Naming convention for the safety-related code

Status: **decided 2026-11-21 with the author.** Applied to the link frame code (`sdv_common_components/link/`) and the ESP32 firmware
(`esp32/`). The older infotainment and cluster code (`qnx/hypervisor/ui/`) has not been checked against it and is not renamed.

The aim is that a reader of the code, and of the review that follows, can see from a name what a value is and whether it can be trusted.

1. **Units in names.** A time or a physical quantity carries its unit as a suffix: `timestampMs`, `kStatusPeriodMs`, `nowMs`, `speedMmPerS`,
   `distanceMm`. A byte count is `...Size`, a count of things is `...Count`. A helper that works for several units (the dummy vehicle's `triangle`)
   says in its comment which unit its values have.
2. **Unchecked values are marked.** Bytes and values that came from the cable or the radio and have not passed the frame checks (size, length
   field, CRC, version, channel; see [link_frame.md](link_frame.md)) start with `unchecked`: `uncheckedIn`, `uncheckedSize`, `uncheckedByte`,
   `uncheckedBytes`. The marker is dropped where the checks have passed: the `Frame` that `decodeRaw` fills (only on `Ok`) is trusted, its fields
   have plain names. A relay that never checks (the gateway) keeps the marker all the way. The word *raw* is not used for this: in the frame code
   "raw frame" already means the unencoded bytes (`encodeRaw`, `kMaxRawSize`).
3. **The existing style stays.** `camelCase` for functions and variables, `PascalCase` for types and enumerators, `kName` for constants,
   a trailing underscore for private members, lower-case namespaces (`sdv::link`).
