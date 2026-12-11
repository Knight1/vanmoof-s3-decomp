# bleware — Find My (FMNA) provisioning storage

> **Scope: the FMI build only.** This chapter documents `bleware_2.4.01.bin`,
> *not* the 1.4.01 decomp target. The Find My Network Accessory stack is absent
> from 1.4.01 (and from `bleware_1.4.01.bin`'s flash entirely) — it ships only in
> the FMI-capable images. It is documented here because the on-flash artefact
> (the blob at external-flash `0x7C000`) shows up in S3 SPI dumps and the
> `VanMooof-Module` Go tool now decodes it.
>
> Addresses below are **OEM (post-promotion flash) addresses**; the raw-file
> offset into `bleware_2.4.01.bin` is `OEM + 0x90` (the OAD header), matching the
> `flash 0x… (file offset 0x…)` convention in `hardware.md`.

## Apple FMNA-R5 SDK

2.4.01 embeds Apple's Find My Network Accessory reference stack. The upstream
source file names survive in assert/log strings:

```
source/xs3_fmna_image_provisioning.c   ← VanMoof platform glue
fmna-r5/platform/fmna_nvm_platform.c   ← NV storage platform layer
fmna-r5/platform/fmna_adv_platform.c
fmna-r5/fmna_crypto.c
fmna-r5/fmna_state_machine.c
fmna-r5/fmna_connection.c
fmna-r5/fmna_{paired_owner,nonowner,config}_control_point.c
```

`fmna_nvm_platform.c` + `xs3_fmna_image_provisioning.c` are the read/write/sync
path for the provisioning data. The firmware calls the provisioned record the
**"FMNA factory blob."**

## External-flash region

The FMNA NV region is **16 KB at external-flash `0x7B000..0x7EFFF`** (four 4 KB
sectors), erased as a unit by the `fmna-erase-external` monitor command. Layout:

| Sector | Role |
| --- | --- |
| `0x7B000` | swap sector (compaction scratch) |
| `0x7C000` | **main data (area A)** — the live v2 record |
| `0x7D000` | legacy v1 field area / spill |
| `0x7E000` | legacy v1 field area / spill |

It is a two-area, atomically-rewritten store: a write stages into `0x7B000`,
then the loader picks whichever of `0x7B000`/`0x7C000` is valid. A second
**internal** master copy lives in CC2642 on-chip flash (the "HAWK" page at
`0x54000`, below); the fall back to it happens only when the external load
fails, and it re-syncs the external area from the page on boot
(`"…not provisioned yet, checking internal"`,
`sync_image_provisioning_area`). So a wipe of `0x7C000` self-heals on reboot -
but a mass erase (error-23 debug unlock) wipes the internal page while
`FCFG1` (the BLE MAC the AES key derives from) and the external SPI flash both
survive, and the accessory stays "not provisioned" whenever the external load
also fails (torn swap write at `0x7B000`, "Migration failed", corrupt blob).

## Internal "HAWK" image-provisioning page (`0x54000`)

One 0x2000 on-chip flash sector between the app image and `bleboot`
(`0x56000`). Source: `source/xs3_fmna_image_provisioning.c`
(`sync_image_provisioning_area` @ OEM `0x9F70`, file `0xA000`):

| Offset | Size | Contents | Copied to record |
| --- | --- | --- | --- |
| `0x54000` | 4 | magic `"HAWK"` | - |
| `0x54004` | 65 | EC P-256 public key | `+0x19` |
| `0x54045` | 65 | EC P-256 public key | `+0x5A` |
| `0x54086` | 16 | software-auth UUID | `+0x9B` |
| `0x54096` | 16 | ASCII serial number | `+0x01` |
| `0x540A6` | 1024 | software-auth token | `+0xAB` |
| `0x544A6` | 8 | metadata / flags | `+0x11` |
| `0x544AE` | 32 | SHA-256 over `[0x54000..0x544AE)` | - |

All fields are contiguous and exist in the decrypted v2 record, so the page can
be rebuilt byte-exactly from a SPI dump (`VanMooof-Module -fmna-hawk`). It does
not cover `secret1` (`+0x4AB`), `Q_A` (`+0x4CB`) or `secret2` (`+0x504`); a
record re-created from the page erases those. "Provisioned" at runtime is the
RAM record version byte (`0x200048F1 == 2`), set by the external loader or by
the page fall back; `fmna_is_provisioned()` @ file `0x2E8AC` (OEM `0x2E81C`),
state names ("not provisioned / unpaired / pairing / paired") @ file `0x33B12`.

## Monitor commands (`source/monitor/cmd_fmna.c`)

| Command | Effect |
| --- | --- |
| `info` (cmd_info.c) | prints `FMNA status …… : %s, %sactivated` (state + activation) |
| `fmna-erase-external` | erase 0x7B000/0x7C000/0x7D000/0x7E000 |
| `fmna-blob-upload-int` | Y-Modem a 0x54000 page (up to 0x2000 B), then re-run the synchronizer; prints `FMNA is provisioned: %d`; platform-resets on success |
| `fmna-rework` | erase-external + Y-Modem + sync; **its success check is inverted and prints `Failed to sync` after a successful synchronisation** (data is still stored; verify with `info` after reboot) |
| `fmna-set-serialnumber <ASCII>` | memcpy(16 B) into record `+0x01`, then store (`0x2E220`); ASCII string, not hex |
| `fmna-get-serialnumber` / `fmna-get-auth-uuid` | print record fields |
| `fmna-unpair` / `ble-erase-fmna-bonds` | force unpair; erase the on-chip FMNA bonds |
| `fmna-enable-pairing` | put the stack into pairing mode |

Both upload commands write through the file-transfer module
(`FUN_00010958`, dest whitelisted to `(0x54000, <0x2001)`), i.e. the same
Y-Modem path the OAD uses.

## Reprovisioning after an error-23 mass erase

Bike error 23 = the STM32 cannot talk to the CC2642. The fix - a debug-port
unlock / forced mass erase - wipes all on-chip flash: the app, the FMNA bonds,
and the HAWK page at `0x54000`. FCFG1 (BLE MAC -> AES key) and the external
SPI record survive. Because the synchronizer only restores external from
internal (never the reverse), a lost HAWK page is not rebuilt from the
external record by itself; the loader must first fail for the accessory to
even reach the "checking internal" path. `info` reporting
`FMNA status ...: not provisioned` therefore pins the fault on the external
store too (torn swap write, migration failure, corruption - or the bike was
never FMI-provisioned).

The repair, given a SPI dump whose record still validates
(`VanMooof-Module -fmna`):

1. `fmna-erase-external` in the bledebug shell (clears a torn swap cleanly),
2. either write the raw record page (dump `0x7C000..0x7C800`) back over
   hardware SPI (full fidelity - keeps serial, token, `secret1`/`Q_A`/
   `secret2`), or rebuild the HAWK page from the dump
   (`-fmna-hawk`) and upload it with `fmna-blob-upload-int` (the serial is
   part of the page; the three fields above come back erased),
   `loadbin ... 0x54000` over JLink works too - same session as the bleware
   reflash, before any further unsecure.
3. cold boot, verify with `info` (expect `unpaired`, not `not provisioned`),
   re-pair Find My with the owner - the on-chip bonds did not survive.

## v2 record format (area A, `0x7C000`)

| Offset | Size | Contents |
| --- | --- | --- |
| `0x7C000` | `0x530` (1328) | AES-128-CBC ciphertext (IV = 0), 83 blocks |
| `0x7C530` | `0x2B0` | `0xFF` erase padding |
| `0x7C7E0` | `0x20` | SHA-256 of the first `0x7E0` B (`ciphertext ‖ padding`) |

The SHA-256 covers the *ciphertext*, so it validates the read independently of
the key. Verified against an OEM dump: `SHA-256(ct ‖ 0xFF…) == bytes@0x7C7E0`.

### Encryption — device-bound

The AES-128 key derives from the CC2642 factory BLE MAC at `FCFG1 + 0x2E8`
(`0x500012E8`):

```c
/* key_derive @ 0x2A538 */
for (i = 0; i < 16; i++)
    key[i] = mac[i % 6] + i;     /* mac = FCFG1 little-endian order */
```

`mac` is the six MAC bytes as stored in FCFG1 — the reverse of the printed
`AA:BB:CC:DD:EE:FF`. The key is therefore per-device: a blob cloned to another
bike will not decrypt. (Binding, not strong secrecy — the MAC is semi-public:
the backend hands it to the signed-in owner via `bikeDetails.macAddress`, and
on a factory bike it equals the registered/announced MAC, since production
burned FCFG1 with it and mainware re-asserts it at boot via the inter-chip
`CMD_BLE_MAC`.)

The key derivation reads the *physical chip's* FCFG1 at runtime (never the
announced MAC): on the original chip they coincide; after a CC2642
replacement they do not, so a raw copy of the encrypted record stays
undecryptable on the new chip - only the HAWK-page route re-binds, because the
firmware re-encrypts the record under the live FCFG1 when it first stores it.

