# mainware firmware: what changed 1.09.03 (ES3) → 2.1.4 (ES4)

A diff of the OEM images `mainware_1.09.03.bin` (S3/X3) and `mainware_2.1.4.bin`
(S4), both STM32F413VGT6 applications at `0x08020000`.

> **Headline:** 2.1.4 is **the 1.09.03 code base ported to S4 hardware**, built
> eight days later. It adds a new LiPo charger and fuel gauge, I²C lamp drivers and
> a real hardware ship mode. The S4 has no eShifter and no LED display; their code
> is **still in the image**, switched off by the model byte at `+0x145`.

Addresses are 2.1.4 runtime addresses unless marked *(ES3)*. Statements marked
**[inferred]** are interpretation, not something the code states outright.

## Image header

| Field (file offset) | 1.09.03 | 2.1.4 |
| --- | --- | --- |
| `+0x04` version | `0x010903F4` | `0x020104F4` |
| `+0x08` crc32 | `0x76C1AB9D` | `0xD2F0C400` |
| `+0x0C` image size | `0x0002FCC8` (195 784) | `0x00031604` (202 244, **+6 460**) |
| `+0x10` build date | `Jun  7 2023 07:21:48` | `Jun 15 2023 07:31:39` |
| `+0x204` reset vector | `0x0803F3A5` | `0x0804020D` |

SHA-256:
- 1.09.03 `c6fc600f0bd30269c0e87813fbd9f0a12a99e6d2b4510bdccf96fab584aa5dcc`
- 2.1.4 `b01338edce7dae5000026114d3f7acf2115f142564981b12841b5ddf9033a406`

585 of the 645 functions auto-analysis finds in 1.09.03 are identical in 2.1.4 once
addresses are masked. The main state machine is only partly recovered as functions,
so it was compared with a linear disassembly as well.

## Model configuration

- The first boot after a version change writes `+0x145 = 0x01` (`0x0803F56A`): ES4,
  no eShifter, no display. 1.09.03 writes `0x06`: ES3, both fitted.
- **Cross-flash hazard:** 2.1.4 on an S3 therefore disables its shifter and display
  until the console command `model 3` restores `0x06`.
- The boot banner derives the model from the version word: major 2 prints `ES4`.
- `0x0802C37C` (display) now returns early when bit 2 is clear, and `0x0802A48C`
  adds a check of the shifter bit.
- All six gear-ratio/speed tables have the same values.

## LiPo: `lipo.c`

2.1.4 puts the internal LiPo behind a five-entry operations table at `0x200009E8`,
filled at boot by `0x080307D4`:

| Offset | Operation | STC3115 (ES3 parts) | RT9426A + BQ25180 (S4 parts) |
| --- | --- | --- | --- |
| `+0x00` | reset gauge | `0x0803D348` | command `0x0041` |
| `+0x04` | sleep | `0x0803D5B4` | gauge command `0x74AA` |
| `+0x08` | ship mode | `0x0803D5B4` (same as sleep) | gauge `0x64AA`, then **charger ship mode** |
| `+0x0C` | read gauge | `0x08030770` | `0x08030738` |
| `+0x10` | charge status | none (GPIO is used) | `0x080306E4` |

The STC3115 is probed first. Only if that fails are the RT9426A and then the BQ25180
tried, all on the same I²C bus (handle `0x2000073C`).

Readings go to a common record at `0x200009FE`: voltage `+0`, current `+2`,
temperature `+4`, SoC ×10 `+6` (`0xFFF` = no reading yet).

### Charger: BQ25180 (I²C `0xD4`, 7-bit `0x6A`)

`0x0803FA1C` checks that the low nibble of register `0x0C` is 0, then writes:

| Reg | Name | Reset | Written | Effect |
| --- | --- | --- | --- | --- |
| `0x04` | ICHG_CTRL | `0x05` | `0x30` | charging enabled, **210 mA** |
| `0x03` | VBAT_CTRL | `0x46` | `0x46` | **4.20 V** (the reset value) |
| `0x07` | IC_CTRL | `0x84` | `0x87` | **I²C watchdog disabled** |
| `0x09` | SHIP_RST | `0x11` | `0x0B` | long press = **hardware reset** (reset default: ship mode); WAKE1 300 ms, WAKE2 3 s |
| `0x0A` | SYS_REG | `0x40` | `0x00` | SYS tracks the battery (reset default: 4.5 V) |
| `0x06` | CHARGECTRL1 | `0x56` | `0x7F` | battery-undervoltage field `010` → `111`; low three interrupt masks all set |
| `0x08` | TMR_ILIM | `0x4D` | `0x0D` | long press **5 s** (reset default 10 s); input limit stays 500 mA |
| `0x0C` | MASK_ID | `0xC0` | `0xF0` | all four interrupt masks set |

- 210 mA assumes 10 mA per code above 31, which matches a published setting of
  `0x2A` = 150 mA. The voltage meant by undervoltage code `111` was not confirmed.
