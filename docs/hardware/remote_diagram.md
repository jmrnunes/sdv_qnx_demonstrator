# Remote control diagram

Status: draft, 2026-11-04; joystick updated 2026-12-02. The remote is an ESP32 with an ADS1115 that reads three
potentiometers and a steering trim potentiometer, an analog joystick used as a digital one,
and a recentre button. Cruise control is not on the remote: it is proposed on the infotainment
([cruise_control.md](../architecture/cruise_control.md), 2026-12-05). The ESP32
pin plan is in [remote_pinout.md](remote_pinout.md). It is powered from a slim power bank through the dev
board's USB port, and the board's own regulator makes the 3.3 V. The battery level is
not monitored. To program the ESP32 over its USB port, unplug the power bank first.
A power bank that switches itself off at a low load would cut the remote, so the
bank is tested with the remote running. See section 6 of the [README](../../README.md) and the
[shopping list](shopping_list.md).

```
                              REMOTE CONTROL
  ┌───────────┐  ┌────────────┐  ┌────────────┐  ┌────────────┐
  │ JOYSTICK  │  │ THROTTLE / │  │  STEERING  │  │    PRND    │
  │ up/down:  │  │   BRAKE    │  │   WHEEL    │  │   LEVER    │
  │  blinkers │  │  (trigger) │  │            │  │            │
  │ fwd: low  │  │            │  │            │  │            │
  │ back: high│  │            │  │            │  │            │
  │ press:    │  │            │  │            │  │            │
  │  horn     │  │ potentio-  │  │ potentio-  │  │ potentio-  │
  │ (2 axes + │  │ meter      │  │ meter      │  │ meter      │
  └─────┬─────┘  └─────┬──────┘  └─────┬──────┘  └─────┬──────┘
        │ 2 analog,    │ analog        │ analog        │ analog
        │ 1 digital    ▼               ▼               ▼
        │        ┌────────────────────────────────────────────┐   ┌──────────┐
        │        │       ADS1115: steer, thr/brk, PRND, trim  │◄──│ TRIM pot │
        │        └─────────────────────┬──────────────────────┘   └──────────┘
        │                              │ I2C
        ▼                              ▼
  ┌───────────────────────────────────────────────────────────┐   ┌──────────┐
  │                   ESP32 (remote control)                  │◄──│ RECENTRE │
  │                                                           │   │ button   │
  └────────────────────────────────────┬──────────────────────┘   └──────────┘
                                       │ radio link
                                       ▼
                             to the gateway board
```

The trim potentiometer, an offset for the steering centre, is the fourth analog input
(A3, drawn to the right of the ADS1115). The safety core limits the trim to ±10% of the steering range and shows its value on the
display.
