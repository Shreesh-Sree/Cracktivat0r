/* win32compat.h -- Win32 shims so kevinburke/sshpass builds with MinGW-w64.
 *
 * Strategy:
 *   - pty     -> an inheritable pipe pair (masterpt = parent's read end)
 *   - fork    -> CreateProcessA in the caller's thread
 *   - waitpid -> WaitForSingleObject on the process handle
 *   - select  -> WaitForSingleObject with a timeout
 *   - winsize -> ignored (no ConPTY; ssh works fine without it)
 *
 * Only used when _WIN32 is defined. */

#include <windows.h>
#include <io.h>
#include <process.h>
#include <sys/types.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* Suppress sshpass's own posix_openpt() fallback, which wants /dev/ptmx. */
#ifndef HAVE_POSIX_OPENPT
#define HAVE_POSIX_OPENPT 1
#endif

static int win32_fcntl( int fd, int cmd, ... )
{
    (void) fd; (void) cmd;
    return 0;
}

/* config.h replaces malloc with rpl_malloc (an autoconf probe artifact);
 * MinGW's malloc is fine, so drop the replacement instead of defining a
 * shim that would recurse through its own macro. */
#ifdef malloc
#undef malloc
#endif
#ifdef realloc
#undef realloc
#endif
#ifdef calloc
#undef calloc
#endif
void *malloc( size_t );
void *calloc( size_t, size_t );

/* ---- POSIX shims ------------------------------------------------------- */
#define WNOHANG            1
#define WIFEXITED(s)       (((s) & 0xff) == 0)
#define WEXITSTATUS(s)     (((s) >> 8) & 0xff)
#define WIFSIGNALED(s)     (((s) & 0x7f) != 0)
#define O_NOCTTY           0
#define O_NONBLOCK         0
#define TIOCGWINSZ         0
#define TIOCSWINSZ         1
#define SIG_SETMASK        0
#define F_SETFL            4

#ifndef SIGCHLD
#define SIGHUP             1
#define SIGINT             2
#define SIGQUIT            3
#define SIGTERM            15
#define SIGCHLD            17
#define SIGWINCH           28
#endif

typedef struct winsize { int ws_row, ws_col, ws_xpixel, ws_ypixel; } winsize;

/* ---- child process plumbing -------------------------------------------- */
typedef int sigset_t;
typedef intptr_t win32_pid;
static win32_pid win32_child_handle;
static int win32_childpid;

/* waitpid(pid, &status, flags) -> 1 once the child has exited, else 0. */
static int win32_waitpid( int pid, int *status, int flags )
{
    (void) pid;
    if( !win32_child_handle )
        return 0;
    DWORD wr = WaitForSingleObject( (HANDLE) (intptr_t) win32_child_handle,
                                    (flags & WNOHANG) ? 0 : INFINITE );
    if( wr != WAIT_OBJECT_0 )
        return 0;
    DWORD code = 0;
    GetExitCodeProcess( (HANDLE) (intptr_t) win32_child_handle, &code );
    CloseHandle( (HANDLE) (intptr_t) win32_child_handle );
    win32_child_handle = 0;
    /* sshpass expects a wait(2) status, i.e. the exit code in the high byte. */
    *status = (int) (code << 8);
    return 1;
}

/* ---- pty emulation over a pipe pair ------------------------------------ */
/* masterpt is the parent's read end; the child's stdio is wired to the
 * write/read ends inside win32_execvp. */
static int win32_pipe_in;     /* parent writes -> child stdin  */
static int win32_pipe_out_rd; /* parent reads  <- child stdout */
static int win32_pipe_out_wr; /* child's stdout handle         */

static int win32_openpt_pair( void )
{
    HANDLE r, w;
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof( sa );
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    HANDLE out_rd, out_wr;
    if( !CreatePipe( &r, &w, &sa, 0 ) )
        return -1;
    win32_pipe_in = (int) (intptr_t) w;
    if( !CreatePipe( &out_rd, &out_wr, &sa, 0 ) ) {
        CloseHandle( r ); CloseHandle( w );
        return -1;
    }
    win32_pipe_out_rd = (int) (intptr_t) out_rd;
    win32_pipe_out_wr = (int) (intptr_t) out_wr;
    return win32_pipe_out_rd;
}

