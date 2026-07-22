/* hybrid/syscalls.c — minimal bare-metal newlib POSIX syscall stubs.
 *
 * newlib's reentrancy layer (malloc->_sbrk, printf->_write, abort->_exit, ...)
 * references these; every bare-metal newlib build must supply them. These are
 * link-satisfying stubs only — a production image would route _write to a UART
 * and _sbrk to a real heap window (or, better for the hybrid image, bind
 * memcpy/snprintf/malloc to the OEM's own libc and drop newlib entirely). */

#include <sys/stat.h>

extern char _end;            /* end of .bss, from the linker script */
static char *s_heap;

void *_sbrk(int incr)
{
    if (s_heap == 0) {
        s_heap = &_end;
    }
    char *prev = s_heap;
    s_heap += incr;
    return prev;
}

int  _write (int f, const char *b, int n) { (void)f; (void)b; return n; }
int  _read  (int f, char *b, int n)       { (void)f; (void)b; (void)n; return 0; }
int  _close (int f)                       { (void)f; return -1; }
int  _lseek (int f, int o, int w)         { (void)f; (void)o; (void)w; return 0; }
int  _fstat (int f, struct stat *s)       { (void)f; s->st_mode = S_IFCHR; return 0; }
int  _isatty(int f)                       { (void)f; return 1; }
int  _kill  (int p, int s)                { (void)p; (void)s; return -1; }
int  _getpid(void)                        { return 1; }
void _exit  (int c)                       { (void)c; for (;;) { } }
