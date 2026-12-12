# Milestones (draft)

Status: draft, 2026-11-05. The deadline is **15 December 2026, 14:00 ET**. The hours
available per week are not fixed yet, so these dates are targets to review each week,
not promises. Risks are in [risks.md](risks.md); the items most likely to stop the
project come first.

The dates below are superseded by the temporary [three-week plan](three_week_plan.md) (2026-11-20); the scope stays.

| By | What is done | How we know |
|---|---|---|
| 8 November | Parts ordered, including the display panel. QNX boots on the Pi 4 with the serial console. The item definition is written and the HARA drafted for the first scenarios: no code is needed for this and it runs in parallel with the bench spikes | R1, R4 (panel choice) checked; order list closed; first HARA rows reviewed |
| 15 November | The hypervisor with a Linux guest runs. The shared region is read from the guest. The gateway ESP32 talks to the Pi over USB. On the bench, the ESP32 reads the Pico over I2C with two distance sensors, and a status display on the Pico shows a state word | R2, R3, R5, R14 checked; R8 started |
| 22 November | The message format is specified. The safety core receives and checks frames. The truck drives through the abstraction. A basic cluster window shows the state | R6, R10 checked. Music decided (R12) |
| 29 November | The auditor logs what it sees. The standalone injector sends faults. The vehicle firmware has the fault hooks and the injection log | R9 checked. The test catalogue exists |
| 6 December | Chaos runs on the track. Logs joined. Failing scenarios saved and replayed. The HARA and FMEA scenarios filled in | R11 checked. The failure analysis rows link to tests |
| 8 to 12 December | Footage and edit. **Freeze on 13 December** (moved from the 12th on 2026-12-12) | Every claim in the video can be shown from the repository |
| 13 to 15 December | Buffer. The repositories made public, with the licence visible, and the submission filled in before the deadline | A clean clone builds and runs from the instructions |

Not in the plan: a simulator, a standards-based middleware bridge, a test farm. They are
listed as future work in the README.