### Decrypted record (0x530 B)

Field offsets recovered from the v1 migration loader (`0xD944`) and confirmed by
decrypting an OEM dump:

| Offset | Size | Field |
| --- | --- | --- |
| `+0x000` | 1 | format version (`0x02`) |
| `+0x001` | 16 | accessory serial number (ASCII, NUL-padded — e.g. `"ASY3113989"`) |
| `+0x011` | 8 | metadata / flags |
| `+0x019` | 65 | EC P-256 public key (`0x04 ‖ X ‖ Y`) |
| `+0x05A` | 65 | EC P-256 public key (`0x04 ‖ X ‖ Y`) |
| `+0x09B` | 16 | software-authentication UUID |
| `+0x0AB` | 1024 | **software-authentication token** (Apple, ASN.1/DER) |
| `+0x4AB` | 32 | key material |
| `+0x4CB` | 57 | EC P-224 public key — Apple server key Q_A (`0x04 ‖ X ‖ Y`) |
| `+0x504` | 32 | key material |
| `+0x524` | 12 | unused (`0xFF`) |

The token decodes as DER (`openssl asn1parse`): a SET of SEQUENCEs carrying an
embedded ECDSA signature. The in-RAM struct base is `0x200048F0`; the decrypted
record loads at struct `+1` (version byte at `+0`).

