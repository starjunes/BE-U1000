/**
 *****************************************************************************
 *  @file       source/syscalls.c
 *  @brief      newlib system call stubs for BE-U1000 bare-metal
 *****************************************************************************
 */
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <sys/stat.h>

extern int __io_putchar(int ch) __attribute__((weak));
extern int __io_getchar(void) __attribute__((weak));

__attribute__((externally_visible, visibility("default")))
int _close(int file)
{
    (void) file;
    return -1;
}

__attribute__((externally_visible, visibility("default")))
int _fstat(int file, struct stat *st)
{
    (void) file;
    st->st_mode = S_IFCHR;
    return 0;
}

__attribute__((externally_visible, visibility("default")))
int _isatty(int file)
{
    (void) file;
    return 1;
}

__attribute__((externally_visible, visibility("default")))
off_t _lseek(int file, off_t ptr, int dir)
{
    (void) file; (void) ptr; (void) dir;
    return 0;
}

__attribute__((externally_visible, visibility("default")))
ssize_t _read(int file, char *ptr, size_t len)
{
    (void) file;
    for (size_t i = 0; i < len; i++) {
        *ptr++ = __io_getchar();
    }
    return len;
}

__attribute__((externally_visible, visibility("default")))
ssize_t _write(int file, const char *ptr, size_t len)
{
    (void) file;
    for (size_t i = 0; i < len; i++) {
        __io_putchar(*ptr++);
    }
    return len;
}

extern char _heap_start[];
char *heap_ptr;

__attribute__((externally_visible, visibility("default")))
char* _sbrk(int nbytes)
{
    char *base;
    if (!heap_ptr)
        heap_ptr = (char*)&_heap_start;
    base = heap_ptr;
    heap_ptr += nbytes;
    return base;
}

__attribute__((externally_visible, visibility("default")))
void _exit(int exit_status)
{
    (void) exit_status;
    while (1);
}

__attribute__((externally_visible, visibility("default")))
int _kill(int pid, int sig)
{
    (void) pid; (void) sig;
    errno = EINVAL;
    return -1;
}

__attribute__((externally_visible, visibility("default")))
int _getpid()
{
    return 1;
}
