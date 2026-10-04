#include <sys/stat.h>
#include <stdint.h>

void _exit(int status)
{
    (void)status;
    while (1) {}
}

int _close(int file)
{
    (void)file;
    return -1;
}

int _fstat(int file, struct stat *st)
{
    (void)file;

    if (st)
        st->st_mode = S_IFCHR;

    return 0;
}

int _isatty(int file)
{
    (void)file;
    return 1;
}

int _lseek(int file, int ptr, int dir)
{
    (void)file;
    (void)ptr;
    (void)dir;
    return 0;
}

int _read(int file, char *ptr, int len)
{
    (void)file;
    (void)ptr;
    (void)len;
    return 0;
}

int _write(int file, const char *ptr, int len)
{
    (void)file;
    (void)ptr;
    return len;
}

int _sbrk(int incr)
{
    extern char _ebss;

    static char *heap_end = 0;

    if (heap_end == 0)
        heap_end = &_ebss;

    char *prev_heap_end = heap_end;

    if (heap_end + incr >= (char *)0x20020000)
        return -1;

    heap_end += incr;

    return (int)prev_heap_end;
}

int _getpid(void)
{
    return 1;
}

int _kill(int pid, int sig)
{
    (void)pid;
    (void)sig;
    return -1;
}
