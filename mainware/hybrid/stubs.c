/* hybrid/stubs.c — definitions the hybrid image needs that are NOT OEM symbols.
 *
 * A few OEM sites are bare CMSIS-style instructions that the decomp rendered as
 * named function calls for readability. They have no OEM function to bind in
 * oem_symbols.ld, so the hybrid build defines them here as tiny inline stubs. */

/* OEM main+0xC (0x0803DEB4) is a bare `cpsie i` (global IRQ enable). */
void enableIRQinterrupts(void) { __asm volatile ("cpsie i" ::: "memory"); }