- With the maskable interrupts off, the interrupt line is left to report
  **button presses** **[inferred]**, which is also all the firmware reads on it.

**Button through the charger.** PC13 is new: configured at `0x0802ED7C`, added to
the wake pins at all five STOP-mode setup sites, and serviced by EXTI15_10
(`0x0803D754`). The handler sets a flag; the main loop (`0x08030914`) then reads
charger register `0x01` and injects a reset-button event:

| STAT1 bit | Press | Event code |
| --- | --- | --- |
| 1, WAKE1 | 300 ms | `6` |
| 0, WAKE2 | 3 s | `2` (wins if both are set) |

Event `2` starts the `USER Reset` sequence (`0x080344D4`) without needing PD2 held
for 1.5 s. Holding on to 5 s makes the charger itself do a hardware reset. This
implies the S4 reset button is wired to the charger **[inferred]**.

**Charge status** (`0x080306E4`) becomes the existing state byte at `+0x3E0`:

| Charger reports | State |
| --- | --- |
| STAT0 bits 6:5 = 0 | 0 unknown |
| 1 or 2 (constant current / voltage) | 1 charging |
| 3 (done) | 2 full |
| FLAG0 non-zero | 3 error, overrides the above |

With an STC3115 the old method remains: timing the level of PE4. The rules for
*when* to charge the LiPo (start at or below 70 %, stop above 85 %) are unchanged.

### Fuel gauge: RT9426A (I²C `0xAA`, 7-bit `0x55`)

- `0x08040128` checks device ID `0x426A` at register `0x0E`.
- It reads current `0x04`, temperature `0x06` (0.1 K, converted to 0.1 °C),
  voltage `0x08` and SoC `0x2C` (whole percent, scaled ×10).
- If bit 8 of Flag3 (`0x30`) is set it logs `rt9426a: configuring`, writes the
  extended pages, then clears the bit. That looks like a "gauge was reset" marker
  **[inferred]**.
- Page 2 register `0x4A` is set to `0x041A` = 1050, plausibly the capacity in mAh
  **[inferred]**.
- The public datasheet does not list the `0x64xx`/`0x74xx` commands; shutdown is
  known from the string `unable to shutdown fuel gauge`.

### Console

`stc` / `stcreset` are replaced by `lipo` / `liporeset`. `lipo` prints the active
driver, the readings, and every BQ25180 STAT0, STAT1 and FLAG0 bit. With an STC3115
fitted it still queries and prints the charger section if that chip answers.

### Weak error handling

- `0x080307D4` **always returns 0**, so the caller's `ERR LiPo init` can never be
  logged. Only the driver's own `ERR init …` lines appear.
- If neither gauge answers, the operations table stays empty. The next sleep, ship
  or reset call then prints `FATAL error File [../src/lipo.c]` and **loops forever**
  (`0x080320D0`) until something external, such as a watchdog, resets the MCU.
- A gauge without a working charger boots normally but logs `ERR init BQ25180`.

## Shipping mode

**1.09.03 has no hardware ship mode.** It stops the STC3115 and puts the MCU in STOP,
so the LiPo keeps powering the board. 2.1.4 can disconnect it.

The state sequence is the same in both versions:

1. State 7 waits 10 s, sets the persistent shipping flag `+0x314 = 1`, selects sleep
   type `0x0A`, and goes to state 6.
2. State `0x13` diverts once through state `0x11`, which sets the wake counter
   `+0x344` to `0xFE`; on an ES3 this is where the shifter is parked in gear 2.
3. Back in `0x13`, settings are saved to EEPROM and lamps, motor and BLE shut down.
4. State `0x14` powers down the LiPo parts, then calls `EnterSTOPMode`.

Only step 4 changed (`0x08028D9C`):

| Sleep type | 1.09.03 | 2.1.4 |
| --- | --- | --- |
| `0x0A` | STC3115 stopped | **ship operation** |
| any other | STC3115 stopped | sleep operation |

On S4 parts the ship operation (`0x080307A0`) shuts the gauge down, then writes
**`0x41` to SHIP_RST**: ship mode, wake on button press or adapter insertion. SYS
drops to 0 V, so the MCU is off, not asleep. The `EnterSTOPMode` call after it only
matters if power is still present **[inferred]**. If the gauge shutdown fails, the
function returns early and **ship mode is never requested**.

Type `0x0A` is not only the shipping command. It is also selected:

- when the battery is at or below **5 %** SoC (`0x08027AC4`);
- after a LiPo top-up from sleep, `LiPo charged to at least %d%%. Going back to
  sleep` (`0x0802967E`).

An S4 therefore cuts its own power on a nearly empty battery, where an S3 stays in
STOP. `factory-shipping` (`0x080370E0`) uses the ship operation too.