/* select()/pselect() on the master fd: wait for the pipe, or time out. */
static int win32_pselect( int masterpt, void *readfd, void *writefd, void *excfd,
                          void *timeout, void *sigmask )
{
    (void) readfd; (void) writefd; (void) excfd; (void) sigmask;
    DWORD ms = timeout ? *(const DWORD *) timeout : INFINITE;
    DWORD wr = WaitForSingleObject( (HANDLE) (intptr_t) masterpt, ms );
    return wr == WAIT_OBJECT_0 ? 1 : 0;
}

static int win32_read( int fd, char *buf, int len )
{
    DWORD got = 0;
    if( !ReadFile( (HANDLE) (intptr_t) fd, buf, (DWORD) len, &got, NULL ) )
        return -1;
    return (int) got;
}

static int win32_write( int fd, const char *buf, int len )
{
    DWORD put = 0;
    if( !WriteFile( (HANDLE) (intptr_t) fd, buf, (DWORD) len, &put, NULL ) )
        return -1;
    return (int) put;
}

/* execvp: build a command line, CreateProcess the child, and return without
 * waiting -- the caller's loop does the reading, waitpid() does the joining. */
static int win32_execvp( const char *file, char *const argv[] )
{
    char cmdline[32768];
    size_t n = 0;
    int i;

    /* Quote only what needs it: cmd.exe strips the outer quotes of a fully
     * quoted command line and mangles the rest. */
    for( i = 0; argv[i]; ++i ) {
        const char *s = argv[i];
        size_t l = strlen( s );
        int needs_quotes = (i == 0);
        size_t k;
        if( !needs_quotes ) {
            for( k = 0; k < l; ++k ) {
                if( s[k] == ' ' || s[k] == '\t' ) {
                    needs_quotes = 1;
                    break;
                }
            }
        }
        if( i ) cmdline[n++] = ' ';
        if( needs_quotes ) cmdline[n++] = 0x22; /* " */
        for( k = 0; k < l; ++k ) {
            if( s[k] == 0x22 || s[k] == 0x5c ) cmdline[n++] = 0x5c; /* backslash */
            cmdline[n++] = s[k];
        }
        if( needs_quotes ) cmdline[n++] = 0x22;
    }
    cmdline[n] = 0;

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset( &si, 0, sizeof( si ) );
    si.cb = sizeof( si );
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput  = (HANDLE) (intptr_t) win32_pipe_in;
    si.hStdOutput = (HANDLE) (intptr_t) win32_pipe_out_wr;
    si.hStdError  = (HANDLE) (intptr_t) win32_pipe_out_wr;

    if( !CreateProcessA( NULL, cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi ) ) {
        return -1;
    }
    CloseHandle( pi.hThread );

    /* Parent no longer needs its own copies of the child ends. */
    CloseHandle( (HANDLE) (intptr_t) win32_pipe_in );
    win32_pipe_in = -1;
    /* Close our copy of the child's stdout handle, or the parent's read on
     * win32_pipe_out_rd never sees EOF once the child exits. */
    CloseHandle( (HANDLE) (intptr_t) win32_pipe_out_wr );
    win32_pipe_out_wr = -1;

    win32_child_handle = (win32_pid) (intptr_t) pi.hProcess;
    win32_childpid = 1;
    (void) file;
    return 0;
}

#define posix_openpt(f)   win32_openpt_pair()
#define grantpt(m)        (0)
#define unlockpt(m)       (0)
#define ptsname(m)        ("")
#define setsid()          (0)
#define open(f, m)        _open(f, m)
#define close(f)          _close(f)
#define read(f, b, n)     win32_read((f), (b), (n))
#define write(f, b, n)    win32_write((f), (b), (n))
#define ioctl(f, r, a)    (0)
#define sigemptyset(s)    (*(s) = 0)
#define sigaddset(s, x)   (void) (s)
#define sigprocmask(h, s, o) (0)
#define fcntl(fd, cmd, ...) win32_fcntl((fd), (cmd))
/* select() fds are 1-based on POSIX; the Win32 shim wants the raw handle. */
#define pselect(n, r, w, e, t, s) win32_pselect((n) - 1, (r), (w), (e), (t), (s))
#define waitpid(p, st, f) win32_waitpid((p), (st), (f))