### Legacy v1 layout

Before v2 packed everything into the single encrypted `0x7C000` blob, the fields
were stored per-sector (`fmna_nvm_platform.c`, plaintext + per-area integrity):

| Sector | Read | Fields |
| --- | --- | --- |
| `0x7E000` | `0x1C` | serial + metadata (24 B) |
| `0x7D000` | `0x86` | two 65 B P-256 public keys |
| `0x7C000` | active area | 16 B field + 1024 B token |
| `0x7F000` | `0xD9` | 32 B + 57 B P-224 (Q_A) + 32 B, HMAC-verified |

`0xD944` migrates this v1 layout into a v2 record (`"Attempting migration"`,
`"v1 swap not cleared"`, `"Incompatible storage downgrade"`).

## Function map (`bleware_2.4.01.bin`)

| OEM addr | file off | Role |
| --- | --- | --- |
| `0x14F08` | `0x14F98` | NVM init: validate/select active area, call loader, handle migration |
| `0x248C4` | `0x24954` | **record loader**: read `0x530`@area + `0x20`@area+`0x7E0`, SHA-256 verify, AES-CBC decrypt, require version == 2 |
| `0x25380` | `0x25410` | AES-128-CBC decrypt in place (83 × 16 B, IV = 0) |
| `0x2A538` | `0x2A5C8` | derive AES key from FCFG1 MAC |
| `0x1BB84` | `0x1BC14` | SHA-256 over `ciphertext ‖ 0xFF` up to `0x7E0` |
| `0x215B0` | `0x21640` | decrypting external-flash read primitive (mode 4/5 select) |
| `0x18308` | `0x18398` | area "has data?" probe (4 KB-chunk all-`0xFF` test) |
| `0x1DDE8` | `0x1DE78` | swap → main commit / compaction: valid swap record (SHA-256 via `0x27872`) → erase **0x7C000..0x7FFFF (0x4000, incl. the v1 area at 0x7F000)**, copy the 0x1000 record in, re-verify, erase swap; torn residue → erase the swap sector only, main untouched |
| `0xD944`  | `0xD9D4`  | v1 → v2 migration loader (field map source) |
| `0x29F84` | `0x2A014` | `fmna-erase-external` (erase 0x7B000/0x7C000/0x7D000/0x7E000) |
| `0x9F70` | `0xA000` | `sync_image_provisioning_area` / image-provisioning check: NVM init, then on external failure validate the HAWK page at 0x54000 (magic + SHA-256), copy fields into the RAM record, store it to 0x7B000 and commit; returns -2 when the external record loaded fine (page never checked) |
| `0xE5C8` | `0xE658` | record store: all-0xFF UUID probe (`0x2E2E0`) - a blank record is a silent no-op (status byte set, "success"); `Refusing to save` only when the UUID is set but the record is not provisioned; otherwise build encrypted record (`0x22BB4`), write swap, commit (`0x1DE78`) |
| `0x2E81C` | `0x2E8AC` | `fmna_is_provisioned()`: RAM record version byte at `0x200048F1` == 2 |
| `0x2DFC8` | `0x2E058` | Y-Modem receive into the internal page (wraps file-transfer `0x108C8`/`0x10958`, dest whitelisted to 0x54000, size < 0x2001) |
| `0x29D6C` | `0x29DFC` | FMNA state getter: 0 = not provisioned, 1 = unpaired, 2 = pairing, 3 = paired, bit 2 = activated |
| `~0x1382C` | `0x138BC` | `fmna-rework` handler (cmd_fmna.c): erase-external + Y-Modem + sync; success check is inverted, prints `Failed to sync` after a successful sync |
| `~0x143EC` | `0x1447C` | `fmna-blob-upload-int` handler: Y-Modem + sync + print `FMNA is provisioned: %d` + platform reset on success |
| `0x4410` | `0x44A0` | `xs3_gatt_backoffice.c` handler: backoffice type 10 = "wipe Find My" -> `0x280E0` helper (erase the HAWK page, verify blank), then `fmna-erase-external` + storage re-init; gated on `is_provisioned` |
| `0x28050` | `0x280E0` | wipe helper behind backoffice type 10: flash-erase the 0x54000 page, all-0xFF verify, external erase, re-init |