**Waking from shipping** (`0x08027330`). With the shipping flag set, 1.09.03 starts
only if a charger is present or the reset button (PD2) is held; otherwise it goes to
state 8, "accidental wake". In ES4 mode 2.1.4 skips that last test and always starts.
That fits hardware where only the button or an adapter can restore power
**[inferred]**.

## Deep sleep

The wake counter `+0x344` is persistent. 168 or more means "too many wakes, sleep
deeper"; `BleDeepSleep soc %d wakeups %d` also forces it to 168 at 19 % SoC or less.
That logic is unchanged.

What changed is the wake after BLE was put to sleep (`Wake BLE`, then state `0x0F`,
`0x0802754C`):

| | 1.09.03 | 2.1.4 |
| --- | --- | --- |
| counter < 168 | `FIrst time use` → state `0x0A` | same |
| counter ≥ 168 | `FIrst time use` → state `0x0A` | **`Wake from DeepSleep` → state `0x28`** |

State `0x0A` is the leave-shipping sequence. State `0x28` is the normal start, the
one a button press uses: it turns the lights on, or shows the SoC if the battery is
too low. So 1.09.03 treated a rider returning after a long idle period as unboxing a
new bike, and 2.1.4 fixes that. **The change is not tied to the model bit**, and
1.09.03 lacks it.

It matters more on the S4: after a real power cut only the EEPROM record can tell
deep sleep from first use **[inferred]**.

## Lights: `lights.c`

The fade engine, pattern tables and auto/on/off logic are unchanged. Only the
brightness callback of each channel is now chosen at boot (`0x0802FFE0`):

| Channel | I²C drivers | PWM fallback |
| --- | --- | --- |
| 0 | LM3644 LED2 | TIM CCR2 |
| 1 | LM3644 LED1 | TIM CCR1 |
| 2 | LM36010 | TIM CCR3 |

- The LM3644 is the front light (`Failed to write to frontlight enable register`),
  which makes the LM36010 the rear **[inferred]**.
- **All or nothing:** both chips must probe and configure correctly. If either
  fails, all three channels use PWM (`Lights initialized with PWM drivers`), which
  presumably leaves an S4 without lights **[inferred]**.

| | LM3644 (`0xC6`, 7-bit `0x63`) | LM36010 (`0xC8`, 7-bit `0x64`) |
| --- | --- | --- |
| ID check | reg `0x0C` bits 5:3 = 0 | reg `0x06` bits 5:3 = 0 |
| Setup | reg `0x08` = `0x22` | software reset (reg `0x06` = `0x80`), reg `0x02` = `0x05` |
| Brightness | `level × 64 / 100` → regs `0x05`, `0x06` | `level × 127 / 100` → reg `0x04` |
| Mode | reg `0x01`: torch, plus one enable bit per LED | reg `0x01`: torch, or off at 0 |
| At 100 % | code 64 of 127, about **91 mA per LED** | code 127, full scale, about **376 mA** |

- Both run in continuous torch mode; the flash function is never used. 91 mA is for
  the standard LM3644; the LM3644TT variant gives about twice that.
- Writes happen only when the level changes, but a fade moves one percent at a time,
  so each step is a full I²C transaction followed by a fault read.
- Faults (shorts, thermal, over/undervoltage, NTC) are **only logged**. None sets a
  bike error flag or turns a lamp off.
- Already in 1.09.03: in ES4 mode, "lights off" still drives channels 1 and 2 at
  100 %, so one front LED and the rear stay on.

## Other changes

- **Speed:** computed with a fixed factor of 216 (`0x0803A778`); 1.09.03 chose 228 or
  192 from a setting. These look like wheel circumference in cm **[inferred]**.
- **Motor speed limit:** scaled by 228/216 (+5.6 %) before it is sent (`0x08028880`),
  presumably because the motor controller assumes the 228 wheel **[inferred]**.
- **SIM:** ICCIDs starting `898823` are accepted besides `8931440400`. In ES4 mode
  the SIM-detect pin no longer blocks the modem.
- **Sound volume groups:** new defaults at `+0xF4`/`+0xF8`/`+0xFC`: `0x0010005E`,
  `0x3E2F33A0`, `0xC1C0CC01` (were `0`, `0xBC3F33FF`, `0x43C0CC00`).
- **Console:** the BLE MAC is printed with `:` instead of `.`.

No other changes were found in BLE commands, battery Modbus, alarm or update code,
though not every small difference was traced by hand.

## Limits

This is static analysis only; nothing was run on a bike. Chip register meanings come
from the vendor datasheets and TI forum posts, partly through search extracts because
the TI PDFs could not be opened directly. Check the BQ25180 table against the
datasheet before relying on it for hardware work.

References: [BQ25180](https://www.ti.com/lit/ds/symlink/bq25180.pdf) ·
[RT9426A](https://www.richtek.com/assets/product_file/RT9426A/DS9426A-01.pdf) ·
[LM3644](https://www.ti.com/lit/ds/symlink/lm3644.pdf) ·
[LM36010](https://www.ti.com/lit/ds/symlink/lm36010.pdf)
