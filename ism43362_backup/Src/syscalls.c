/*
 * syscalls.c: newlib's file calls, which nothing here uses. Defined so that
 * libnosys's versions (and their "not implemented" linker warnings, printed
 * before garbage collection removes them) aren't pulled in by the startup
 * code's references. Each fails.
 */
#include <errno.h>
#include <sys/stat.h>

int _close(int fd) { (void)fd; errno = EBADF; return -1; }
int _lseek(int fd, int off, int whence) { (void)fd; (void)off; (void)whence; errno = EBADF; return -1; }
int _read(int fd, char *buf, int len) { (void)fd; (void)buf; (void)len; errno = EBADF; return -1; }
int _write(int fd, const char *buf, int len) { (void)fd; (void)buf; (void)len; errno = EBADF; return -1; }