### Write paths - what can touch the external store

Checked against the post-mass-erase state (internal page gone, external load
failing): **with a blank swap sector, boot never writes to the external
record** - loader fails, the internal fallback finds no HAWK magic, the sync
exits -3. A blank RAM record cannot be stored by accident either (`0xE5C8`
no-ops on the all-0xFF UUID probe). The writers, and their triggers:

| Writer | Trigger | Effect on external store |
| --- | --- | --- |
| compaction `0x1DE78` (every NVM init) | swap non-blank | torn residue -> swap erased only; valid swap -> **0x7C000..0x7FFFF erased**, swap promoted (finishes an interrupted store) |
| v1→v2 migration `0x14998` | main holds a v1-layout record (hash @+0x410 valid, `0x278BC`; v2 blobs / blank areas never match) | store path rewrite with the migrated record |
| sync from page `0xA000` | HAWK page valid + external load failed | area A rewritten; **store failure branch calls `fmna-erase-external` (all four sectors)** |
| `0xE69C`-tail stores: `0x21720` (Apple factory-reset field wipe, clears secret1/Q_A/secret2 then stores), `0x2F21A` (token rotation, fmna_crypto.c), set-serial `0x2E220` | runtime, need a provisioned record | normal swap+commit cycle |
| backoffice type 10 | explicit app command, refused while unprovisioned | HAWK page + all four sectors wiped |

The commit's erase span (0x4000, reaching 0x7F000) is wider than the four
documented NV sectors - v1-era leftovers at 0x7F000 do not survive a
compaction.

These functions are part of the Apple FMNA-R5 platform port; when the 2.4.01
image is picked up as a decomp target they go in a `src/fmna_nvm_platform.c` /
`src/xs3_fmna_image_provisioning.c` pair. The same external-flash SPI driver and
secrets-store primitives documented in `hardware.md` underlie them.

## Tooling

`VanMooof-Module -f dump.rom -fmna` decodes the blob from a flash dump
(serial, UUID, token, keys), deriving the key from the BLE MAC (auto-detected
from the dump's secrets sector or boot log, or via `-fmna-mac`). See that
project's `FMNA.md`.
