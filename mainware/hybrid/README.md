# hybrid/ — appended hybrid-image experiment

Goal: run our reconstructed C **on a bike** by *appending* our functions to the
free flash above the intact OEM `mainware_1.07.06` image and binding everything
they call/read to the OEM's own code and state. (Not a full replacement — the
OEM's HAL/RTOS is interleaved with its app in `0x08020000..~0x080556A0`, so you
can't keep the RTOS and replace the app; they share the region. Append is the
only coherent hybrid.)

## Files
| file | what |
|---|---|
| `oem_symbols.ld` | 139 `PROVIDE()` bindings: every symbol our code references but doesn't define, mapped to its absolute OEM address (flash funcs/rodata + fixed SRAM globals). |
| `stubs.c` | `enableIRQinterrupts` = inline `cpsie i` (an OEM inline instruction our decomp named as a call). |
| `syscalls.c` | minimal newlib POSIX stubs (`_sbrk`/`_write`/…) so libc links. |
| `hybrid.ld` | append-placement: our `.text`/`.rodata` at free flash `0x08056000+`, `.data`/`.bss` in free SRAM `0x2000A000+`. Discards OEM vectors/envelope. |
| `test.elf` / `test.map` | proof link, whole tree kept (`--no-gc-sections`) — 188 KB, all refs resolve. |
| `append.elf` / `append.bin` | placed append image, rooted at the BMS-Modbus override set — **2.8 KB at `0x08056000`**. |

## The three binding categories (what "add our functions" requires)
1. **Callee functions** — HAL / Muco / libc / other app funcs → bound to OEM addrs.
2. **Read-only rodata** — strings, `REQ_*` display descriptors, name tables → OEM addrs.
3. **Shared mutable globals** — `g_log_func`, `g_scheduler`, session-ctx caches, … the
   OEM *owns and initialises*. Our tree currently DEFINES some of these (log.c,
   scheduler.c), so an append link allocates fresh zeroed duplicates in our `.bss`
   → our overrides would use empty state (e.g. call a null `g_log_func`). **Fix:**
   exclude the RTOS-runtime objects (`log.o`, `scheduler.o`, `app.o`, …) from the
   append and bind their funcs+globals to OEM — i.e. "keep the RTOS parts."

## Status
- ✅ **Reference side complete** — `test.elf` links clean; zero unbound OEM symbols.
- ✅ **Append placement works** — `append.bin` = 2.8 KB, correctly placed at `0x08056000`,
  calls resolve to our appended fns + OEM absolute addresses.
- ⚠️ **Shared-global boundary** — must exclude RTOS objects + bind their globals (see cat 3).
- ✅ **Entry redirect (ISR) prototyped** — `vectors_hybrid.c` / `vtor.elf` (112 B):
  `hybrid_install_vectors()` copies the OEM vector table to a 512-aligned RAM table,
  overrides the EXTI9_5 slot (idx 39) with our handler, and points VTOR at it —
  disasm-verified (`str.w r3,[r1,#0x9c]` then `str r1,[VTOR]`). Our handler bumps a
  proof marker (`g_hybrid_exti9_5_count` @ `0x2000A000`) then chains to the OEM ISR,
  so behaviour is preserved. Order-independent; needs no per-call-site patching.
