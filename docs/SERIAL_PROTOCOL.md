# Serial Protocol

Applies to both MCUs (MCU A / MCU B). Each MCU controls its own 4 local
pumps, addressed as `P1`-`P4`. These are **local, per-MCU numbers only** -
the global chemical-to-pump mapping (which physical pump is `stock_1`,
`acid_1`, `base`, etc.) is decided later, on the Python/host side. That
mapping is not verified yet and is out of scope for this firmware.

## Connection

- Baud rate: **115200**, 8N1.
- Line-based: commands and responses are terminated by `\n` or `\r`.
- On boot/reset, the MCU prints `BOOT READY` once, followed by informational
  `Pn DRV_STATUS 0x...` lines (one per pump). **These are not responses to
  any command** - a host should either drain them before sending the first
  real command, or treat `BOOT READY` as a signal that the MCU just
  reset. Send `PING` afterwards to confirm the link is actually up.
- Any line the MCU emits that does not start with `OK`, `ERR`, `DONE`, or
  a `Pn RUNNING ...` progress line is purely informational/diagnostic and
  should be ignored by a strict client.

## Commands

| Command | Effect |
|---|---|
| `PING` | Connection test. |
| `STATUS` | Return busy/idle state of all 4 local pumps. |
| `DOSE Pn <ml>` | Start dosing `<ml>` millilitres on local pump `n`. |
| `STOP Pn` | Stop local pump `n` immediately. |
| `STOPALL` | Stop all local pumps immediately, unconditionally. |

Command names are case-insensitive (`dose p1 5.0` works); responses are
always uppercase. Pump tokens are `P1`.`P4` (case-insensitive `P`).

## Responses

```
OK READY                                        <- PING
OK STATUS P1=IDLE P2=IDLE P3=IDLE P4=IDLE        <- STATUS
OK START P1 5.000                                <- DOSE accepted, pump started
P1 RUNNING 3.120 ml remaining                    <- progress, ~1x/second while running
DONE P1 5.000                                    <- dose finished normally
ERR P1 BUSY                                      <- DOSE/STOP while pump already busy
ERR P1 LIMIT_EXCEEDED                            <- ml <= 0, ml > MAX_SINGLE_DOSE_ML, or non-numeric
ERR P1 TIMEOUT                                   <- pump exceeded MAX_RUNTIME_MS, forcibly stopped
ERR P1 INVALID_PUMP                              <- pump token out of range or malformed
ERR INVALID_COMMAND                              <- unknown command or malformed arguments
OK STOP P1                                       <- STOP accepted (idempotent, even if already idle)
OK STOPALL                                       <- STOPALL accepted
```

`ERR Pn INVALID_PUMP` echoes back the exact pump token that was sent (e.g.
`ERR P9 INVALID_PUMP` for a real MCU with only 4 pumps), not a fabricated
pump number - there is no valid index to report in that case.

## Limits

- `MAX_SINGLE_DOSE_ML = 50.0` - any `DOSE` above this is rejected with
  `LIMIT_EXCEEDED`. Provisional value, to be re-validated during real
  water-only operation.
- `MAX_RUNTIME_MS = 30000` - a pump running longer than this without
  finishing its move is forcibly stopped (`ERR Pn TIMEOUT`). Provisional
  value, same caveat.
- Doses `<= 0` ml, or non-numeric amounts, are rejected (`LIMIT_EXCEEDED`).

## Safety behavior

- All 4 driver EN pins default to **disabled** on boot/reset
  (`DRIVER_DISABLE_LEVEL`, active-high on this wiring - `LOW` enables,
  `HIGH` disables, see `DRIVER_ENABLE_LEVEL`/`DRIVER_DISABLE_LEVEL` in
  `src/main.cpp`).
- A pump's driver is enabled only for the duration of an active `DOSE`.
- The driver is disabled again whenever a pump reaches `DONE`, is
  explicitly `STOP`ped, is caught by `STOPALL`, or hits its `TIMEOUT`.
- `STOPALL` is read and processed on every `loop()` iteration regardless of
  what any pump is doing - the firmware never blocks on a long `delay()`
  while dosing, so `STOPALL` takes effect within one loop iteration
  (sub-millisecond in practice).
- Stopping (via `STOP`/`STOPALL`/`TIMEOUT`) is an immediate hard stop
  (`moveTo(currentPosition())`), not a decelerate-to-stop ramp.

## Parallel operation

Pumps are independent - nothing stops two or more `DOSE` commands for
different pumps from running at the same time (no global busy lock). This
is intentional and unchanged from the original firmware design. A single
pump rejects a second `DOSE` while it is already busy (`ERR Pn BUSY`).

## Example session

```
> PING
< OK READY
> STATUS
< OK STATUS P1=IDLE P2=IDLE P3=IDLE P4=IDLE
> DOSE P1 5.0
< OK START P1 5.000
< P1 RUNNING 3.120 ml remaining
< DONE P1 5.000
> DOSE P2 999
< ERR P2 LIMIT_EXCEEDED
> DOSE P1 5.0
< OK START P1 5.000
> STOP P1
< OK STOP P1
> STOPALL
< OK STOPALL
> DOSE P9 5.0
< ERR P9 INVALID_PUMP
```