- ✅ **Free-SRAM sweep — layout LOCKED.** SRAM is essentially full (Reset_Handler
  literals): OEM static globals end at `_ebss=0x20009DB0`; heap/stack runs to
  `_estack=0x20037000`; `0x2003700C..0x2004FC00` is the OEM in-SRAM circular log
  buffer (~100 KB). So the relocated vector table lives in **flash** (`.hvectors`
  @ `0x08056000`, 512-aligned — VTOR takes a flash pointer), needing **zero free
  SRAM**; the only SRAM touched is a 4-byte proof marker in the 1 KB gap above the
  log at `0x2004FC00`. Consequence: appended overrides must stay SRAM-light (bind
  shared globals to OEM, don't add `.data`/`.bss`) — there's no free SRAM window.
- ✅ **Bootstrap LOCATED — a 4-byte data patch, no code re-encoding.** `0x08020200`
  (OEM vector base) is referenced *only* in `main`, at its single VTOR write
  (`SCB->VTOR = *(0x0803E110)`), which runs before the boot-magic branch on every
  cold/warm boot (STOP-wake resets through `main` too). Patch that literal:
  `0x0803E110` (file offset `0x1E110`): `00 02 02 08` → `00 60 05 08`
  (`0x08020200` → `0x08056000`). The OEM's own code then installs our flash table;
  `hybrid_install_vectors` is unnecessary (drop it — root only `g_hybrid_vectors`
  + `hybrid_exti9_5_handler`).
- ✅ **Header CRC + length — SOLVED.** Format 1 (application ware): MPEG-2 CRC-32
  (poly `0x04C11DB7`, init `0xFFFFFFFF`, no reflect, LE words) over the whole image
  with bytes `[8:16)` (crc+imageSize) blanked to `0xFF`. The existing
  `../tools/patch_image_header.py` implements it; confirmed byte-exact against the
  OEM (`0xB4DA066F`).
- ✅ **Complete image produced + verified** — `hybrid/mainware_hybrid.bin`
  (222,128 B, `crc32=0x6721A245`, integrity re-verified). EXTI9_5 → our handler →
  marker + **our reconstructed `exti9_5_app_hook`** (wheel-speed capture) + OEM HAL
  demux; its scheduler/state-flags/NVIC deps bound to OEM. Proof our *own* logic
  runs on the bike. (Swapping the hook call for the OEM ISR gives a safe
  behaviour-identical variant.)
- ✅ **Marker placement verified** — moved to the SRAM top word `0x2004FFFC`. The
  earlier `0x2004FC00` was **unsafe**: `log_putc` writes a byte *at* `0x2004FC00`
  before wrapping (write path `*cur=b; if(cur+1 > 0x2004FC00) wrap`), so the marker
  would have been clobbered + corrupted the log. `0x2004FFFC` is above its reach.
- ⬜ **Pre-flash confirmation (bench)**: mainboot recovery path works (so a bad
  flash is recoverable) — confirm you can force a re-download before committing.

## Complete flash recipe (all tooled — see `mainware_hybrid.bin`)
1. Build the override blob → `vtor.bin` (flash vector table + handler).
2. Assemble: OEM image + patch `0x1E110` (`0x08020200`→`0x08056000`) + pad + blob.
3. `python3 ../tools/patch_image_header.py mainware_hybrid.bin`  (imageSize + CRC).
4. Flash (mainboot recovery confirmed first). On boot: OEM `main` sets VTOR → our
   flash table → wheel-pulse EXTI9_5 → our handler (`0x2004FFFC`++, runs our hook).
   Read `0x2004FFFC` (ES3 console / BLE) → nonzero = our reconstructed code ran.

SRAM map: `.data`/`.bss` `0x20000014-0x20009DB0` · heap/stack `-0x20037000` ·
log buffer `0x2003700C-0x2004FC00` **inclusive** (log_putc writes through
`0x2004FC00`) · free `0x2004FC04-0x2004FFFF` — marker at top word `0x2004FFFC`.

## mainboot recovery (read before flashing)

mainboot (`muco-boot.bin`, a licensed Muco Technologies STM32F4 loader) **validates
the application CRC at every boot** and keeps a **Shadow (backup) copy** — confirmed
from its strings: `"APP CRC ok"` → boot the loaded app; `"APP CRC error"` →
`"Copy Shadow to App.."` (when `"SHADOW CRC ok"`) → boot the recovered app. (It slots
Loaded / Shadow / Shifter / Motor / Battery apps, each CRC-checked.)

Recovery model:
1. **A bad-CRC flash self-heals.** If a write lands with a wrong envelope CRC,
   mainboot rejects it and reinstalls the Shadow. Keep the Shadow bank holding a
   known-good mainware and a botched write is recoverable automatically.
2. **Our hybrid has a VALID CRC**, so mainboot boots it — the residual risk is
   *valid-but-buggy* (boots, then misbehaves), which does **not** auto-fall-back.
   To recover that:
   - Push a good mainware over the normal OTA/BLE path (it stages to Shadow) → reboot
     → mainboot installs Shadow→AP. Works if BLE/console still function.
   - Force download mode: write `0x55AA5507` to `0x20000000` + reset (10× ESC on the
     ES3 console triggers exactly this) — reachable only if the app boots far enough
     to service UART7.
   - **SWD/JTAG — the guaranteed, app-independent net.** Re-flash mainware directly.

**Before flashing:** (a) confirm the Shadow bank holds a known-good mainware; (b) have
an SWD probe attached with a verified re-flash procedure; (c) optionally test the
recovery path first by flashing a *deliberately CRC-corrupt* image and confirming
mainboot logs `"APP CRC error"` and restores the Shadow.

Function-override (non-ISR) still needs call-site patching — option (b) — but every
ISR-hook override (wheel-speed, announce-RX, buttons) works via this clean VTOR path.

Build the VTOR prototype:
```
arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -T hybrid/hybrid.ld \
  -Wl,--gc-sections -Wl,--undefined=hybrid_install_vectors -nostartfiles -nostdlib \
  hybrid/vectors_hybrid.o -o hybrid/vtor.elf
```

## Build the append image
```
arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -mfloat-abi=soft \
  -T hybrid/hybrid.ld -T hybrid/oem_symbols.ld -Wl,--gc-sections -nostartfiles \
  -Wl,--undefined=<override_fn> ...  \
  build/*.o hybrid/stubs.o hybrid/syscalls.o -o hybrid/append.elf
```
(For a *correct* image, replace `build/*.o` with only the override objects and add
the excluded RTOS objects' funcs/globals to `oem_symbols.ld`.)
