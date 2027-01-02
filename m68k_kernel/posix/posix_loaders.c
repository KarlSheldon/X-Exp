#include "k68_kernel.h"
#include "xexp_guest.h"
#include "k68_net.h"
#include "datatypes/datatypes.h"
#include "intuition/intuition.h"
#include "graphics/rastport.h"
#include "workbench_apps.h"
#include "gdrive_ipc.h"
#include "k68_hmem.h"
#include "rexx/storage.h"
#include "libraries/scanner_vendors.h"
#include "libraries/toolbar.h"
#include "libraries/ribbon.h"
#include "libraries/asl.h"
#include "devices/amiga_devices.h"

extern struct MsgPort *exec_create_port(const char *name, BYTE pri);
extern void            exec_delete_port(struct MsgPort *mp);
extern struct MsgPort *exec_find_port(const char *name);
extern struct Message *exec_get_msg(struct MsgPort *mp);
extern void            exec_reply_msg(struct Message *msg);

/* Clean-room Multi-Process MC68060 User-Mode POSIX Runtime, Streaming ELF32 +
 * PT_INTERP (/lib/ld.so.1) + #! Loader, Complete Linux/m68k unistd_32.h Syscall
 * Layer (glibc 2.39 ABI), and AmigaDOS Hunk Executable Loader. */

extern int k68_enter_user_mode(trapframe_t *tf);
extern int gdrive_vfs_mount(const gdrive_ipc_mount_t *req);
extern int gdrive_vfs_unmount(void);
extern void gdrive_vfs_clear_tree(void);
extern int gdrive_vfs_put_node(const gdrive_ipc_node_t *in, const uint8_t *payload, uint32_t plen);
extern int gdrive_vfs_pop_op(gdrive_ipc_op_t *out, uint8_t *data_out, uint32_t data_cap, uint32_t *out_len);
extern int gdrive_vfs_ack_op(const gdrive_ipc_ack_t *ack);
extern void gdrive_vfs_get_status(gdrive_ipc_status_t *out);
extern void gdrive_vfs_set_quota(const gdrive_ipc_quota_t *q);
static void wb_ext_win_close_owner(uint32_t owner_pid);

#define PAGE_SZ             4096U
#define PAGE_MASK           0xFFFFF000U
#define PAGE_ALIGN_UP(x)    (((x) + 4095U) & PAGE_MASK)
#define PAGE_ALIGN_DOWN(x)  ((x) & PAGE_MASK)

/* Linux/m68k errnos (negated) */
#define EPERM         1
#define ENOENT        2
#define ESRCH         3
#define EINTR         4
#define EIO           5
#define ENXIO         6
#define E2BIG         7
#define ENOEXEC       8
#define EBADF         9
#define ECHILD       10
#define EAGAIN       11
#define ENOMEM       12
#define EACCES       13
#define EFAULT       14
#define EBUSY        16
#define EEXIST       17
#define EXDEV        18
#define ENODEV       19
#define ENOTDIR      20
#define EISDIR       21
#define EINVAL       22
#define ENFILE       23
#define EMFILE       24
#define ENOTTY       25
#define ENOSPC       28
#define ESPIPE       29
#define EROFS        30
#define EPIPE        32
#define ERANGE       34
#define EDEADLK      35
#define ENAMETOOLONG 36
#define ENOSYS       38
#define ENOTEMPTY    39
#define ELOOP        40
#define ENOMSG       42
#define EIDRM        43
#define ENODATA      61
#define EOVERFLOW    75
#define EMSGSIZE     90
#define EOPNOTSUPP   95
#define EAFNOSUPPORT 97
#define EADDRINUSE   98
#define EISCONN     106
#define ENOTCONN    107
#define ESHUTDOWN   108
#define ETIMEDOUT   110
#define ECONNREFUSED 111
#define EALREADY    114
#define EINPROGRESS 115

/* Linux/m68k open flags */
#define L_O_ACCMODE   0x00003U
#define L_O_RDONLY    0x00000U
#define L_O_WRONLY    0x00001U
#define L_O_RDWR      0x00002U
#define L_O_CREAT     0x00040U
#define L_O_EXCL      0x00080U
#define L_O_TRUNC     0x00200U
#define L_O_APPEND    0x00400U
#define L_O_NONBLOCK  0x00800U
#define L_O_DIRECTORY 0x04000U
#define L_O_NOFOLLOW  0x08000U
#define L_O_CLOEXEC   0x80000U
#define L_AT_FDCWD    (-100)
#define L_AT_SYMLINK_NOFOLLOW 0x100U
#define L_AT_REMOVEDIR        0x200U

/* mmap / mremap flags & prot */
#define L_PROT_NONE   0U
#define L_PROT_READ   1U
#define L_PROT_WRITE  2U
#define L_PROT_EXEC   4U
#define L_MAP_SHARED  0x01U
#define L_MAP_PRIVATE 0x02U
#define L_MAP_FIXED   0x10U
#define L_MAP_ANON    0x20U
#define L_MREMAP_MAYMOVE 1U
#define L_MREMAP_FIXED   2U

/* clone flags */
#define L_CLONE_VM      0x00000100U
#define L_CLONE_FILES   0x00000400U
#define L_CLONE_SIGHAND 0x00000800U
#define L_CLONE_VFORK   0x00004000U
#define L_CLONE_THREAD  0x00010000U
#define L_CLONE_SETTLS  0x00080000U
#define L_CLONE_PARENT_SETTID  0x00100000U
#define L_CLONE_CHILD_CLEARTID 0x00200000U
#define L_CLONE_CHILD_SETTID   0x01000000U

/* fcntl / flock cmds */
#define L_F_DUPFD         0
#define L_F_GETFD         1
#define L_F_SETFD         2
#define L_F_GETFL         3
#define L_F_SETFL         4
#define L_F_GETLK         5
#define L_F_SETLK         6
#define L_F_SETLKW        7
#define L_F_SETOWN        8
#define L_F_GETOWN        9
#define L_F_SETOWN_EX    15
#define L_F_GETOWN_EX    16
#define L_F_GETLK64      12
#define L_F_SETLK64      13
#define L_F_SETLKW64     14
#define L_F_OFD_GETLK    36
#define L_F_OFD_SETLK    37
#define L_F_OFD_SETLKW   38
#define L_F_DUPFD_CLOEXEC 1030
#define L_F_SETPIPE_SZ   1031
#define L_F_GETPIPE_SZ   1032
#define L_F_ADD_SEALS    1033
#define L_F_GET_SEALS    1034
#define L_F_SEAL_SEAL         0x0001U
#define L_F_SEAL_SHRINK       0x0002U
#define L_F_SEAL_GROW         0x0004U
#define L_F_SEAL_WRITE        0x0008U
#define L_F_SEAL_FUTURE_WRITE 0x0010U
#define L_F_SEAL_EXEC         0x0020U
#define L_MFD_CLOEXEC         0x0001U
#define L_MFD_ALLOW_SEALING   0x0002U
#define L_F_RDLCK         0
#define L_F_WRLCK         1
#define L_F_UNLCK         2
#define L_LOCK_SH         1
#define L_LOCK_EX         2
#define L_LOCK_NB         4
#define L_LOCK_UN         8

/* at / mmap / madvise / waitid / ipc extras */
#define L_AT_EACCESS          0x200U
#define L_AT_EMPTY_PATH       0x1000U
#define L_MAP_SHARED_VALIDATE 0x03U
#define L_MAP_FIXED_NOREPLACE 0x100000U
#define L_MADV_DONTNEED       4U
#define L_SEM_UNDO            0x1000U
#define L_WSTOPPED            2U
#define L_WEXITED             4U
#define L_WCONTINUED          8U
#define L_WNOWAIT             0x01000000U

/* signal flags */
#define L_SA_NOCLDWAIT    0x00000002U
#define L_SA_SIGINFO      0x00000004U
#define L_SA_ONSTACK      0x08000000U
#define L_SA_RESTART      0x10000000U
#define L_SA_NODEFER      0x40000000U
#define L_SA_RESETHAND    0x80000000U
#define L_SS_ONSTACK      1U
#define L_SS_DISABLE      2U
#define L_SI_QUEUE        (-1)
#define L_SI_TIMER        (-2)
#define L_CLD_EXITED      1
#define L_CLD_KILLED      2
#define L_CLD_STOPPED     5
#define L_CLD_CONTINUED   6
#define L_SIGEV_SIGNAL    0
#define L_SIGEV_NONE      1
#define L_SIGEV_THREAD_ID 4

/* epoll / eventfd / timerfd */
#define L_EPOLLIN         0x001U
#define L_EPOLLOUT        0x004U
#define L_EPOLLERR        0x008U
#define L_EPOLLHUP        0x010U
#define L_EPOLLRDHUP      0x2000U
#define L_EPOLLET         0x80000000U
#define L_EPOLLONESHOT    0x40000000U
#define L_EPOLL_CTL_ADD   1
#define L_EPOLL_CTL_DEL   2
#define L_EPOLL_CTL_MOD   3
#define L_EFD_SEMAPHORE   0x00001U
#define L_EFD_NONBLOCK    0x00800U
#define L_EFD_CLOEXEC     0x80000U
#define L_TFD_NONBLOCK    0x00800U
#define L_TFD_CLOEXEC     0x80000U
#define L_TFD_TIMER_ABSTIME 1U

/* socket constants */
#define L_AF_UNIX         1
#define L_AF_INET         2
#define L_AF_NETLINK     16
#define L_SOCK_STREAM     1
#define L_SOCK_DGRAM      2
#define L_SOCK_SEQPACKET  5
#define L_SOL_SOCKET      1
#define L_SCM_RIGHTS      1
#define L_MSG_PEEK        0x02U
#define L_MSG_DONTWAIT    0x40U
#define L_MSG_NOSIGNAL    0x4000U
#define L_MSG_CMSG_CLOEXEC 0x40000000U

/* ioctl cmds (m68k verified) */
#define L_TCGETS     0x5401U
#define L_TCSETS     0x5402U
#define L_TCSETSW    0x5403U
#define L_TCSETSF    0x5404U
#define L_TCSBRK     0x5409U
#define L_TCFLSH     0x540BU
#define L_TIOCSCTTY  0x540EU
#define L_TIOCGPGRP  0x540FU
#define L_TIOCSPGRP  0x5410U
#define L_TIOCGWINSZ 0x5413U
#define L_TIOCSWINSZ 0x5414U
#define L_FIONREAD   0x541BU
#define L_FIONBIO    0x5421U
#define L_TIOCNOTTY  0x5422U
#define L_TCSBRKP    0x5425U
#define L_FIONCLEX   0x5450U
#define L_FIOCLEX    0x5451U
#define L_TIOCGPTN    0x80045430U
#define L_TIOCSPTLCK  0x40045431U
#define L_TIOCGPTPEER 0x00005441U

/* termios bits (m68k verified) */
#define L_ICRNL      0000400U
#define L_OPOST      0000001U
#define L_ONLCR      0000004U
#define L_ISIG       0000001U
#define L_ICANON     0000002U
#define L_ECHO       0000010U
#define L_VINTR      0
#define L_VERASE     2
#define L_VKILL      3
#define L_VEOF       4
#define L_VTIME      5
#define L_VMIN       6

/* ELF32 / auxv constants */
#define PT_LOAD    1U
#define PT_INTERP  3U
#define PT_PHDR    6U
#define ET_EXEC    2U
#define ET_DYN     3U
#define PF_X       1U
#define PF_W       2U
#define PF_R       4U

#define AT_NULL     0U
#define AT_PHDR     3U
#define AT_PHENT    4U
#define AT_PHNUM    5U
#define AT_PAGESZ   6U
#define AT_BASE     7U
#define AT_FLAGS    8U
#define AT_ENTRY    9U
#define AT_UID     11U
#define AT_EUID    12U
#define AT_GID     13U
#define AT_EGID    14U
#define AT_PLATFORM 15U
#define AT_HWCAP   16U
#define AT_CLKTCK  17U
#define AT_SECURE  23U
#define AT_RANDOM  25U
#define AT_EXECFN  31U

#define K68_INTERP_BASE      0x70000000U
#define K68_PIE_BASE         0x20000000U
#define K68_MMAP_BASE        0x40000000U
#define K68_MMAP_LIMIT       0x6E000000U
#define K68_STACK_GROW_LIMIT 0xBF700000U /* 8 MiB below K68_USER_STACK_TOP */

/* Exact Linux/m68k unistd_32.h syscall numbers */
#define SYS_EXIT              1
#define SYS_FORK              2
#define SYS_READ              3
#define SYS_WRITE             4
#define SYS_OPEN              5
#define SYS_CLOSE             6
#define SYS_WAITPID           7
#define SYS_CREAT             8
#define SYS_LINK              9
#define SYS_UNLINK           10
#define SYS_EXECVE           11
#define SYS_CHDIR            12
#define SYS_TIME             13
#define SYS_MKNOD            14
#define SYS_CHMOD            15
#define SYS_LSEEK            19
#define SYS_GETPID           20
#define SYS_SETUID           23
#define SYS_GETUID           24
#define SYS_PTRACE           26
#define SYS_ALARM            27
#define SYS_PAUSE            29
#define SYS_UTIME            30
#define SYS_ACCESS           33
#define SYS_NICE             34
#define SYS_SYNC             36
#define SYS_KILL             37
#define SYS_RENAME           38
#define SYS_MKDIR            39
#define SYS_RMDIR            40
#define SYS_DUP              41
#define SYS_PIPE             42
#define SYS_TIMES            43
#define SYS_BRK              45
#define SYS_SETGID           46
#define SYS_GETGID           47
#define SYS_GETEUID          49
#define SYS_GETEGID          50
#define SYS_IOCTL            54
#define SYS_FCNTL            55
#define SYS_SETPGID          57
#define SYS_UMASK            60
#define SYS_CHROOT           61
#define SYS_DUP2             63
#define SYS_GETPPID          64
#define SYS_GETPGRP          65
#define SYS_SETSID           66
#define SYS_SETREUID         70
#define SYS_SETREGID         71
#define SYS_SETHOSTNAME      74
#define SYS_SETRLIMIT        75
#define SYS_GETRLIMIT        76
#define SYS_GETRUSAGE        77
#define SYS_GETTIMEOFDAY     78
#define SYS_GETGROUPS        80
#define SYS_SETGROUPS        81
#define SYS_SYMLINK          83
#define SYS_READLINK         85
#define SYS_MMAP             90
#define SYS_MUNMAP           91
#define SYS_TRUNCATE         92
#define SYS_FTRUNCATE        93
#define SYS_FCHMOD           94
#define SYS_GETPRIORITY      96
#define SYS_SETPRIORITY      97
#define SYS_STATFS           99
#define SYS_FSTATFS         100
#define SYS_SOCKETCALL      102
#define SYS_SETITIMER       104
#define SYS_GETITIMER       105
#define SYS_STAT            106
#define SYS_LSTAT           107
#define SYS_FSTAT           108
#define SYS_WAIT4           114
#define SYS_SYSINFO         116
#define SYS_IPC             117
#define SYS_FSYNC           118
#define SYS_CLONE           120
#define SYS_UNAME           122
#define SYS_CACHEFLUSH      123
#define SYS_MPROTECT        125
#define SYS_GETPGID         132
#define SYS_FCHDIR          133
#define SYS_LLSEEK          140
#define SYS_GETDENTS        141
#define SYS_NEWSELECT       142
#define SYS_FLOCK           143
#define SYS_MSYNC           144
#define SYS_READV           145
#define SYS_WRITEV          146
#define SYS_GETSID          147
#define SYS_FDATASYNC       148
#define SYS_MLOCK           150
#define SYS_MUNLOCK         151
#define SYS_MLOCKALL        152
#define SYS_MUNLOCKALL      153
#define SYS_SCHED_SETPARAM  154
#define SYS_SCHED_GETPARAM  155
#define SYS_SCHED_SETSCHED  156
#define SYS_SCHED_GETSCHED  157
#define SYS_SCHED_YIELD     158
#define SYS_SCHED_PRIO_MAX  159
#define SYS_SCHED_PRIO_MIN  160
#define SYS_SCHED_RR_INT    161
#define SYS_NANOSLEEP       162
#define SYS_MREMAP          163
#define SYS_SETRESUID       164
#define SYS_GETRESUID       165
#define SYS_GETPAGESIZE     166
#define SYS_POLL            168
#define SYS_SETRESGID       170
#define SYS_GETRESGID       171
#define SYS_PRCTL           172
#define SYS_RT_SIGRETURN    173
#define SYS_RT_SIGACTION    174
#define SYS_RT_SIGPROCMASK  175
#define SYS_RT_SIGPENDING   176
#define SYS_RT_SIGTIMEDWAIT 177
#define SYS_RT_SIGQUEUEINFO 178
#define SYS_RT_SIGSUSPEND   179
#define SYS_PREAD64         180
#define SYS_PWRITE64        181
#define SYS_GETCWD          183
#define SYS_SIGALTSTACK     186
#define SYS_SENDFILE        187
#define SYS_VFORK           190
#define SYS_UGETRLIMIT      191
#define SYS_MMAP2           192
#define SYS_TRUNCATE64      193
#define SYS_FTRUNCATE64     194
#define SYS_STAT64          195
#define SYS_LSTAT64         196
#define SYS_FSTAT64         197
#define SYS_CHOWN32         198
#define SYS_GETUID32        199
#define SYS_GETGID32        200
#define SYS_GETEUID32       201
#define SYS_GETEGID32       202
#define SYS_SETREUID32      203
#define SYS_SETREGID32      204
#define SYS_GETGROUPS32     205
#define SYS_SETGROUPS32     206
#define SYS_FCHOWN32        207
#define SYS_SETRESUID32     208
#define SYS_GETRESUID32     209
#define SYS_SETRESGID32     210
#define SYS_GETRESGID32     211
#define SYS_LCHOWN32        212
#define SYS_SETUID32        213
#define SYS_SETGID32        214
#define SYS_SETFSUID32      215
#define SYS_SETFSGID32      216
#define SYS_GETDENTS64      220
#define SYS_GETTID          221
#define SYS_TKILL           222
#define SYS_FUTEX           235
#define SYS_SENDFILE64      236
#define SYS_MINCORE         237
#define SYS_MADVISE         238
#define SYS_FCNTL64         239
#define SYS_FADVISE64       246
#define SYS_EXIT_GROUP      247
#define SYS_EPOLL_CREATE    249
#define SYS_EPOLL_CTL       250
#define SYS_EPOLL_WAIT      251
#define SYS_SET_TID_ADDRESS 253
#define SYS_TIMER_CREATE    254
#define SYS_TIMER_SETTIME   255
#define SYS_TIMER_GETTIME   256
#define SYS_TIMER_GETOVERRUN 257
#define SYS_TIMER_DELETE    258
#define SYS_CLOCK_SETTIME   259
#define SYS_CLOCK_GETTIME   260
#define SYS_CLOCK_GETRES    261
#define SYS_CLOCK_NANOSLEEP 262
#define SYS_STATFS64        263
#define SYS_FSTATFS64       264
#define SYS_TGKILL          265
#define SYS_UTIMES          266
#define SYS_FADVISE64_64    267
#define SYS_WAITID          277
#define SYS_INOTIFY_INIT    284
#define SYS_INOTIFY_ADD_WATCH 285
#define SYS_INOTIFY_RM_WATCH  286
#define SYS_OPENAT          288
#define SYS_MKDIRAT         289
#define SYS_MKNODAT         290
#define SYS_FCHOWNAT        291
#define SYS_FUTIMESAT       292
#define SYS_FSTATAT64       293
#define SYS_UNLINKAT        294
#define SYS_RENAMEAT        295
#define SYS_LINKAT          296
#define SYS_SYMLINKAT       297
#define SYS_READLINKAT      298
#define SYS_FCHMODAT        299
#define SYS_FACCESSAT       300
#define SYS_PSELECT6        301
#define SYS_PPOLL           302
#define SYS_SET_ROBUST_LIST 304
#define SYS_GET_ROBUST_LIST 305
#define SYS_SPLICE          306
#define SYS_SYNC_FILE_RANGE 307
#define SYS_TEE             308
#define SYS_SCHED_SETAFF    311
#define SYS_SCHED_GETAFF    312
#define SYS_GETCPU          314
#define SYS_EPOLL_PWAIT     315
#define SYS_UTIMENSAT       316
#define SYS_SIGNALFD        317
#define SYS_TIMERFD_CREATE  318
#define SYS_EVENTFD         319
#define SYS_FALLOCATE       320
#define SYS_TIMERFD_SETTIME 321
#define SYS_TIMERFD_GETTIME 322
#define SYS_SIGNALFD4       323
#define SYS_EVENTFD2        324
#define SYS_EPOLL_CREATE1   325
#define SYS_DUP3            326
#define SYS_PIPE2           327
#define SYS_INOTIFY_INIT1   328
#define SYS_PREADV          329
#define SYS_PWRITEV         330
#define SYS_RT_TGSIGQUEUEINFO 331
#define SYS_GET_THREAD_AREA 333
#define SYS_SET_THREAD_AREA 334
#define SYS_ATOMIC_CMPXCHG  335
#define SYS_ATOMIC_BARRIER  336
#define SYS_PRLIMIT64       339
#define SYS_SYNCFS          343
#define SYS_RENAMEAT2       351
#define SYS_GETRANDOM       352
#define SYS_MEMFD_CREATE    353
#define SYS_EXECVEAT        355
#define SYS_SOCKET          356
#define SYS_SOCKETPAIR      357
#define SYS_BIND            358
#define SYS_CONNECT         359
#define SYS_LISTEN          360
#define SYS_ACCEPT4         361
#define SYS_GETSOCKOPT      362
#define SYS_SETSOCKOPT      363
#define SYS_GETSOCKNAME     364
#define SYS_GETPEERNAME     365
#define SYS_SENDTO          366
#define SYS_SENDMSG         367
#define SYS_RECVFROM        368
#define SYS_RECVMSG         369
#define SYS_SHUTDOWN        370
#define SYS_RECVMMSG        371
#define SYS_SENDMMSG        372
#define SYS_MEMBARRIER      374
#define SYS_MLOCK2          375
#define SYS_COPY_FILE_RANGE 376
#define SYS_PREADV2         377
#define SYS_PWRITEV2        378
#define SYS_STATX           379
#define SYS_RSEQ            384
#define SYS_SEMGET          393
#define SYS_SEMCTL          394
#define SYS_SHMGET          395
#define SYS_SHMCTL          396
#define SYS_SHMAT           397
#define SYS_SHMDT           398
#define SYS_MSGGET          399
#define SYS_MSGSND          400
#define SYS_MSGRCV          401
#define SYS_MSGCTL          402
#define SYS_CLOCK_GETTIME64 403
#define SYS_CLOCK_SETTIME64 404
#define SYS_CLOCK_GETRES64  406
#define SYS_CLOCK_NSLEEP64  407
#define SYS_TIMER_GETTIME64 408
#define SYS_TIMER_SETTIME64 409
#define SYS_TIMERFD_GETTIME64 410
#define SYS_TIMERFD_SETTIME64 411
#define SYS_UTIMENSAT64     412
#define SYS_PSELECT6_64     413
#define SYS_PPOLL64         414
#define SYS_RECVMMSG_TIME64 417
#define SYS_SEMTIMEDOP_TIME64 420
#define SYS_RT_SIGTIMEDWAIT64 421
#define SYS_FUTEX64         422
#define SYS_AMIGA_LVO       499

extern uint32_t k68_call_lvo(void *base, int32_t neg_lvo, const uint32_t *regs14);
extern int      k68_exec_hunk_entry(void *entry, const char *arg_ptr, uint32_t arg_len);
extern int      k68_exec_hunk_entry_ex(void *entry, const char *arg_ptr, uint32_t arg_len, void *stack_top, void *sysbase);
#define SYS_SCHED_RR_INT64  423
#define SYS_CLOSE_RANGE     436
#define SYS_FACCESSAT2      439
#define SYS_EPOLL_PWAIT2    441
#define SYS_FCHMODAT2       452
/* Additional legacy POSIX/Linux & modern Linux/m68k syscalls */
#define SYS_RESTART_SYSCALL 0
#define SYS_CHOWN           16
#define SYS_STIME           25
#define SYS_SIGNAL          48
#define SYS_SIGACTION       67
#define SYS_SGETMASK        68
#define SYS_SSETMASK        69
#define SYS_SIGSUSPEND      72
#define SYS_SIGPENDING      73
#define SYS_SETTIMEOFDAY    79
#define SYS_SELECT          82
#define SYS_FCHOWN          95
#define SYS_SIGRETURN       119
#define SYS_SETDOMAINNAME   121
#define SYS_SIGPROCMASK     126
#define SYS_PERSONALITY     136
#define SYS_SETFSUID        138
#define SYS_SETFSGID        139
#define SYS_LCHOWN          182
#define SYS_CAPGET          184
#define SYS_CAPSET          185
#define SYS_SETXATTR        223
#define SYS_LSETXATTR       224
#define SYS_FSETXATTR       225
#define SYS_GETXATTR        226
#define SYS_LGETXATTR       227
#define SYS_FGETXATTR       228
#define SYS_LISTXATTR       229
#define SYS_LLISTXATTR      230
#define SYS_FLISTXATTR      231
#define SYS_REMOVEXATTR     232
#define SYS_LREMOVEXATTR    233
#define SYS_FREMOVEXATTR    234
#define SYS_READAHEAD       240
#define SYS_MQ_OPEN         271
#define SYS_MQ_UNLINK       272
#define SYS_MQ_TIMEDSEND    273
#define SYS_MQ_TIMEDRECEIVE 274
#define SYS_MQ_NOTIFY       275
#define SYS_MQ_GETSETATTR   276
#define SYS_VMSPLICE        309
#define SYS_PROCESS_VM_READV  345
#define SYS_PROCESS_VM_WRITEV 346
#define SYS_SCHED_SETATTR   349
#define SYS_SCHED_GETATTR   350
#define SYS_MQ_TIMEDSEND_TIME64    418
#define SYS_MQ_TIMEDRECEIVE_TIME64 419
#define SYS_PIDFD_SEND_SIGNAL 424
#define SYS_PIDFD_OPEN      434
#define SYS_CLONE3          435
#define SYS_OPENAT2         437
#define SYS_PIDFD_GETFD     438
#define SYS_UMOUNT2         52
#define SYS_USTAT           62
#define SYS_REBOOT          88
#define SYS_FANOTIFY_INIT   337
#define SYS_FANOTIFY_MARK   338
#define SYS_CLOCK_ADJTIME   342
#define SYS_PKEY_MPROTECT   381
#define SYS_PKEY_ALLOC      382
#define SYS_PKEY_FREE       383
#define SYS_CLOCK_ADJTIME64 405

/* ==================== Kernel Process, File, Pipe, VMA, UNIX, Epoll & Lock Tables ==================== */
#define MAX_PROCS       48
#define MAX_PROC_FDS   128
#define MAX_OFILES     256
#define MAX_PIPES       48
#define MAX_VMAS      1024
#define MAX_UNIX_SOCKS  32
#define MAX_EPOLL_SETS  16
#define MAX_EPOLL_FDS   64
#define MAX_FLOCKS      64
#define MAX_NAMED_FIFOS 16
#define MAX_PTYS         8
#define PTY_BUF_SZ    4096U
#define MAX_SYSV_SHM    16
#define SYSV_SHM_MAX_PAGES 64U
#define MAX_SHM_ATT     32
#define MAX_SYSV_SEM    16
#define SYSV_SEM_MAX    16
#define MAX_SYSV_MSG    16
#define SYSV_MSG_MAX    32U
#define PIPE_BUF_SZ  32768U
#define USOCK_RX_CAP 65536U

#define PROC_FREE       0
#define PROC_RUNNABLE   1
#define PROC_WAITING    2
#define PROC_ZOMBIE     3
#define PROC_WAIT_FUTEX 4
#define PROC_STOPPED    5
#define PROC_SLEEPING   6

#define WAIT_NONE       0
#define WAIT_CHILD      1
#define WAIT_PIPE       2
#define WAIT_VFORK      3
#define WAIT_FUTEX      4
#define WAIT_IO         5
#define WAIT_SLEEP      6
#define WAIT_SIG        7

#define OF_NONE        0
#define OF_FILE        1
#define OF_DIR         2
#define OF_TTY         3
#define OF_PIPE_R      4
#define OF_PIPE_W      5
#define OF_DEV_NULL    6
#define OF_DEV_ZERO    7
#define OF_DEV_URANDOM 8
#define OF_PROC_MEM    9
#define OF_SOCKET      10
#define OF_DEV_FULL    11
#define OF_UNIX_SOCK   12
#define OF_EPOLL       13
#define OF_EVENTFD     14
#define OF_TIMERFD     15
#define OF_FIFO_R      16
#define OF_FIFO_W      17
#define OF_MEMFD       18
#define OF_PTY_MASTER  19
#define OF_PTY_SLAVE   20
#define OF_NETLINK     21
#define OF_SIGNALFD    22
#define OF_INOTIFY     23
#define OF_MQUEUE      24
#define OF_PIDFD       25
#define OF_PROC_COMM   26

/* Inotify constants (Linux/m68k verified) */
#define L_IN_ACCESS        0x00000001U
#define L_IN_MODIFY        0x00000002U
#define L_IN_ATTRIB        0x00000004U
#define L_IN_CLOSE_WRITE   0x00000008U
#define L_IN_CLOSE_NOWRITE 0x00000010U
#define L_IN_OPEN          0x00000020U
#define L_IN_MOVED_FROM    0x00000040U
#define L_IN_MOVED_TO      0x00000080U
#define L_IN_CREATE        0x00000100U
#define L_IN_DELETE        0x00000200U
#define L_IN_DELETE_SELF   0x00000400U
#define L_IN_MOVE_SELF     0x00000800U
#define L_IN_Q_OVERFLOW    0x00004000U
#define L_IN_IGNORED       0x00008000U
#define L_IN_MASK_CREATE   0x10000000U
#define L_IN_MASK_ADD      0x20000000U
#define L_IN_ISDIR         0x40000000U
#define L_IN_ONESHOT       0x80000000U

#define MAX_INOTIFY_INST     8
#define MAX_INOTIFY_WATCHES 16
#define INOTIFY_BUF_CAP   4096U

#define MAX_POSIX_MQ        16
#define POSIX_MQ_MAX_MSGS   64U
#define POSIX_MQ_MAX_MSGSIZE 65536U

#define MAX_XATTRS          64
#define XATTR_MAX_VAL     4096U
#define L_XATTR_CREATE       1U
#define L_XATTR_REPLACE      2U

#define L_RESOLVE_NO_XDEV       0x01ULL
#define L_RESOLVE_NO_MAGICLINKS 0x02ULL
#define L_RESOLVE_NO_SYMLINKS   0x04ULL
#define L_RESOLVE_BENEATH       0x08ULL
#define L_RESOLVE_IN_ROOT       0x10ULL
#define L_RESOLVE_CACHED        0x20ULL
#define L_RESOLVE_ALL_MASK      0x3FULL

#define L_FUTEX_WAITERS    0x80000000U
#define L_FUTEX_OWNER_DIED 0x40000000U
#define L_FUTEX_TID_MASK   0x3FFFFFFFU

#define L_CLONE_PIDFD      0x00001000U

typedef struct {
    bool     used;
    bool     locked;
    uint32_t master_refs;
    uint32_t slave_refs;
    uint8_t *m2s;
    uint8_t *s2m;
    uint32_t m2s_r, m2s_w, m2s_cnt;
    uint32_t s2m_r, s2m_w, s2m_cnt;
    uint32_t iflag, oflag, cflag, lflag;
    uint8_t  cc[19];
    uint16_t ws_row, ws_col, ws_xpx, ws_ypx;
    uint32_t pgrp;
} pty_pair_t;

typedef struct {
    uint8_t  used;
    uint8_t  rmid;
    int32_t  key;
    uint32_t size;
    uint32_t npages;
    uint32_t nattch;
    uint32_t uid, gid, cpid, lpid;
    uint64_t atime, dtime, ctime;
    uint32_t mode;
    uint32_t frames[SYSV_SHM_MAX_PAGES];
} sysv_shm_t;

typedef struct {
    uint8_t  used;
    int      shmid;
    uint32_t urp;
    uint32_t va;
    uint32_t size;
} sysv_shm_att_t;

typedef struct {
    uint8_t  used;
    int32_t  key;
    uint32_t nsems;
    uint32_t uid, gid;
    uint64_t otime, ctime;
    uint32_t mode;
    int16_t  vals[SYSV_SEM_MAX];
    uint32_t pids[SYSV_SEM_MAX];
} sysv_sem_t;

typedef struct {
    int32_t  mtype;
    uint32_t len;
    uint8_t *data;
} sysv_msg_ent_t;

typedef struct {
    uint8_t        used;
    int32_t        key;
    uint32_t       uid, gid, cbytes, qbytes, lspid, lrpid;
    uint64_t       stime, rtime, ctime;
    uint32_t       mode;
    uint32_t       count;
    sysv_msg_ent_t msgs[SYSV_MSG_MAX];
} sysv_msg_t;

typedef struct {
    bool     used;
    uint8_t *buf;
    uint32_t rpos, wpos, count;
    int      readers, writers;
} pipe_t;

typedef struct {
    bool     used;
    int      type;          /* SOCK_STREAM, SOCK_DGRAM, or SOCK_SEQPACKET */
    bool     nonblock;
    bool     listening;
    bool     connected;
    bool     shut_rd, shut_wr, peer_fin;
    int      peer;          /* index in g_unix_socks or -1 */
    uint8_t  path_len;      /* abstract when path_len > 0 && path[0] == '\0' */
    char     path[108];
    int      accept_q[8];
    int      accept_head, accept_cnt;
    uint8_t *rx_buf;
    uint32_t rx_head, rx_tail, rx_cnt;
    int      fd_q[16];      /* SCM_RIGHTS queued ofile indices (refcnt held!) */
    int      fd_head, fd_cnt;
    uint32_t peer_pid;
    uint32_t peer_uid, peer_gid;
} unix_sock_t;

typedef struct {
    bool     used;
    int      fd;
    uint32_t events;
    uint32_t last_events;
    uint64_t data;
} epoll_item_t;

typedef struct {
    bool         used;
    epoll_item_t items[MAX_EPOLL_FDS];
} epoll_set_t;

typedef struct {
    bool     used;
    char     path[256];
    uint32_t pid;
    int16_t  ofile_idx;     /* -1 = POSIX fcntl lock, >=0 = OFD lock */
    int16_t  lock_type;     /* F_RDLCK / F_WRLCK */
    bool     is_flock;      /* true = flock(2), false = fcntl(2) */
    uint64_t start;
    uint64_t len;           /* 0 = to EOF */
} file_lock_t;

typedef struct {
    bool     used;
    char     path[256];
    int      pipe_idx;
    uint32_t mode;
    int      waiting_readers;
    int      waiting_writers;
    uint32_t r_opens;
    uint32_t w_opens;
} named_fifo_t;

typedef struct {
    int      refcnt;
    uint8_t  kind;
    uint8_t  detached;      /* 1 = unlinked while open, backed by vdata */
    uint8_t  eventfd_sem;   /* EFD_SEMAPHORE */
    uint8_t  pad0;
    uint32_t flags;
    uint64_t pos;
    int      pipe_idx;
    int      sock_id;       /* bsdsocket id (OF_SOCKET) or unix_sock id (OF_UNIX_SOCK) */
    int      aux_idx;       /* epoll_idx or fifo_idx */
    uint64_t eventfd_val;
    uint64_t timerfd_next_ms;
    uint64_t timerfd_int_ms;
    uint64_t timerfd_exp;
    uint32_t timerfd_clock;
    uint32_t sfd_mask[2];
    uint32_t memfd_seals;
    int32_t  f_owner;
    uint32_t pidfd_pid;
    char     path[256];
    char    *vdata;         /* /proc virtual file, OF_MEMFD, netlink reply, or detached OF_FILE */
    uint32_t vlen;
    uint32_t vcap;
    uint32_t *shm_frames;   /* zero-copy physical frames for OF_MEMFD MAP_SHARED */
    uint32_t shm_npages;
} ofile_t;

/* Compact 16-byte VMA entry (allocated dynamically per process so KRAM BSS stays small) */
typedef struct {
    uint32_t start;
    uint32_t end;
    uint32_t file_off;
    int16_t  ofile_idx;     /* >=0 if MAP_SHARED file mapping (refcnt held) */
    uint8_t  prot;
    uint8_t  flags;         /* bit 0 = is_anon, bit 1 = MAP_SHARED */
} vma_t;

typedef struct {
    int     refcnt;
    int16_t fds[MAX_PROC_FDS];
    uint8_t fd_cloexec[MAX_PROC_FDS];
} fd_table_t;

typedef struct {
    uint8_t  sig;
    int32_t  si_code;
    uint32_t si_pid;
    uint32_t si_uid;
    uint32_t si_val;
    int32_t  si_timerid;
    int32_t  si_overrun;
} sigq_ent_t;

typedef struct {
    bool     used;
    uint32_t owner_tgid;
    uint32_t target_tid;
    uint32_t clockid;
    int32_t  sigev_notify;
    int32_t  signo;
    uint32_t sigev_val;
    uint64_t next_ms;
    uint64_t int_ms;
    int32_t  overrun;
} posix_timer_t;

typedef struct {
    bool     used;
    uint32_t tgid;
    int16_t  sem_slot;
    uint16_t semnum;
    int16_t  adj;
} sem_undo_t;

#define MAX_PTIMERS   32
#define MAX_SEM_UNDOS 64

typedef struct {
    int         state;
    int         wait_kind;
    int         parent_idx;     /* -1 = AmigaDOS shell */
    uint32_t    pid, tgid, ppid, pgid, sid;
    uint32_t    uid, euid, suid, gid, egid, sgid;
    uint32_t    fsuid, fsgid;
    uint32_t    groups[16];
    uint8_t     ngroups;
    int32_t     priority;
    int32_t     sched_policy;
    int32_t     sched_priority;
    uint32_t    cpu_affinity;
    uint8_t     pdeathsig;
    uint8_t     dumpable;
    uint8_t     keepcaps;
    uint8_t     child_subreaper;
    uint8_t     no_new_privs;
    uint64_t    timerslack_ns;
    uint32_t    personality;
    uint32_t    cap_eff, cap_prm, cap_inh;
    uint64_t    child_ru_ms;
    uint32_t    rseq_uva;
    uint32_t    rseq_sig;
    uint16_t    pkey_mask;
    char        root_dir[128];
    bool        is_thread;
    bool        vfork_shared_vm;
    uint32_t    exit_status;    /* POSIX wait status */
    int32_t     wait_pid;
    uint32_t    wait_status_uva;
    uint32_t    wait_rusage_uva;
    uint32_t    wait_options;
    int         wait_pipe_idx;  /* >=0 waiting on pipe */
    int         wait_vfork_child; /* >=0 blocked in vfork until child exec/exit */
    uint8_t     wait_fifo_slot_plus1; /* 0 = none, else fidx + 1 */
    uint8_t     wait_fifo_dir;        /* 1 = reader, 2 = writer */
    uint32_t    wait_fifo_gen;
    uint32_t    futex_wait_urp;
    uint32_t    futex_wait_uva;
    uint32_t    futex_wait_pa;  /* physical addr for shared futexes */
    uint32_t    futex_wait_mask;
    uint64_t    futex_deadline_ms;
    uint64_t    sleep_until_ms;
    uint64_t    io_deadline_ms;
    uint8_t     io_waiting;
    uint8_t     stopped_sig;
    uint8_t     continued;
    uint8_t     ptraced;
    uint32_t    urp;
    bool        shares_vm;      /* true for CLONE_VM threads or active vfork child */
    bool        shares_fds;
    int         fd_tbl_idx;
    trapframe_t tf;
    uint8_t     fpu_state[108];
    uint32_t    brk_base, brk_cur;
    uint32_t    mmap_hint;
    uint32_t    tls_tp;
    uint32_t    clear_child_tid;
    uint32_t    robust_list;
    uint32_t    umask_val;
    uint64_t    ru_start_ms;
    uint64_t    itimer_real_next_ms;
    uint64_t    itimer_real_int_ms;
    uint64_t    rlim_cur[16];
    uint64_t    rlim_max[16];
    uint32_t    altstack_sp;
    uint32_t    altstack_size;
    uint32_t    altstack_flags;
    char        comm[32];
    char        cwd[256];
    char        exe_path[256];
    vma_t      *vmas;
    int         vma_count;
    uint8_t     sig_actions[65][20]; /* Linux/m68k kernel_sigaction blob (1..64) */
    uint32_t    sig_mask[2];         /* [0]=sigs 1..32, [1]=sigs 33..64 */
    uint32_t    sig_pending[2];
    sigq_ent_t  sig_q[8];
    uint32_t    sig_fault_addr;      /* last fault addr for SIGSEGV/SIGBUS */
    int32_t     sig_code;
    uint8_t     sigsuspend_active;
    uint32_t    sigsuspend_saved_mask[2];
    uint8_t     restartable_syscall;
    uint32_t    restart_d0;
} proc_t;

#define K68_SIGFRAME_MAGIC 0x53494752U
typedef struct {
    uint32_t    ret_pc;         /* +0   -> frame_uva + 16 */
    uint32_t    arg_sig;        /* +4 */
    uint32_t    arg_info;       /* +8   -> frame_uva + offsetof(siginfo) */
    uint32_t    arg_ucontext;   /* +12  -> frame_uva + offsetof(ucontext) */
    uint16_t    tramp[4];       /* +16: moveq #82,%d0; not.b %d0; trap #0; nop */
    uint32_t    magic;          /* +24: K68_SIGFRAME_MAGIC */
    uint32_t    saved_mask[2];  /* +28 */
    trapframe_t saved_tf;       /* +36 (80 bytes -> +116) */
    uint8_t     saved_fpu[108]; /* +116 */
    uint8_t     siginfo[128];   /* +224 (exact m68k sizeof(siginfo_t) == 128) */
    uint8_t     ucontext[544];  /* +352 (uc_stack@8, uc_mcontext@20, uc_sigmask@524) */
} k68_sigframe_t;

static proc_t         g_procs[MAX_PROCS];
static fd_table_t     g_fdtbls[MAX_PROCS];
static ofile_t        g_ofiles[MAX_OFILES];
static pipe_t         g_pipes[MAX_PIPES];
static unix_sock_t    g_unix_socks[MAX_UNIX_SOCKS];
static epoll_set_t    g_epolls[MAX_EPOLL_SETS];
static file_lock_t    g_flocks[MAX_FLOCKS];
static named_fifo_t   g_named_fifos[MAX_NAMED_FIFOS];
static pty_pair_t     g_ptys[MAX_PTYS];
static sysv_shm_t     g_sysv_shm[MAX_SYSV_SHM];
static sysv_shm_att_t g_sysv_att[MAX_SHM_ATT];
static sysv_sem_t     g_sysv_sem[MAX_SYSV_SEM];
static sysv_msg_t     g_sysv_msg[MAX_SYSV_MSG];
static posix_timer_t  g_ptimers[MAX_PTIMERS];
static sem_undo_t     g_sem_undos[MAX_SEM_UNDOS];
typedef struct {
    bool     used;
    int32_t  wd;
    uint32_t mask;
    char     path[256];
} inotify_watch_t;

typedef struct {
    bool             used;
    int32_t          next_wd;
    inotify_watch_t *watches;
    uint8_t         *ev_buf;
    uint32_t         ev_head, ev_tail, ev_cnt, ev_cap;
} inotify_inst_t;

typedef struct {
    uint32_t prio;
    uint32_t len;
    uint8_t *data;
} posix_mq_msg_t;

typedef struct {
    bool            used;
    bool            unlinked;
    char            name[64];
    uint32_t        mode;
    uint32_t        maxmsg;
    uint32_t        msgsize;
    uint32_t        curmsgs;
    int             open_refs;
    posix_mq_msg_t *msgs;
    int             notify_proc_idx;
    int             notify_signo;
    int             notify_method;
    uint32_t        notify_val;
} posix_mq_t;

typedef struct {
    bool     used;
    char     path[128];
    char     name[64];
    uint8_t *val;
    uint32_t len;
} xattr_ent_t;

static inotify_inst_t g_inotify[MAX_INOTIFY_INST];
static uint32_t       g_inotify_cookie = 1U;
static posix_mq_t     g_posix_mq[MAX_POSIX_MQ];
static xattr_ent_t    g_xattrs[MAX_XATTRS];
static char           g_hostname[65] = "amiga060";
static char           g_domainname[65] = "(none)";
static int64_t        g_rt_offset_sec = 0;
static int            g_cur_proc = -1;
static uint32_t       g_next_pid = 10;
static volatile uint32_t g_timer_ticks = 0;

static uint32_t posix_rt_now_sec(void) {
    int64_t v = (int64_t)k68_rtc_now_sec() + g_rt_offset_sec;
    return (v < 0) ? 0U : (uint32_t)v;
}
int g_last_user_rc = 0;

/* Termios state shared by OF_TTY console descriptors */
static uint32_t g_tty_iflag = L_ICRNL | 0x0400U;
static uint32_t g_tty_oflag = L_OPOST | L_ONLCR;
static uint32_t g_tty_cflag = 0x00BFU;
static uint32_t g_tty_lflag = L_ISIG | L_ICANON | L_ECHO | 0x8030U;
static uint8_t  g_tty_cc[19] = { 3, 28, 127, 21, 4, 0, 1, 0, 17, 19, 26, 0, 18, 15, 23, 22, 0, 0, 0 };
static uint16_t g_tty_ws[4] = { 25, 80, 640, 400 };
static char     g_tty_line[512];
static uint32_t g_tty_lpos = 0, g_tty_llen = 0;

static uint64_t k68_now_ms(void) {
    uint32_t lo = pv_r32(KPV_RTC_BASE + 0x08);
    uint32_t hi = pv_r32(KPV_RTC_BASE + 0x0C);
    uint32_t lo2 = pv_r32(KPV_RTC_BASE + 0x08);
    if (lo2 < lo) hi = pv_r32(KPV_RTC_BASE + 0x0C);
    return ((uint64_t)hi << 32) | (uint64_t)lo2;
}

uint64_t k68_uptime_ms(void) {
    return k68_now_ms();
}

/* Clean-room 20-round ChaCha20 CSPRNG */
static uint32_t g_csprng_key[8];
static uint32_t g_csprng_ctr = 1U;
static uint32_t g_csprng_nonce[3];
static uint8_t  g_csprng_buf[64];
static size_t   g_csprng_pos = 64U;
static bool     g_csprng_seeded = false;

static uint32_t chacha_rotl(uint32_t v, int s) { return (v << s) | (v >> (32 - s)); }

static void chacha_qr(uint32_t *x, int a, int b, int c, int d) {
    x[a] += x[b]; x[d] = chacha_rotl(x[d] ^ x[a], 16);
    x[c] += x[d]; x[b] = chacha_rotl(x[b] ^ x[c], 12);
    x[a] += x[b]; x[d] = chacha_rotl(x[d] ^ x[a], 8);
    x[c] += x[d]; x[b] = chacha_rotl(x[b] ^ x[c], 7);
}

static void csprng_block(uint8_t out[64]) {
    uint32_t s[16] = {
        0x61707865U, 0x3320646EU, 0x79622D32U, 0x6B206574U,
        g_csprng_key[0], g_csprng_key[1], g_csprng_key[2], g_csprng_key[3],
        g_csprng_key[4], g_csprng_key[5], g_csprng_key[6], g_csprng_key[7],
        g_csprng_ctr++, g_csprng_nonce[0], g_csprng_nonce[1], g_csprng_nonce[2]
    };
    uint32_t w[16];
    for (int i = 0; i < 16; i++) w[i] = s[i];
    for (int r = 0; r < 10; r++) {
        chacha_qr(w, 0, 4, 8, 12); chacha_qr(w, 1, 5, 9, 13);
        chacha_qr(w, 2, 6, 10, 14); chacha_qr(w, 3, 7, 11, 15);
        chacha_qr(w, 0, 5, 10, 15); chacha_qr(w, 1, 6, 11, 12);
        chacha_qr(w, 2, 7, 8, 13); chacha_qr(w, 3, 4, 9, 14);
    }
    for (int i = 0; i < 16; i++) {
        uint32_t v = w[i] + s[i];
        out[i * 4 + 0] = (uint8_t)(v & 0xFFU);
        out[i * 4 + 1] = (uint8_t)((v >> 8) & 0xFFU);
        out[i * 4 + 2] = (uint8_t)((v >> 16) & 0xFFU);
        out[i * 4 + 3] = (uint8_t)((v >> 24) & 0xFFU);
    }
}

static void csprng_stir(void) {
    uint64_t ms = k68_now_ms();
    uint32_t sec = k68_rtc_now_sec();
    uint32_t sp_mix = (uint32_t)(uintptr_t)&ms;
    uint32_t ent[8] = {
        (uint32_t)ms, (uint32_t)(ms >> 32), sec, (uint32_t)g_timer_ticks,
        g_next_pid, sp_mix, pv_r32(KPV_RTC_BASE + 0x08) ^ 0x68060314U, g_csprng_ctr ^ 0xA5A55A5AU
    };
    for (int i = 0; i < 8; i++) {
        g_csprng_key[i] ^= ent[i] + 0x9E3779B9U * (uint32_t)(i + 1);
    }
    g_csprng_nonce[0] ^= sec ^ (uint32_t)ms;
    g_csprng_nonce[1] ^= (uint32_t)g_timer_ticks;
    g_csprng_nonce[2] ^= sp_mix;
    g_csprng_seeded = true;
}

static void csprng_fill(uint8_t *out, size_t n) {
    if (!g_csprng_seeded) csprng_stir();
    else {
        uint32_t t = (uint32_t)k68_now_ms();
        g_csprng_key[0] ^= t;
        g_csprng_nonce[0] ^= (uint32_t)g_timer_ticks;
    }
    size_t off = 0;
    while (off < n) {
        if (g_csprng_pos >= sizeof(g_csprng_buf)) {
            csprng_block(g_csprng_buf);
            g_csprng_pos = 0U;
        }
        size_t take = sizeof(g_csprng_buf) - g_csprng_pos;
        if (take > n - off) take = n - off;
        k68_memcpy(out + off, g_csprng_buf + g_csprng_pos, take);
        g_csprng_pos += take;
        off += take;
    }
}

void sched68_init(void) {
    for (int i = 0; i < MAX_PTYS; i++) {
        if (g_ptys[i].m2s) k68_free(g_ptys[i].m2s);
        if (g_ptys[i].s2m) k68_free(g_ptys[i].s2m);
    }
    for (int i = 0; i < MAX_SYSV_MSG; i++) {
        for (uint32_t j = 0; j < g_sysv_msg[i].count; j++) {
            if (g_sysv_msg[i].msgs[j].data) k68_free(g_sysv_msg[i].msgs[j].data);
        }
    }
    for (int i = 0; i < MAX_INOTIFY_INST; i++) {
        if (g_inotify[i].watches) k68_free(g_inotify[i].watches);
        if (g_inotify[i].ev_buf) k68_free(g_inotify[i].ev_buf);
    }
    for (int i = 0; i < MAX_POSIX_MQ; i++) {
        if (g_posix_mq[i].msgs) {
            for (uint32_t j = 0; j < g_posix_mq[i].curmsgs; j++) {
                if (g_posix_mq[i].msgs[j].data) k68_free(g_posix_mq[i].msgs[j].data);
            }
            k68_free(g_posix_mq[i].msgs);
        }
    }
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (g_xattrs[i].val) k68_free(g_xattrs[i].val);
    }
    k68_memset(g_inotify, 0, sizeof(g_inotify));
    k68_memset(g_posix_mq, 0, sizeof(g_posix_mq));
    k68_memset(g_xattrs, 0, sizeof(g_xattrs));
    g_inotify_cookie = 1U;
    k68_memset(g_procs, 0, sizeof(g_procs));
    k68_memset(g_fdtbls, 0, sizeof(g_fdtbls));
    k68_memset(g_ofiles, 0, sizeof(g_ofiles));
    k68_memset(g_pipes, 0, sizeof(g_pipes));
    k68_memset(g_unix_socks, 0, sizeof(g_unix_socks));
    k68_memset(g_epolls, 0, sizeof(g_epolls));
    k68_memset(g_flocks, 0, sizeof(g_flocks));
    k68_memset(g_named_fifos, 0, sizeof(g_named_fifos));
    k68_memset(g_ptys, 0, sizeof(g_ptys));
    k68_memset(g_sysv_shm, 0, sizeof(g_sysv_shm));
    k68_memset(g_sysv_att, 0, sizeof(g_sysv_att));
    k68_memset(g_sysv_sem, 0, sizeof(g_sysv_sem));
    k68_memset(g_sysv_msg, 0, sizeof(g_sysv_msg));
    k68_memset(g_ptimers, 0, sizeof(g_ptimers));
    k68_memset(g_sem_undos, 0, sizeof(g_sem_undos));
    for (int i = 0; i < MAX_PROCS; i++) g_procs[i].fd_tbl_idx = -1;
    for (int i = 0; i < MAX_UNIX_SOCKS; i++) g_unix_socks[i].peer = -1;
    k68_strcpy(g_hostname, "amiga060");
    k68_strcpy(g_domainname, "(none)");
    g_rt_offset_sec = 0;
    g_tty_ws[0] = 25; g_tty_ws[1] = 80; g_tty_ws[2] = 640; g_tty_ws[3] = 400;
    g_tty_lpos = g_tty_llen = 0;
    g_csprng_seeded = false;
    g_csprng_pos = sizeof(g_csprng_buf);
    g_csprng_ctr = 1U;
    g_cur_proc = -1;
    g_next_pid = 10;
    g_last_user_rc = 0;
}

static uint64_t abs_ms_to_mono_deadline(uint32_t clockid, uint64_t abs_ms, uint64_t mono_now) {
    if (clockid == 0 || clockid == 5 /* CLOCK_REALTIME / COARSE */) {
        uint64_t wall_ms = (uint64_t)posix_rt_now_sec() * 1000ULL + (mono_now % 1000ULL);
        return (abs_ms <= wall_ms) ? mono_now : (mono_now + (abs_ms - wall_ms));
    }
    return (abs_ms <= mono_now) ? mono_now : abs_ms;
}

static void proc_sigq_push(proc_t *t, int sig, int32_t si_code, uint32_t si_pid, uint32_t si_uid,
                           uint32_t si_val, int32_t si_timerid, int32_t si_overrun) {
    if (!t || sig < 1 || sig > 64) return;
    int slot = -1;
    for (int i = 0; i < 8; i++) {
        if (t->sig_q[i].sig == 0) { slot = i; break; }
    }
    if (slot < 0) slot = 0;
    t->sig_q[slot].sig = (uint8_t)sig;
    t->sig_q[slot].si_code = si_code;
    t->sig_q[slot].si_pid = si_pid;
    t->sig_q[slot].si_uid = si_uid;
    t->sig_q[slot].si_val = si_val;
    t->sig_q[slot].si_timerid = si_timerid;
    t->sig_q[slot].si_overrun = si_overrun;
}

static bool proc_sigq_pop(proc_t *t, int sig, sigq_ent_t *out) {
    if (!t || sig < 1 || sig > 64) return false;
    for (int i = 0; i < 8; i++) {
        if (t->sig_q[i].sig == (uint8_t)sig) {
            if (out) *out = t->sig_q[i];
            t->sig_q[i].sig = 0;
            return true;
        }
    }
    return false;
}

static void ptimer_delete_owner(uint32_t tgid) {
    for (int i = 0; i < MAX_PTIMERS; i++) {
        if (g_ptimers[i].used && g_ptimers[i].owner_tgid == tgid) {
            g_ptimers[i].used = false;
        }
    }
}

static void sem_undo_clear_slot(int sem_slot) {
    for (int i = 0; i < MAX_SEM_UNDOS; i++) {
        if (g_sem_undos[i].used && g_sem_undos[i].sem_slot == sem_slot) {
            g_sem_undos[i].used = false;
        }
    }
}

static void sem_undo_record(uint32_t tgid, int sem_slot, uint16_t semnum, int16_t op) {
    if (op == 0) return;
    int free_s = -1;
    for (int i = 0; i < MAX_SEM_UNDOS; i++) {
        sem_undo_t *u = &g_sem_undos[i];
        if (u->used && u->tgid == tgid && u->sem_slot == sem_slot && u->semnum == semnum) {
            int32_t na = (int32_t)u->adj - (int32_t)op;
            if (na == 0) u->used = false;
            else u->adj = (int16_t)(na > 32767 ? 32767 : (na < -32768 ? -32768 : na));
            return;
        }
        if (!u->used && free_s < 0) free_s = i;
    }
    if (free_s >= 0) {
        g_sem_undos[free_s].used = true;
        g_sem_undos[free_s].tgid = tgid;
        g_sem_undos[free_s].sem_slot = (int16_t)sem_slot;
        g_sem_undos[free_s].semnum = semnum;
        g_sem_undos[free_s].adj = (int16_t)(-op);
    }
}

static void wake_io_waiters(void);
static void sem_undo_revert_tgid(uint32_t tgid) {
    bool changed = false;
    for (int i = 0; i < MAX_SEM_UNDOS; i++) {
        sem_undo_t *u = &g_sem_undos[i];
        if (!u->used || u->tgid != tgid) continue;
        if (u->sem_slot >= 0 && u->sem_slot < MAX_SYSV_SEM && g_sysv_sem[u->sem_slot].used &&
            u->semnum < g_sysv_sem[u->sem_slot].nsems) {
            int32_t nv = (int32_t)g_sysv_sem[u->sem_slot].vals[u->semnum] + (int32_t)u->adj;
            if (nv < 0) nv = 0;
            if (nv > 32767) nv = 32767;
            g_sysv_sem[u->sem_slot].vals[u->semnum] = (int16_t)nv;
            changed = true;
        }
        u->used = false;
    }
    if (changed) wake_io_waiters();
}

static void proc_wake_for_signal(proc_t *q, int sig) {
    if (!q || sig < 1 || sig > 64) return;
    if (q->state == PROC_WAITING && q->wait_kind == WAIT_IO) {
        q->wait_kind = WAIT_NONE;
        q->state = PROC_RUNNABLE;
        return;
    }
    int w = (sig - 1) >> 5;
    uint32_t bit = 1U << ((sig - 1) & 31);
    if ((q->sig_mask[w] & bit) != 0 && sig != 9 && sig != 19) return;
    if (q->state == PROC_SLEEPING ||
        (q->state == PROC_WAITING && (q->wait_kind == WAIT_PIPE || q->wait_kind == WAIT_CHILD))) {
        if (q->state == PROC_WAITING && q->wait_kind == WAIT_PIPE) {
            q->restart_d0 = q->tf.d[0];
            q->tf.pc += 2;
            q->io_waiting = 0;
            q->io_deadline_ms = 0;
        } else if (q->state == PROC_WAITING && q->wait_kind == WAIT_CHILD) {
            q->restart_d0 = q->tf.d[0];
            q->restartable_syscall = 1;
        }
        q->wait_pipe_idx = -1;
        q->wait_kind = WAIT_NONE;
        q->sleep_until_ms = 0;
        q->tf.d[0] = (uint32_t)-EINTR;
        q->state = PROC_RUNNABLE;
    }
}

static void proc_set_sig_pending(proc_t *t, int sig);
static void check_timers_and_sleepers(void) {
    uint64_t now = k68_now_ms();
    for (int i = 0; i < MAX_OFILES; i++) {
        ofile_t *of = &g_ofiles[i];
        if (of->refcnt > 0 && of->kind == OF_TIMERFD && of->timerfd_next_ms && now >= of->timerfd_next_ms) {
            if (of->timerfd_int_ms > 0) {
                uint64_t cnt = 1ULL + (now - of->timerfd_next_ms) / of->timerfd_int_ms;
                of->timerfd_exp += cnt;
                of->timerfd_next_ms += cnt * of->timerfd_int_ms;
            } else {
                of->timerfd_exp++;
                of->timerfd_next_ms = 0;
            }
        }
    }
    for (int i = 0; i < MAX_PTIMERS; i++) {
        posix_timer_t *pt = &g_ptimers[i];
        if (!pt->used || !pt->next_ms || now < pt->next_ms) continue;
        int32_t exp = 1;
        if (pt->int_ms > 0) {
            uint64_t cnt = 1ULL + (now - pt->next_ms) / pt->int_ms;
            if (cnt > 0x7FFFFFFFU) cnt = 0x7FFFFFFFU;
            exp = (int32_t)cnt;
            pt->next_ms += cnt * pt->int_ms;
            pt->overrun += (exp - 1);
        } else {
            pt->next_ms = 0;
        }
        if (pt->sigev_notify != L_SIGEV_NONE && pt->signo >= 1 && pt->signo <= 64) {
            proc_t *tgt = NULL;
            for (int j = 0; j < MAX_PROCS; j++) {
                proc_t *q = &g_procs[j];
                if (q->state == PROC_FREE || q->state == PROC_ZOMBIE) continue;
                if (pt->sigev_notify == L_SIGEV_THREAD_ID && q->pid == pt->target_tid) { tgt = q; break; }
                if (pt->sigev_notify != L_SIGEV_THREAD_ID && q->tgid == pt->owner_tgid) { tgt = q; break; }
            }
            if (tgt) {
                proc_sigq_push(tgt, pt->signo, L_SI_TIMER, tgt->tgid, tgt->uid, pt->sigev_val, i + 1, pt->overrun);
                proc_set_sig_pending(tgt, pt->signo);
                proc_wake_for_signal(tgt, pt->signo);
            }
        }
    }
    for (int i = 0; i < MAX_PROCS; i++) {
        proc_t *q = &g_procs[i];
        if (q->state == PROC_FREE || q->state == PROC_ZOMBIE) continue;
        if (q->itimer_real_next_ms && now >= q->itimer_real_next_ms) {
            proc_set_sig_pending(q, 14 /* SIGALRM */);
            if (q->itimer_real_int_ms > 0) {
                q->itimer_real_next_ms = now + q->itimer_real_int_ms;
            } else {
                q->itimer_real_next_ms = 0;
            }
            if (((q->sig_mask[0] & (1U << 13)) == 0) &&
                (q->state == PROC_SLEEPING ||
                 (q->state == PROC_WAITING && (q->wait_kind == WAIT_PIPE || q->wait_kind == WAIT_CHILD)))) {
                proc_wake_for_signal(q, 14);
                continue;
            }
        }
        if (q->state == PROC_SLEEPING && q->wait_kind == WAIT_SLEEP && now >= q->sleep_until_ms) {
            q->wait_kind = WAIT_NONE;
            q->sleep_until_ms = 0;
            q->tf.d[0] = 0;
            q->state = PROC_RUNNABLE;
        } else if (q->state == PROC_SLEEPING && q->wait_kind == WAIT_SIG &&
                   q->sleep_until_ms && now >= q->sleep_until_ms) {
            q->wait_kind = WAIT_NONE;
            q->sleep_until_ms = 0;
            q->tf.d[0] = (uint32_t)-EAGAIN;
            q->state = PROC_RUNNABLE;
        } else if (q->state == PROC_WAIT_FUTEX && q->futex_deadline_ms && now >= q->futex_deadline_ms) {
            q->wait_kind = WAIT_NONE;
            q->futex_wait_urp = q->futex_wait_uva = q->futex_wait_pa = 0;
            q->futex_deadline_ms = 0;
            q->tf.d[0] = (uint32_t)-ETIMEDOUT;
            q->state = PROC_RUNNABLE;
        } else if (q->state == PROC_WAITING && q->wait_kind == WAIT_IO) {
            q->wait_kind = WAIT_NONE;
            q->state = PROC_RUNNABLE;
        }
    }
}

void k68_timer_tick(void) {
    g_timer_ticks++;
    if (g_sysbase) g_sysbase->Elapsed = g_timer_ticks;
    check_timers_and_sleepers();
}

#define VMA_FLAG_ANON   0x01U
#define VMA_FLAG_SHARED 0x02U

typedef struct {
    bool     used;
    char     path[256];
    uint32_t file_size;
} shared_map_t;

static shared_map_t g_smaps[32];

static int smap_alloc(const char *path, uint32_t file_size) {
    for (int i = 0; i < 32; i++) {
        if (!g_smaps[i].used) {
            g_smaps[i].used = true;
            k68_strncpy(g_smaps[i].path, path, sizeof(g_smaps[i].path) - 1);
            g_smaps[i].file_size = file_size;
            return i;
        }
    }
    return -1;
}

static bool smap_referenced(int sid) {
    if (sid < 0 || sid >= 32) return false;
    for (int i = 0; i < MAX_PROCS; i++) {
        proc_t *p = &g_procs[i];
        if (p->state == PROC_FREE || p->state == PROC_ZOMBIE || !p->vmas) continue;
        for (int j = 0; j < p->vma_count; j++) {
            if (p->vmas[j].ofile_idx == sid) return true;
        }
    }
    return false;
}

static void smap_sync_vma(proc_t *p, uint32_t start, uint32_t end) {
    if (!p || !p->vmas) return;
    for (int j = 0; j < p->vma_count; j++) {
        vma_t *v = &p->vmas[j];
        if (!(v->flags & VMA_FLAG_SHARED) || (v->flags & VMA_FLAG_ANON) || v->ofile_idx < 0 || v->ofile_idx >= 32)
            continue;
        if (!(v->prot & L_PROT_WRITE)) continue;
        uint32_t s = (v->start > start) ? v->start : start;
        uint32_t e = (v->end < end) ? v->end : end;
        if (e <= s) continue;
        shared_map_t *sm = &g_smaps[v->ofile_idx];
        if (!sm->used || !sm->path[0]) continue;
        uint32_t foff_base = v->file_off + (s - v->start);
        uint32_t max_len = e - s;
        fs_stat_t st;
        if (vfs_stat(sm->path, &st) == 0 && st.size > foff_base) {
            uint64_t avail = st.size - foff_base;
            if (max_len > avail) max_len = (uint32_t)avail;
        } else if (sm->file_size > foff_base) {
            uint32_t avail = sm->file_size - foff_base;
            if (max_len > avail) max_len = avail;
        } else {
            continue;
        }
        uint32_t done = 0;
        while (done < max_len) {
            uint32_t va = s + done;
            uint32_t pg_rem = PAGE_SZ - (va & (PAGE_SZ - 1U));
            uint32_t ch = (max_len - done) < pg_rem ? (max_len - done) : pg_rem;
            uint32_t pa = mmu68_translate_pa(p->urp, va);
            if (pa) {
                uint32_t wr = 0;
                vfs_write_at(sm->path, foff_base + done, k68_phys_to_kva(pa), ch, &wr);
            }
            done += ch;
        }
    }
}

static void smap_gc(void) {
    for (int i = 0; i < 32; i++) {
        if (g_smaps[i].used && !smap_referenced(i)) {
            g_smaps[i].used = false;
            g_smaps[i].path[0] = '\0';
        }
    }
}

static int ofile_alloc(uint8_t kind) {
    for (int i = 0; i < MAX_OFILES; i++) {
        if (g_ofiles[i].refcnt == 0) {
            k68_memset(&g_ofiles[i], 0, sizeof(ofile_t));
            g_ofiles[i].refcnt = 1;
            g_ofiles[i].kind = kind;
            g_ofiles[i].pipe_idx = -1;
            g_ofiles[i].sock_id = -1;
            g_ofiles[i].aux_idx = -1;
            return i;
        }
    }
    return -1;
}

static ofile_t *proc_get_of(proc_t *p, int fd);
static void wake_pipe_waiters(int pidx) {
    if (pidx < 0 || pidx >= MAX_PIPES) return;
    if (g_pipes[pidx].count == 0 || g_pipes[pidx].count >= PIPE_BUF_SZ) {
        for (int ei = 0; ei < MAX_EPOLL_SETS; ei++) {
            if (!g_epolls[ei].used) continue;
            for (int k = 0; k < MAX_EPOLL_FDS; k++) {
                epoll_item_t *it = &g_epolls[ei].items[k];
                if (!it->used || !(it->events & L_EPOLLET)) continue;
                for (int pi = 0; pi < MAX_PROCS; pi++) {
                    if (g_procs[pi].state == PROC_FREE) continue;
                    ofile_t *fof = proc_get_of(&g_procs[pi], it->fd);
                    if (fof && fof->pipe_idx == pidx) {
                        if (g_pipes[pidx].count == 0) it->last_events &= ~L_EPOLLIN;
                        if (g_pipes[pidx].count >= PIPE_BUF_SZ) it->last_events &= ~L_EPOLLOUT;
                        break;
                    }
                }
            }
        }
    }
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].state == PROC_WAITING &&
            ((g_procs[i].wait_kind == WAIT_PIPE && g_procs[i].wait_pipe_idx == pidx) ||
             g_procs[i].wait_kind == WAIT_IO)) {
            g_procs[i].wait_pipe_idx = -1;
            g_procs[i].wait_kind = WAIT_NONE;
            g_procs[i].state = PROC_RUNNABLE;
        }
    }
}

static void wake_io_waiters(void) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].state == PROC_WAITING && g_procs[i].wait_kind == WAIT_IO) {
            g_procs[i].wait_kind = WAIT_NONE;
            g_procs[i].state = PROC_RUNNABLE;
        }
    }
}

static void pty_free(int pi) {
    if (pi < 0 || pi >= MAX_PTYS) return;
    if (g_ptys[pi].m2s) k68_free(g_ptys[pi].m2s);
    if (g_ptys[pi].s2m) k68_free(g_ptys[pi].s2m);
    k68_memset(&g_ptys[pi], 0, sizeof(pty_pair_t));
}

static int pty_alloc(void) {
    for (int i = 0; i < MAX_PTYS; i++) {
        if (!g_ptys[i].used) {
            uint8_t *m2s = (uint8_t *)k68_zalloc(PTY_BUF_SZ);
            uint8_t *s2m = (uint8_t *)k68_zalloc(PTY_BUF_SZ);
            if (!m2s || !s2m) {
                if (m2s) k68_free(m2s);
                if (s2m) k68_free(s2m);
                return -1;
            }
            k68_memset(&g_ptys[i], 0, sizeof(pty_pair_t));
            g_ptys[i].used = true;
            g_ptys[i].locked = true;
            g_ptys[i].m2s = m2s;
            g_ptys[i].s2m = s2m;
            g_ptys[i].iflag = g_tty_iflag;
            g_ptys[i].oflag = g_tty_oflag;
            g_ptys[i].cflag = g_tty_cflag;
            g_ptys[i].lflag = g_tty_lflag;
            k68_memcpy(g_ptys[i].cc, g_tty_cc, 19);
            g_ptys[i].ws_row = 25;
            g_ptys[i].ws_col = 80;
            g_ptys[i].ws_xpx = 640;
            g_ptys[i].ws_ypx = 400;
            return i;
        }
    }
    return -1;
}

static void pty_release(ofile_t *of) {
    int pi = of->aux_idx;
    if (pi < 0 || pi >= MAX_PTYS || !g_ptys[pi].used) return;
    if (of->kind == OF_PTY_MASTER && g_ptys[pi].master_refs > 0) g_ptys[pi].master_refs--;
    if (of->kind == OF_PTY_SLAVE && g_ptys[pi].slave_refs > 0) g_ptys[pi].slave_refs--;
    wake_io_waiters();
    if (g_ptys[pi].master_refs == 0 && g_ptys[pi].slave_refs == 0) {
        pty_free(pi);
    }
}

static int usock_alloc(int type) {
    for (int i = 0; i < MAX_UNIX_SOCKS; i++) {
        if (!g_unix_socks[i].used) {
            k68_memset(&g_unix_socks[i], 0, sizeof(unix_sock_t));
            g_unix_socks[i].used = true;
            g_unix_socks[i].type = type;
            g_unix_socks[i].peer = -1;
            return i;
        }
    }
    return -1;
}

static unix_sock_t *usock_get(int id) {
    if (id < 0 || id >= MAX_UNIX_SOCKS || !g_unix_socks[id].used) return NULL;
    return &g_unix_socks[id];
}

static int usock_ensure_buf(unix_sock_t *u) {
    if (!u->rx_buf) {
        u->rx_buf = (uint8_t *)k68_malloc(USOCK_RX_CAP);
        if (!u->rx_buf) return -ENOMEM;
    }
    return 0;
}

static int usock_rx_push(unix_sock_t *u, const uint8_t *data, uint32_t len) {
    if (!len) return 0;
    if (usock_ensure_buf(u) != 0) return -ENOMEM;
    if (len > USOCK_RX_CAP - u->rx_cnt) return -EAGAIN;
    uint32_t done = 0;
    while (done < len) {
        uint32_t ch = USOCK_RX_CAP - u->rx_tail;
        if (ch > len - done) ch = len - done;
        k68_memcpy(u->rx_buf + u->rx_tail, data + done, ch);
        u->rx_tail = (u->rx_tail + ch) % USOCK_RX_CAP;
        u->rx_cnt += ch;
        done += ch;
    }
    wake_io_waiters();
    return (int)done;
}

static uint32_t usock_rx_peek(const unix_sock_t *u, uint8_t *dst, uint32_t len) {
    if (!u->rx_buf || u->rx_cnt == 0 || !len) return 0;
    uint32_t n = len < u->rx_cnt ? len : u->rx_cnt;
    uint32_t pos = u->rx_head, done = 0;
    while (done < n) {
        uint32_t ch = USOCK_RX_CAP - pos;
        if (ch > n - done) ch = n - done;
        k68_memcpy(dst + done, u->rx_buf + pos, ch);
        pos = (pos + ch) % USOCK_RX_CAP;
        done += ch;
    }
    return done;
}

static uint32_t usock_rx_pop(unix_sock_t *u, uint8_t *dst, uint32_t len, bool peek) {
    if (peek) return usock_rx_peek(u, dst, len);
    if (!u->rx_buf || u->rx_cnt == 0 || !len) return 0;
    uint32_t n = len < u->rx_cnt ? len : u->rx_cnt;
    uint32_t done = 0;
    while (done < n) {
        uint32_t ch = USOCK_RX_CAP - u->rx_head;
        if (ch > n - done) ch = n - done;
        if (dst) k68_memcpy(dst + done, u->rx_buf + u->rx_head, ch);
        u->rx_head = (u->rx_head + ch) % USOCK_RX_CAP;
        u->rx_cnt -= ch;
        done += ch;
    }
    wake_io_waiters();
    return done;
}

static int usock_dgram_push(unix_sock_t *u, int from_id, const uint8_t *data, uint32_t len) {
    if (len > 4096U) return -EMSGSIZE;
    if (usock_ensure_buf(u) != 0) return -ENOMEM;
    uint32_t need = 4U + len;
    if (need > USOCK_RX_CAP - u->rx_cnt) return -EAGAIN;
    uint8_t hdr[4];
    fs_wr16be(hdr + 0, (uint16_t)(from_id >= 0 ? from_id : 0xFFFF));
    fs_wr16be(hdr + 2, (uint16_t)len);
    usock_rx_push(u, hdr, 4);
    if (len) usock_rx_push(u, data, len);
    return (int)len;
}

static int usock_dgram_pop(unix_sock_t *u, int *from_id_out, uint8_t *dst, uint32_t max_len, bool peek) {
    if (!u->rx_buf || u->rx_cnt < 4U) return -EAGAIN;
    uint8_t hdr[4];
    usock_rx_peek(u, hdr, 4);
    uint16_t fid = fs_rd16be(hdr + 0);
    uint16_t dlen = fs_rd16be(hdr + 2);
    if (from_id_out) *from_id_out = (fid == 0xFFFFU) ? -1 : (int)fid;
    if (u->rx_cnt < 4U + dlen) return -EAGAIN;
    uint32_t copy_n = dlen < max_len ? dlen : max_len;
    if (peek) {
        uint32_t pos = (u->rx_head + 4U) % USOCK_RX_CAP, done = 0;
        while (done < copy_n) {
            uint32_t ch = USOCK_RX_CAP - pos;
            if (ch > copy_n - done) ch = copy_n - done;
            k68_memcpy(dst + done, u->rx_buf + pos, ch);
            pos = (pos + ch) % USOCK_RX_CAP;
            done += ch;
        }
        return (int)copy_n;
    }
    usock_rx_pop(u, NULL, 4, false);
    if (copy_n) usock_rx_pop(u, dst, copy_n, false);
    if (dlen > copy_n) usock_rx_pop(u, NULL, dlen - copy_n, false);
    return (int)copy_n;
}

static uint32_t usock_dgram_peek_len(const unix_sock_t *u) {
    if (!u->rx_buf || u->rx_cnt < 4U) return 0;
    uint8_t hdr[4];
    usock_rx_peek(u, hdr, 4);
    return (uint32_t)fs_rd16be(hdr + 2);
}

static int usock_poll_events(int uid) {
    unix_sock_t *u = usock_get(uid);
    if (!u) return 0x20; /* POLLNVAL */
    int ev = 0;
    if (u->listening) {
        if (u->accept_cnt > 0) ev |= 0x01;
        return ev;
    }
    if (u->rx_cnt > 0 || u->fd_cnt > 0 || u->peer_fin || u->shut_rd) ev |= 0x01;
    if (!u->shut_wr && (u->type == L_SOCK_STREAM || u->type == L_SOCK_SEQPACKET) && u->connected) {
        unix_sock_t *peer = usock_get(u->peer);
        if (peer && !peer->shut_rd && peer->rx_cnt < USOCK_RX_CAP) ev |= 0x04;
    } else if (u->type == L_SOCK_DGRAM && !u->shut_wr) {
        ev |= 0x04;
    }
    if (u->peer_fin) ev |= 0x10; /* POLLHUP */
    return ev;
}

static void ofile_put(int idx);
static void usock_close(int uid) {
    unix_sock_t *u = usock_get(uid);
    if (!u) return;
    if (u->peer >= 0) {
        unix_sock_t *peer = usock_get(u->peer);
        if (peer && peer->peer == uid) {
            peer->peer_fin = true;
            peer->peer = -1;
        }
    }
    while (u->fd_cnt > 0) {
        int ofi = u->fd_q[u->fd_head];
        u->fd_head = (u->fd_head + 1) % 16;
        u->fd_cnt--;
        if (ofi >= 0) ofile_put(ofi);
    }
    if (u->rx_buf) { k68_free(u->rx_buf); u->rx_buf = NULL; }
    k68_memset(u, 0, sizeof(*u));
    u->peer = -1;
    wake_io_waiters();
}

static int usock_find_by_addr(const char *addr, uint8_t len) {
    if (!addr || len == 0) return -1;
    int non_listen_match = -1;
    for (int i = 0; i < MAX_UNIX_SOCKS; i++) {
        if (g_unix_socks[i].used && g_unix_socks[i].path_len == len) {
            bool eq = true;
            for (uint8_t k = 0; k < len; k++) {
                if (g_unix_socks[i].path[k] != addr[k]) { eq = false; break; }
            }
            if (eq) {
                if (g_unix_socks[i].listening) return i;
                if (non_listen_match < 0) non_listen_match = i;
            }
        }
    }
    return non_listen_match;
}

static uint8_t usock_parse_sa(const uint8_t *sa, uint32_t al, char out[108]) {
    if (al < 3U) return 0;
    uint32_t avail = al - 2U;
    if (avail > 108U) avail = 108U;
    if (sa[2] == '\0') {
        k68_memcpy(out, sa + 2, avail);
        return (uint8_t)avail;
    }
    uint32_t n = 0;
    while (n < avail && sa[2 + n] != '\0') { out[n] = (char)sa[2 + n]; n++; }
    if (n < 108U) out[n++] = '\0';
    return (uint8_t)n;
}

static int usock_find_by_path(const char *path) {
    if (!path || !path[0]) return -1;
    size_t l = k68_strlen(path) + 1U;
    if (l > 108U) l = 108U;
    return usock_find_by_addr(path, (uint8_t)l);
}

static uint32_t usock_build_sa(const unix_sock_t *u, uint8_t sa[110]) {
    k68_memset(sa, 0, 110);
    fs_wr16be(sa, L_AF_UNIX);
    if (!u || u->path_len == 0) return 2U;
    uint32_t pl = u->path_len > 108U ? 108U : u->path_len;
    k68_memcpy(sa + 2, u->path, pl);
    return 2U + pl;
}

static int fifo_find_by_path(const char *path) {
    for (int i = 0; i < MAX_NAMED_FIFOS; i++) {
        if (g_named_fifos[i].used && k68_strcmp(g_named_fifos[i].path, path) == 0) return i;
    }
    return -1;
}


/* ==================== Inotify, POSIX MQueue, and Xattr Helpers ==================== */
static int u_copy_to(proc_t *p, uint32_t uva, const void *src, size_t n);
static fd_table_t *proc_fdtbl(proc_t *p);
static int proc_alloc_fd(proc_t *p, int min_fd);
static void proc_kill_other(int idx, int sig);
static void inotify_split_path(const char *path, char *dir_out, size_t dir_sz, const char **base_out) {
    const char *last_slash = NULL;
    for (const char *q = path; *q; q++) if (*q == '/') last_slash = q;
    if (!last_slash) {
        k68_strncpy(dir_out, "/", dir_sz - 1);
        *base_out = path;
    } else if (last_slash == path) {
        k68_strncpy(dir_out, "/", dir_sz - 1);
        *base_out = last_slash + 1;
    } else {
        size_t dl = (size_t)(last_slash - path);
        if (dl >= dir_sz) dl = dir_sz - 1;
        k68_memcpy(dir_out, path, dl);
        dir_out[dl] = '\0';
        *base_out = last_slash + 1;
    }
}

static bool inotify_buf_write(inotify_inst_t *inst, const void *data, uint32_t n) {
    if (!inst || !inst->ev_buf || n == 0 || inst->ev_cnt + n > inst->ev_cap) return false;
    const uint8_t *b = (const uint8_t *)data;
    for (uint32_t i = 0; i < n; i++) {
        inst->ev_buf[inst->ev_tail] = b[i];
        inst->ev_tail = (inst->ev_tail + 1U) % inst->ev_cap;
    }
    inst->ev_cnt += n;
    return true;
}

static uint32_t inotify_buf_peek32be(const inotify_inst_t *inst, uint32_t off) {
    uint32_t v = 0;
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t idx = (inst->ev_head + off + i) % inst->ev_cap;
        v = (v << 8) | (uint32_t)inst->ev_buf[idx];
    }
    return v;
}

static void inotify_buf_read(inotify_inst_t *inst, uint8_t *out, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        out[i] = inst->ev_buf[inst->ev_head];
        inst->ev_head = (inst->ev_head + 1U) % inst->ev_cap;
    }
    inst->ev_cnt -= n;
}

static void inotify_queue_event(inotify_inst_t *inst, int32_t wd, uint32_t mask, uint32_t cookie, const char *name) {
    if (!inst || !inst->used || !inst->ev_buf) return;
    uint32_t nlen = 0, padded = 0;
    if (name && name[0]) {
        nlen = (uint32_t)k68_strlen(name) + 1U;
        padded = (nlen + 3U) & ~3U;
        if (padded > 256U) padded = 256U;
    }
    uint32_t rec_sz = 16U + padded;
    if (inst->ev_cnt + rec_sz > inst->ev_cap) {
        if (inst->ev_cnt + 16U <= inst->ev_cap) {
            uint8_t ov[16]; k68_memset(ov, 0, sizeof(ov));
            fs_wr32be(ov + 0, (uint32_t)-1);
            fs_wr32be(ov + 4, L_IN_Q_OVERFLOW);
            inotify_buf_write(inst, ov, 16U);
            wake_io_waiters();
        }
        return;
    }
    uint8_t hdr[16]; k68_memset(hdr, 0, sizeof(hdr));
    fs_wr32be(hdr + 0, (uint32_t)wd);
    fs_wr32be(hdr + 4, mask);
    fs_wr32be(hdr + 8, cookie);
    fs_wr32be(hdr + 12, padded);
    inotify_buf_write(inst, hdr, 16U);
    if (padded > 0) {
        uint8_t nb[256]; k68_memset(nb, 0, padded);
        uint32_t cpy = nlen < padded ? nlen : padded;
        k68_memcpy(nb, name, cpy);
        nb[padded - 1U] = '\0';
        inotify_buf_write(inst, nb, padded);
    }
    wake_io_waiters();
}

static void inotify_emit(const char *path, uint32_t mask, uint32_t cookie, bool is_dir) {
    if (!path || !path[0]) return;
    char dir[256];
    const char *base = "";
    inotify_split_path(path, dir, sizeof(dir), &base);
    uint32_t evmask = mask | (is_dir ? L_IN_ISDIR : 0U);
    for (int i = 0; i < MAX_INOTIFY_INST; i++) {
        inotify_inst_t *inst = &g_inotify[i];
        if (!inst->used || !inst->watches) continue;
        for (int j = 0; j < MAX_INOTIFY_WATCHES; j++) {
            inotify_watch_t *w = &inst->watches[j];
            if (!w->used) continue;
            if ((w->mask & mask) == 0) continue;
            bool fired = false;
            if (k68_strcmp(w->path, path) == 0) {
                inotify_queue_event(inst, w->wd, evmask, cookie, NULL);
                fired = true;
            } else if (base[0] && k68_strcmp(w->path, dir) == 0) {
                inotify_queue_event(inst, w->wd, evmask, cookie, base);
                fired = true;
            }
            if (fired && (w->mask & L_IN_ONESHOT)) {
                int32_t wd = w->wd;
                w->used = false;
                inotify_queue_event(inst, wd, L_IN_IGNORED, 0U, NULL);
            }
        }
    }
}

static void inotify_free_inst(int idx) {
    if (idx < 0 || idx >= MAX_INOTIFY_INST) return;
    inotify_inst_t *inst = &g_inotify[idx];
    if (inst->watches) k68_free(inst->watches);
    if (inst->ev_buf) k68_free(inst->ev_buf);
    k68_memset(inst, 0, sizeof(*inst));
}

static void mq_free_slot(int idx) {
    if (idx < 0 || idx >= MAX_POSIX_MQ) return;
    posix_mq_t *mq = &g_posix_mq[idx];
    if (mq->msgs) {
        for (uint32_t j = 0; j < mq->curmsgs; j++) {
            if (mq->msgs[j].data) k68_free(mq->msgs[j].data);
        }
        k68_free(mq->msgs);
    }
    k68_memset(mq, 0, sizeof(*mq));
}

static int mq_find_by_name(const char *name) {
    for (int i = 0; i < MAX_POSIX_MQ; i++) {
        if (g_posix_mq[i].used && !g_posix_mq[i].unlinked && k68_strcmp(g_posix_mq[i].name, name) == 0) return i;
    }
    return -1;
}

static int mq_normalize_name(const char *in, char *out, size_t out_sz) {
    if (!in || !in[0]) return -EINVAL;
    if (in[0] == '/') in++;
    if (!in[0]) return -EINVAL;
    for (const char *q = in; *q; q++) if (*q == '/') return -EINVAL;
    if (k68_strlen(in) >= out_sz) return -ENAMETOOLONG;
    k68_strncpy(out, in, out_sz - 1);
    out[out_sz - 1] = '\0';
    return 0;
}

static int xattr_set(const char *path, const char *name, const uint8_t *val, uint32_t len, uint32_t flags) {
    if (!path || !path[0] || !name || !name[0]) return -EINVAL;
    if (k68_strlen(name) >= 64U || len > XATTR_MAX_VAL) return -ERANGE;
    if (flags & ~(L_XATTR_CREATE | L_XATTR_REPLACE)) return -EINVAL;
    int existing = -1, free_slot = -1;
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (g_xattrs[i].used) {
            if (k68_strcmp(g_xattrs[i].path, path) == 0 && k68_strcmp(g_xattrs[i].name, name) == 0) {
                existing = i; break;
            }
        } else if (free_slot < 0) free_slot = i;
    }
    if (existing >= 0 && (flags & L_XATTR_CREATE)) return -EEXIST;
    if (existing < 0 && (flags & L_XATTR_REPLACE)) return -ENODATA;
    int slot = (existing >= 0) ? existing : free_slot;
    if (slot < 0) return -ENOSPC;
    uint8_t *nb = len ? (uint8_t *)k68_malloc(len) : NULL;
    if (len && !nb) return -ENOMEM;
    if (len) k68_memcpy(nb, val, len);
    if (g_xattrs[slot].val) k68_free(g_xattrs[slot].val);
    g_xattrs[slot].used = true;
    k68_strncpy(g_xattrs[slot].path, path, sizeof(g_xattrs[slot].path) - 1);
    g_xattrs[slot].path[sizeof(g_xattrs[slot].path) - 1] = '\0';
    k68_strncpy(g_xattrs[slot].name, name, sizeof(g_xattrs[slot].name) - 1);
    g_xattrs[slot].name[sizeof(g_xattrs[slot].name) - 1] = '\0';
    g_xattrs[slot].val = nb;
    g_xattrs[slot].len = len;
    inotify_emit(path, L_IN_ATTRIB, 0U, false);
    return 0;
}

static int32_t xattr_get(const char *path, const char *name, proc_t *p, uint32_t val_uva, uint32_t size) {
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (g_xattrs[i].used && k68_strcmp(g_xattrs[i].path, path) == 0 && k68_strcmp(g_xattrs[i].name, name) == 0) {
            if (size == 0) return (int32_t)g_xattrs[i].len;
            if (size < g_xattrs[i].len) return -ERANGE;
            if (g_xattrs[i].len && u_copy_to(p, val_uva, g_xattrs[i].val, g_xattrs[i].len) != 0) return -EFAULT;
            return (int32_t)g_xattrs[i].len;
        }
    }
    return -ENODATA;
}

static int32_t xattr_list(const char *path, proc_t *p, uint32_t list_uva, uint32_t size) {
    uint32_t total = 0;
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (g_xattrs[i].used && k68_strcmp(g_xattrs[i].path, path) == 0) {
            total += (uint32_t)k68_strlen(g_xattrs[i].name) + 1U;
        }
    }
    if (size == 0) return (int32_t)total;
    if (size < total) return -ERANGE;
    uint32_t off = 0;
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (g_xattrs[i].used && k68_strcmp(g_xattrs[i].path, path) == 0) {
            uint32_t l = (uint32_t)k68_strlen(g_xattrs[i].name) + 1U;
            if (u_copy_to(p, list_uva + off, g_xattrs[i].name, l) != 0) return -EFAULT;
            off += l;
        }
    }
    return (int32_t)total;
}

static int xattr_remove(const char *path, const char *name) {
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (g_xattrs[i].used && k68_strcmp(g_xattrs[i].path, path) == 0 && k68_strcmp(g_xattrs[i].name, name) == 0) {
            if (g_xattrs[i].val) k68_free(g_xattrs[i].val);
            k68_memset(&g_xattrs[i], 0, sizeof(xattr_ent_t));
            return 0;
        }
    }
    return -ENODATA;
}

static void xattr_cleanup_path(const char *path) {
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (g_xattrs[i].used && k68_strcmp(g_xattrs[i].path, path) == 0) {
            if (g_xattrs[i].val) k68_free(g_xattrs[i].val);
            k68_memset(&g_xattrs[i], 0, sizeof(xattr_ent_t));
        }
    }
}

static void xattr_rename_path(const char *oldp, const char *newp) {
    for (int i = 0; i < MAX_XATTRS; i++) {
        if (g_xattrs[i].used && k68_strcmp(g_xattrs[i].path, oldp) == 0) {
            k68_strncpy(g_xattrs[i].path, newp, sizeof(g_xattrs[i].path) - 1);
            g_xattrs[i].path[sizeof(g_xattrs[i].path) - 1] = '\0';
        }
    }
}

static int pidfd_alloc_for_pid(proc_t *p, uint32_t target_pid, uint32_t flags) {
    fd_table_t *ft = proc_fdtbl(p);
    int fd = proc_alloc_fd(p, 0);
    if (!ft || fd < 0) return fd < 0 ? fd : -EMFILE;
    int o = ofile_alloc(OF_PIDFD);
    if (o < 0) return -ENFILE;
    g_ofiles[o].pidfd_pid = target_pid;
    g_ofiles[o].flags = L_O_RDWR | (flags & L_O_NONBLOCK);
    ft->fds[fd] = (int16_t)o;
    ft->fd_cloexec[fd] = 1; /* pidfd is always FD_CLOEXEC per Linux ABI */
    return fd;
}

static void flock_release_pid_path(uint32_t pid, const char *path, bool only_flock) {
    for (int i = 0; i < MAX_FLOCKS; i++) {
        if (!g_flocks[i].used || g_flocks[i].pid != pid) continue;
        if (!only_flock && !g_flocks[i].is_flock && g_flocks[i].ofile_idx >= 0) continue; /* OFD lock lives with open file desc */
        if (only_flock && !g_flocks[i].is_flock) continue;
        if (path && k68_strcmp(g_flocks[i].path, path) != 0) continue;
        g_flocks[i].used = false;
    }
}

static void flock_release_ofile(int ofi) {
    bool woke = false;
    for (int i = 0; i < MAX_FLOCKS; i++) {
        if (g_flocks[i].used && g_flocks[i].ofile_idx == ofi) {
            g_flocks[i].used = false;
            woke = true;
        }
    }
    if (woke) wake_io_waiters();
}

static void detach_open_files_for_path(const char *px) {
    for (int i = 0; i < MAX_OFILES; i++) {
        ofile_t *of = &g_ofiles[i];
        if (of->refcnt <= 0 || of->kind != OF_FILE || of->detached) continue;
        if (k68_strcmp(of->path, px) != 0) continue;
        fs_stat_t st;
        uint32_t sz = 0;
        if (vfs_stat(px, &st) == 0 && !(st.mode & FS_MODE_IFDIR)) {
            sz = (st.size <= (4U * 1024U * 1024U)) ? (uint32_t)st.size : (4U * 1024U * 1024U);
        }
        uint32_t cap = sz < 256U ? 256U : sz;
        char *buf = (char *)k68_zalloc(cap);
        if (buf) {
            uint32_t rd = 0;
            if (sz > 0) vfs_read_at(px, 0, buf, sz, &rd);
            of->vdata = buf;
            of->vlen = rd;
            of->vcap = cap;
            of->detached = 1;
        }
    }
}

static void ofile_put(int idx) {
    if (idx < 0 || idx >= MAX_OFILES || g_ofiles[idx].refcnt <= 0) return;
    g_ofiles[idx].refcnt--;
    if (g_ofiles[idx].refcnt > 0) return;
    flock_release_ofile(idx);
    ofile_t *of = &g_ofiles[idx];
    if (of->kind == OF_SOCKET && of->sock_id >= 0) {
        bsd_close_socket(of->sock_id);
        of->sock_id = -1;
        wake_io_waiters();
    } else if (of->kind == OF_UNIX_SOCK && of->sock_id >= 0) {
        usock_close(of->sock_id);
        of->sock_id = -1;
    } else if (of->kind == OF_EPOLL && of->aux_idx >= 0 && of->aux_idx < MAX_EPOLL_SETS) {
        k68_memset(&g_epolls[of->aux_idx], 0, sizeof(epoll_set_t));
        of->aux_idx = -1;
    } else if ((of->kind == OF_PTY_MASTER || of->kind == OF_PTY_SLAVE) && of->aux_idx >= 0 && of->aux_idx < MAX_PTYS) {
        pty_release(of);
        of->aux_idx = -1;
    } else if (of->kind == OF_INOTIFY && of->aux_idx >= 0 && of->aux_idx < MAX_INOTIFY_INST) {
        inotify_free_inst(of->aux_idx);
        of->aux_idx = -1;
    } else if (of->kind == OF_MQUEUE && of->aux_idx >= 0 && of->aux_idx < MAX_POSIX_MQ) {
        posix_mq_t *mq = &g_posix_mq[of->aux_idx];
        if (mq->open_refs > 0) mq->open_refs--;
        if (mq->unlinked && mq->open_refs == 0) mq_free_slot(of->aux_idx);
        of->aux_idx = -1;
    } else if (of->kind == OF_FILE && !of->detached && of->path[0]) {
        uint32_t acc = of->flags & L_O_ACCMODE;
        inotify_emit(of->path, (acc == L_O_RDONLY) ? L_IN_CLOSE_NOWRITE : L_IN_CLOSE_WRITE, 0U, false);
    }
    if (of->pipe_idx >= 0 && of->pipe_idx < MAX_PIPES) {
        pipe_t *pp = &g_pipes[of->pipe_idx];
        if ((of->kind == OF_PIPE_R || of->kind == OF_FIFO_R) && pp->readers > 0) pp->readers--;
        if ((of->kind == OF_PIPE_W || of->kind == OF_FIFO_W) && pp->writers > 0) pp->writers--;
        wake_pipe_waiters(of->pipe_idx);
        bool keep_for_fifo = (of->kind == OF_FIFO_R || of->kind == OF_FIFO_W) &&
                             (of->aux_idx >= 0 && of->aux_idx < MAX_NAMED_FIFOS && g_named_fifos[of->aux_idx].used);
        if (!keep_for_fifo && pp->readers == 0 && pp->writers == 0) {
            if (pp->buf) k68_free(pp->buf);
            k68_memset(pp, 0, sizeof(*pp));
        }
    }
    if (of->shm_frames) {
        for (uint32_t i = 0; i < of->shm_npages; i++) {
            if (of->shm_frames[i]) mmu68_free_frame(of->shm_frames[i]);
        }
        k68_free(of->shm_frames);
        of->shm_frames = NULL;
        of->shm_npages = 0;
    }
    if (of->vdata) k68_free(of->vdata);
    k68_memset(of, 0, sizeof(*of));
}

static int fdtbl_alloc(void) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_fdtbls[i].refcnt == 0) {
            g_fdtbls[i].refcnt = 1;
            for (int j = 0; j < MAX_PROC_FDS; j++) {
                g_fdtbls[i].fds[j] = -1;
                g_fdtbls[i].fd_cloexec[j] = 0;
            }
            return i;
        }
    }
    return -1;
}

static int fdtbl_clone(int src_idx) {
    int dst = fdtbl_alloc();
    if (dst < 0) return -1;
    if (src_idx >= 0 && src_idx < MAX_PROCS) {
        for (int j = 0; j < MAX_PROC_FDS; j++) {
            int16_t ofi = g_fdtbls[src_idx].fds[j];
            g_fdtbls[dst].fds[j] = ofi;
            g_fdtbls[dst].fd_cloexec[j] = g_fdtbls[src_idx].fd_cloexec[j];
            if (ofi >= 0 && ofi < MAX_OFILES) g_ofiles[ofi].refcnt++;
        }
    }
    return dst;
}

static void fdtbl_put(int idx) {
    if (idx < 0 || idx >= MAX_PROCS || g_fdtbls[idx].refcnt <= 0) return;
    g_fdtbls[idx].refcnt--;
    if (g_fdtbls[idx].refcnt > 0) return;
    for (int j = 0; j < MAX_PROC_FDS; j++) {
        int16_t ofi = g_fdtbls[idx].fds[j];
        if (ofi >= 0) {
            g_fdtbls[idx].fds[j] = -1;
            g_fdtbls[idx].fd_cloexec[j] = 0;
            ofile_put(ofi);
        }
    }
}

static fd_table_t *proc_fdtbl(proc_t *p) {
    if (!p || p->fd_tbl_idx < 0 || p->fd_tbl_idx >= MAX_PROCS) return NULL;
    return &g_fdtbls[p->fd_tbl_idx];
}

static int proc_alloc_fd(proc_t *p, int min_fd) {
    fd_table_t *ft = proc_fdtbl(p);
    if (!ft) return -EMFILE;
    if (min_fd < 0) min_fd = 0;
    for (int i = min_fd; i < MAX_PROC_FDS; i++) {
        if (ft->fds[i] < 0) return i;
    }
    return -EMFILE;
}

static ofile_t *proc_get_of(proc_t *p, int fd) {
    fd_table_t *ft = proc_fdtbl(p);
    if (!ft || fd < 0 || fd >= MAX_PROC_FDS) return NULL;
    int idx = ft->fds[fd];
    if (idx < 0 || idx >= MAX_OFILES || g_ofiles[idx].refcnt <= 0) return NULL;
    return &g_ofiles[idx];
}

static void proc_close_fd(proc_t *p, int fd) {
    fd_table_t *ft = proc_fdtbl(p);
    if (!ft || fd < 0 || fd >= MAX_PROC_FDS) return;
    int idx = ft->fds[fd];
    if (idx >= 0) {
        /* flock(2) is per open-file-description; released in ofile_put() via flock_release_ofile(). */
        ft->fds[fd] = -1;
        ft->fd_cloexec[fd] = 0;
        ofile_put(idx);
    }
}

static uint32_t ofile_poll_events(ofile_t *of) {
    if (!of) return 0x0020U; /* POLLNVAL */
    switch (of->kind) {
        case OF_PIPE_R:
        case OF_FIFO_R: {
            if (of->pipe_idx < 0 || of->pipe_idx >= MAX_PIPES) return 0x0010U;
            pipe_t *pp = &g_pipes[of->pipe_idx];
            bool pending_w = (of->aux_idx >= 0 && of->aux_idx < MAX_NAMED_FIFOS &&
                              g_named_fifos[of->aux_idx].used &&
                              g_named_fifos[of->aux_idx].waiting_writers > 0);
            uint32_t ev = 0;
            if (pp->count > 0) ev |= 0x0001U; /* POLLIN */
            if (pp->writers == 0 && !pending_w) ev |= 0x0011U; /* POLLHUP | POLLIN (EOF readable) */
            return ev;
        }
        case OF_PIPE_W:
        case OF_FIFO_W: {
            if (of->pipe_idx < 0 || of->pipe_idx >= MAX_PIPES) return 0x0008U;
            pipe_t *pp = &g_pipes[of->pipe_idx];
            bool pending_r = (of->kind == OF_FIFO_W && of->aux_idx >= 0 && of->aux_idx < MAX_NAMED_FIFOS &&
                              g_named_fifos[of->aux_idx].used &&
                              g_named_fifos[of->aux_idx].waiting_readers > 0);
            uint32_t ev = 0;
            if (pp->readers == 0 && !pending_r) ev |= 0x000CU; /* POLLERR | POLLOUT */
            else if (pp->count < PIPE_BUF_SZ) ev |= 0x0004U; /* POLLOUT */
            return ev;
        }
        case OF_SOCKET:
            return (uint32_t)bsd_poll_events(of->sock_id);
        case OF_UNIX_SOCK:
            return (uint32_t)usock_poll_events(of->sock_id);
        case OF_TTY: {
            uint32_t ev = 0x0004U; /* POLLOUT */
            if ((of->aux_idx == 0 && kcon_input_active()) || g_tty_lpos < g_tty_llen || kcon_has_key()) ev |= 0x0001U;
            return ev;
        }
        case OF_PTY_MASTER: {
            int pi = of->aux_idx;
            if (pi < 0 || pi >= MAX_PTYS || !g_ptys[pi].used) return 0x0010U;
            uint32_t ev = 0;
            if (g_ptys[pi].s2m_cnt > 0) ev |= 0x0001U;
            if (g_ptys[pi].m2s_cnt < PTY_BUF_SZ) ev |= 0x0004U;
            if (g_ptys[pi].slave_refs == 0 && g_ptys[pi].s2m_cnt == 0) ev |= 0x0010U;
            return ev;
        }
        case OF_PTY_SLAVE: {
            int pi = of->aux_idx;
            if (pi < 0 || pi >= MAX_PTYS || !g_ptys[pi].used) return 0x0010U;
            uint32_t ev = 0;
            if (g_ptys[pi].m2s_cnt > 0) ev |= 0x0001U;
            if (g_ptys[pi].s2m_cnt < PTY_BUF_SZ) ev |= 0x0004U;
            if (g_ptys[pi].master_refs == 0) ev |= 0x0011U;
            return ev;
        }
        case OF_NETLINK:
            return (of->pos < of->vlen) ? 0x0005U : 0x0004U;
        case OF_SIGNALFD: {
            if (g_cur_proc >= 0 && g_cur_proc < MAX_PROCS) {
                const proc_t *cp = &g_procs[g_cur_proc];
                if ((cp->sig_pending[0] & of->sfd_mask[0]) || (cp->sig_pending[1] & of->sfd_mask[1])) return 0x0001U;
            }
            return 0U;
        }
        case OF_INOTIFY: {
            int ii = of->aux_idx;
            if (ii >= 0 && ii < MAX_INOTIFY_INST && g_inotify[ii].used && g_inotify[ii].ev_cnt > 0) return 0x0001U;
            return 0U;
        }
        case OF_MQUEUE: {
            int mi = of->aux_idx;
            if (mi < 0 || mi >= MAX_POSIX_MQ || !g_posix_mq[mi].used) return 0x0010U;
            uint32_t ev = 0;
            if (g_posix_mq[mi].curmsgs > 0) ev |= 0x0001U;
            if (g_posix_mq[mi].curmsgs < g_posix_mq[mi].maxmsg) ev |= 0x0004U;
            return ev;
        }
        case OF_PIDFD: {
            bool exited = true;
            for (int i = 0; i < MAX_PROCS; i++) {
                if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE &&
                    g_procs[i].tgid == of->pidfd_pid) { exited = false; break; }
            }
            return exited ? 0x0001U : 0U;
        }
        case OF_EVENTFD: {
            uint32_t ev = 0;
            if (of->eventfd_val > 0) ev |= 0x0001U;
            if (of->eventfd_val < 0xFFFFFFFFFFFFFFFEULL) ev |= 0x0004U;
            return ev;
        }
        case OF_TIMERFD:
            check_timers_and_sleepers();
            return (of->timerfd_exp > 0) ? 0x0001U : 0U;
        default:
            return 0x0005U; /* POLLIN | POLLOUT */
    }
}

static vma_t *proc_ensure_vmas(proc_t *p) {
    if (!p) return NULL;
    if (!p->vmas) {
        p->vmas = (vma_t *)k68_zalloc(MAX_VMAS * sizeof(vma_t));
    }
    return p->vmas;
}

static void sync_vm_siblings(proc_t *p) {
    if (!p || !p->urp || !p->vmas) return;
    for (int i = 0; i < MAX_PROCS; i++) {
        proc_t *q = &g_procs[i];
        if (q == p || q->state == PROC_FREE || q->state == PROC_ZOMBIE) continue;
        if (q->urp != p->urp) continue;
        q->brk_cur = p->brk_cur;
        q->mmap_hint = p->mmap_hint;
        if (proc_ensure_vmas(q)) {
            q->vma_count = p->vma_count;
            if (p->vma_count > 0) k68_memcpy(q->vmas, p->vmas, (size_t)p->vma_count * sizeof(vma_t));
        }
    }
}

static void vma_add(proc_t *p, uint32_t start, uint32_t end, uint8_t prot, uint8_t flags, uint32_t file_off, int16_t smap_id) {
    if (end <= start || !proc_ensure_vmas(p)) return;
    for (int i = 0; i < p->vma_count; i++) {
        if (p->vmas[i].start == start && p->vmas[i].end == end) {
            p->vmas[i].prot = prot;
            p->vmas[i].flags = flags;
            p->vmas[i].file_off = file_off;
            p->vmas[i].ofile_idx = smap_id;
            sync_vm_siblings(p);
            return;
        }
    }
    if (p->vma_count < MAX_VMAS) {
        p->vmas[p->vma_count].start = start;
        p->vmas[p->vma_count].end = end;
        p->vmas[p->vma_count].file_off = file_off;
        p->vmas[p->vma_count].ofile_idx = smap_id;
        p->vmas[p->vma_count].prot = prot;
        p->vmas[p->vma_count].flags = flags;
        p->vma_count++;
        sync_vm_siblings(p);
    }
}

static vma_t *vma_find(proc_t *p, uint32_t va) {
    if (!p || !p->vmas) return NULL;
    for (int i = 0; i < p->vma_count; i++) {
        if (va >= p->vmas[i].start && va < p->vmas[i].end) return &p->vmas[i];
    }
    return NULL;
}

static uint32_t vma_find_free_range(proc_t *p, uint32_t len) {
    uint32_t start = p->mmap_hint;
    if (start < K68_MMAP_BASE || start >= K68_MMAP_LIMIT) start = K68_MMAP_BASE;
    for (int pass = 0; pass < 2; pass++) {
        uint32_t cand = (pass == 0) ? start : K68_MMAP_BASE;
        uint32_t limit = (pass == 0) ? K68_MMAP_LIMIT : start;
        while (cand + len <= limit && cand + len > cand) {
            uint32_t end = cand + len;
            bool clash = false;
            uint32_t skip_to = 0;
            if (p->vmas) for (int i = 0; i < p->vma_count; i++) {
                vma_t *v = &p->vmas[i];
                if (v->end > cand && v->start < end) {
                    clash = true;
                    if (v->end > skip_to) skip_to = v->end;
                }
            }
            if (!clash) return cand;
            cand = PAGE_ALIGN_UP(skip_to);
        }
    }
    return 0;
}

static void vma_remove_range(proc_t *p, uint32_t start, uint32_t end) {
    if (!p || !p->vmas) return;
    int out = 0;
    for (int i = 0; i < p->vma_count; i++) {
        vma_t v = p->vmas[i];
        if (v.end <= start || v.start >= end) {
            p->vmas[out++] = v;
        } else if (v.start < start && v.end > end) {
            uint32_t right_off = v.file_off + (end - v.start);
            p->vmas[out++] = (vma_t){ v.start, start, v.file_off, v.ofile_idx, v.prot, v.flags };
            if (out < MAX_VMAS) p->vmas[out++] = (vma_t){ end, v.end, right_off, v.ofile_idx, v.prot, v.flags };
        } else if (v.start < start) {
            p->vmas[out++] = (vma_t){ v.start, start, v.file_off, v.ofile_idx, v.prot, v.flags };
        } else if (v.end > end) {
            uint32_t right_off = v.file_off + (end - v.start);
            p->vmas[out++] = (vma_t){ end, v.end, right_off, v.ofile_idx, v.prot, v.flags };
        }
    }
    p->vma_count = out;
    sync_vm_siblings(p);
    smap_gc();
}

static void vma_set_prot(proc_t *p, uint32_t start, uint32_t end, uint8_t prot) {
    if (!p || !p->vmas || end <= start) return;
    vma_t *out_v = (vma_t *)k68_malloc(MAX_VMAS * sizeof(vma_t));
    if (!out_v) return;
    int out = 0;
    for (int i = 0; i < p->vma_count && out < MAX_VMAS; i++) {
        vma_t v = p->vmas[i];
        if (v.end <= start || v.start >= end) {
            out_v[out++] = v;
        } else {
            if (v.start < start && out < MAX_VMAS) {
                out_v[out++] = (vma_t){ v.start, start, v.file_off, v.ofile_idx, v.prot, v.flags };
            }
            uint32_t ov_s = (v.start > start) ? v.start : start;
            uint32_t ov_e = (v.end < end) ? v.end : end;
            if (ov_e > ov_s && out < MAX_VMAS) {
                out_v[out++] = (vma_t){ ov_s, ov_e, v.file_off + (ov_s - v.start), v.ofile_idx, prot, v.flags };
            }
            if (v.end > end && out < MAX_VMAS) {
                out_v[out++] = (vma_t){ end, v.end, v.file_off + (end - v.start), v.ofile_idx, v.prot, v.flags };
            }
        }
    }
    p->vma_count = out;
    k68_memcpy(p->vmas, out_v, (size_t)out * sizeof(vma_t));
    k68_free(out_v);
    sync_vm_siblings(p);
}

static int proc_demand_page(proc_t *p, uint32_t va, bool write) {
    if (va < K68_POSIX_VA_BASE || va >= K68_POSIX_VA_END) return -1;
    uint32_t pg = PAGE_ALIGN_DOWN(va);
    if (mmu68_resolve_cow(p->urp, pg) == 0) return 0;
    if (mmu68_translate_pa(p->urp, pg) != 0) {
        return -1; /* Already mapped: PROT_NONE (PTE_SUPER) or non-COW WP violation */
    }
    /* Stack auto-growth */
    if (pg >= K68_STACK_GROW_LIMIT && pg < K68_USER_STACK_TOP) {
        uint32_t nframe = mmu68_alloc_frame();
        if (!nframe) return -1;
        return mmu68_map_user_page_noflush(p->urp, pg, nframe, true);
    }
    /* Demand-zero anonymous VMA (deny PROT_NONE!) */
    vma_t *v = vma_find(p, va);
    if (v && (v->flags & VMA_FLAG_ANON) && v->prot != 0 && (!write || (v->prot & L_PROT_WRITE))) {
        uint32_t nframe = mmu68_alloc_frame();
        if (!nframe) return -1;
        if (v->flags & VMA_FLAG_SHARED) {
            return mmu68_map_user_page_shared_noflush(p->urp, pg, nframe, (v->prot & L_PROT_WRITE) != 0);
        }
        return mmu68_map_user_page_noflush(p->urp, pg, nframe, (v->prot & L_PROT_WRITE) != 0);
    }
    return -1;
}

static int u_copy_from(proc_t *p, void *dst, uint32_t uva, size_t n) {
    if (!n) return 0;
    uint32_t cur = uva, end = uva + (uint32_t)n;
    if (end < cur) return -EFAULT;
    for (uint32_t pg = PAGE_ALIGN_DOWN(cur); pg < end; pg += PAGE_SZ) {
        uint32_t pa = 0;
        if (mmu68_translate_user(p->urp, pg, false, &pa) != 0) {
            if (proc_demand_page(p, pg, false) != 0) return -EFAULT;
        }
        if (pg >= 0xFFFFF000U) break;
    }
    return copy_from_user(p->urp, dst, uva, n);
}

static int u_copy_to(proc_t *p, uint32_t uva, const void *src, size_t n) {
    if (!n) return 0;
    uint32_t cur = uva, end = uva + (uint32_t)n;
    if (end < cur) return -EFAULT;
    for (uint32_t pg = PAGE_ALIGN_DOWN(cur); pg < end; pg += PAGE_SZ) {
        uint32_t pa = 0;
        if (mmu68_translate_user(p->urp, pg, true, &pa) != 0) {
            if (proc_demand_page(p, pg, true) != 0) return -EFAULT;
        }
        if (pg >= 0xFFFFF000U) break;
    }
    return copy_to_user(p->urp, uva, src, n);
}

static int u_copy_str(proc_t *p, char *dst, uint32_t uva, size_t max) {
    if (!uva || !max) return -EFAULT;
    size_t i = 0;
    while (i + 1 < max) {
        uint32_t cur = uva + (uint32_t)i;
        if (i > 0 && cur < uva) return -EFAULT;
        uint32_t pa = 0;
        if (mmu68_translate_user(p->urp, cur, false, &pa) != 0) {
            if (proc_demand_page(p, cur, false) != 0 ||
                mmu68_translate_user(p->urp, cur, false, &pa) != 0) {
                return -EFAULT;
            }
        }
        uint32_t off = cur & 0xFFFU;
        const char *kp = (const char *)k68_phys_to_kva(pa);
        uint32_t lim = PAGE_SZ - off;
        for (uint32_t k = 0; k < lim && i + 1 < max; k++) {
            char c = kp[k];
            dst[i++] = c;
            if (c == '\0') return (int)(i - 1);
        }
    }
    dst[max - 1] = '\0';
    return (int)(max - 1);
}

static bool has_amiga_volume_prefix(const char *in) {
    if (!in || !in[0] || in[0] == '/') return false;
    const char *col = k68_strchr(in, ':');
    if (!col || col == in) return false;
    for (const char *s = in; s < col; s++) {
        if (*s == '/') return false;
    }
    size_t pl = (size_t)(col - in);
    if (pl >= 24) return false;
    char pfx[24];
    k68_memcpy(pfx, in, pl);
    pfx[pl] = '\0';
    static const char *const k_known[] = {
        "SYS", "RAM", "C", "S", "LIBS", "DEVS", "L", "T", "FONTS", "ENV", "ENVARC",
        "CLASSES", "PREFS", "REXX", "REXXC", "CLIPS", "KEYMAPS", "PRINTERS", "LOCALE",
        "HELP", "NIL", "CON", "PIPE", "CD0", "DF0", "DF1", "DF2", "DF3",
        "NDK", "INCLUDE", "AUTODOCS", NULL
    };
    for (int i = 0; k_known[i]; i++) {
        if (k68_stricmp(pfx, k_known[i]) == 0) return true;
    }
    if (pl == 3 && (pfx[0] == 'D' || pfx[0] == 'd') && (pfx[1] == 'H' || pfx[1] == 'h') &&
        pfx[2] >= '0' && pfx[2] <= '9') return true;
    int mc = vfs_mount_count();
    for (int i = 0; i < mc; i++) {
        char dev[24], mnt[48]; const char *fn = NULL;
        if (vfs_get_mount_info(i, dev, mnt, &fn) == 0 && k68_stricmp(pfx, dev) == 0) return true;
    }
    int ac = vfs_assign_count();
    for (int i = 0; i < ac; i++) {
        k68_assign_t one;
        if (vfs_assign_get(i, &one) == 0 && k68_stricmp(pfx, one.name) == 0) return true;
    }
    return false;
}

static void map_virtual_shm(char *out, size_t out_sz) {
    if (k68_strcmp(out, "/dev/shm") == 0) {
        k68_strncpy(out, "/ram/.shm", out_sz);
    } else if (k68_strncmp(out, "/dev/shm/", 9) == 0) {
        char tmp[512];
        k68_snprintf(tmp, sizeof(tmp), "/ram/.shm/%s", out + 9);
        k68_strncpy(out, tmp, out_sz);
    }
}

/* Resolve path relative to dirfd/cwd */
static void resolve_proc_path(proc_t *p, int dirfd, const char *in, char *out, size_t out_sz) {
    if (!in || !in[0]) { k68_strncpy(out, p->cwd, out_sz); return; }
    if (in[0] == '/' || has_amiga_volume_prefix(in)) {
        if (p->root_dir[0] && in[0] == '/') {
            char norm[512];
            vfs_translate_path(in, "/", norm, sizeof(norm));
            size_t rl = k68_strlen(p->root_dir);
            if (k68_strncmp(norm, p->root_dir, rl) == 0 && (norm[rl] == '\0' || norm[rl] == '/')) {
                k68_strncpy(out, norm, out_sz);
            } else if (k68_strcmp(norm, "/") == 0) {
                k68_strncpy(out, p->root_dir, out_sz);
            } else {
                k68_snprintf(out, out_sz, "%s%s", p->root_dir, norm);
            }
        } else {
            vfs_translate_path(in, p->cwd, out, out_sz);
        }
        map_virtual_shm(out, out_sz);
        return;
    }
    const char *base = p->cwd;
    if (dirfd != L_AT_FDCWD && dirfd >= 0) {
        ofile_t *of = proc_get_of(p, dirfd);
        if (of && of->kind == OF_DIR && of->path[0]) base = of->path;
    }
    char joined[512];
    if (k68_strcmp(base, "/") == 0) k68_snprintf(joined, sizeof(joined), "/%s", in);
    else k68_snprintf(joined, sizeof(joined), "%s/%s", base, in);
    vfs_translate_path(joined, "/", out, out_sz);
    if (p->root_dir[0]) {
        size_t rl = k68_strlen(p->root_dir);
        if (k68_strncmp(out, p->root_dir, rl) != 0 || (out[rl] != '\0' && out[rl] != '/')) {
            char jailed[512];
            if (k68_strcmp(out, "/") == 0) k68_strncpy(jailed, p->root_dir, sizeof(jailed));
            else k68_snprintf(jailed, sizeof(jailed), "%s%s", p->root_dir, out);
            k68_strncpy(out, jailed, out_sz);
        }
    }
    map_virtual_shm(out, out_sz);
}

/* Exact m68k struct stat64 (0x5C bytes), struct stat (0x40 bytes), struct statx (0x100 bytes) */
static void wr_be16(uint8_t *p, uint16_t v) { fs_wr16be(p, v); }
static void wr_be32(uint8_t *p, uint32_t v) { fs_wr32be(p, v); }
static void wr_be64(uint8_t *p, uint64_t v) { fs_wr64be(p, v); }

static uint64_t makedev_m68k(uint32_t maj, uint32_t min) {
    return ((uint64_t)(maj & 0xFFFU) << 8) | (uint64_t)(min & 0xFFU);
}

static void fill_stat64(uint8_t *b, const fs_stat_t *st, uint64_t rdev) {
    k68_memset(b, 0, 0x5C);
    uint64_t ino = st->ino ? (uint64_t)st->ino : 1ULL;
    uint32_t nlink = (st->mode & FS_MODE_IFDIR) ? 2U : 1U;
    uint32_t mt = st->mtime ? (uint32_t)st->mtime : k68_rtc_now_sec();
    uint64_t blks = (st->size + 511ULL) / 512ULL;
    wr_be64(b + 0x00, (ino >= 90000U && ino < 100000U) ? 2ULL : 1ULL); /* st_dev */
    wr_be32(b + 0x0A, (uint32_t)ino); /* __st_ino */
    wr_be32(b + 0x0E, st->mode);  /* st_mode */
    wr_be32(b + 0x12, nlink);     /* st_nlink */
    wr_be32(b + 0x16, st->uid);   /* st_uid */
    wr_be32(b + 0x1A, st->gid);   /* st_gid */
    wr_be64(b + 0x1E, rdev);      /* st_rdev */
    wr_be64(b + 0x28, st->size);  /* st_size */
    wr_be32(b + 0x30, 4096U);     /* st_blksize */
    wr_be64(b + 0x34, blks);      /* st_blocks */
    wr_be32(b + 0x3C, mt);        /* st_atime */
    wr_be32(b + 0x44, mt);        /* st_mtime */
    wr_be32(b + 0x4C, mt);        /* st_ctime */
    wr_be64(b + 0x54, ino);       /* st_ino */
}

static void fill_old_stat(uint8_t *b, const fs_stat_t *st, uint64_t rdev) {
    k68_memset(b, 0, 0x40);
    uint32_t mt = st->mtime ? (uint32_t)st->mtime : k68_rtc_now_sec();
    wr_be16(b + 0x00, 1);
    wr_be32(b + 0x04, st->ino ? st->ino : 1U);
    wr_be16(b + 0x08, (uint16_t)st->mode);
    wr_be16(b + 0x0A, (st->mode & FS_MODE_IFDIR) ? 2 : 1);
    wr_be16(b + 0x0C, (uint16_t)st->uid);
    wr_be16(b + 0x0E, (uint16_t)st->gid);
    wr_be16(b + 0x10, (uint16_t)rdev);
    wr_be32(b + 0x14, (uint32_t)st->size);
    wr_be32(b + 0x18, 4096U);
    wr_be32(b + 0x1C, (uint32_t)((st->size + 511ULL) / 512ULL));
    wr_be32(b + 0x20, mt);
    wr_be32(b + 0x28, mt);
    wr_be32(b + 0x30, mt);
}

static void fill_statx(uint8_t *b, const fs_stat_t *st, uint64_t rdev) {
    k68_memset(b, 0, 0x100);
    uint64_t ino = st->ino ? (uint64_t)st->ino : 1ULL;
    uint64_t mt = st->mtime ? st->mtime : (uint64_t)k68_rtc_now_sec();
    wr_be32(b + 0x00, 0x07FFU); /* STATX_BASIC_STATS */
    wr_be32(b + 0x04, 4096U);
    wr_be32(b + 0x10, (st->mode & FS_MODE_IFDIR) ? 2U : 1U);
    wr_be32(b + 0x14, st->uid);
    wr_be32(b + 0x18, st->gid);
    wr_be16(b + 0x1C, (uint16_t)st->mode);
    wr_be64(b + 0x20, ino);
    wr_be64(b + 0x28, st->size);
    wr_be64(b + 0x30, (st->size + 511ULL) / 512ULL);
    wr_be64(b + 0x40, mt);
    wr_be64(b + 0x50, mt);
    wr_be64(b + 0x60, mt);
    wr_be64(b + 0x70, mt);
    wr_be32(b + 0x80, (uint32_t)((rdev >> 8) & 0xFFFU));
    wr_be32(b + 0x84, (uint32_t)(rdev & 0xFFU));
    wr_be32(b + 0x88, 1);
    wr_be32(b + 0x8C, 1);
}

static void fill_statfs64(uint8_t *b, const char *path) {
    k68_memset(b, 0, 0x54);
    uint64_t tot = 64ULL * 1024ULL * 1024ULL, fre = 32ULL * 1024ULL * 1024ULL;
    vfs_statfs(path, &tot, &fre);
    uint64_t blks = tot / 4096ULL, bfre = fre / 4096ULL;
    uint32_t magic = 0x50465303U; /* PFS3 */
    if (k68_strncmp(path, "/ram", 4) == 0 || k68_strncmp(path, "/dev/shm", 8) == 0) {
        magic = 0x01021994U; /* TMPFS_MAGIC (glibc shm_open checks this!) */
    } else if (k68_strncmp(path, "/dev/pts", 8) == 0) {
        magic = 0x1CD1U; /* DEVPTS_SUPER_MAGIC */
    } else if (k68_strncmp(path, "/proc", 5) == 0) {
        magic = 0x9FA0U; /* PROC_SUPER_MAGIC */
    }
    wr_be32(b + 0x00, magic);
    wr_be32(b + 0x04, 4096U);
    wr_be64(b + 0x08, blks);
    wr_be64(b + 0x10, bfre);
    wr_be64(b + 0x18, bfre);
    wr_be64(b + 0x20, 16384ULL);
    wr_be64(b + 0x28, 12000ULL);
    wr_be32(b + 0x38, 107U);
    wr_be32(b + 0x3C, 4096U);
}

static void fill_statfs32(uint8_t *b, const char *path) {
    k68_memset(b, 0, 64);
    uint64_t tot = 64ULL * 1024ULL * 1024ULL, fre = 32ULL * 1024ULL * 1024ULL;
    vfs_statfs(path, &tot, &fre);
    uint32_t blks = (uint32_t)(tot / 4096ULL), bfre = (uint32_t)(fre / 4096ULL);
    uint32_t magic = 0x50465303U; /* PFS3 */
    if (k68_strncmp(path, "/ram", 4) == 0 || k68_strncmp(path, "/dev/shm", 8) == 0) {
        magic = 0x01021994U; /* TMPFS_MAGIC */
    } else if (k68_strncmp(path, "/dev/pts", 8) == 0) {
        magic = 0x1CD1U; /* DEVPTS_SUPER_MAGIC */
    } else if (k68_strncmp(path, "/proc", 5) == 0) {
        magic = 0x9FA0U; /* PROC_SUPER_MAGIC */
    }
    wr_be32(b + 0,  magic);
    wr_be32(b + 4,  4096U);
    wr_be32(b + 8,  blks);
    wr_be32(b + 12, bfre);
    wr_be32(b + 16, bfre);
    wr_be32(b + 20, 16384U);
    wr_be32(b + 24, 12000U);
    wr_be32(b + 36, 107U);
    wr_be32(b + 40, 4096U);
    wr_be32(b + 44, 0U);
}

static void fill_rusage(uint8_t *b, const proc_t *p) {
    k68_memset(b, 0, 72);
    uint64_t el = k68_now_ms();
    if (el >= p->ru_start_ms) el -= p->ru_start_ms; else el = 0;
    wr_be32(b + 0, (uint32_t)(el / 1000ULL));
    wr_be32(b + 4, (uint32_t)((el % 1000ULL) * 1000ULL));
    wr_be32(b + 8, 0);
    wr_be32(b + 12, (uint32_t)((el % 1000ULL) * 100U));
    wr_be32(b + 16, 4096U);
}

static bool match_proc_self_prefix(proc_t *p, const char *px, const char **sub_out) {
    if (k68_strcmp(px, "/proc/self") == 0) { if (sub_out) *sub_out = ""; return true; }
    if (k68_strncmp(px, "/proc/self/", 11) == 0) { if (sub_out) *sub_out = px + 11; return true; }
    char pbuf[24];
    k68_snprintf(pbuf, sizeof(pbuf), "/proc/%u", p->tgid);
    size_t pl = k68_strlen(pbuf);
    if (k68_strcmp(px, pbuf) == 0) { if (sub_out) *sub_out = ""; return true; }
    if (k68_strncmp(px, pbuf, pl) == 0 && px[pl] == '/') { if (sub_out) *sub_out = px + pl + 1; return true; }
    return false;
}

static int parse_fd_num(const char *s) {
    if (!s || !*s) return -1;
    int v = 0;
    for (const char *q = s; *q; q++) {
        if (*q < '0' || *q > '9') return -1;
        v = v * 10 + (*q - '0');
        if (v >= MAX_PROC_FDS) return -1;
    }
    return v;
}


static proc_t *match_proc_pid_prefix(proc_t *cur, const char *px, const char **sub_out) {
    if (match_proc_self_prefix(cur, px, sub_out)) return cur;
    if (k68_strncmp(px, "/proc/", 6) == 0 && px[6] >= '0' && px[6] <= '9') {
        uint32_t tpid = 0;
        const char *q = px + 6;
        while (*q >= '0' && *q <= '9') { tpid = tpid * 10U + (uint32_t)(*q - '0'); q++; }
        if (*q == '\0' || *q == '/') {
            for (int i = 0; i < MAX_PROCS; i++) {
                if (g_procs[i].state != PROC_FREE && (g_procs[i].tgid == tpid || g_procs[i].pid == tpid)) {
                    if (sub_out) *sub_out = (*q == '/') ? (q + 1) : "";
                    return &g_procs[i];
                }
            }
        }
    }
    return NULL;
}

static proc_t *resolve_proc_task_target(proc_t *ptgt, const char **sub_io) {
    if (!ptgt || !sub_io || !*sub_io) return ptgt;
    const char *sub = *sub_io;
    if (k68_strncmp(sub, "task/", 5) == 0 && sub[5] >= '0' && sub[5] <= '9') {
        uint32_t tid = 0;
        const char *q = sub + 5;
        while (*q >= '0' && *q <= '9') { tid = tid * 10U + (uint32_t)(*q - '0'); q++; }
        if (*q == '\0' || *q == '/') {
            for (int i = 0; i < MAX_PROCS; i++) {
                if (g_procs[i].state != PROC_FREE && g_procs[i].tgid == ptgt->tgid && g_procs[i].pid == tid) {
                    *sub_io = (*q == '/') ? (q + 1) : "";
                    return &g_procs[i];
                }
            }
            return NULL;
        }
    }
    return ptgt;
}

static bool is_sysfs_dir(const char *px) {
    return (k68_strcmp(px, "/sys") == 0 ||
            k68_strcmp(px, "/sys/devices") == 0 ||
            k68_strcmp(px, "/sys/devices/system") == 0 ||
            k68_strcmp(px, "/sys/devices/system/cpu") == 0);
}

static bool is_sysfs_file(const char *px) {
    return (k68_strcmp(px, "/sys/devices/system/cpu/online") == 0 ||
            k68_strcmp(px, "/sys/devices/system/cpu/possible") == 0);
}

static bool is_proc_global_file(const char *px) {
    return (k68_strcmp(px, "/proc/cpuinfo") == 0 ||
            k68_strcmp(px, "/proc/meminfo") == 0 ||
            k68_strcmp(px, "/proc/mounts") == 0 ||
            k68_strcmp(px, "/proc/uptime") == 0 ||
            k68_strcmp(px, "/proc/version") == 0 ||
            k68_strcmp(px, "/proc/stat") == 0 ||
            k68_strcmp(px, "/proc/loadavg") == 0 ||
            k68_strcmp(px, "/proc/sys/kernel/ngroups_max") == 0 ||
            k68_strcmp(px, "/proc/sys/kernel/rtsig-max") == 0 ||
            k68_strcmp(px, "/proc/sys/vm/overcommit_memory") == 0);
}

static uint32_t build_proc_file(proc_t *p, const char *px, char *txt, uint32_t max_sz) {
    k68_memset(txt, 0, max_sz);
    if (k68_strcmp(px, "/proc/loadavg") == 0) {
        uint32_t runn = 0, tot = 0;
        for (int i = 0; i < MAX_PROCS; i++) {
            if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE) {
                tot++;
                if (g_procs[i].state == PROC_RUNNABLE) runn++;
            }
        }
        if (!runn) runn = 1;
        if (!tot) tot = 1;
        k68_snprintf(txt, max_sz, "0.25 0.15 0.08 %u/%u %u\n", runn, tot, g_next_pid ? g_next_pid - 1U : 1U);
        return (uint32_t)k68_strlen(txt);
    }
    if (k68_strcmp(px, "/proc/sys/kernel/ngroups_max") == 0) {
        k68_strcpy(txt, "16\n"); return 3U;
    }
    if (k68_strcmp(px, "/proc/sys/kernel/rtsig-max") == 0) {
        k68_strcpy(txt, "32\n"); return 3U;
    }
    if (k68_strcmp(px, "/proc/sys/vm/overcommit_memory") == 0) {
        k68_strcpy(txt, "0\n"); return 2U;
    }
    if (k68_strcmp(px, "/sys/devices/system/cpu/online") == 0 ||
        k68_strcmp(px, "/sys/devices/system/cpu/possible") == 0) {
        k68_strcpy(txt, "0\n"); return 2U;
    }
    if (k68_strcmp(px, "/proc/cpuinfo") == 0) {
        k68_snprintf(txt, max_sz,
                     "CPU:\t\t68060\nMMU:\t\t68060\nFPU:\t\t68060\nClocking:\t100.0MHz\n"
                     "BogoMips:\t200.00\nCalibration:\t1000000 loops\n");
        return (uint32_t)k68_strlen(txt);
    }
    if (k68_strcmp(px, "/proc/meminfo") == 0) {
        uint32_t tot_kb = mmu68_total_frames() * 4U;
        uint32_t fre_kb = mmu68_free_frames() * 4U;
        k68_snprintf(txt, max_sz,
                     "MemTotal:\t%u kB\nMemFree:\t%u kB\nMemAvailable:\t%u kB\n"
                     "Buffers:\t0 kB\nCached:\t\t0 kB\nSwapTotal:\t0 kB\nSwapFree:\t0 kB\n",
                     tot_kb, fre_kb, fre_kb);
        return (uint32_t)k68_strlen(txt);
    }
    if (k68_strcmp(px, "/proc/version") == 0) {
        k68_snprintf(txt, max_sz,
                     "Linux version 6.6.0-amiga060 (amigaos68k@cleanroom) (gcc 13.3.0) #1 MC68060 POSIX+Exec\n");
        return (uint32_t)k68_strlen(txt);
    }
    if (k68_strcmp(px, "/proc/uptime") == 0) {
        uint64_t ms = k68_now_ms();
        k68_snprintf(txt, max_sz, "%u.%02u %u.%02u\n",
                     (uint32_t)(ms / 1000ULL), (uint32_t)((ms % 1000ULL) / 10ULL),
                     (uint32_t)(ms / 2000ULL), (uint32_t)((ms % 2000ULL) / 20ULL));
        return (uint32_t)k68_strlen(txt);
    }
    if (k68_strcmp(px, "/proc/stat") == 0) {
        uint32_t t = g_timer_ticks;
        k68_snprintf(txt, max_sz,
                     "cpu  %u 0 %u %u 0 0 0 0 0 0\ncpu0 %u 0 %u %u 0 0 0 0 0 0\n"
                     "intr 0\nctxt %u\nbtime %u\nprocesses %u\nprocs_running 1\nprocs_blocked 0\n",
                     t, t / 4U, t * 2U, t, t / 4U, t * 2U, t * 2U, k68_rtc_now_sec(), g_next_pid);
        return (uint32_t)k68_strlen(txt);
    }
    if (k68_strcmp(px, "/proc/mounts") == 0) {
        uint32_t pos = 0;
        bool has_root = false;
        int mc = vfs_mount_count();
        for (int i = 0; i < mc && pos + 80 < max_sz; i++) {
            char dev[24], mnt[48]; const char *fn = NULL;
            if (vfs_get_mount_info(i, dev, mnt, &fn) == 0) {
                if (k68_strcmp(mnt, "/") == 0) has_root = true;
                pos += (uint32_t)k68_snprintf(txt + pos, max_sz - pos, "%s %s %s rw 0 0\n",
                                              dev, mnt, fn ? fn : "pfs3");
            }
        }
        if (!has_root && pos + 32 < max_sz) {
            pos += (uint32_t)k68_snprintf(txt + pos, max_sz - pos, "DH0: / pfs3 rw 0 0\n");
        }
        pos += (uint32_t)k68_snprintf(txt + pos, max_sz - pos,
                                      "tmpfs /ram tmpfs rw 0 0\ntmpfs /dev/shm tmpfs rw 0 0\nproc /proc proc ro 0 0\n");
        return pos;
    }
    const char *sub = NULL;
    proc_t *pt = match_proc_pid_prefix(p, px, &sub);
    if (pt && sub) {
        pt = resolve_proc_task_target(pt, &sub);
        if (!pt) return 0;
        if (k68_strcmp(sub, "comm") == 0) {
            k68_snprintf(txt, max_sz, "%s\n", pt->comm[0] ? pt->comm : "proc");
            return (uint32_t)k68_strlen(txt);
        }
        if (k68_strcmp(sub, "loginuid") == 0) {
            /* glibc getlogin_r requires exact decimal with NO trailing newline! */
            k68_snprintf(txt, max_sz, "%u", pt->uid);
            return (uint32_t)k68_strlen(txt);
        }
        if (k68_strncmp(sub, "fdinfo/", 7) == 0) {
            int fdn = parse_fd_num(sub + 7);
            ofile_t *fof = (fdn >= 0) ? proc_get_of(pt, fdn) : NULL;
            if (!fof) return 0;
            uint32_t pos = (uint32_t)k68_snprintf(txt, max_sz,
                "pos:\t%llu\nflags:\t0%o\nmnt_id:\t0\n",
                (unsigned long long)fof->pos, (unsigned int)fof->flags);
            if (fof->kind == OF_PIDFD) {
                int out_pid = -1;
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && g_procs[i].tgid == fof->pidfd_pid) {
                        out_pid = (int)fof->pidfd_pid; break;
                    }
                }
                pos += (uint32_t)k68_snprintf(txt + pos, max_sz - pos, "Pid:\t%d\n", out_pid);
            }
            return pos;
        }
        if (k68_strcmp(sub, "cmdline") == 0) {
            size_t l = k68_strlen(pt->exe_path);
            if (l + 1 < max_sz) k68_memcpy(txt, pt->exe_path, l + 1);
            return (uint32_t)(l + 1);
        }
        if (k68_strcmp(sub, "environ") == 0) {
            k68_snprintf(txt, max_sz, "PATH=/usr/bin:/bin:/sbin:/usr/sbin");
            return (uint32_t)k68_strlen(txt) + 1U;
        }
        if (k68_strcmp(sub, "statm") == 0) {
            k68_strcpy(txt, "1024 512 256 128 0 384 0\n");
            return (uint32_t)k68_strlen(txt);
        }
        if (k68_strcmp(sub, "limits") == 0) {
            k68_snprintf(txt, max_sz,
                "Limit                     Soft Limit           Hard Limit           Units\n"
                "Max stack size            %-20llu %-20llu bytes\n"
                "Max open files            %-20llu %-20llu files\n",
                (unsigned long long)pt->rlim_cur[3], (unsigned long long)pt->rlim_max[3],
                (unsigned long long)pt->rlim_cur[7], (unsigned long long)pt->rlim_max[7]);
            return (uint32_t)k68_strlen(txt);
        }
        if (k68_strcmp(sub, "stat") == 0) {
            uint32_t nthr = 0;
            for (int i = 0; i < MAX_PROCS; i++)
                if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE && g_procs[i].tgid == pt->tgid) nthr++;
            if (!nthr) nthr = 1;
            k68_snprintf(txt, max_sz, "%u (%s) R %u %u %u 0 -1 0 0 0 0 0 %u 0 0 0 20 0 %u 0 0 0 0 0\n",
                         pt->pid, pt->comm[0] ? pt->comm : "proc", pt->ppid, pt->pgid, pt->sid, g_timer_ticks, nthr);
            return (uint32_t)k68_strlen(txt);
        }
        if (k68_strcmp(sub, "status") == 0) {
            uint32_t nthr = 0;
            for (int i = 0; i < MAX_PROCS; i++)
                if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE && g_procs[i].tgid == pt->tgid) nthr++;
            if (!nthr) nthr = 1;
            k68_snprintf(txt, max_sz,
                         "Name:\t%s\nState:\tR (running)\nTgid:\t%u\nPid:\t%u\nPPid:\t%u\n"
                         "Uid:\t%u %u %u %u\nGid:\t%u %u %u %u\nThreads:\t%u\n",
                         pt->comm[0] ? pt->comm : "proc", pt->tgid, pt->pid, pt->ppid,
                         pt->uid, pt->euid, pt->suid, pt->fsuid,
                         pt->gid, pt->egid, pt->sgid, pt->fsgid, nthr);
            return (uint32_t)k68_strlen(txt);
        }
        if (k68_strcmp(sub, "maps") == 0) {
            uint32_t pos = 0;
            if (pt->vmas) for (int i = 0; i < pt->vma_count && pos + 80 < max_sz; i++) {
                vma_t *v = &pt->vmas[i];
                const char *tag;
                if (v->start == K68_STACK_GROW_LIMIT && v->end == K68_USER_STACK_TOP) tag = "[stack]";
                else if (pt->brk_base && v->start == pt->brk_base) tag = "[heap]";
                else if (v->flags & VMA_FLAG_ANON) tag = "[anon]";
                else tag = (v->start >= K68_INTERP_BASE ? "/lib/ld.so.1" : pt->exe_path);
                pos += (uint32_t)k68_snprintf(txt + pos, max_sz - pos,
                                              "%08x-%08x %c%c%c%c %08x 00:01 0 %s\n",
                                              v->start, v->end,
                                              (v->prot & L_PROT_READ) ? 'r' : '-',
                                              (v->prot & L_PROT_WRITE) ? 'w' : '-',
                                              (v->prot & L_PROT_EXEC) ? 'x' : '-',
                                              (v->flags & VMA_FLAG_SHARED) ? 's' : 'p',
                                              v->file_off, tag);
            }
            return pos;
        }
    }
    return 0;
}

static int stat_virtual_or_vfs_ex(proc_t *p, const char *px_in, bool nofollow, fs_stat_t *st, uint64_t *rdev_out) {
    char cur[512];
    k68_strncpy(cur, px_in, sizeof(cur) - 1);
    cur[sizeof(cur) - 1] = '\0';
    const char *px = cur;
    int sym_hops = 0;
retry_stat:
    if (rdev_out) *rdev_out = 0;
    k68_memset(st, 0, sizeof(*st));
    if (k68_strcmp(px, "/dev/null") == 0)    { st->ino = 90001U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 3); return 0; }
    if (k68_strcmp(px, "/dev/zero") == 0)    { st->ino = 90002U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 5); return 0; }
    if (k68_strcmp(px, "/dev/full") == 0)    { st->ino = 90003U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 7); return 0; }
    if (k68_strcmp(px, "/dev/random") == 0)  { st->ino = 90004U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 8); return 0; }
    if (k68_strcmp(px, "/dev/urandom") == 0) { st->ino = 90005U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 9); return 0; }
    if (k68_strcmp(px, "/dev/tty") == 0)     { st->ino = 90006U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(5, 0); return 0; }
    if (k68_strcmp(px, "/dev/console") == 0) { st->ino = 90007U; st->mode = 0020600U; if (rdev_out) *rdev_out = makedev_m68k(5, 1); return 0; }
    if (k68_strcmp(px, "/dev/ptmx") == 0)    { st->ino = 90500U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(5, 2); return 0; }
    if (k68_strcmp(px, "/dev/pts") == 0)     { st->ino = 90501U; st->mode = FS_MODE_IFDIR | 0755U; return 0; }
    if (k68_strncmp(px, "/dev/pts/", 9) == 0) {
        int pi = parse_fd_num(px + 9);
        if (pi < 0 || pi >= MAX_PTYS || !g_ptys[pi].used) return -ENOENT;
        st->ino = 90510U + (uint32_t)pi; st->mode = 0020620U;
        if (rdev_out) *rdev_out = makedev_m68k(136, (uint32_t)pi);
        return 0;
    }
    if (k68_strcmp(px, "/dev/stdin") == 0 || k68_strcmp(px, "/dev/stdout") == 0 ||
        k68_strcmp(px, "/dev/stderr") == 0 || k68_strcmp(px, "/dev/fd") == 0) {
        if (nofollow) {
            st->ino = 90008U + (uint32_t)px[5];
            st->mode = FS_MODE_IFLNK | 0777U;
            return 0;
        }
        if (k68_strcmp(px, "/dev/fd") == 0) { st->ino = 90015U; st->mode = FS_MODE_IFDIR | 0555U; return 0; }
        int tfd = (k68_strcmp(px, "/dev/stdin") == 0) ? 0 : (k68_strcmp(px, "/dev/stdout") == 0 ? 1 : 2);
        ofile_t *of = proc_get_of(p, tfd);
        if (!of) return -EBADF;
        st->ino = 90010U + (uint32_t)tfd;
        st->mode = (of->kind == OF_TTY) ? 0020666U : (FS_MODE_IFREG | 0666U);
        return 0;
    }
    if (k68_strcmp(px, "/dev") == 0 || k68_strcmp(px, "/proc") == 0 || is_sysfs_dir(px) ||
        k68_strcmp(px, "/proc/sys") == 0 || k68_strcmp(px, "/proc/sys/kernel") == 0 ||
        k68_strcmp(px, "/proc/sys/vm") == 0) {
        st->ino = 90020U + (uint32_t)px[1] + (uint32_t)k68_strlen(px);
        st->mode = FS_MODE_IFDIR | 0555U;
        return 0;
    }
    if (is_sysfs_file(px)) {
        st->ino = 90090U + (uint32_t)px[k68_strlen(px) - 1];
        st->mode = FS_MODE_IFREG | 0444U;
        return 0;
    }
    const char *sub = NULL;
    proc_t *pt = match_proc_pid_prefix(p, px, &sub);
    if (pt && sub) {
        pt = resolve_proc_task_target(pt, &sub);
        if (!pt) return -ENOENT;
        if (!sub[0] || k68_strcmp(sub, "fd") == 0 || k68_strcmp(sub, "fdinfo") == 0 || k68_strcmp(sub, "task") == 0) {
            st->ino = 90022U + (uint32_t)(sub[0] ? sub[2] : 0);
            st->mode = FS_MODE_IFDIR | 0555U;
            return 0;
        }
        if (k68_strcmp(sub, "exe") == 0) {
            if (nofollow) { st->ino = 90024U; st->mode = FS_MODE_IFLNK | 0777U; st->size = k68_strlen(pt->exe_path); return 0; }
            return vfs_stat_posix(pt->exe_path, st, true);
        }
        if (k68_strcmp(sub, "cwd") == 0) {
            if (nofollow) { st->ino = 90025U; st->mode = FS_MODE_IFLNK | 0777U; st->size = k68_strlen(pt->cwd); return 0; }
            return vfs_stat_posix(pt->cwd, st, true);
        }
        if (k68_strncmp(sub, "fd/", 3) == 0) {
            int fd = parse_fd_num(sub + 3);
            if (fd < 0 || !proc_get_of(pt, fd)) return -ENOENT;
            st->ino = 90100U + (uint32_t)fd;
            st->mode = nofollow ? (FS_MODE_IFLNK | 0700U) : (FS_MODE_IFREG | 0600U);
            return 0;
        }
        if (k68_strncmp(sub, "fdinfo/", 7) == 0) {
            int fd = parse_fd_num(sub + 7);
            if (fd < 0 || !proc_get_of(pt, fd)) return -ENOENT;
            st->ino = 90150U + (uint32_t)fd;
            st->mode = FS_MODE_IFREG | 0444U;
            return 0;
        }
        if (k68_strcmp(sub, "comm") == 0) {
            st->ino = 90035U + pt->pid;
            st->mode = FS_MODE_IFREG | 0644U;
            return 0;
        }
        if (k68_strcmp(sub, "cmdline") == 0 || k68_strcmp(sub, "environ") == 0 ||
            k68_strcmp(sub, "maps") == 0 || k68_strcmp(sub, "stat") == 0 ||
            k68_strcmp(sub, "statm") == 0 || k68_strcmp(sub, "limits") == 0 ||
            k68_strcmp(sub, "status") == 0 || k68_strcmp(sub, "loginuid") == 0) {
            st->ino = 90030U + (uint32_t)sub[0] + (uint32_t)sub[1];
            st->mode = FS_MODE_IFREG | 0444U;
            return 0;
        }
        return -ENOENT;
    }
    if (is_proc_global_file(px)) {
        st->ino = 90040U + (uint32_t)px[6] + (uint32_t)k68_strlen(px);
        st->mode = FS_MODE_IFREG | 0444U;
        return 0;
    }
    int fidx = fifo_find_by_path(px);
    if (fidx >= 0) {
        st->ino = 91000U + (uint32_t)fidx;
        st->mode = 0010000U | (g_named_fifos[fidx].mode & 07777U);
        return 0;
    }
    int uid = usock_find_by_path(px);
    if (uid >= 0) {
        st->ino = 92000U + (uint32_t)uid;
        st->mode = 0140755U;
        return 0;
    }
    int r = vfs_stat_posix(cur, st, !nofollow);
    if (r == -ENOENT && !nofollow && sym_hops < 4) {
        fs_stat_t lst;
        if (vfs_stat_posix(cur, &lst, false) == 0 && (lst.mode & FS_MODE_IFMT) == FS_MODE_IFLNK) {
            char ltarget[512];
            int rl = vfs_readlink(cur, ltarget, sizeof(ltarget) - 1);
            if (rl > 0) {
                ltarget[rl] = '\0';
                if (k68_strncmp(ltarget, "/proc", 5) == 0 ||
                    k68_strncmp(ltarget, "/sys", 4) == 0 ||
                    k68_strncmp(ltarget, "/dev", 4) == 0) {
                    k68_strncpy(cur, ltarget, sizeof(cur) - 1);
                    cur[sizeof(cur) - 1] = '\0';
                    sym_hops++;
                    goto retry_stat;
                }
            }
        }
    }
    return r;
}

static int fstat_ofile(proc_t *p, ofile_t *of, fs_stat_t *st, uint64_t *rdev_out) {
    (void)p;
    if (rdev_out) *rdev_out = 0;
    k68_memset(st, 0, sizeof(*st));
    switch (of->kind) {
        case OF_DEV_NULL:    st->ino = 90001U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 3); return 0;
        case OF_DEV_ZERO:    st->ino = 90002U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 5); return 0;
        case OF_DEV_FULL:    st->ino = 90003U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 7); return 0;
        case OF_DEV_URANDOM: st->ino = 90005U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(1, 9); return 0;
        case OF_TTY:         st->ino = 90006U; st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(5, 0); return 0;
        case OF_PTY_MASTER:  st->ino = 90500U + (uint32_t)(of->aux_idx >= 0 ? of->aux_idx : 0); st->mode = 0020666U; if (rdev_out) *rdev_out = makedev_m68k(5, 2); return 0;
        case OF_PTY_SLAVE:   st->ino = 90510U + (uint32_t)(of->aux_idx >= 0 ? of->aux_idx : 0); st->mode = 0020620U; if (rdev_out) *rdev_out = makedev_m68k(136, (uint32_t)(of->aux_idx >= 0 ? of->aux_idx : 0)); return 0;
        case OF_PIPE_R:
        case OF_PIPE_W:
        case OF_FIFO_R:
        case OF_FIFO_W:
            st->ino = 90020U + (uint32_t)(of->pipe_idx >= 0 ? of->pipe_idx : 0);
            st->mode = 0010600U;
            return 0;
        case OF_PROC_MEM:
            st->ino = 90030U;
            st->mode = FS_MODE_IFREG | 0444U;
            st->size = of->vlen;
            return 0;
        case OF_PROC_COMM:
            st->ino = 90035U;
            st->mode = FS_MODE_IFREG | 0644U;
            return 0;
        case OF_MEMFD:
            st->ino = 93000U + (uint32_t)(of - g_ofiles);
            st->mode = FS_MODE_IFREG | 0600U;
            st->size = of->vlen;
            return 0;
        case OF_SOCKET:
            st->ino = 90040U + (uint32_t)(of->sock_id >= 0 ? of->sock_id : 0);
            st->mode = 0140666U;
            return 0;
        case OF_UNIX_SOCK:
            st->ino = 92000U + (uint32_t)(of->sock_id >= 0 ? of->sock_id : 0);
            st->mode = 0140666U;
            return 0;
        case OF_NETLINK:
            st->ino = 92500U + (uint32_t)(of - g_ofiles);
            st->mode = 0140666U;
            return 0;
        case OF_EPOLL:
        case OF_EVENTFD:
        case OF_TIMERFD:
        case OF_SIGNALFD:
        case OF_INOTIFY:
        case OF_MQUEUE:
        case OF_PIDFD:
            st->ino = 94000U + (uint32_t)(of - g_ofiles);
            st->mode = 0000600U;
            return 0;
        case OF_FILE:
            if (of->detached) {
                st->ino = 95000U + (uint32_t)(of - g_ofiles);
                st->mode = FS_MODE_IFREG | 0600U;
                st->size = of->vlen;
                st->mtime = k68_rtc_now_sec();
                return 0;
            }
            return vfs_stat_posix(of->path, st, true);
        default:
            if (k68_strcmp(of->path, "/dev") == 0 || k68_strcmp(of->path, "/proc") == 0 ||
                k68_strncmp(of->path, "/proc/", 6) == 0) {
                return stat_virtual_or_vfs_ex(p, of->path, false, st, rdev_out);
            }
            return vfs_stat_posix(of->path, st, true);
    }
}

/* ==================== Context Switch Helper ==================== */
static void switch_to_proc(int next_idx) {
    if (next_idx < 0 || next_idx >= MAX_PROCS) return;
    if (g_cur_proc >= 0 && g_cur_proc < MAX_PROCS && g_procs[g_cur_proc].state != PROC_FREE &&
        g_cur_proc != next_idx) {
        k68_save_fpu(g_procs[g_cur_proc].fpu_state);
    }
    int prev = g_cur_proc;
    g_cur_proc = next_idx;
    mmu68_switch_urp(g_procs[next_idx].urp);
    if (prev != next_idx) {
        k68_restore_fpu(g_procs[next_idx].fpu_state);
    }
}

static int pick_runnable_other(int skip_idx) {
    for (int step = 1; step <= MAX_PROCS; step++) {
        int i = (skip_idx + step) % MAX_PROCS;
        if (i != skip_idx && g_procs[i].state == PROC_RUNNABLE) return i;
    }
    return -1;
}

static void wake_vfork_parent(proc_t *child) {
    int pi = child->parent_idx;
    if (pi >= 0 && pi < MAX_PROCS) {
        proc_t *par = &g_procs[pi];
        if (par->state == PROC_WAITING && par->wait_vfork_child == (int)(child - g_procs)) {
            par->wait_vfork_child = -1;
            par->wait_kind = WAIT_NONE;
            par->state = PROC_RUNNABLE;
        }
    }
}

static uint32_t futex_wake_addr(uint32_t urp, uint32_t uva, uint32_t pa, uint32_t max_wake, uint32_t bitset) {
    if (!urp || !uva || max_wake == 0) return 0;
    uint32_t woken = 0;
    int start = (g_cur_proc >= 0 && g_cur_proc < MAX_PROCS) ? (g_cur_proc + 1) : 0;
    for (int step = 0; step < MAX_PROCS && woken < max_wake; step++) {
        int i = (start + step) % MAX_PROCS;
        proc_t *q = &g_procs[i];
        bool match = (q->state == PROC_WAIT_FUTEX) &&
                     ((q->futex_wait_urp == urp && q->futex_wait_uva == uva) ||
                      (pa != 0 && q->futex_wait_pa == pa));
        if (match && (q->futex_wait_mask & bitset) != 0) {
            q->futex_wait_urp = 0;
            q->futex_wait_uva = 0;
            q->futex_wait_pa = 0;
            q->futex_wait_mask = 0;
            q->futex_deadline_ms = 0;
            q->wait_kind = WAIT_NONE;
            q->state = PROC_RUNNABLE;
            q->tf.d[0] = 0;
            woken++;
        }
    }
    return woken;
}

static bool urp_shared_by_other(int self_idx, uint32_t urp) {
    if (!urp) return false;
    for (int j = 0; j < MAX_PROCS; j++) {
        if (j == self_idx) continue;
        if (g_procs[j].state != PROC_FREE && g_procs[j].state != PROC_ZOMBIE &&
            g_procs[j].urp == urp) {
            return true;
        }
    }
    return false;
}

static void proc_release_resources(proc_t *p) {
    int idx = (int)(p - g_procs);
    if (p->urp && !p->vfork_shared_vm) {
        smap_sync_vma(p, K68_POSIX_VA_BASE, K68_POSIX_VA_END);
    }
    if (p->wait_fifo_slot_plus1 > 0) {
        int fi = (int)p->wait_fifo_slot_plus1 - 1;
        if (fi >= 0 && fi < MAX_NAMED_FIFOS) {
            if (p->wait_fifo_dir == 1 && g_named_fifos[fi].waiting_readers > 0) g_named_fifos[fi].waiting_readers--;
            if (p->wait_fifo_dir == 2 && g_named_fifos[fi].waiting_writers > 0) g_named_fifos[fi].waiting_writers--;
        }
        p->wait_fifo_slot_plus1 = 0;
        p->wait_fifo_dir = 0;
    }
    if (p->fd_tbl_idx >= 0) {
        fdtbl_put(p->fd_tbl_idx);
        p->fd_tbl_idx = -1;
    }
    if (!p->is_thread) {
        flock_release_pid_path(p->tgid, NULL, false);
        sem_undo_revert_tgid(p->tgid);
        ptimer_delete_owner(p->tgid);
        wb_ext_win_close_owner(p->tgid);
    }
    if (p->urp && !p->vfork_shared_vm && !urp_shared_by_other(idx, p->urp)) {
        mmu68_free_user_space(p->urp);
    }
    p->urp = 0;
    p->vfork_shared_vm = false;
    if (p->vmas) {
        k68_free(p->vmas);
        p->vmas = NULL;
    }
    p->vma_count = 0;
    smap_gc();
}

static void robust_mark_dead(proc_t *p, uint32_t entry, int32_t futex_off) {
    entry &= ~1U; /* strip FUTEX_PI / low flag bit */
    if (!entry) return;
    uint32_t faddr = (uint32_t)((int32_t)entry + futex_off);
    uint32_t fval = 0;
    if (u_copy_from(p, &fval, faddr, 4) == 0 && (fval & 0x3FFFFFFFU) == p->pid) {
        uint32_t nval = (fval & 0x80000000U) | 0x40000000U; /* FUTEX_OWNER_DIED */
        if (u_copy_to(p, faddr, &nval, 4) == 0) {
            uint32_t pa = mmu68_translate_pa(p->urp, faddr);
            futex_wake_addr(p->urp, faddr, pa, 1, 0xFFFFFFFFU);
        }
    }
}

static void proc_walk_robust_list(proc_t *p) {
    if (!p->robust_list || !p->urp) return;
    uint32_t head[3];
    if (u_copy_from(p, head, p->robust_list, sizeof(head)) != 0) return;
    int32_t futex_off = (int32_t)head[1];
    uint32_t next = head[0] & ~1U;
    for (int step = 0; step < 64 && next && next != p->robust_list; step++) {
        robust_mark_dead(p, next, futex_off);
        uint32_t nx = 0;
        if (u_copy_from(p, &nx, next, 4) != 0) break;
        next = nx & ~1U;
    }
    uint32_t pending = head[2] & ~1U;
    if (pending && pending != p->robust_list) {
        robust_mark_dead(p, pending, futex_off);
    }
    p->robust_list = 0;
}

static void proc_clear_tid_and_wake(proc_t *p) {
    proc_walk_robust_list(p);
    if (p->clear_child_tid && p->urp) {
        uint32_t zero = 0;
        uint32_t tid_uva = p->clear_child_tid;
        uint32_t urp = p->urp;
        uint32_t pa = mmu68_translate_pa(urp, tid_uva);
        p->clear_child_tid = 0;
        if (u_copy_to(p, tid_uva, &zero, 4) == 0) {
            futex_wake_addr(urp, tid_uva, pa, 1, 0xFFFFFFFFU);
        }
    }
}

static bool has_live_tgid_sibling(int self_idx, uint32_t tgid) {
    for (int j = 0; j < MAX_PROCS; j++) {
        if (j == self_idx) continue;
        if (g_procs[j].state != PROC_FREE && g_procs[j].state != PROC_ZOMBIE &&
            g_procs[j].tgid == tgid) {
            return true;
        }
    }
    return false;
}

static void teardown_tgid_siblings(int leader_idx, uint32_t tgid) {
    for (int j = 0; j < MAX_PROCS; j++) {
        if (j == leader_idx) continue;
        proc_t *s = &g_procs[j];
        if (s->state != PROC_FREE && s->state != PROC_ZOMBIE && s->tgid == tgid) {
            proc_clear_tid_and_wake(s);
            wake_vfork_parent(s);
            proc_release_resources(s);
            k68_memset(s, 0, sizeof(*s));
            s->fd_tbl_idx = -1;
        }
    }
}

static bool sig_is_default_ignore(int sig) {
    return (sig == 17 /* SIGCHLD */ || sig == 18 /* SIGCONT */ ||
            sig == 23 /* SIGURG */  || sig == 28 /* SIGWINCH */);
}

static bool sig_is_stop(int sig) {
    return (sig == 19 /* SIGSTOP */ || sig == 20 /* SIGTSTP */ ||
            sig == 21 /* SIGTTIN */ || sig == 22 /* SIGTTOU */);
}

static bool sig_is_masked(const proc_t *t, int sig) {
    if (sig == 9 || sig == 19) return false;
    if (sig < 1 || sig > 64) return true;
    int w = (sig - 1) >> 5;
    uint32_t bit = 1U << ((sig - 1) & 31);
    return (t->sig_mask[w] & bit) != 0;
}

static void proc_set_sig_pending(proc_t *t, int sig) {
    if (sig >= 1 && sig <= 64) {
        t->sig_pending[(sig - 1) >> 5] |= (1U << ((sig - 1) & 31));
    }
}

static void wake_parent_for_child(proc_t *child, int pi, bool is_stop, bool is_cont) {
    if (pi < 0 || pi >= MAX_PROCS) return;
    proc_t *par = &g_procs[pi];
    if (!is_stop && !is_cont) proc_set_sig_pending(par, 17 /* SIGCHLD */);
    if (par->state == PROC_WAITING && par->wait_kind == WAIT_CHILD) {
        bool match = (par->wait_pid == -1) ||
                     (par->wait_pid == 0 && child->pgid == par->pgid) ||
                     (par->wait_pid < -1 && child->pgid == (uint32_t)(-par->wait_pid)) ||
                     (par->wait_pid > 0 && (uint32_t)par->wait_pid == child->tgid);
        if (!match) return;
        if (is_stop && !(par->wait_options & 2U /* WUNTRACED */)) return;
        if (is_cont && !(par->wait_options & 8U /* WCONTINUED */)) return;
        par->wait_kind = WAIT_NONE;
        par->state = PROC_RUNNABLE;
        par->tf.pc -= 2; /* retry wait syscall cleanly so status/rusage/reap are exact */
    } else if (par->state == PROC_SLEEPING && (par->wait_kind == WAIT_SIG || par->wait_kind == WAIT_SLEEP) &&
               !is_stop && !is_cont && !sig_is_masked(par, 17)) {
        par->wait_kind = WAIT_NONE;
        par->sleep_until_ms = 0;
        par->tf.d[0] = (uint32_t)-EINTR;
        par->state = PROC_RUNNABLE;
    }
}

static void proc_reparent_children(int dead_idx) {
    /* Find nearest living ancestor marked as child subreaper */
    int reaper = -1;
    int anc = (dead_idx >= 0 && dead_idx < MAX_PROCS) ? g_procs[dead_idx].parent_idx : -1;
    for (int depth = 0; depth < MAX_PROCS && anc >= 0 && anc < MAX_PROCS; depth++) {
        if (g_procs[anc].state != PROC_FREE && g_procs[anc].state != PROC_ZOMBIE && g_procs[anc].child_subreaper) {
            reaper = anc; break;
        }
        if (g_procs[anc].parent_idx == anc) break;
        anc = g_procs[anc].parent_idx;
    }
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].state != PROC_FREE && g_procs[i].parent_idx == dead_idx) {
            proc_t *c = &g_procs[i];
            if (c->state != PROC_ZOMBIE && c->pdeathsig >= 1 && c->pdeathsig <= 64) {
                int pdsig = (int)c->pdeathsig;
                bool masked = sig_is_masked(c, pdsig);
                uint32_t handler = fs_rd32be(c->sig_actions[pdsig] + 0);
                if (!masked && (pdsig == 9 || (handler == 0 && !sig_is_default_ignore(pdsig) && !sig_is_stop(pdsig)))) {
                    proc_kill_other(i, pdsig);
                } else {
                    proc_set_sig_pending(c, pdsig);
                    if (c->state == PROC_SLEEPING || c->state == PROC_WAIT_FUTEX ||
                        (c->state == PROC_WAITING && (c->wait_kind == WAIT_IO || c->wait_kind == WAIT_PIPE || c->wait_kind == WAIT_CHILD))) {
                        c->wait_kind = WAIT_NONE;
                        c->state = PROC_RUNNABLE;
                        c->tf.d[0] = (uint32_t)-EINTR;
                    }
                }
            }
            if (reaper >= 0) {
                c->parent_idx = reaper;
                c->ppid = g_procs[reaper].tgid;
                if (c->state == PROC_ZOMBIE) wake_parent_for_child(c, reaper, false, false);
            } else if (c->state == PROC_ZOMBIE) {
                k68_memset(c, 0, sizeof(proc_t));
                c->fd_tbl_idx = -1;
            } else {
                c->parent_idx = -1;
                c->ppid = 1;
            }
        }
    }
}

static void proc_kill_other(int idx, int sig) {
    if (idx < 0 || idx >= MAX_PROCS) return;
    proc_t *t = &g_procs[idx];
    if (t->state == PROC_FREE || t->state == PROC_ZOMBIE) return;
    uint32_t tgid = t->tgid;
    int pi = t->parent_idx;
    teardown_tgid_siblings(idx, tgid);
    proc_clear_tid_and_wake(t);
    wake_vfork_parent(t);
    proc_reparent_children(idx);
    proc_release_resources(t);
    t->pid = tgid;
    t->is_thread = false;
    t->exit_status = (uint32_t)(sig & 0x7F);
    t->state = PROC_ZOMBIE;
    wake_parent_for_child(t, pi, false, false);
}

static int g_posix_in_ui_pump = 0;
static uint64_t g_posix_last_ui_ms = 0;

static void posix_pump_workbench_ui(bool force) {
    if (g_posix_in_ui_pump) return;
    uint64_t now = k68_now_ms();
    if (!force && (now - g_posix_last_ui_ms) < 40ULL) return;
    extern void wb_desktop_tick_bar(void);
    g_posix_in_ui_pump = 1;
    g_posix_last_ui_ms = now;
    intuition_poll_input();
    wb_desktop_tick_bar();
    intuition_process_tick();
    net_poll();
    g_posix_in_ui_pump = 0;
}

/* Terminate current process/thread and choose next trapframe_t* (or NULL to return to shell) */
static trapframe_t *proc_do_exit(int idx, int exit_code, int sig, bool exit_group) {
    proc_t *p = &g_procs[idx];
    uint32_t tgid = p->tgid;
    int pi = p->parent_idx;

    proc_clear_tid_and_wake(p);
    wake_vfork_parent(p);

    /* Non-group thread exit via SYS_EXIT: survive if ANY sibling thread in tgid is still alive! */
    if (!exit_group && sig == 0 && has_live_tgid_sibling(idx, tgid)) {
        proc_release_resources(p);
        k68_memset(p, 0, sizeof(*p));
        p->fd_tbl_idx = -1;
        int nxt = pick_runnable_other(idx);
        if (nxt >= 0) {
            switch_to_proc(nxt);
            return &g_procs[nxt].tf;
        }
        g_cur_proc = -1;
        mmu68_switch_urp(0);
        return NULL;
    }

    teardown_tgid_siblings(idx, tgid);
    proc_reparent_children(idx);
    proc_release_resources(p);
    p->pid = tgid;
    p->is_thread = false;
    p->exit_status = sig ? (uint32_t)(sig & 0x7F) : (((uint32_t)exit_code & 0xFFU) << 8);
    p->state = PROC_ZOMBIE;

    bool auto_reap = false;
    if (pi >= 0 && pi < MAX_PROCS) {
        const uint8_t *chld_act = g_procs[pi].sig_actions[17];
        uint32_t chld_h = fs_rd32be(chld_act + 0);
        uint32_t chld_fl = fs_rd32be(chld_act + 4);
        if (chld_h == 1U /* SIG_IGN */ || (chld_fl & L_SA_NOCLDWAIT)) auto_reap = true;
    }

    if (pi < 0 || auto_reap) {
        if (pi < 0) g_last_user_rc = sig ? (128 + sig) : (exit_code & 0xFF);
        if (pi >= 0) wake_parent_for_child(p, pi, false, false);
        k68_memset(p, 0, sizeof(*p));
        p->fd_tbl_idx = -1;
        for (;;) {
            int nxt = pick_runnable_other(idx);
            if (nxt >= 0) {
                switch_to_proc(nxt);
                return &g_procs[nxt].tf;
            }
            if (pi >= 0 && g_procs[pi].state == PROC_WAITING) {
                g_procs[pi].wait_kind = WAIT_NONE;
                g_procs[pi].state = PROC_RUNNABLE;
                switch_to_proc(pi);
                return &g_procs[pi].tf;
            }
            bool any_live = false;
            for (int j = 0; j < MAX_PROCS; j++) {
                if (j != idx && g_procs[j].state != PROC_FREE && g_procs[j].state != PROC_ZOMBIE) {
                    any_live = true;
                    break;
                }
            }
            if (!any_live) break;
            posix_pump_workbench_ui(true);
            k68_timer_tick();
        }
        g_cur_proc = -1;
        mmu68_switch_urp(0);
        return NULL;
    }

    wake_parent_for_child(p, pi, false, false);
    int nxt = pick_runnable_other(idx);
    if (nxt >= 0) {
        switch_to_proc(nxt);
        return &g_procs[nxt].tf;
    }
    proc_t *par = &g_procs[pi];
    if (par->state == PROC_WAITING) {
        par->wait_kind = WAIT_NONE;
        par->state = PROC_RUNNABLE;
        switch_to_proc(pi);
        return &par->tf;
    }
    g_last_user_rc = sig ? (128 + sig) : (exit_code & 0xFF);
    g_cur_proc = -1;
    mmu68_switch_urp(0);
    return NULL;
}

/* Deliver unmasked pending signals to process ci before returning to user mode */
static trapframe_t *deliver_pending_signals(int ci) {
    if (ci < 0 || ci >= MAX_PROCS) return NULL;
    proc_t *p = &g_procs[ci];
    if (p->state == PROC_FREE || p->state == PROC_ZOMBIE || p->state == PROC_STOPPED) return &p->tf;

    uint32_t eff_mask0 = p->sig_mask[0] & ~((1U << (9 - 1)) | (1U << (19 - 1)));
    uint32_t eff_mask1 = p->sig_mask[1];

    for (int sig = 1; sig <= 64; sig++) {
        int w = (sig - 1) >> 5;
        uint32_t bit = 1U << ((sig - 1) & 31);
        uint32_t emask = (w == 0) ? eff_mask0 : eff_mask1;
        if (!(p->sig_pending[w] & bit) || (emask & bit)) continue;

        p->sig_pending[w] &= ~bit;
        if (sig == 9 /* SIGKILL */) return proc_do_exit(ci, 0, 9, true);

        const uint8_t *act = p->sig_actions[sig];
        uint32_t handler  = fs_rd32be(act + 0);
        uint32_t sa_flags = fs_rd32be(act + 4);
        uint32_t mask0    = fs_rd32be(act + 12);
        uint32_t mask1    = fs_rd32be(act + 16);

        if (handler == 1U /* SIG_IGN */) continue;
        if (handler == 0U /* SIG_DFL */) {
            if (sig_is_default_ignore(sig)) continue;
            if (sig_is_stop(sig)) {
                p->state = PROC_STOPPED;
                p->stopped_sig = (uint8_t)sig;
                wake_parent_for_child(p, p->parent_idx, true, false);
                int nxt = pick_runnable_other(ci);
                if (nxt >= 0) { switch_to_proc(nxt); return &g_procs[nxt].tf; }
                return &p->tf;
            }
            return proc_do_exit(ci, 0, sig, true);
        }

        /* Choose signal stack (honor SA_ONSTACK) */
        uint32_t base_sp = p->tf.usp;
        bool on_alt = (p->altstack_sp && p->altstack_size &&
                       base_sp >= p->altstack_sp && base_sp < p->altstack_sp + p->altstack_size);
        if ((sa_flags & L_SA_ONSTACK) && p->altstack_sp && p->altstack_size &&
            !(p->altstack_flags & L_SS_DISABLE) && !on_alt) {
            base_sp = p->altstack_sp + p->altstack_size;
        }
        uint32_t frame_uva = (base_sp - (uint32_t)sizeof(k68_sigframe_t)) & ~3U;
        if (frame_uva < K68_POSIX_VA_BASE || frame_uva >= K68_USER_STACK_TOP) {
            return proc_do_exit(ci, 0, 11, true);
        }

        k68_sigframe_t *sf = (k68_sigframe_t *)k68_zalloc(sizeof(k68_sigframe_t));
        if (!sf) return proc_do_exit(ci, 0, 11, true);
        if (p->restartable_syscall && (sa_flags & L_SA_RESTART)) {
            p->tf.pc -= 2;
            p->tf.d[0] = p->restart_d0;
        }
        p->restartable_syscall = 0;
        uint32_t rest_m0 = p->sigsuspend_active ? p->sigsuspend_saved_mask[0] : p->sig_mask[0];
        uint32_t rest_m1 = p->sigsuspend_active ? p->sigsuspend_saved_mask[1] : p->sig_mask[1];
        p->sigsuspend_active = 0;

        k68_save_fpu(p->fpu_state);
        sf->ret_pc       = frame_uva + 16U;
        sf->arg_sig      = (uint32_t)sig;
        sf->arg_info     = frame_uva + (uint32_t)offsetof(k68_sigframe_t, siginfo);
        sf->arg_ucontext = frame_uva + (uint32_t)offsetof(k68_sigframe_t, ucontext);
        sf->tramp[0]     = 0x7052U; /* moveq #82, %d0 */
        sf->tramp[1]     = 0x4600U; /* not.b %d0 -> 173 (SYS_RT_SIGRETURN) */
        sf->tramp[2]     = 0x4E40U; /* trap #0 */
        sf->tramp[3]     = 0x4E71U; /* nop */
        sf->magic        = K68_SIGFRAME_MAGIC;
        sf->saved_mask[0] = rest_m0;
        sf->saved_mask[1] = rest_m1;
        sf->saved_tf     = p->tf;
        k68_memcpy(sf->saved_fpu, p->fpu_state, sizeof(sf->saved_fpu));

        /* Exact 128-byte Linux/m68k siginfo_t */
        sigq_ent_t sq;
        bool has_sq = proc_sigq_pop(p, sig, &sq);
        fs_wr32be(sf->siginfo + 0, (uint32_t)sig);
        fs_wr32be(sf->siginfo + 4, 0);
        if (sig == 11 || sig == 7 || sig == 4 || sig == 8) {
            fs_wr32be(sf->siginfo + 8, (uint32_t)p->sig_code);
            fs_wr32be(sf->siginfo + 12, p->sig_fault_addr);
        } else if (has_sq) {
            fs_wr32be(sf->siginfo + 8, (uint32_t)sq.si_code);
            if (sq.si_code == L_SI_TIMER) {
                fs_wr32be(sf->siginfo + 12, (uint32_t)sq.si_timerid);
                fs_wr32be(sf->siginfo + 16, (uint32_t)sq.si_overrun);
            } else {
                fs_wr32be(sf->siginfo + 12, sq.si_pid);
                fs_wr32be(sf->siginfo + 16, sq.si_uid);
            }
            fs_wr32be(sf->siginfo + 20, sq.si_val);
        } else {
            fs_wr32be(sf->siginfo + 8, (uint32_t)p->sig_code);
            fs_wr32be(sf->siginfo + 12, p->tgid);
            fs_wr32be(sf->siginfo + 16, p->uid);
        }
        p->sig_fault_addr = 0;
        p->sig_code = 0;

        /* Minimal Linux/m68k ucontext_t (uc_stack@8, uc_mcontext@20, uc_sigmask@524) */
        fs_wr32be(sf->ucontext + 8, p->altstack_sp);
        fs_wr32be(sf->ucontext + 12, on_alt ? L_SS_ONSTACK : p->altstack_flags);
        fs_wr32be(sf->ucontext + 16, p->altstack_size);
        fs_wr32be(sf->ucontext + 20, 2U); /* MCONTEXT_VERSION */
        for (int r = 0; r < 8; r++) fs_wr32be(sf->ucontext + 24 + r * 4, p->tf.d[r]);
        for (int r = 0; r < 7; r++) fs_wr32be(sf->ucontext + 56 + r * 4, p->tf.a[r]);
        fs_wr32be(sf->ucontext + 84, p->tf.usp);
        fs_wr32be(sf->ucontext + 88, p->tf.pc);
        fs_wr32be(sf->ucontext + 92, (uint32_t)p->tf.sr);
        fs_wr32be(sf->ucontext + 524, rest_m0);
        fs_wr32be(sf->ucontext + 528, rest_m1);

        int cp_rc = u_copy_to(p, frame_uva, sf, sizeof(*sf));
        k68_free(sf);
        if (cp_rc != 0) {
            return proc_do_exit(ci, 0, 11, true);
        }

        p->sig_mask[0] |= mask0;
        p->sig_mask[1] |= mask1;
        if (!(sa_flags & L_SA_NODEFER)) {
            p->sig_mask[w] |= bit;
        }
        p->sig_mask[0] &= ~((1U << (9 - 1)) | (1U << (19 - 1)));
        if (sa_flags & L_SA_RESETHAND) {
            for (int i = 0; i < MAX_PROCS; i++) {
                if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE &&
                    g_procs[i].tgid == p->tgid) {
                    k68_memset(g_procs[i].sig_actions[sig], 0, 20);
                }
            }
        }
        p->tf.usp = frame_uva;
        p->tf.pc  = handler;
        return &p->tf;
    }
    if (p->sigsuspend_active && !p->io_waiting) {
        p->sig_mask[0] = p->sigsuspend_saved_mask[0] & ~((1U << (9 - 1)) | (1U << (19 - 1)));
        p->sig_mask[1] = p->sigsuspend_saved_mask[1];
        p->sigsuspend_active = 0;
    }
    return &p->tf;
}

static bool proc_has_unmasked_pending(const proc_t *p) {
    uint32_t em0 = p->sig_mask[0] & ~((1U << (9 - 1)) | (1U << (19 - 1)));
    uint32_t em1 = p->sig_mask[1];
    uint32_t p0 = p->sig_pending[0] & ~em0;
    uint32_t p1 = p->sig_pending[1] & ~em1;
    if (!p0 && !p1) return false;
    for (int sig = 1; sig <= 64; sig++) {
        uint32_t word = (sig <= 32) ? p0 : p1;
        uint32_t bit = 1U << ((sig - 1) & 31);
        if (!(word & bit)) continue;
        if (sig == 9 || sig == 19) return true;
        uint32_t handler = fs_rd32be(p->sig_actions[sig] + 0);
        if (handler == 1U) continue;
        if (handler == 0U && sig_is_default_ignore(sig)) continue;
        return true;
    }
    return false;
}

/* Preemptive Level 6 Timer IRQ handler for User Mode */
trapframe_t *posix_timer_preempt_trap(trapframe_t *tf) {
    k68_timer_tick();
    int ci = g_cur_proc;
    if (ci < 0 || ci >= MAX_PROCS || g_procs[ci].state == PROC_FREE) {
        g_last_user_rc = 1;
        return NULL;
    }
    g_procs[ci].tf = *tf;
    posix_pump_workbench_ui(false);
    int other = pick_runnable_other(ci);
    if (other >= 0) {
        switch_to_proc(other);
        ci = other;
    }
    return deliver_pending_signals(ci);
}

/* User CPU exception handler (vectors 3=SIGBUS, 4/8=SIGILL, 5=SIGFPE, 9=SIGTRAP) */
trapframe_t *posix_cpu_exception_trap(trapframe_t *tf) {
    int ci = g_cur_proc;
    if (ci < 0 || ci >= MAX_PROCS || g_procs[ci].state == PROC_FREE) {
        g_last_user_rc = 132;
        return NULL;
    }
    proc_t *p = &g_procs[ci];
    p->tf = *tf;
    uint32_t vec = (tf->fvo & 0x0FFFU) >> 2;
    int sig = 4; /* SIGILL */
    if (vec == 3) sig = 7;       /* Address Error -> SIGBUS */
    else if (vec == 5) sig = 8;  /* Zero Divide -> SIGFPE */
    else if (vec == 9 || vec == 47) sig = 5;  /* Trace / TRAP #15 -> SIGTRAP */
    if (sig == 5 && p->ptraced) {
        p->state = PROC_STOPPED;
        p->stopped_sig = 5;
        wake_parent_for_child(p, p->parent_idx, true, false);
        int nxt = pick_runnable_other(ci);
        if (nxt >= 0) { switch_to_proc(nxt); return &g_procs[nxt].tf; }
        return &p->tf;
    }
    uint32_t handler = fs_rd32be(p->sig_actions[sig] + 0);
    if (handler > 1U && !sig_is_masked(p, sig)) {
        p->sig_fault_addr = tf->pc;
        p->sig_code = 1;
        proc_set_sig_pending(p, sig);
        return deliver_pending_signals(ci);
    }
    kcon_printf("\n[CPU-EXC] pid=%u vec=%u sig=%d pc=0x%08x\n", p->pid, vec, sig, tf->pc);
    return proc_do_exit(ci, 0, sig, true);
}

/* ==================== Streaming ELF32 + PT_INTERP + #! Loader ==================== */
typedef struct __attribute__((packed)) {
    uint8_t  e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t e_version, e_entry, e_phoff, e_shoff, e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum;
} Elf32_Ehdr;

typedef struct __attribute__((packed)) {
    uint32_t p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align;
} Elf32_Phdr;

static uint8_t elf_flags_to_prot(uint32_t pf) {
    uint8_t prot = 0;
    if (pf & PF_R) prot |= L_PROT_READ;
    if (pf & PF_W) prot |= L_PROT_WRITE;
    if (pf & PF_X) prot |= L_PROT_EXEC;
    return prot;
}

static int elf_read_src(const char *path, const uint8_t *mem, uint32_t mem_len,
                        uint32_t off, void *dst, uint32_t n, uint32_t *out_rd) {
    if (mem) {
        if (off >= mem_len) { *out_rd = 0; return 0; }
        uint32_t avail = mem_len - off;
        uint32_t take = n < avail ? n : avail;
        k68_memcpy(dst, mem + off, take);
        *out_rd = take;
        return 0;
    }
    return vfs_read_at(path, off, dst, n, out_rd);
}

static int map_elf_segments_ex(proc_t *p, const char *path, const uint8_t *mem, uint32_t mem_len,
                               uint32_t urp, const Elf32_Ehdr *eh, uint32_t load_bias,
                               uint32_t *out_max_va, uint32_t *out_phdr_va,
                               char *interp_out, size_t interp_sz) {
    if (eh->e_phnum == 0 || eh->e_phnum > 32 || eh->e_phentsize < sizeof(Elf32_Phdr)) return -ENOEXEC;
    Elf32_Phdr phdrs[32];
    uint32_t ph_bytes = (uint32_t)eh->e_phnum * (uint32_t)eh->e_phentsize;
    if (eh->e_phentsize == sizeof(Elf32_Phdr)) {
        uint32_t rd = 0;
        if (elf_read_src(path, mem, mem_len, eh->e_phoff, phdrs, ph_bytes, &rd) != 0 || rd < ph_bytes) return -ENOEXEC;
    } else {
        for (uint16_t i = 0; i < eh->e_phnum; i++) {
            uint32_t rd = 0;
            if (elf_read_src(path, mem, mem_len, eh->e_phoff + (uint32_t)i * eh->e_phentsize,
                             &phdrs[i], sizeof(Elf32_Phdr), &rd) != 0 || rd < sizeof(Elf32_Phdr)) return -ENOEXEC;
        }
    }

    uint32_t max_va = 0;
    uint32_t phdr_va = 0;
    bool got_pt_phdr = false;
    uint8_t *io = (uint8_t *)k68_malloc(131072);
    if (!io) return -ENOMEM;

    for (uint16_t i = 0; i < eh->e_phnum; i++) {
        Elf32_Phdr *ph = &phdrs[i];
        if (ph->p_type == PT_INTERP && interp_out && interp_sz > 0) {
            uint32_t ilen = ph->p_filesz < (interp_sz - 1) ? ph->p_filesz : (uint32_t)(interp_sz - 1);
            uint32_t rd = 0;
            if (elf_read_src(path, mem, mem_len, ph->p_offset, interp_out, ilen, &rd) == 0) {
                interp_out[rd] = '\0';
            }
            continue;
        }
        if (ph->p_type == PT_PHDR) {
            phdr_va = load_bias + ph->p_vaddr;
            got_pt_phdr = true;
            continue;
        }
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) continue;

        uint32_t seg_vaddr = load_bias + ph->p_vaddr;
        uint32_t seg_end   = seg_vaddr + ph->p_memsz;
        uint32_t pg_start  = PAGE_ALIGN_DOWN(seg_vaddr);
        uint32_t pg_end    = PAGE_ALIGN_UP(seg_end);
        if (pg_start < K68_POSIX_VA_BASE || pg_end > K68_POSIX_VA_END) {
            k68_free(io);
            return -ENOMEM;
        }
        if (!got_pt_phdr && ph->p_offset <= eh->e_phoff &&
            eh->e_phoff < ph->p_offset + ph->p_filesz) {
            phdr_va = seg_vaddr + (eh->e_phoff - ph->p_offset);
        }

        for (uint32_t va = pg_start; va < pg_end; va += PAGE_SZ) {
            uint32_t pa = 0;
            if (mmu68_translate_user(urp, va, false, &pa) != 0) {
                pa = mmu68_alloc_frame();
                if (!pa) { k68_free(io); return -ENOMEM; }
                mmu68_map_user_page_noflush(urp, va, pa, true);
            } else {
                mmu68_protect_user_page_noflush(urp, va, true);
            }
        }

        uint32_t rem = ph->p_filesz;
        uint32_t foff = ph->p_offset;
        uint32_t dst_va = seg_vaddr;
        while (rem > 0) {
            uint32_t ch = rem < 131072U ? rem : 131072U;
            uint32_t rd = 0;
            if (elf_read_src(path, mem, mem_len, foff, io, ch, &rd) != 0 || rd == 0) {
                k68_free(io);
                return -ENOEXEC;
            }
            if (copy_to_user(urp, dst_va, io, rd) != 0) {
                k68_free(io);
                return -EFAULT;
            }
            posix_pump_workbench_ui(false);
            rem -= rd; foff += rd; dst_va += rd;
        }

        uint8_t seg_prot = elf_flags_to_prot(ph->p_flags);
        bool writable = (seg_prot & L_PROT_WRITE) != 0;
        for (uint32_t va = pg_start; va < pg_end; va += PAGE_SZ) {
            vma_t *old = vma_find(p, va);
            bool keep_w = writable || (old && (old->prot & L_PROT_WRITE));
            mmu68_protect_user_page_noflush(urp, va, keep_w);
        }
        vma_add(p, pg_start, pg_end, seg_prot, 0, ph->p_offset, -1);
        if (pg_end > max_va) max_va = pg_end;
    }

    if (urp == mmu68_current_urp()) mmu68_flush_all();
    k68_free(io);
    if (out_max_va) *out_max_va = max_va;
    if (out_phdr_va) *out_phdr_va = phdr_va;
    return 0;
}

static int build_user_stack(proc_t *p, uint32_t urp, const char *execfn,
                            int argc, char **argv, int envc, char **envp,
                            uint32_t phdr_va, uint16_t phent, uint16_t phnum,
                            uint32_t interp_base, uint32_t main_entry, uint32_t *out_sp) {
    uint32_t st_lo = K68_USER_STACK_TOP - K68_USER_STACK_INIT;
    for (uint32_t va = st_lo; va < K68_USER_STACK_TOP; va += PAGE_SZ) {
        uint32_t pa = mmu68_alloc_frame();
        if (!pa) return -ENOMEM;
        mmu68_map_user_page_noflush(urp, va, pa, true);
    }
    if (urp == mmu68_current_urp()) mmu68_flush_all();
    vma_add(p, K68_STACK_GROW_LIMIT, K68_USER_STACK_TOP, L_PROT_READ | L_PROT_WRITE, VMA_FLAG_ANON, 0, -1);

    if (envc > 128) envc = 128;
    if (argc > 256) argc = 256;
    uint32_t *env_uvas = (uint32_t *)k68_zalloc(128U * sizeof(uint32_t));
    uint32_t *arg_uvas = (uint32_t *)k68_zalloc(256U * sizeof(uint32_t));
    if (!env_uvas || !arg_uvas) {
        if (env_uvas) k68_free(env_uvas);
        if (arg_uvas) k68_free(arg_uvas);
        return -ENOMEM;
    }

    uint32_t sp = K68_USER_STACK_TOP;
    uint8_t rnd[16];
    csprng_fill(rnd, 16);
    sp -= 16;
    uint32_t at_random = sp;
    copy_to_user(urp, sp, rnd, 16);

    const char *plat = "m68k";
    sp -= 5;
    uint32_t at_platform = sp;
    copy_to_user(urp, sp, plat, 5);

    uint32_t efn_len = (uint32_t)k68_strlen(execfn) + 1U;
    sp -= efn_len;
    uint32_t at_execfn = sp;
    copy_to_user(urp, sp, execfn, efn_len);

    for (int i = envc - 1; i >= 0; i--) {
        uint32_t l = (uint32_t)k68_strlen(envp[i]) + 1U;
        sp -= l;
        copy_to_user(urp, sp, envp[i], l);
        env_uvas[i] = sp;
    }
    for (int i = argc - 1; i >= 0; i--) {
        uint32_t l = (uint32_t)k68_strlen(argv[i]) + 1U;
        sp -= l;
        copy_to_user(urp, sp, argv[i], l);
        arg_uvas[i] = sp;
    }
    sp &= ~15U;

    uint32_t aux[40];
    int na = 0;
    aux[na++] = AT_PHDR;     aux[na++] = phdr_va;
    aux[na++] = AT_PHENT;    aux[na++] = phent;
    aux[na++] = AT_PHNUM;    aux[na++] = phnum;
    aux[na++] = AT_PAGESZ;   aux[na++] = PAGE_SZ;
    aux[na++] = AT_BASE;     aux[na++] = interp_base;
    aux[na++] = AT_FLAGS;    aux[na++] = 0;
    aux[na++] = AT_ENTRY;    aux[na++] = main_entry;
    aux[na++] = AT_UID;      aux[na++] = p->uid;
    aux[na++] = AT_EUID;     aux[na++] = p->euid;
    aux[na++] = AT_GID;      aux[na++] = p->gid;
    aux[na++] = AT_EGID;     aux[na++] = p->egid;
    aux[na++] = AT_PLATFORM; aux[na++] = at_platform;
    aux[na++] = AT_HWCAP;    aux[na++] = 0;
    aux[na++] = AT_CLKTCK;   aux[na++] = 100;
    aux[na++] = AT_SECURE;   aux[na++] = 0;
    aux[na++] = AT_RANDOM;   aux[na++] = at_random;
    aux[na++] = AT_EXECFN;   aux[na++] = at_execfn;
    aux[na++] = AT_NULL;     aux[na++] = 0;

    uint32_t total_words = 1U + (uint32_t)argc + 1U + (uint32_t)envc + 1U + (uint32_t)na;
    sp -= total_words * 4U;
    sp &= ~15U;
    uint32_t base_sp = sp;

    uint32_t w = base_sp;
    uint32_t be = (uint32_t)argc;
    copy_to_user(urp, w, &be, 4); w += 4;
    for (int i = 0; i < argc; i++) { copy_to_user(urp, w, &arg_uvas[i], 4); w += 4; }
    be = 0; copy_to_user(urp, w, &be, 4); w += 4;
    for (int i = 0; i < envc; i++) { copy_to_user(urp, w, &env_uvas[i], 4); w += 4; }
    be = 0; copy_to_user(urp, w, &be, 4); w += 4;
    for (int i = 0; i < na; i++) { copy_to_user(urp, w, &aux[i], 4); w += 4; }

    k68_free(env_uvas);
    k68_free(arg_uvas);
    *out_sp = base_sp;
    return 0;
}

static void proc_set_comm_from_path(proc_t *p, const char *path) {
    const char *base = path;
    for (const char *s = path; *s; s++) if (*s == '/') base = s + 1;
    k68_strncpy(p->comm, base[0] ? base : path, sizeof(p->comm) - 1);
    p->comm[sizeof(p->comm) - 1] = '\0';
}

static int load_elf_into_proc_ex(proc_t *p, const char *posix_path, const uint8_t *mem, uint32_t mem_len,
                                 int argc, char **argv, int envc, char **envp, int depth) {
    if (depth > 4) return -ENOEXEC;
    uint8_t hdr[256];
    uint32_t rd = 0;
    int rrc = elf_read_src(posix_path, mem, mem_len, 0, hdr, sizeof(hdr), &rd);
    if (rrc == -21) return -EACCES;
    if (rrc != 0 || rd < 4) return (rrc < 0) ? rrc : -ENOENT;

    /* Handle #! shebang scripts */
    if (hdr[0] == '#' && hdr[1] == '!') {
        uint32_t len = rd < 255 ? rd : 255;
        hdr[len] = '\0';
        char *s = (char *)(hdr + 2);
        while (*s == ' ' || *s == '\t') s++;
        char *interp = s;
        while (*s && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') s++;
        char *opt = NULL;
        if (*s == ' ' || *s == '\t') {
            *s++ = '\0';
            while (*s == ' ' || *s == '\t') s++;
            if (*s && *s != '\r' && *s != '\n') {
                opt = s;
                while (*s && *s != '\r' && *s != '\n') s++;
            }
        }
        *s = '\0';
        if (!interp[0]) return -ENOEXEC;
        char **nargv = (char **)k68_zalloc(1024U * sizeof(char *));
        if (!nargv) return -ENOMEM;
        int na = 0;
        nargv[na++] = interp;
        if (opt && opt[0] && na < 1021) nargv[na++] = opt;
        nargv[na++] = (char *)posix_path;
        for (int i = 1; i < argc && na < 1023; i++) nargv[na++] = argv[i];
        char ipx[256];
        vfs_translate_path(interp, "/", ipx, sizeof(ipx));
        int lrc = load_elf_into_proc_ex(p, ipx, NULL, 0, na, nargv, envc, envp, depth + 1);
        k68_free(nargv);
        return lrc;
    }

    if (rd < sizeof(Elf32_Ehdr)) return -ENOEXEC;
    const Elf32_Ehdr *eh = (const Elf32_Ehdr *)hdr;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != 1 || eh->e_ident[5] != 2 || eh->e_machine != 4) {
        return -ENOEXEC;
    }

    uint32_t new_urp = mmu68_create_user_space();
    if (!new_urp) return -ENOMEM;
    if (!proc_ensure_vmas(p)) { mmu68_free_user_space(new_urp); return -ENOMEM; }

    uint32_t old_urp = p->urp;
    bool old_shared = p->shares_vm || p->vfork_shared_vm;
    vma_t *saved_vmas = (vma_t *)k68_malloc(MAX_VMAS * sizeof(vma_t));
    if (!saved_vmas) { mmu68_free_user_space(new_urp); return -ENOMEM; }
    int saved_vcnt = p->vma_count;
    if (saved_vcnt > 0) k68_memcpy(saved_vmas, p->vmas, (size_t)saved_vcnt * sizeof(vma_t));
    p->urp = new_urp;
    p->vma_count = 0;

    uint32_t load_bias = (eh->e_type == ET_DYN) ? K68_PIE_BASE : 0U;
    uint32_t max_va = 0, phdr_va = 0;
    char interp_path[160]; interp_path[0] = '\0';

    int rc = map_elf_segments_ex(p, posix_path, mem, mem_len, new_urp, eh, load_bias, &max_va, &phdr_va, interp_path, sizeof(interp_path));
    if (rc != 0) {
        p->urp = old_urp;
        mmu68_free_user_space(new_urp);
        if (saved_vcnt > 0) k68_memcpy(p->vmas, saved_vmas, (size_t)saved_vcnt * sizeof(vma_t));
        p->vma_count = saved_vcnt;
        k68_free(saved_vmas);
        return rc;
    }

    uint32_t main_entry = load_bias + eh->e_entry;
    uint32_t start_pc = main_entry;
    uint32_t interp_base = 0;

    if (interp_path[0]) {
        char ipx[256];
        vfs_translate_path(interp_path, "/", ipx, sizeof(ipx));
        Elf32_Ehdr ieh;
        uint32_t ird = 0;
        if (vfs_read_at(ipx, 0, &ieh, sizeof(ieh), &ird) != 0 || ird < sizeof(ieh) ||
            ieh.e_ident[0] != 0x7F || ieh.e_ident[1] != 'E' || ieh.e_machine != 4) {
            kcon_printf("[ELF] Failed to load PT_INTERP: %s\n", ipx);
            p->urp = old_urp;
            mmu68_free_user_space(new_urp);
            if (saved_vcnt > 0) k68_memcpy(p->vmas, saved_vmas, (size_t)saved_vcnt * sizeof(vma_t));
            p->vma_count = saved_vcnt;
            k68_free(saved_vmas);
            return -ENOENT;
        }
        interp_base = K68_INTERP_BASE;
        rc = map_elf_segments_ex(p, ipx, NULL, 0, new_urp, &ieh, interp_base, NULL, NULL, NULL, 0);
        if (rc != 0) {
            p->urp = old_urp;
            mmu68_free_user_space(new_urp);
            if (saved_vcnt > 0) k68_memcpy(p->vmas, saved_vmas, (size_t)saved_vcnt * sizeof(vma_t));
            p->vma_count = saved_vcnt;
            k68_free(saved_vmas);
            return rc;
        }
        start_pc = interp_base + ieh.e_entry;
    }

    uint32_t user_sp = 0;
    rc = build_user_stack(p, new_urp, posix_path, argc, argv, envc, envp,
                          phdr_va, eh->e_phentsize, eh->e_phnum, interp_base, main_entry, &user_sp);
    if (rc != 0) {
        p->urp = old_urp;
        mmu68_free_user_space(new_urp);
        k68_memcpy(p->vmas, saved_vmas, (size_t)saved_vcnt * sizeof(vma_t));
        p->vma_count = saved_vcnt;
        k68_free(saved_vmas);
        return rc;
    }
    k68_free(saved_vmas);

    /* Commit new address space (never free parent's URP if vfork/CLONE_VM!) */
    p->urp = new_urp;
    p->shares_vm = false;
    p->vfork_shared_vm = false;
    if (max_va < K68_POSIX_VA_BASE) max_va = K68_POSIX_VA_BASE;
    p->brk_base = p->brk_cur = PAGE_ALIGN_UP(max_va);
    p->mmap_hint = K68_MMAP_BASE;
    p->tls_tp = 0;
    p->clear_child_tid = 0;
    p->robust_list = 0;
    p->rseq_uva = 0;
    p->rseq_sig = 0;
    p->pkey_mask = 1U;
    p->altstack_sp = 0;
    p->altstack_size = 0;
    p->altstack_flags = L_SS_DISABLE;
    p->itimer_real_next_ms = 0;
    p->itimer_real_int_ms = 0;
    ptimer_delete_owner(p->tgid);
    p->ru_start_ms = k68_now_ms();
    k68_strncpy(p->exe_path, posix_path, sizeof(p->exe_path) - 1);
    proc_set_comm_from_path(p, posix_path);
    k68_memset(&p->tf, 0, sizeof(p->tf));
    p->tf.usp = user_sp;
    p->tf.sr = 0x0000U;
    p->tf.pc = start_pc;
    k68_memset(p->fpu_state, 0, sizeof(p->fpu_state));

    if (!old_shared && old_urp) mmu68_free_user_space(old_urp);
    smap_gc();
    return 0;
}

static int load_elf_into_proc(proc_t *p, const char *posix_path, int argc, char **argv, int envc, char **envp, int depth) {
    return load_elf_into_proc_ex(p, posix_path, NULL, 0, argc, argv, envc, envp, depth);
}

/* ==================== Core Syscall Helpers ==================== */
static int finish_open_fd(fd_table_t *ft, int fd, int o, uint32_t flags) {
    g_ofiles[o].flags = flags;
    ft->fds[fd] = (int16_t)o;
    ft->fd_cloexec[fd] = (flags & L_O_CLOEXEC) ? 1 : 0;
    return fd;
}

static int do_open_path(proc_t *p, int dirfd, const char *path, uint32_t flags, uint32_t mode,
                        bool *would_block, int *block_pipe_idx) {
    if (would_block) *would_block = false;
    if (block_pipe_idx) *block_pipe_idx = -1;
    fd_table_t *ft = proc_fdtbl(p);
    if (!ft) return -EMFILE;
    char px[512];
    resolve_proc_path(p, dirfd, path, px, sizeof(px));

    int fd = proc_alloc_fd(p, 0);
    if (fd < 0) return fd;
    int sym_hops = 0;
retry_open:

    if (k68_strcmp(px, "/dev/null") == 0)    { int o = ofile_alloc(OF_DEV_NULL);    return o < 0 ? -ENFILE : finish_open_fd(ft, fd, o, flags); }
    if (k68_strcmp(px, "/dev/zero") == 0)    { int o = ofile_alloc(OF_DEV_ZERO);    return o < 0 ? -ENFILE : finish_open_fd(ft, fd, o, flags); }
    if (k68_strcmp(px, "/dev/full") == 0)    { int o = ofile_alloc(OF_DEV_FULL);    return o < 0 ? -ENFILE : finish_open_fd(ft, fd, o, flags); }
    if (k68_strcmp(px, "/dev/urandom") == 0 || k68_strcmp(px, "/dev/random") == 0) {
        int o = ofile_alloc(OF_DEV_URANDOM); return o < 0 ? -ENFILE : finish_open_fd(ft, fd, o, flags);
    }
    if (k68_strcmp(px, "/dev/tty") == 0 || k68_strcmp(px, "/dev/console") == 0) {
        int o = ofile_alloc(OF_TTY);         return o < 0 ? -ENFILE : finish_open_fd(ft, fd, o, flags);
    }
    if (k68_strcmp(px, "/dev/ptmx") == 0) {
        int pi = pty_alloc();
        if (pi < 0) return -ENFILE;
        int o = ofile_alloc(OF_PTY_MASTER);
        if (o < 0) { pty_free(pi); return -ENFILE; }
        g_ptys[pi].master_refs = 1;
        g_ofiles[o].aux_idx = pi;
        return finish_open_fd(ft, fd, o, flags);
    }
    if (k68_strncmp(px, "/dev/pts/", 9) == 0) {
        int pi = parse_fd_num(px + 9);
        if (pi < 0 || pi >= MAX_PTYS || !g_ptys[pi].used) return -ENOENT;
        if (g_ptys[pi].locked) return -EIO;
        int o = ofile_alloc(OF_PTY_SLAVE);
        if (o < 0) return -ENFILE;
        g_ptys[pi].slave_refs++;
        g_ofiles[o].aux_idx = pi;
        return finish_open_fd(ft, fd, o, flags);
    }
    if (k68_strcmp(px, "/dev/stdin") == 0 || k68_strcmp(px, "/dev/stdout") == 0 || k68_strcmp(px, "/dev/stderr") == 0) {
        int tfd = (k68_strcmp(px, "/dev/stdin") == 0) ? 0 : (k68_strcmp(px, "/dev/stdout") == 0 ? 1 : 2);
        ofile_t *tof = proc_get_of(p, tfd);
        if (!tof) return -EBADF;
        ft->fds[fd] = ft->fds[tfd];
        ft->fd_cloexec[fd] = (flags & L_O_CLOEXEC) ? 1 : 0;
        tof->refcnt++;
        return fd;
    }
    if (k68_strcmp(px, "/dev") == 0 || k68_strcmp(px, "/dev/pts") == 0 || k68_strcmp(px, "/proc") == 0 ||
        k68_strcmp(px, "/dev/fd") == 0 || is_sysfs_dir(px) ||
        k68_strcmp(px, "/proc/sys") == 0 || k68_strcmp(px, "/proc/sys/kernel") == 0 ||
        k68_strcmp(px, "/proc/sys/vm") == 0) {
        if ((flags & L_O_ACCMODE) != L_O_RDONLY) return -EISDIR;
        int o = ofile_alloc(OF_DIR);
        if (o < 0) return -ENFILE;
        k68_strncpy(g_ofiles[o].path, px, sizeof(g_ofiles[o].path) - 1);
        return finish_open_fd(ft, fd, o, flags);
    }
    const char *sub = NULL;
    proc_t *pt = match_proc_pid_prefix(p, px, &sub);
    if (pt && sub) {
        pt = resolve_proc_task_target(pt, &sub);
        if (!pt) return -ENOENT;
        if (!sub[0] || k68_strcmp(sub, "fd") == 0 || k68_strcmp(sub, "fdinfo") == 0 || k68_strcmp(sub, "task") == 0) {
            if ((flags & L_O_ACCMODE) != L_O_RDONLY) return -EISDIR;
            int o = ofile_alloc(OF_DIR);
            if (o < 0) return -ENFILE;
            const char *dpath = !sub[0] ? "/proc/self" :
                                (k68_strcmp(sub, "fd") == 0 ? "/proc/self/fd" :
                                (k68_strcmp(sub, "fdinfo") == 0 ? "/proc/self/fdinfo" : "/proc/self/task"));
            k68_strncpy(g_ofiles[o].path, dpath, sizeof(g_ofiles[o].path) - 1);
            return finish_open_fd(ft, fd, o, flags);
        }
        if (k68_strncmp(sub, "fd/", 3) == 0) {
            int tfd = parse_fd_num(sub + 3);
            ofile_t *tof = (tfd >= 0) ? proc_get_of(pt, tfd) : NULL;
            if (!tof) return -ENOENT;
            ft->fds[fd] = ft->fds[tfd];
            ft->fd_cloexec[fd] = (flags & L_O_CLOEXEC) ? 1 : 0;
            tof->refcnt++;
            return fd;
        }
        if (k68_strcmp(sub, "comm") == 0) {
            int o = ofile_alloc(OF_PROC_COMM);
            if (o < 0) return -ENFILE;
            g_ofiles[o].aux_idx = (int)(pt - g_procs);
            return finish_open_fd(ft, fd, o, flags);
        }
        if (k68_strcmp(sub, "exe") == 0) {
            k68_strncpy(px, pt->exe_path, sizeof(px) - 1);
        } else if (k68_strcmp(sub, "cwd") == 0) {
            k68_strncpy(px, pt->cwd, sizeof(px) - 1);
        } else {
            int o = ofile_alloc(OF_PROC_MEM);
            if (o < 0) return -ENFILE;
            char *txt = (char *)k68_zalloc(4096);
            if (!txt) { ofile_put(o); return -ENOMEM; }
            uint32_t vl = build_proc_file(p, px, txt, 4096);
            if (vl == 0 && k68_strcmp(sub, "cmdline") != 0 && k68_strcmp(sub, "environ") != 0 &&
                k68_strcmp(sub, "maps") != 0 && k68_strcmp(sub, "stat") != 0 &&
                k68_strcmp(sub, "status") != 0 && k68_strcmp(sub, "statm") != 0 &&
                k68_strcmp(sub, "limits") != 0 && k68_strcmp(sub, "loginuid") != 0) {
                k68_free(txt); ofile_put(o); return -ENOENT;
            }
            g_ofiles[o].vdata = txt;
            g_ofiles[o].vlen = vl;
            g_ofiles[o].vcap = 4096;
            return finish_open_fd(ft, fd, o, flags);
        }
    }
    if (is_proc_global_file(px) || is_sysfs_file(px)) {
        int o = ofile_alloc(OF_PROC_MEM);
        if (o < 0) return -ENFILE;
        char *txt = (char *)k68_zalloc(2048);
        if (!txt) { ofile_put(o); return -ENOMEM; }
        g_ofiles[o].vdata = txt;
        g_ofiles[o].vlen = build_proc_file(p, px, txt, 2048);
        g_ofiles[o].vcap = 2048;
        return finish_open_fd(ft, fd, o, flags);
    }

    int fidx = fifo_find_by_path(px);
    if (fidx >= 0) {
        named_fifo_t *nf = &g_named_fifos[fidx];
        uint32_t acc = flags & L_O_ACCMODE;
        bool nb = (flags & L_O_NONBLOCK) != 0;
        if (nf->pipe_idx < 0 || nf->pipe_idx >= MAX_PIPES) return -ENXIO;
        pipe_t *pp = &g_pipes[nf->pipe_idx];
        if (acc == L_O_WRONLY) {
            if (nb && pp->readers == 0 && nf->waiting_readers == 0) return -ENXIO;
            if (!nb) {
                if (p->wait_fifo_slot_plus1 == (uint8_t)(fidx + 1) && p->wait_fifo_dir == 2) {
                    bool ready = (pp->readers > 0 || nf->waiting_readers > 0 || nf->r_opens != p->wait_fifo_gen);
                    if (ready) {
                        if (nf->waiting_writers > 0) nf->waiting_writers--;
                        p->wait_fifo_slot_plus1 = 0; p->wait_fifo_dir = 0;
                    } else if (proc_has_unmasked_pending(p)) {
                        if (nf->waiting_writers > 0) nf->waiting_writers--;
                        p->wait_fifo_slot_plus1 = 0; p->wait_fifo_dir = 0;
                        return -EINTR;
                    } else {
                        if (would_block) *would_block = true;
                        if (block_pipe_idx) *block_pipe_idx = nf->pipe_idx;
                        return -EAGAIN;
                    }
                } else if (pp->readers == 0 && nf->waiting_readers == 0) {
                    p->wait_fifo_slot_plus1 = (uint8_t)(fidx + 1);
                    p->wait_fifo_dir = 2;
                    p->wait_fifo_gen = nf->r_opens;
                    nf->waiting_writers++;
                    if (would_block) *would_block = true;
                    if (block_pipe_idx) *block_pipe_idx = nf->pipe_idx;
                    return -EAGAIN;
                }
            }
        } else if (acc == L_O_RDONLY) {
            if (!nb) {
                if (p->wait_fifo_slot_plus1 == (uint8_t)(fidx + 1) && p->wait_fifo_dir == 1) {
                    bool ready = (pp->writers > 0 || nf->waiting_writers > 0 || nf->w_opens != p->wait_fifo_gen);
                    if (ready) {
                        if (nf->waiting_readers > 0) nf->waiting_readers--;
                        p->wait_fifo_slot_plus1 = 0; p->wait_fifo_dir = 0;
                    } else if (proc_has_unmasked_pending(p)) {
                        if (nf->waiting_readers > 0) nf->waiting_readers--;
                        p->wait_fifo_slot_plus1 = 0; p->wait_fifo_dir = 0;
                        return -EINTR;
                    } else {
                        if (would_block) *would_block = true;
                        if (block_pipe_idx) *block_pipe_idx = nf->pipe_idx;
                        return -EAGAIN;
                    }
                } else if (pp->writers == 0 && nf->waiting_writers == 0) {
                    p->wait_fifo_slot_plus1 = (uint8_t)(fidx + 1);
                    p->wait_fifo_dir = 1;
                    p->wait_fifo_gen = nf->w_opens;
                    nf->waiting_readers++;
                    if (would_block) *would_block = true;
                    if (block_pipe_idx) *block_pipe_idx = nf->pipe_idx;
                    return -EAGAIN;
                }
            }
        }
        uint8_t kind = (acc == L_O_WRONLY) ? OF_FIFO_W : OF_FIFO_R;
        int o = ofile_alloc(kind);
        if (o < 0) return -ENFILE;
        g_ofiles[o].pipe_idx = nf->pipe_idx;
        g_ofiles[o].aux_idx = fidx;
        k68_strncpy(g_ofiles[o].path, px, sizeof(g_ofiles[o].path) - 1);
        if (kind == OF_FIFO_R) { pp->readers++; nf->r_opens++; }
        else { pp->writers++; nf->w_opens++; }
        wake_pipe_waiters(nf->pipe_idx);
        return finish_open_fd(ft, fd, o, flags);
    }

    fs_stat_t lst;
    int lrc = vfs_stat_posix(px, &lst, false);
    if (lrc == 0 && (lst.mode & FS_MODE_IFMT) == FS_MODE_IFLNK) {
        if (flags & L_O_NOFOLLOW) return -ELOOP;
        if ((flags & L_O_CREAT) && (flags & L_O_EXCL)) return -EEXIST;
    }

    fs_stat_t st;
    int src = vfs_stat_posix(px, &st, true);
    if (src == -ENOENT && lrc == 0 && (lst.mode & FS_MODE_IFMT) == FS_MODE_IFLNK && sym_hops < 4) {
        char ltarget[512];
        int rl = vfs_readlink(px, ltarget, sizeof(ltarget) - 1);
        if (rl > 0) {
            ltarget[rl] = '\0';
            if (k68_strncmp(ltarget, "/proc", 5) == 0 ||
                k68_strncmp(ltarget, "/sys", 4) == 0 ||
                k68_strncmp(ltarget, "/dev", 4) == 0) {
                k68_strncpy(px, ltarget, sizeof(px) - 1);
                px[sizeof(px) - 1] = '\0';
                sym_hops++;
                goto retry_open;
            }
        }
    }
    bool exists = (src == 0);
    if (!exists && src != -ENOENT) return src;
    if (exists && (flags & L_O_CREAT) && (flags & L_O_EXCL)) return -EEXIST;
    bool created = false;
    if (!exists) {
        if (!(flags & L_O_CREAT)) return -ENOENT;
        int wrc = vfs_write_all(px, "", 0);
        if (wrc != 0) return (wrc < 0) ? wrc : -EIO;
        if (vfs_stat_posix(px, &st, true) != 0) return -EIO;
        if (mode & 07777U) vfs_chmod(px, (mode & ~p->umask_val) & 07777U);
        created = true;
    }
    if ((flags & L_O_DIRECTORY) && !(st.mode & FS_MODE_IFDIR)) return -ENOTDIR;
    if ((st.mode & FS_MODE_IFDIR) && (flags & L_O_ACCMODE) != L_O_RDONLY) return -EISDIR;
    if ((flags & L_O_TRUNC) && !(st.mode & FS_MODE_IFDIR)) {
        vfs_truncate(px, 0);
        if (exists) inotify_emit(px, L_IN_MODIFY, 0U, false);
    }

    bool is_dir = (st.mode & FS_MODE_IFDIR) != 0;
    int o = ofile_alloc(is_dir ? OF_DIR : OF_FILE);
    if (o < 0) return -ENFILE;
    k68_strncpy(g_ofiles[o].path, px, sizeof(g_ofiles[o].path) - 1);
    if (created) inotify_emit(px, L_IN_CREATE, 0U, is_dir);
    inotify_emit(px, L_IN_OPEN, 0U, is_dir);
    return finish_open_fd(ft, fd, o, flags);
}

static int do_mmap_common(proc_t *p, uint32_t addr, uint32_t len, uint32_t prot, uint32_t flags, int fd, uint64_t off) {
    if (len == 0) return -EINVAL;
    uint32_t stype = flags & 0x0FU;
    if (stype != L_MAP_SHARED && stype != L_MAP_PRIVATE && stype != L_MAP_SHARED_VALIDATE) return -EINVAL;
    uint32_t plen = PAGE_ALIGN_UP(len);
    if (plen == 0 || plen > 64U * 1024U * 1024U) return -ENOMEM;
    uint32_t base = 0;
    if (flags & L_MAP_FIXED_NOREPLACE) {
        if (addr & 0xFFFU) return -EINVAL;
        base = addr;
        if (base < K68_POSIX_VA_BASE || base + plen > K68_POSIX_VA_END) return -ENOMEM;
        if (p->vmas) for (int i = 0; i < p->vma_count; i++) {
            if (p->vmas[i].end > base && p->vmas[i].start < base + plen) return -EEXIST;
        }
    } else if (flags & L_MAP_FIXED) {
        if (addr & 0xFFFU) return -EINVAL;
        base = addr;
        if (base < K68_POSIX_VA_BASE || base + plen > K68_POSIX_VA_END) return -ENOMEM;
        smap_sync_vma(p, base, base + plen);
        for (uint32_t va = base; va < base + plen; va += PAGE_SZ) {
            mmu68_unmap_user_page_noflush(p->urp, va);
        }
        mmu68_flush_all();
        vma_remove_range(p, base, base + plen);
    } else {
        if (addr >= K68_POSIX_VA_BASE && addr + plen < K68_STACK_GROW_LIMIT) {
            uint32_t cand = PAGE_ALIGN_DOWN(addr);
            bool clash = false;
            if (p->vmas) for (int i = 0; i < p->vma_count; i++) {
                if (p->vmas[i].end > cand && p->vmas[i].start < cand + plen) { clash = true; break; }
            }
            if (!clash) base = cand;
        }
        if (!base) {
            base = vma_find_free_range(p, plen);
            if (!base) return -ENOMEM;
            if (base + plen > p->mmap_hint && base + plen < K68_MMAP_LIMIT) {
                p->mmap_hint = base + plen;
            }
        }
    }
    if (base < K68_POSIX_VA_BASE || base + plen > K68_POSIX_VA_END) return -ENOMEM;

    bool is_anon = (flags & L_MAP_ANON) != 0 || fd < 0;
    bool is_shared = (flags & L_MAP_SHARED) != 0;
    bool readable = (prot & L_PROT_READ) != 0 || (prot & L_PROT_EXEC) != 0;
    bool writable = (prot & L_PROT_WRITE) != 0;
    bool prot_none = (prot & 7U) == 0;
    int16_t smap_id = -1;

    if (!is_anon && fd >= 0) {
        ofile_t *of = proc_get_of(p, fd);
        if (!of) return -EBADF;
        if (is_shared && of->kind == OF_FILE && !of->detached && of->path[0]) {
            fs_stat_t st; uint32_t fsz = 0;
            if (vfs_stat(of->path, &st) == 0) fsz = (uint32_t)st.size;
            smap_id = (int16_t)smap_alloc(of->path, fsz);
        }
    }

    bool eager = !prot_none && ((!is_anon) || is_shared || (plen <= 1024U * 1024U));
    bool mapped_memfd_shm = false;
    if (!is_anon && is_shared && fd >= 0 && !prot_none) {
        ofile_t *of = proc_get_of(p, fd);
        if (of && of->kind == OF_MEMFD) {
            uint64_t end_off = (uint64_t)off + (uint64_t)plen;
            if (end_off > 8U * 1024U * 1024U) return -ENOMEM;
            uint32_t need_pages = (uint32_t)((end_off + PAGE_SZ - 1U) / PAGE_SZ);
            if (need_pages == 0) need_pages = 1;
            if (need_pages > of->shm_npages) {
                uint32_t *nf = (uint32_t *)k68_zalloc(need_pages * sizeof(uint32_t));
                if (!nf) return -ENOMEM;
                for (uint32_t i = 0; i < of->shm_npages; i++) nf[i] = of->shm_frames[i];
                uint32_t old_np = of->shm_npages;
                for (uint32_t i = old_np; i < need_pages; i++) {
                    uint32_t pa = mmu68_alloc_frame();
                    if (!pa) {
                        for (uint32_t j = old_np; j < i; j++) mmu68_free_frame(nf[j]);
                        k68_free(nf);
                        return -ENOMEM;
                    }
                    if (of->vdata && (i * PAGE_SZ) < of->vlen) {
                        uint32_t avail = of->vlen - (i * PAGE_SZ);
                        if (avail > PAGE_SZ) avail = PAGE_SZ;
                        k68_memcpy(k68_phys_to_kva(pa), of->vdata + (i * PAGE_SZ), avail);
                    }
                    nf[i] = pa;
                }
                if (of->shm_frames) k68_free(of->shm_frames);
                of->shm_frames = nf;
                of->shm_npages = need_pages;
            }
            uint32_t start_pg = (uint32_t)(off / PAGE_SZ);
            uint32_t np = plen / PAGE_SZ;
            for (uint32_t i = 0; i < np; i++) {
                uint32_t pa = of->shm_frames[start_pg + i];
                mmu68_ref_frame(pa);
                if (mmu68_map_user_page_shared_noflush(p->urp, base + i * PAGE_SZ, pa, writable) != 0) {
                    mmu68_free_frame(pa);
                    for (uint32_t j = 0; j < i; j++) {
                        mmu68_unmap_user_page_noflush(p->urp, base + j * PAGE_SZ);
                    }
                    mmu68_flush_all();
                    return -ENOMEM;
                }
            }
            mmu68_flush_all();
            mapped_memfd_shm = true;
            eager = false;
        }
    }
    if (eager) {
        if (is_shared && plen > 8U * 1024U * 1024U) return -ENOMEM;
        for (uint32_t va = base; va < base + plen; va += PAGE_SZ) {
            uint32_t pa = mmu68_alloc_frame();
            if (!pa) { mmu68_flush_all(); return -ENOMEM; }
            if (is_shared) mmu68_map_user_page_shared_noflush(p->urp, va, pa, true);
            else mmu68_map_user_page_noflush(p->urp, va, pa, true);
        }
        mmu68_flush_all();
    }

    if (!mapped_memfd_shm && !is_anon && fd >= 0 && !prot_none) {
        ofile_t *of = proc_get_of(p, fd);
        if (of->kind == OF_FILE && !of->detached) {
            uint8_t *io = (uint8_t *)k68_malloc(32768);
            if (!io) return -ENOMEM;
            uint32_t done = 0;
            while (done < len) {
                uint32_t ch = (len - done) < 32768U ? (len - done) : 32768U;
                uint32_t rd = 0;
                if (vfs_read_at(of->path, off + done, io, ch, &rd) != 0 || rd == 0) break;
                copy_to_user(p->urp, base + done, io, rd);
                done += rd;
            }
            k68_free(io);
        } else if (of->kind == OF_MEMFD && of->shm_frames && off < of->vlen) {
            uint32_t cp = of->vlen - (uint32_t)off;
            if (cp > len) cp = len;
            uint32_t done = 0;
            while (done < cp) {
                uint32_t pos = (uint32_t)off + done;
                uint32_t pg = pos / PAGE_SZ;
                uint32_t po = pos % PAGE_SZ;
                if (pg >= of->shm_npages) break;
                uint32_t ch = PAGE_SZ - po;
                if (ch > cp - done) ch = cp - done;
                copy_to_user(p->urp, base + done, (const char *)k68_phys_to_kva(of->shm_frames[pg]) + po, ch);
                done += ch;
            }
        } else if ((of->kind == OF_MEMFD || (of->kind == OF_FILE && of->detached)) && of->vdata && off < of->vlen) {
            uint32_t cp = of->vlen - (uint32_t)off;
            if (cp > len) cp = len;
            copy_to_user(p->urp, base, of->vdata + off, cp);
        }
    }

    if ((eager || mapped_memfd_shm) && !writable) {
        for (uint32_t va = base; va < base + plen; va += PAGE_SZ) {
            mmu68_protect_user_page_prot_noflush(p->urp, va, readable, false);
        }
        if (p->urp == mmu68_current_urp()) mmu68_flush_all();
    }
    uint8_t vfl = (is_anon ? VMA_FLAG_ANON : 0U) | (is_shared ? VMA_FLAG_SHARED : 0U);
    vma_add(p, base, base + plen, (uint8_t)(prot & 7U), vfl, (uint32_t)off, smap_id);
    return (int)base;
}

static int emit_dirent(proc_t *p, uint32_t buf_uva, uint32_t count, uint32_t *written,
                       uint64_t ino, uint64_t off, uint8_t dtype, const char *name, bool is64) {
    uint32_t nl = (uint32_t)k68_strlen(name);
    uint8_t tmp[256];
    if (is64) {
        uint16_t rec = (uint16_t)((19U + nl + 1U + 3U) & ~3U);
        if (*written + rec > count || rec > sizeof(tmp)) return 0;
        k68_memset(tmp, 0, rec);
        wr_be64(tmp + 0, ino);
        wr_be64(tmp + 8, off);
        wr_be16(tmp + 16, rec);
        tmp[18] = dtype;
        k68_memcpy(tmp + 19, name, nl);
        if (u_copy_to(p, buf_uva + *written, tmp, rec) != 0) return -EFAULT;
        *written += rec;
        return 1;
    } else {
        uint16_t rec = (uint16_t)((10U + nl + 2U + 3U) & ~3U);
        if (*written + rec > count || rec > sizeof(tmp)) return 0;
        k68_memset(tmp, 0, rec);
        wr_be32(tmp + 0, (uint32_t)ino);
        wr_be32(tmp + 4, (uint32_t)off);
        wr_be16(tmp + 8, rec);
        k68_memcpy(tmp + 10, name, nl);
        tmp[rec - 1] = dtype;
        if (u_copy_to(p, buf_uva + *written, tmp, rec) != 0) return -EFAULT;
        *written += rec;
        return 1;
    }
}

static int do_getdents(proc_t *p, int fd, uint32_t buf_uva, uint32_t count, bool is64) {
    ofile_t *of = proc_get_of(p, fd);
    if (!of || of->kind != OF_DIR) return -ENOTDIR;
    uint32_t written = 0;

    if (k68_strcmp(of->path, "/dev") == 0) {
        static const char *const devs[] = {
            ".", "..", "null", "zero", "full", "random", "urandom",
            "tty", "console", "stdin", "stdout", "stderr", "fd", "shm", "ptmx", "pts", NULL
        };
        static const uint8_t dtypes[] = { 4, 4, 2, 2, 2, 2, 2, 2, 2, 10, 10, 10, 4, 4, 2, 4 };
        while (devs[of->pos]) {
            int er = emit_dirent(p, buf_uva, count, &written, 90000ULL + of->pos, of->pos + 1ULL,
                                 dtypes[of->pos], devs[of->pos], is64);
            if (er < 0) return er;
            if (er == 0) break;
            of->pos++;
        }
        return (int)written;
    }
    if (k68_strcmp(of->path, "/dev/pts") == 0) {
        while ((int)of->pos < 2 + MAX_PTYS) {
            int idx = (int)of->pos;
            if (idx == 0 || idx == 1) {
                int er = emit_dirent(p, buf_uva, count, &written, 90500ULL + idx, idx + 1ULL, 4, idx == 0 ? "." : "..", is64);
                if (er < 0) return er;
                if (er == 0) break;
            } else if (g_ptys[idx - 2].used) {
                char nm[16];
                k68_snprintf(nm, sizeof(nm), "%d", idx - 2);
                int er = emit_dirent(p, buf_uva, count, &written, 90510ULL + idx, idx + 1ULL, 2, nm, is64);
                if (er < 0) return er;
                if (er == 0) break;
            }
            of->pos++;
        }
        return (int)written;
    }
    if (k68_strcmp(of->path, "/proc") == 0) {
        static const char *const procs[] = {
            ".", "..", "self", "cpuinfo", "meminfo", "mounts", "uptime", "version", "stat", "loadavg", "sys", NULL
        };
        static const uint8_t ptypes[] = { 4, 4, 10, 8, 8, 8, 8, 8, 8, 8, 4 };
        int base_n = 11;
        while ((int)of->pos < base_n) {
            int er = emit_dirent(p, buf_uva, count, &written, 90100ULL + of->pos, of->pos + 1ULL,
                                 ptypes[of->pos], procs[of->pos], is64);
            if (er < 0) return er;
            if (er == 0) return (int)written;
            of->pos++;
        }
        while ((int)of->pos < base_n + MAX_PROCS) {
            int pi = (int)of->pos - base_n;
            proc_t *q = &g_procs[pi];
            if (q->state != PROC_FREE && !q->is_thread) {
                char nm[16];
                k68_snprintf(nm, sizeof(nm), "%u", q->tgid);
                int er = emit_dirent(p, buf_uva, count, &written, 90200ULL + q->tgid, of->pos + 1ULL, 4, nm, is64);
                if (er < 0) return er;
                if (er == 0) break;
            }
            of->pos++;
        }
        return (int)written;
    }
    if (k68_strcmp(of->path, "/proc/self") == 0) {
        static const char *const selfs[] = {
            ".", "..", "exe", "cwd", "cmdline", "environ", "maps", "stat", "statm", "limits",
            "status", "comm", "loginuid", "fd", "fdinfo", "task", NULL
        };
        static const uint8_t stypes[] = { 4, 4, 10, 10, 8, 8, 8, 8, 8, 8, 8, 8, 8, 4, 4, 4 };
        while (selfs[of->pos]) {
            int er = emit_dirent(p, buf_uva, count, &written, 90300ULL + of->pos, of->pos + 1ULL,
                                 stypes[of->pos], selfs[of->pos], is64);
            if (er < 0) return er;
            if (er == 0) break;
            of->pos++;
        }
        return (int)written;
    }
    if (k68_strcmp(of->path, "/proc/self/task") == 0) {
        while ((int)of->pos < 2 + MAX_PROCS) {
            int idx = (int)of->pos;
            if (idx == 0 || idx == 1) {
                int er = emit_dirent(p, buf_uva, count, &written, 90600ULL + idx, idx + 1ULL, 4, idx == 0 ? "." : "..", is64);
                if (er < 0) return er;
                if (er == 0) break;
            } else {
                proc_t *q = &g_procs[idx - 2];
                if (q->state != PROC_FREE && q->state != PROC_ZOMBIE && q->tgid == p->tgid) {
                    char nm[16];
                    k68_snprintf(nm, sizeof(nm), "%u", q->pid);
                    int er = emit_dirent(p, buf_uva, count, &written, 90610ULL + q->pid, idx + 1ULL, 4, nm, is64);
                    if (er < 0) return er;
                    if (er == 0) break;
                }
            }
            of->pos++;
        }
        return (int)written;
    }
    if (k68_strcmp(of->path, "/proc/self/fdinfo") == 0) {
        fd_table_t *ft = proc_fdtbl(p);
        while ((int)of->pos < 2 + MAX_PROC_FDS) {
            int idx = (int)of->pos;
            if (idx == 0 || idx == 1) {
                int er = emit_dirent(p, buf_uva, count, &written, 90700ULL + idx, idx + 1ULL, 4, idx == 0 ? "." : "..", is64);
                if (er < 0) return er;
                if (er == 0) break;
            } else if (ft && ft->fds[idx - 2] >= 0) {
                char nm[16];
                k68_snprintf(nm, sizeof(nm), "%d", idx - 2);
                int er = emit_dirent(p, buf_uva, count, &written, 90710ULL + idx, idx + 1ULL, 8, nm, is64);
                if (er < 0) return er;
                if (er == 0) break;
            }
            of->pos++;
        }
        return (int)written;
    }
    if (k68_strcmp(of->path, "/proc/self/fd") == 0 || k68_strcmp(of->path, "/dev/fd") == 0) {
        fd_table_t *ft = proc_fdtbl(p);
        while ((int)of->pos < 2 + MAX_PROC_FDS) {
            int idx = (int)of->pos;
            if (idx == 0 || idx == 1) {
                int er = emit_dirent(p, buf_uva, count, &written, 90400ULL + idx, idx + 1ULL, 4, idx == 0 ? "." : "..", is64);
                if (er < 0) return er;
                if (er == 0) break;
            } else if (ft && ft->fds[idx - 2] >= 0) {
                char nm[16];
                k68_snprintf(nm, sizeof(nm), "%d", idx - 2);
                int er = emit_dirent(p, buf_uva, count, &written, 90410ULL + idx, idx + 1ULL, 10, nm, is64);
                if (er < 0) return er;
                if (er == 0) break;
            }
            of->pos++;
        }
        return (int)written;
    }

    const int MAX_DE = 1024;
    fs_dirent_t *ents = (fs_dirent_t *)k68_zalloc((size_t)MAX_DE * sizeof(fs_dirent_t));
    if (!ents) return -ENOMEM;
    int real_n = vfs_readdir(of->path, ents, MAX_DE);
    if (real_n < 0) { k68_free(ents); return real_n; }
    int total_n = real_n + 2;
    while ((int)of->pos < total_n) {
        int idx = (int)of->pos;
        const char *name; uint64_t ino; uint8_t dtype;
        if (idx == 0) { name = "."; ino = 1; dtype = 4; }
        else if (idx == 1) { name = ".."; ino = 1; dtype = 4; }
        else {
            fs_dirent_t *e = &ents[idx - 2];
            name = e->name;
            ino = e->ino ? (uint64_t)e->ino : (uint64_t)(idx + 10);
            dtype = e->is_symlink ? 10 : (e->is_dir ? 4 : 8);
        }
        int er = emit_dirent(p, buf_uva, count, &written, ino, (uint64_t)(idx + 1), dtype, name, is64);
        if (er < 0) { k68_free(ents); return er; }
        if (er == 0) break;
        of->pos++;
    }
    k68_free(ents);
    return (int)written;
}

static int do_fork_or_clone(int cur_idx, uint32_t flags, uint32_t new_usp, uint32_t ptid_uva, uint32_t tls_val, uint32_t ctid_uva) {
    int ci = -1;
    for (int i = 0; i < MAX_PROCS; i++) if (g_procs[i].state == PROC_FREE) { ci = i; break; }
    if (ci < 0) return -EAGAIN;

    proc_t *par = &g_procs[cur_idx];
    proc_t *ch = &g_procs[ci];
    k68_memset(ch, 0, sizeof(*ch));
    ch->fd_tbl_idx = -1;

    bool is_thread = (flags & L_CLONE_THREAD) != 0;
    bool is_vfork  = (flags & L_CLONE_VFORK) != 0;
    /* Honor CLONE_VM EVEN when paired with CLONE_VFORK (glibc 2.39 posix_spawn!) */
    bool share_vm  = ((flags & L_CLONE_VM) != 0) || is_vfork;
    bool share_fds = (flags & L_CLONE_FILES) != 0 || is_thread;
    ch->urp = share_vm ? par->urp : mmu68_clone_cow(par->urp);
    if (!ch->urp) return -ENOMEM;

    int nft = share_fds ? par->fd_tbl_idx : fdtbl_clone(par->fd_tbl_idx);
    if (nft < 0) {
        if (!share_vm) mmu68_free_user_space(ch->urp);
        return -EMFILE;
    }
    if (share_fds) g_fdtbls[nft].refcnt++;

    ch->shares_vm       = share_vm;
    ch->vfork_shared_vm = is_vfork && !is_thread;
    ch->shares_fds      = share_fds;
    ch->fd_tbl_idx      = nft;
    ch->state           = PROC_RUNNABLE;
    ch->wait_kind       = WAIT_NONE;
    ch->io_waiting      = 0;
    ch->wait_fifo_slot_plus1 = 0;
    ch->wait_fifo_dir   = 0;
    ch->wait_fifo_gen   = 0;
    ch->is_thread       = is_thread;
    ch->pid             = g_next_pid++;
    ch->tgid            = is_thread ? par->tgid : ch->pid;
    ch->ppid            = is_thread ? par->ppid : par->pid;
    ch->parent_idx      = is_thread ? par->parent_idx : cur_idx;
    ch->pgid            = par->pgid;
    ch->sid             = par->sid;
    ch->uid = par->uid; ch->euid = par->euid; ch->suid = par->suid;
    ch->gid = par->gid; ch->egid = par->egid; ch->sgid = par->sgid;
    ch->fsuid = par->fsuid; ch->fsgid = par->fsgid;
    ch->ngroups = par->ngroups;
    k68_memcpy(ch->groups, par->groups, sizeof(ch->groups));
    k68_memcpy(ch->rlim_cur, par->rlim_cur, sizeof(ch->rlim_cur));
    k68_memcpy(ch->rlim_max, par->rlim_max, sizeof(ch->rlim_max));
    ch->priority        = par->priority;
    ch->sched_policy    = par->sched_policy;
    ch->sched_priority  = par->sched_priority;
    ch->cpu_affinity    = par->cpu_affinity ? par->cpu_affinity : 1U;
    ch->pdeathsig       = 0;
    ch->dumpable        = par->dumpable;
    ch->keepcaps        = par->keepcaps;
    ch->child_subreaper = 0;
    ch->no_new_privs    = par->no_new_privs;
    ch->timerslack_ns   = par->timerslack_ns ? par->timerslack_ns : 50000ULL;
    ch->personality     = par->personality;
    ch->cap_eff         = par->cap_eff;
    ch->cap_prm         = par->cap_prm;
    ch->cap_inh         = par->cap_inh;
    ch->child_ru_ms     = 0;
    ch->rseq_uva        = 0;
    ch->rseq_sig        = 0;
    ch->pkey_mask       = par->pkey_mask ? par->pkey_mask : 1U;
    k68_strncpy(ch->root_dir, par->root_dir, sizeof(ch->root_dir) - 1);
    ch->wait_pipe_idx   = -1;
    ch->wait_vfork_child = -1;
    ch->ru_start_ms     = k68_now_ms();
    ch->tf = par->tf;
    k68_save_fpu(par->fpu_state);
    k68_memcpy(ch->fpu_state, par->fpu_state, sizeof(ch->fpu_state));
    ch->tf.d[0] = 0;
    if (new_usp) ch->tf.usp = new_usp;
    ch->brk_base = par->brk_base;
    ch->brk_cur = par->brk_cur;
    ch->mmap_hint = par->mmap_hint;
    ch->tls_tp = (flags & L_CLONE_SETTLS) ? tls_val : par->tls_tp;
    ch->clear_child_tid = (flags & L_CLONE_CHILD_CLEARTID) ? ctid_uva : 0;
    ch->umask_val = par->umask_val;
    ch->altstack_sp = par->altstack_sp;
    ch->altstack_size = par->altstack_size;
    ch->altstack_flags = par->altstack_flags;
    k68_strncpy(ch->comm, par->comm, sizeof(ch->comm) - 1);
    k68_strncpy(ch->cwd, par->cwd, sizeof(ch->cwd) - 1);
    k68_strncpy(ch->exe_path, par->exe_path, sizeof(ch->exe_path) - 1);
    ch->vma_count = par->vma_count;
    if (par->vma_count > 0 && par->vmas) {
        if (!proc_ensure_vmas(ch)) {
            fdtbl_put(nft);
            if (!share_vm) mmu68_free_user_space(ch->urp);
            k68_memset(ch, 0, sizeof(*ch));
            ch->fd_tbl_idx = -1;
            return -ENOMEM;
        }
        k68_memcpy(ch->vmas, par->vmas, (size_t)par->vma_count * sizeof(vma_t));
    }
    k68_memcpy(ch->sig_actions, par->sig_actions, sizeof(ch->sig_actions));
    ch->sig_mask[0] = par->sig_mask[0];
    ch->sig_mask[1] = par->sig_mask[1];
    if ((flags & L_CLONE_PARENT_SETTID) && ptid_uva) u_copy_to(par, ptid_uva, &ch->pid, 4);
    if ((flags & L_CLONE_CHILD_SETTID) && ctid_uva) u_copy_to(ch, ctid_uva, &ch->pid, 4);
    return ci;
}

static int32_t netlink_handle_req(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len);
static int32_t netlink_pop_buf(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len, bool peek);

static bool pty_ring_push(uint8_t *buf, uint32_t *w, uint32_t *cnt, uint8_t b) {
    if (!buf || *cnt >= PTY_BUF_SZ) return false;
    buf[*w] = b;
    *w = (*w + 1U) % PTY_BUF_SZ;
    (*cnt)++;
    return true;
}

static uint8_t pty_ring_pop(const uint8_t *buf, uint32_t *r, uint32_t *cnt) {
    uint8_t b = buf[*r];
    *r = (*r + 1U) % PTY_BUF_SZ;
    (*cnt)--;
    return b;
}

static int32_t pty_do_read(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len, bool *would_block) {
    int pi = of->aux_idx;
    if (pi < 0 || pi >= MAX_PTYS || !g_ptys[pi].used) return -EIO;
    pty_pair_t *pt = &g_ptys[pi];
    bool is_master = (of->kind == OF_PTY_MASTER);
    uint8_t  *rbuf = is_master ? pt->s2m : pt->m2s;
    uint32_t *rpos = is_master ? &pt->s2m_r : &pt->m2s_r;
    uint32_t *rcnt = is_master ? &pt->s2m_cnt : &pt->m2s_cnt;
    if (*rcnt == 0) {
        if (is_master && pt->slave_refs == 0) return -EIO;
        if (!is_master && pt->master_refs == 0) return 0;
        if (of->flags & L_O_NONBLOCK) return -EAGAIN;
        if (would_block) *would_block = true;
        return -EAGAIN;
    }
    uint32_t n = len < *rcnt ? len : *rcnt;
    uint8_t tmp[256];
    uint32_t done = 0;
    while (done < n) {
        uint32_t ch = (n - done) < sizeof(tmp) ? (n - done) : (uint32_t)sizeof(tmp);
        for (uint32_t i = 0; i < ch; i++) tmp[i] = pty_ring_pop(rbuf, rpos, rcnt);
        if (u_copy_to(p, buf_uva + done, tmp, ch) != 0) return -EFAULT;
        done += ch;
    }
    wake_io_waiters();
    return (int32_t)done;
}

static int32_t pty_do_write(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len, bool *would_block) {
    int pi = of->aux_idx;
    if (pi < 0 || pi >= MAX_PTYS || !g_ptys[pi].used) return -EIO;
    pty_pair_t *pt = &g_ptys[pi];
    bool is_master = (of->kind == OF_PTY_MASTER);
    uint8_t  *wbuf = is_master ? pt->m2s : pt->s2m;
    uint32_t *wpos = is_master ? &pt->m2s_w : &pt->s2m_w;
    uint32_t *wcnt = is_master ? &pt->m2s_cnt : &pt->s2m_cnt;
    uint8_t tmp[256];
    uint32_t done = 0;
    while (done < len) {
        uint32_t ch = (len - done) < sizeof(tmp) ? (len - done) : (uint32_t)sizeof(tmp);
        if (u_copy_from(p, tmp, buf_uva + done, ch) != 0) return done ? (int32_t)done : -EFAULT;
        for (uint32_t i = 0; i < ch; i++) {
            uint8_t b = tmp[i];
            if (is_master) {
                if ((pt->iflag & L_ICRNL) && b == '\r') b = '\n';
                if (!pty_ring_push(wbuf, wpos, wcnt, b)) {
                    if (done > 0) { wake_io_waiters(); return (int32_t)done; }
                    if (of->flags & L_O_NONBLOCK) return -EAGAIN;
                    if (would_block) *would_block = true;
                    return -EAGAIN;
                }
                if ((pt->lflag & L_ECHO) && pt->s2m_cnt < PTY_BUF_SZ) {
                    pty_ring_push(pt->s2m, &pt->s2m_w, &pt->s2m_cnt, b);
                }
            } else {
                if ((pt->oflag & (L_OPOST | L_ONLCR)) == (L_OPOST | L_ONLCR) && b == '\n') {
                    if (pt->s2m_cnt + 2U > PTY_BUF_SZ) {
                        if (done > 0) { wake_io_waiters(); return (int32_t)done; }
                        if (of->flags & L_O_NONBLOCK) return -EAGAIN;
                        if (would_block) *would_block = true;
                        return -EAGAIN;
                    }
                    pty_ring_push(wbuf, wpos, wcnt, '\r');
                }
                if (!pty_ring_push(wbuf, wpos, wcnt, b)) {
                    if (done > 0) { wake_io_waiters(); return (int32_t)done; }
                    if (of->flags & L_O_NONBLOCK) return -EAGAIN;
                    if (would_block) *would_block = true;
                    return -EAGAIN;
                }
            }
            done++;
        }
    }
    wake_io_waiters();
    return (int32_t)done;
}

static int32_t do_read_ofile(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len, bool use_pos, uint64_t off, bool *would_block) {
    if (would_block) *would_block = false;
    if (!len) return 0;
    if ((of->kind == OF_FILE || of->kind == OF_MEMFD) && (of->flags & L_O_ACCMODE) == L_O_WRONLY) return -EBADF;
    if (of->kind == OF_DEV_NULL) return 0;
    if (of->kind == OF_DEV_ZERO || of->kind == OF_DEV_FULL) {
        uint8_t z[256]; k68_memset(z, 0, sizeof(z));
        uint32_t done = 0;
        while (done < len) {
            uint32_t ch = (len - done) < 256U ? (len - done) : 256U;
            if (u_copy_to(p, buf_uva + done, z, ch) != 0) return -EFAULT;
            done += ch;
        }
        return (int32_t)done;
    }
    if (of->kind == OF_DEV_URANDOM) {
        uint8_t rb[256];
        uint32_t done = 0;
        while (done < len) {
            uint32_t ch = (len - done) < 256U ? (len - done) : 256U;
            csprng_fill(rb, ch);
            if (u_copy_to(p, buf_uva + done, rb, ch) != 0) return -EFAULT;
            done += ch;
        }
        return (int32_t)done;
    }
    if (of->kind == OF_TTY) {
        if (kcon_input_active()) {
            uint32_t take = len < 4096U ? len : 4096U;
            uint8_t *tmp = (uint8_t *)k68_malloc(take);
            if (!tmp) return -ENOMEM;
            size_t got = 0;
            (void)kcon_input_read_all((char *)tmp, take, &got);
            if (got > 0 && u_copy_to(p, buf_uva, tmp, (uint32_t)got) != 0) {
                k68_free(tmp);
                return -EFAULT;
            }
            k68_free(tmp);
            return (int32_t)got;
        }
        if (!(g_tty_lflag & L_ICANON)) {
            uint32_t done = 0;
            while (done < len) {
                int c = kcon_try_getc();
                if (c < 0) {
                    if (done > 0) break;
                    if (of->flags & L_O_NONBLOCK) return -EAGAIN;
                    if (g_tty_cc[L_VMIN] == 0 && g_tty_cc[L_VTIME] == 0) return 0;
                    c = kcon_getc();
                    if (c < 0) return 0;
                }
                if ((g_tty_lflag & L_ISIG) && (uint8_t)c == g_tty_cc[L_VINTR]) {
                    proc_set_sig_pending(p, 2 /* SIGINT */);
                    return done ? (int32_t)done : -EINTR;
                }
                if ((g_tty_iflag & L_ICRNL) && c == '\r') c = '\n';
                uint8_t ch = (uint8_t)c;
                if (g_tty_lflag & L_ECHO) kcon_putc((char)ch);
                if (u_copy_to(p, buf_uva + done, &ch, 1) != 0) return -EFAULT;
                done++;
                if (done >= g_tty_cc[L_VMIN] && !kcon_has_key()) break;
            }
            return (int32_t)done;
        }
        if (g_tty_lpos >= g_tty_llen) {
            if ((of->flags & L_O_NONBLOCK) && !kcon_has_key()) return -EAGAIN;
            g_tty_lpos = 0; g_tty_llen = 0;
            while (g_tty_llen < sizeof(g_tty_line) - 1U) {
                int c = kcon_getc();
                if (c < 0) break;
                if ((g_tty_lflag & L_ISIG) && (uint8_t)c == g_tty_cc[L_VINTR]) {
                    proc_set_sig_pending(p, 2);
                    return -EINTR;
                }
                if ((uint8_t)c == g_tty_cc[L_VEOF]) {
                    if (g_tty_llen == 0) return 0;
                    break;
                }
                if ((uint8_t)c == g_tty_cc[L_VERASE] || c == '\b') {
                    if (g_tty_llen > 0) {
                        g_tty_llen--;
                        if (g_tty_lflag & L_ECHO) { kcon_putc('\b'); kcon_putc(' '); kcon_putc('\b'); }
                    }
                    continue;
                }
                if ((g_tty_iflag & L_ICRNL) && c == '\r') c = '\n';
                g_tty_line[g_tty_llen++] = (char)c;
                if (g_tty_lflag & L_ECHO) kcon_putc((char)c);
                if (c == '\n') break;
            }
        }
        uint32_t avail = g_tty_llen - g_tty_lpos;
        uint32_t take = len < avail ? len : avail;
        if (take && u_copy_to(p, buf_uva, g_tty_line + g_tty_lpos, take) != 0) return -EFAULT;
        g_tty_lpos += take;
        return (int32_t)take;
    }
    if (of->kind == OF_PIPE_R || of->kind == OF_FIFO_R) {
        pipe_t *pp = &g_pipes[of->pipe_idx];
        bool has_pending_writer = (of->kind == OF_FIFO_R && of->aux_idx >= 0 &&
                                   of->aux_idx < MAX_NAMED_FIFOS &&
                                   g_named_fifos[of->aux_idx].used &&
                                   g_named_fifos[of->aux_idx].waiting_writers > 0);
        if (pp->count == 0) {
            if (pp->writers == 0 && !has_pending_writer) return 0;
            if (of->flags & L_O_NONBLOCK) return -EAGAIN;
            if (would_block) *would_block = true;
            return -EAGAIN;
        }
        uint32_t n = len < pp->count ? len : pp->count;
        uint32_t done = 0;
        while (done < n) {
            uint32_t ch = PIPE_BUF_SZ - pp->rpos;
            if (ch > n - done) ch = n - done;
            if (u_copy_to(p, buf_uva + done, pp->buf + pp->rpos, ch) != 0) return -EFAULT;
            pp->rpos = (pp->rpos + ch) % PIPE_BUF_SZ;
            pp->count -= ch;
            done += ch;
        }
        wake_pipe_waiters(of->pipe_idx);
        return (int32_t)done;
    }
    if (of->kind == OF_EVENTFD) {
        if (len < 8U) return -EINVAL;
        if (of->eventfd_val == 0) {
            if (of->flags & L_O_NONBLOCK) return -EAGAIN;
            if (would_block) *would_block = true;
            return -EAGAIN;
        }
        uint64_t val = of->eventfd_sem ? 1ULL : of->eventfd_val;
        of->eventfd_val -= val;
        wake_io_waiters();
        if (u_copy_to(p, buf_uva, &val, 8) != 0) return -EFAULT;
        return 8;
    }
    if (of->kind == OF_TIMERFD) {
        if (len < 8U) return -EINVAL;
        check_timers_and_sleepers();
        if (of->timerfd_exp == 0) {
            if (of->flags & L_O_NONBLOCK) return -EAGAIN;
            if (would_block) *would_block = true;
            return -EAGAIN;
        }
        uint64_t val = of->timerfd_exp;
        of->timerfd_exp = 0;
        if (u_copy_to(p, buf_uva, &val, 8) != 0) return -EFAULT;
        return 8;
    }
    if (of->kind == OF_PROC_COMM) {
        int ti = of->aux_idx;
        if (ti < 0 || ti >= MAX_PROCS || g_procs[ti].state == PROC_FREE) return -ESRCH;
        char cbuf[20];
        k68_snprintf(cbuf, sizeof(cbuf), "%s\n", g_procs[ti].comm[0] ? g_procs[ti].comm : "proc");
        uint32_t cl = (uint32_t)k68_strlen(cbuf);
        uint64_t pos = use_pos ? off : of->pos;
        if (pos >= cl) return 0;
        uint32_t n = cl - (uint32_t)pos;
        if (n > len) n = len;
        if (u_copy_to(p, buf_uva, cbuf + pos, n) != 0) return -EFAULT;
        if (!use_pos) of->pos += n;
        return (int32_t)n;
    }
    if (of->kind == OF_PROC_MEM || of->kind == OF_MEMFD || (of->kind == OF_FILE && of->detached)) {
        uint64_t pos = use_pos ? off : of->pos;
        if (pos >= of->vlen || !of->vdata) return 0;
        uint32_t n = of->vlen - (uint32_t)pos;
        if (n > len) n = len;
        if (u_copy_to(p, buf_uva, of->vdata + pos, n) != 0) return -EFAULT;
        if (!use_pos) of->pos += n;
        return (int32_t)n;
    }
    if (of->kind == OF_UNIX_SOCK) {
        unix_sock_t *u = usock_get(of->sock_id);
        if (!u) return -EBADF;
        if (u->shut_rd) return 0;
        if (u->type != L_SOCK_STREAM) {
            if (u->rx_cnt < 4U) {
                if (u->nonblock || (of->flags & L_O_NONBLOCK)) return -EAGAIN;
                if (would_block) *would_block = true;
                return -EAGAIN;
            }
            uint32_t lim = len < 4096U ? len : 4096U;
            uint8_t *io = (uint8_t *)k68_malloc(lim);
            if (!io) return -ENOMEM;
            int r = usock_dgram_pop(u, NULL, io, lim, false);
            if (r > 0 && u_copy_to(p, buf_uva, io, (size_t)r) != 0) { k68_free(io); return -EFAULT; }
            k68_free(io);
            return r;
        }
        if (u->rx_cnt == 0) {
            if (u->peer_fin) return 0;
            if (u->nonblock || (of->flags & L_O_NONBLOCK)) return -EAGAIN;
            if (would_block) *would_block = true;
            return -EAGAIN;
        }
        uint32_t lim = len < u->rx_cnt ? len : u->rx_cnt;
        uint8_t *io = (uint8_t *)k68_malloc(lim);
        if (!io) return -ENOMEM;
        uint32_t r = usock_rx_pop(u, io, lim, false);
        if (r > 0 && u_copy_to(p, buf_uva, io, r) != 0) { k68_free(io); return -EFAULT; }
        k68_free(io);
        return (int32_t)r;
    }
    if (of->kind == OF_SOCKET) {
        uint32_t lim = len < 4096U ? len : 4096U;
        uint8_t *io = (uint8_t *)k68_malloc(lim);
        if (!io) return -ENOMEM;
        int r = bsd_recvfrom_nb(of->sock_id, io, lim, 0, NULL, NULL);
        if (r < 0 && bsd_errno() == EAGAIN) {
            k68_free(io);
            if (!(of->flags & L_O_NONBLOCK) && would_block) *would_block = true;
            return -EAGAIN;
        }
        if (r > 0 && u_copy_to(p, buf_uva, io, (size_t)r) != 0) { k68_free(io); return -EFAULT; }
        k68_free(io);
        return (r < 0) ? -bsd_errno() : r;
    }
    if (of->kind == OF_PTY_MASTER || of->kind == OF_PTY_SLAVE) {
        return pty_do_read(p, of, buf_uva, len, would_block);
    }
    if (of->kind == OF_NETLINK) {
        return netlink_pop_buf(p, of, buf_uva, len, false);
    }
    if (of->kind == OF_SIGNALFD) {
        if (len < 128U) return -EINVAL;
        for (int sig = 1; sig <= 64; sig++) {
            int w = (sig - 1) >> 5;
            uint32_t bit = 1U << ((sig - 1) & 31);
            if ((of->sfd_mask[w] & bit) && (p->sig_pending[w] & bit)) {
                p->sig_pending[w] &= ~bit;
                sigq_ent_t sq;
                bool has_sq = proc_sigq_pop(p, sig, &sq);
                uint8_t si[128]; k68_memset(si, 0, sizeof(si));
                wr_be32(si + 0, (uint32_t)sig);
                if (has_sq) {
                    wr_be32(si + 8, (uint32_t)sq.si_code);
                    wr_be32(si + 12, sq.si_pid);
                    wr_be32(si + 16, sq.si_uid);
                    wr_be32(si + 32, (uint32_t)sq.si_overrun);
                    wr_be32(si + 44, sq.si_val);
                    wr_be64(si + 48, (uint64_t)sq.si_val);
                } else {
                    wr_be32(si + 12, p->tgid);
                    wr_be32(si + 16, p->uid);
                }
                if (u_copy_to(p, buf_uva, si, 128) != 0) return -EFAULT;
                return 128;
            }
        }
        if (of->flags & L_O_NONBLOCK) return -EAGAIN;
        if (would_block) *would_block = true;
        return -EAGAIN;
    }
    if (of->kind == OF_INOTIFY) {
        int ii = of->aux_idx;
        if (ii < 0 || ii >= MAX_INOTIFY_INST || !g_inotify[ii].used) return -EBADF;
        inotify_inst_t *inst = &g_inotify[ii];
        if (inst->ev_cnt == 0) {
            if (of->flags & L_O_NONBLOCK) return -EAGAIN;
            if (would_block) *would_block = true;
            return -EAGAIN;
        }
        uint32_t copied = 0;
        while (inst->ev_cnt >= 16U) {
            uint32_t nlen = inotify_buf_peek32be(inst, 12U);
            uint32_t rec_sz = 16U + nlen;
            if (rec_sz > inst->ev_cnt) break;
            if (copied + rec_sz > len) {
                if (copied == 0) return -EINVAL;
                break;
            }
            uint8_t ev[272];
            if (rec_sz > sizeof(ev)) break;
            inotify_buf_read(inst, ev, rec_sz);
            if (u_copy_to(p, buf_uva + copied, ev, rec_sz) != 0) return -EFAULT;
            copied += rec_sz;
        }
        return (int32_t)copied;
    }
    if (of->kind == OF_DIR) return -EISDIR;
    uint8_t *io = (uint8_t *)k68_malloc(len < 32768U ? len : 32768U);
    if (!io) return -ENOMEM;
    uint64_t pos = use_pos ? off : of->pos;
    uint32_t done = 0;
    while (done < len) {
        uint32_t ch = (len - done) < 32768U ? (len - done) : 32768U;
        uint32_t rd = 0;
        if (vfs_read_at(of->path, pos + done, io, ch, &rd) != 0) {
            k68_free(io);
            return done ? (int32_t)done : -EIO;
        }
        if (rd == 0) break;
        if (u_copy_to(p, buf_uva + done, io, rd) != 0) { k68_free(io); return -EFAULT; }
        done += rd;
        if (rd < ch) break;
    }
    k68_free(io);
    if (!use_pos) of->pos += done;
    return (int32_t)done;
}

static int32_t ofile_write_vdata(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len, bool use_pos, uint64_t off) {
    uint64_t pos = use_pos ? off : ((of->flags & L_O_APPEND) ? of->vlen : of->pos);
    if (pos + len > 16U * 1024U * 1024U) return -ENOSPC;
    uint32_t end = (uint32_t)pos + len;
    if (end > of->vcap) {
        uint32_t nc = of->vcap ? of->vcap : 256U;
        while (nc < end) nc *= 2U;
        char *nb = (char *)k68_zalloc(nc);
        if (!nb) return -ENOMEM;
        if (of->vdata && of->vlen) k68_memcpy(nb, of->vdata, of->vlen);
        if (of->vdata) k68_free(of->vdata);
        of->vdata = nb;
        of->vcap = nc;
    }
    if (u_copy_from(p, of->vdata + pos, buf_uva, len) != 0) return -EFAULT;
    if (end > of->vlen) of->vlen = end;
    if (!use_pos) of->pos = pos + len;
    return (int32_t)len;
}

static int32_t do_write_ofile(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len, bool use_pos, uint64_t off, bool *would_block) {
    if (would_block) *would_block = false;
    if (!len) return 0;
    if ((of->kind == OF_FILE || of->kind == OF_MEMFD) && (of->flags & L_O_ACCMODE) == L_O_RDONLY) return -EBADF;
    if (of->kind == OF_DEV_FULL) return -ENOSPC;
    if (of->kind == OF_DEV_NULL || of->kind == OF_DEV_ZERO || of->kind == OF_DEV_URANDOM) return (int32_t)len;
    if (of->kind == OF_TTY) {
        bool is_stderr = (of->aux_idx == 2);
        char io[256];
        uint32_t done = 0;
        while (done < len) {
            uint32_t ch = (len - done) < 256U ? (len - done) : 256U;
            if (u_copy_from(p, io, buf_uva + done, ch) != 0) return -EFAULT;
            for (uint32_t i = 0; i < ch; i++) {
                char outc = io[i];
                if ((g_tty_oflag & L_OPOST) && (g_tty_oflag & L_ONLCR) && outc == '\n') {
                    outc = '\n';
                }
                if (is_stderr) kcon_putc_direct(outc);
                else kcon_putc(outc);
            }
            done += ch;
        }
        return (int32_t)done;
    }
    if (of->kind == OF_PIPE_W || of->kind == OF_FIFO_W) {
        pipe_t *pp = &g_pipes[of->pipe_idx];
        bool has_pending_reader = (of->kind == OF_FIFO_W && of->aux_idx >= 0 &&
                                   of->aux_idx < MAX_NAMED_FIFOS &&
                                   g_named_fifos[of->aux_idx].used &&
                                   g_named_fifos[of->aux_idx].waiting_readers > 0);
        if (pp->readers == 0 && !has_pending_reader) { proc_set_sig_pending(p, 13 /* SIGPIPE */); return -EPIPE; }
        uint32_t sp = PIPE_BUF_SZ - pp->count;
        if (sp == 0) {
            if (of->flags & L_O_NONBLOCK) return -EAGAIN;
            if (would_block) *would_block = true;
            return -EAGAIN;
        }
        uint32_t n = len < sp ? len : sp;
        uint32_t done = 0;
        while (done < n) {
            uint32_t ch = PIPE_BUF_SZ - pp->wpos;
            if (ch > n - done) ch = n - done;
            if (u_copy_from(p, pp->buf + pp->wpos, buf_uva + done, ch) != 0) return -EFAULT;
            pp->wpos = (pp->wpos + ch) % PIPE_BUF_SZ;
            pp->count += ch;
            done += ch;
        }
        wake_pipe_waiters(of->pipe_idx);
        return (int32_t)done;
    }
    if (of->kind == OF_EVENTFD) {
        if (len < 8U) return -EINVAL;
        uint64_t val = 0;
        if (u_copy_from(p, &val, buf_uva, 8) != 0) return -EFAULT;
        if (val == 0xFFFFFFFFFFFFFFFFULL) return -EINVAL;
        if (val > 0xFFFFFFFFFFFFFFFEULL - of->eventfd_val) {
            if (of->flags & L_O_NONBLOCK) return -EAGAIN;
            if (would_block) *would_block = true;
            return -EAGAIN;
        }
        of->eventfd_val += val;
        wake_io_waiters();
        return 8;
    }
    if (of->kind == OF_UNIX_SOCK) {
        unix_sock_t *u = usock_get(of->sock_id);
        if (!u) return -EBADF;
        if (u->shut_wr || u->peer_fin) { proc_set_sig_pending(p, 13); return -EPIPE; }
        unix_sock_t *peer = usock_get(u->peer);
        if (!peer) { proc_set_sig_pending(p, 13); return -EPIPE; }
        if (peer->shut_rd) { proc_set_sig_pending(p, 13); return -EPIPE; }
        uint32_t lim = len < 4096U ? len : 4096U;
        uint8_t *io = (uint8_t *)k68_malloc(lim);
        if (!io) return -ENOMEM;
        if (u_copy_from(p, io, buf_uva, lim) != 0) { k68_free(io); return -EFAULT; }
        int s = (u->type != L_SOCK_STREAM) ? usock_dgram_push(peer, of->sock_id, io, lim)
                                          : usock_rx_push(peer, io, lim);
        k68_free(io);
        if (s == -EAGAIN && !(u->nonblock || (of->flags & L_O_NONBLOCK)) && would_block) *would_block = true;
        return s;
    }
    if (of->kind == OF_SOCKET) {
        uint32_t lim = len < 4096U ? len : 4096U;
        uint8_t *io = (uint8_t *)k68_malloc(lim);
        if (!io) return -ENOMEM;
        if (u_copy_from(p, io, buf_uva, lim) != 0) { k68_free(io); return -EFAULT; }
        int s = bsd_send(of->sock_id, io, lim, 0);
        k68_free(io);
        if (s < 0) {
            int e = bsd_errno();
            if (e == EPIPE) proc_set_sig_pending(p, 13);
            if (e == EAGAIN && !(of->flags & L_O_NONBLOCK) && would_block) *would_block = true;
            return -e;
        }
        if (s > 0) wake_io_waiters();
        return s;
    }
    if (of->kind == OF_PTY_MASTER || of->kind == OF_PTY_SLAVE) {
        return pty_do_write(p, of, buf_uva, len, would_block);
    }
    if (of->kind == OF_NETLINK) {
        return netlink_handle_req(p, of, buf_uva, len);
    }
    if (of->kind == OF_PROC_COMM) {
        int ti = of->aux_idx;
        if (ti < 0 || ti >= MAX_PROCS || g_procs[ti].state == PROC_FREE) return -ESRCH;
        char nm[16]; k68_memset(nm, 0, sizeof(nm));
        uint32_t cpy = len < 15U ? len : 15U;
        if (cpy && u_copy_from(p, nm, buf_uva, cpy) != 0) return -EFAULT;
        while (cpy > 0 && (nm[cpy - 1U] == '\n' || nm[cpy - 1U] == '\r')) nm[--cpy] = '\0';
        k68_strncpy(g_procs[ti].comm, nm, 15);
        g_procs[ti].comm[15] = '\0';
        return (int32_t)len;
    }
    if (of->kind == OF_MEMFD || (of->kind == OF_FILE && of->detached)) {
        if (of->kind == OF_MEMFD) {
            if (of->memfd_seals & (L_F_SEAL_WRITE | L_F_SEAL_FUTURE_WRITE)) return -EPERM;
            uint64_t wpos = use_pos ? off : ((of->flags & L_O_APPEND) ? of->vlen : of->pos);
            if ((of->memfd_seals & L_F_SEAL_GROW) && (wpos + len > of->vlen)) return -EPERM;
        }
        return ofile_write_vdata(p, of, buf_uva, len, use_pos, off);
    }
    if (of->kind != OF_FILE) return -EBADF;
    uint64_t pos = use_pos ? off : of->pos;
    if (!use_pos && (of->flags & L_O_APPEND)) {
        fs_stat_t st;
        if (vfs_stat(of->path, &st) == 0) pos = st.size;
    }
    uint8_t *io = (uint8_t *)k68_malloc(len < 32768U ? len : 32768U);
    if (!io) return -ENOMEM;
    uint32_t done = 0;
    while (done < len) {
        uint32_t ch = (len - done) < 32768U ? (len - done) : 32768U;
        if (u_copy_from(p, io, buf_uva + done, ch) != 0) { k68_free(io); return -EFAULT; }
        uint32_t wr = 0;
        int wrc = vfs_write_at(of->path, pos + done, io, ch, &wr);
        if (wrc != 0) {
            k68_free(io);
            return done ? (int32_t)done : (wrc < 0 ? wrc : -EIO);
        }
        done += wr;
        if (wr < ch) break;
    }
    k68_free(io);
    if (!use_pos) of->pos = pos + done;
    if (done > 0 && of->path[0]) inotify_emit(of->path, L_IN_MODIFY, 0U, false);
    return (int32_t)done;
}

static int64_t rd_be64s(const uint8_t *p) { return (int64_t)fs_rd64be(p); }
static int32_t rd_be32s(const uint8_t *p) { return (int32_t)fs_rd32be(p); }

static int parse_timespec_uva(proc_t *p, uint32_t uva, bool is64, uint64_t *sec_out, uint64_t *nsec_out) {
    if (!uva) return -EINVAL;
    if (is64) {
        uint8_t b[16];
        if (u_copy_from(p, b, uva, 16) != 0) return -EFAULT;
        int64_t s = rd_be64s(b), ns = rd_be64s(b + 8);
        if (s < 0 || ns < 0 || ns >= 1000000000LL) return -EINVAL;
        *sec_out = (uint64_t)s; *nsec_out = (uint64_t)ns;
    } else {
        uint8_t b[8];
        if (u_copy_from(p, b, uva, 8) != 0) return -EFAULT;
        int32_t s = rd_be32s(b), ns = rd_be32s(b + 4);
        if (s < 0 || ns < 0 || ns >= 1000000000) return -EINVAL;
        *sec_out = (uint64_t)s; *nsec_out = (uint64_t)ns;
    }
    return 0;
}

static uint64_t ts_to_ms_ceil(uint64_t sec, uint64_t nsec) {
    uint64_t ms = sec * 1000ULL + (nsec + 999999ULL) / 1000000ULL;
    return ms;
}

static void write_timespec_uva(proc_t *p, uint32_t uva, bool is64, uint64_t sec, uint64_t nsec) {
    if (!uva) return;
    if (is64) {
        uint8_t b[16];
        wr_be64(b, sec); wr_be64(b + 8, nsec);
        u_copy_to(p, uva, b, 16);
    } else {
        uint8_t b[8];
        wr_be32(b, (uint32_t)sec); wr_be32(b + 4, (uint32_t)nsec);
        u_copy_to(p, uva, b, 8);
    }
}

static bool is_restartable_syscall(uint32_t nr) {
    return (nr == SYS_READ || nr == SYS_WRITE || nr == SYS_READV || nr == SYS_WRITEV ||
            nr == SYS_PREAD64 || nr == SYS_PWRITE64 || nr == SYS_PREADV || nr == SYS_PWRITEV ||
            nr == SYS_PREADV2 || nr == SYS_PWRITEV2 || nr == SYS_WAIT4 || nr == SYS_WAITPID ||
            nr == SYS_WAITID || nr == SYS_ACCEPT4 || nr == SYS_RECVFROM || nr == SYS_SENDTO ||
            nr == SYS_RECVMSG || nr == SYS_SENDMSG || nr == SYS_FUTEX || nr == SYS_FUTEX64 ||
            nr == SYS_SPLICE || nr == SYS_TEE);
}

static bool has_timed_sleeper_other(int ci) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (i == ci) continue;
        const proc_t *q = &g_procs[i];
        if (q->state == PROC_FREE || q->state == PROC_ZOMBIE) continue;
        if ((q->state == PROC_SLEEPING && q->sleep_until_ms > 0) ||
            (q->state == PROC_WAIT_FUTEX && q->futex_deadline_ms > 0) ||
            q->itimer_real_next_ms > 0) {
            return true;
        }
    }
    for (int i = 0; i < MAX_PTIMERS; i++) {
        if (g_ptimers[i].used && g_ptimers[i].next_ms > 0) return true;
    }
    return false;
}

static trapframe_t *cooperative_io_block(int ci, int wait_kind, int pipe_idx) {
    proc_t *p = &g_procs[ci];
    int other = pick_runnable_other(ci);
    while (other < 0 && has_timed_sleeper_other(ci)) {
        posix_pump_workbench_ui(false);
        check_timers_and_sleepers();
        if (proc_has_unmasked_pending(p)) return NULL;
        other = pick_runnable_other(ci);
    }
    if (other < 0) return NULL;
    p->restart_d0 = p->tf.d[0];
    p->restartable_syscall = is_restartable_syscall(p->tf.d[0]) ? 1 : 0;
    p->tf.pc -= 2; /* retry TRAP #0 */
    p->wait_kind = wait_kind;
    p->wait_pipe_idx = pipe_idx;
    p->state = PROC_WAITING;
    switch_to_proc(other);
    return deliver_pending_signals(other);
}

static bool single_proc_sleep_until(proc_t *p, uint64_t deadline_ms) {
    while (k68_now_ms() < deadline_ms) {
        posix_pump_workbench_ui(false);
        check_timers_and_sleepers();
        if (proc_has_unmasked_pending(p)) return true;
        if (pick_runnable_other((int)(p - g_procs)) >= 0) break;
    }
    return proc_has_unmasked_pending(p);
}

static bool flocks_overlap(const file_lock_t *a, const file_lock_t *b) {
    if (k68_strcmp(a->path, b->path) != 0) return false;
    if (a->is_flock != b->is_flock) return false;
    if (a->ofile_idx >= 0 && b->ofile_idx >= 0) {
        if (a->ofile_idx == b->ofile_idx) return false;
    } else if (a->ofile_idx < 0 && b->ofile_idx < 0) {
        if (a->pid == b->pid) return false;
    }
    if (a->lock_type == L_F_RDLCK && b->lock_type == L_F_RDLCK) return false;
    uint64_t a_end = a->len ? (a->start + a->len) : 0xFFFFFFFFFFFFFFFFULL;
    uint64_t b_end = b->len ? (b->start + b->len) : 0xFFFFFFFFFFFFFFFFULL;
    return (a->start < b_end) && (b->start < a_end);
}

static int do_fcntl_lock(proc_t *p, ofile_t *of, int of_idx, uint32_t cmd, uint32_t uva) {
    if (!of->path[0]) return -EINVAL;
    bool is_ofd = (cmd == L_F_OFD_GETLK || cmd == L_F_OFD_SETLK || cmd == L_F_OFD_SETLKW);
    bool is_legacy = (cmd == L_F_GETLK || cmd == L_F_SETLK || cmd == L_F_SETLKW);
    bool is_get = (cmd == L_F_GETLK || cmd == L_F_GETLK64 || cmd == L_F_OFD_GETLK);
    uint8_t fb[24];
    k68_memset(fb, 0, sizeof(fb));
    if (u_copy_from(p, fb, uva, is_legacy ? 16 : 24) != 0) return -EFAULT;
    if (is_ofd && fs_rd32be(fb + 20) != 0) return -EINVAL;
    int16_t ltype = (int16_t)fs_rd16be(fb + 0);
    int16_t lwhen = (int16_t)fs_rd16be(fb + 2);
    int64_t lstart = is_legacy ? (int64_t)rd_be32s(fb + 4) : rd_be64s(fb + 4);
    int64_t llen   = is_legacy ? (int64_t)rd_be32s(fb + 8) : rd_be64s(fb + 12);
    uint64_t base = 0;
    if (lwhen == 1) base = of->pos;
    else if (lwhen == 2) {
        fs_stat_t st;
        if (fstat_ofile(p, of, &st, NULL) == 0) base = st.size;
    }
    int64_t abs_start = (int64_t)base + lstart;
    if (abs_start < 0) return -EINVAL;

    file_lock_t req;
    k68_memset(&req, 0, sizeof(req));
    k68_strncpy(req.path, of->path, sizeof(req.path) - 1);
    req.pid = is_ofd ? 0U : p->tgid;
    req.ofile_idx = is_ofd ? (int16_t)of_idx : -1;
    req.lock_type = ltype;
    req.is_flock = false;
    req.start = (uint64_t)abs_start;
    req.len = (llen > 0) ? (uint64_t)llen : 0ULL;

    if (is_get) {
        for (int i = 0; i < MAX_FLOCKS; i++) {
            if (g_flocks[i].used && flocks_overlap(&g_flocks[i], &req)) {
                wr_be16(fb + 0, (uint16_t)g_flocks[i].lock_type);
                wr_be16(fb + 2, 0);
                if (is_legacy) {
                    wr_be32(fb + 4, (uint32_t)g_flocks[i].start);
                    wr_be32(fb + 8, (uint32_t)g_flocks[i].len);
                    wr_be32(fb + 12, g_flocks[i].ofile_idx >= 0 ? (uint32_t)-1 : g_flocks[i].pid);
                    return u_copy_to(p, uva, fb, 16);
                } else {
                    wr_be64(fb + 4, g_flocks[i].start);
                    wr_be64(fb + 12, g_flocks[i].len);
                    wr_be32(fb + 20, g_flocks[i].ofile_idx >= 0 ? (uint32_t)-1 : g_flocks[i].pid);
                    return u_copy_to(p, uva, fb, 24);
                }
            }
        }
        wr_be16(fb + 0, L_F_UNLCK);
        return u_copy_to(p, uva, fb, is_legacy ? 16 : 24);
    }

    if (ltype == L_F_UNLCK) {
        for (int i = 0; i < MAX_FLOCKS; i++) {
            bool same_owner = is_ofd ? (g_flocks[i].ofile_idx == req.ofile_idx)
                                     : (g_flocks[i].ofile_idx < 0 && g_flocks[i].pid == p->tgid);
            if (g_flocks[i].used && !g_flocks[i].is_flock && same_owner &&
                k68_strcmp(g_flocks[i].path, of->path) == 0) {
                if (req.len == 0 && req.start == 0) g_flocks[i].used = false;
                else if (g_flocks[i].start >= req.start && (!req.len || g_flocks[i].start < req.start + req.len))
                    g_flocks[i].used = false;
            }
        }
        return 0;
    }
    if (ltype != L_F_RDLCK && ltype != L_F_WRLCK) return -EINVAL;
    for (int i = 0; i < MAX_FLOCKS; i++) {
        if (g_flocks[i].used && flocks_overlap(&g_flocks[i], &req)) return -EAGAIN;
    }
    for (int i = 0; i < MAX_FLOCKS; i++) {
        bool same_owner = is_ofd ? (g_flocks[i].ofile_idx == req.ofile_idx)
                                 : (g_flocks[i].ofile_idx < 0 && g_flocks[i].pid == p->tgid);
        if (g_flocks[i].used && !g_flocks[i].is_flock && same_owner &&
            k68_strcmp(g_flocks[i].path, of->path) == 0 &&
            g_flocks[i].start == req.start && g_flocks[i].len == req.len) {
            g_flocks[i].lock_type = ltype;
            return 0;
        }
    }
    for (int i = 0; i < MAX_FLOCKS; i++) {
        if (!g_flocks[i].used) { g_flocks[i] = req; g_flocks[i].used = true; return 0; }
    }
    return -ENFILE;
}

static int do_poll_once(proc_t *p, uint32_t ufds_uva, uint32_t nfds) {
    int ready = 0;
    for (uint32_t i = 0; i < nfds && i < MAX_PROC_FDS; i++) {
        uint8_t pfd[8];
        if (u_copy_from(p, pfd, ufds_uva + i * 8U, 8) != 0) return -EFAULT;
        int32_t fd = (int32_t)fs_rd32be(pfd);
        uint16_t ev = fs_rd16be(pfd + 4), rev = 0;
        if (fd >= 0) {
            ofile_t *of = proc_get_of(p, fd);
            if (!of) rev = 0x0020U; /* POLLNVAL */
            else {
                uint32_t avail = ofile_poll_events(of);
                rev = (uint16_t)(avail & (uint32_t)(ev | 0x0038U)); /* ERR|HUP|NVAL always reported */
            }
        }
        fs_wr16be(pfd + 6, rev);
        u_copy_to(p, ufds_uva + i * 8U, pfd, 8);
        if (rev) ready++;
    }
    return ready;
}

static int do_select_once(proc_t *p, uint32_t nfds, uint32_t rfds_uva, uint32_t wfds_uva, uint32_t efds_uva,
                          const uint32_t *rin, const uint32_t *win, const uint32_t *ein, uint32_t nbytes) {
    uint32_t rout[4], wout[4], eout[4];
    k68_memset(rout, 0, sizeof(rout));
    k68_memset(wout, 0, sizeof(wout));
    k68_memset(eout, 0, sizeof(eout));
    int ready = 0;
    if (nfds > MAX_PROC_FDS) nfds = MAX_PROC_FDS;
    for (uint32_t fd = 0; fd < nfds; fd++) {
        uint32_t wi = fd >> 5, bit = 1U << (fd & 31U);
        bool wr = rfds_uva && (rin[wi] & bit);
        bool ww = wfds_uva && (win[wi] & bit);
        bool we = efds_uva && (ein[wi] & bit);
        if (!wr && !ww && !we) continue;
        ofile_t *of = proc_get_of(p, (int)fd);
        if (!of) return -EBADF;
        uint32_t ev = ofile_poll_events(of);
        if (wr && (ev & 0x0011U)) { rout[wi] |= bit; ready++; }
        if (ww && (ev & 0x0004U)) { wout[wi] |= bit; ready++; }
        if (we && (ev & 0x0008U)) { eout[wi] |= bit; ready++; }
    }
    if (ready > 0) {
        if (rfds_uva) u_copy_to(p, rfds_uva, rout, nbytes);
        if (wfds_uva) u_copy_to(p, wfds_uva, wout, nbytes);
        if (efds_uva) u_copy_to(p, efds_uva, eout, nbytes);
    }
    return ready;
}

static int do_epoll_scan(proc_t *p, epoll_set_t *ep, uint32_t ev_uva, int max_ev) {
    int ready = 0;
    for (int i = 0; i < MAX_EPOLL_FDS && ready < max_ev; i++) {
        epoll_item_t *it = &ep->items[i];
        if (!it->used) continue;
        ofile_t *of = proc_get_of(p, it->fd);
        if (!of) { it->used = false; continue; }
        uint32_t avail = ofile_poll_events(of);
        uint32_t hit = avail & ((it->events & 0x3FFFU) | L_EPOLLERR | L_EPOLLHUP);
        uint32_t emit = hit;
        if (it->events & L_EPOLLET) {
            emit = hit & ~it->last_events;
            it->last_events = hit;
        }
        if (emit) {
            uint8_t out[12];
            wr_be32(out + 0, hit);
            wr_be64(out + 4, it->data);
            if (u_copy_to(p, ev_uva + (uint32_t)ready * 12U, out, 12) != 0) return -EFAULT;
            ready++;
            if (it->events & L_EPOLLONESHOT) it->events = 0;
        }
    }
    return ready;
}

static int do_unix_sendmsg(proc_t *p, ofile_t *of, uint32_t msg_uva, uint32_t flags, bool *wb) {
    (void)flags;
    unix_sock_t *u = usock_get(of->sock_id);
    if (!u) return -EBADF;
    uint8_t mh[28];
    if (u_copy_from(p, mh, msg_uva, sizeof(mh)) != 0) return -EFAULT;
    uint32_t name_uva = fs_rd32be(mh + 0), name_len = fs_rd32be(mh + 4);
    uint32_t iov_uva  = fs_rd32be(mh + 8), iov_len  = fs_rd32be(mh + 12);
    uint32_t ctl_uva  = fs_rd32be(mh + 16), ctl_len = fs_rd32be(mh + 20);

    unix_sock_t *peer = NULL;
    if (name_uva && name_len >= 3) {
        uint8_t sa[112];
        uint32_t al = name_len > sizeof(sa) ? sizeof(sa) : name_len;
        if (u_copy_from(p, sa, name_uva, al) != 0) return -EFAULT;
        char addr_k[108];
        uint8_t plen = usock_parse_sa(sa, al, addr_k);
        int pidx = usock_find_by_addr(addr_k, plen);
        if (pidx < 0) return -ECONNREFUSED;
        peer = usock_get(pidx);
    } else {
        peer = usock_get(u->peer);
    }
    if (!peer || peer->shut_rd || u->shut_wr || u->peer_fin) {
        if (!(flags & L_MSG_NOSIGNAL)) proc_set_sig_pending(p, 13);
        return -EPIPE;
    }

    /* Gather iovec payload */
    uint8_t *buf = (uint8_t *)k68_malloc(4096);
    if (!buf) return -ENOMEM;
    uint32_t total = 0;
    for (uint32_t i = 0; i < iov_len && i < 32 && total < 4096U; i++) {
        uint32_t iov[2];
        if (u_copy_from(p, iov, iov_uva + i * 8U, 8) != 0) { k68_free(buf); return -EFAULT; }
        uint32_t ch = iov[1];
        if (ch > 4096U - total) ch = 4096U - total;
        if (ch && u_copy_from(p, buf + total, iov[0], ch) != 0) { k68_free(buf); return -EFAULT; }
        total += ch;
    }

    int sent = 0;
    if (total > 0) {
        sent = (u->type != L_SOCK_STREAM) ? usock_dgram_push(peer, of->sock_id, buf, total)
                                          : usock_rx_push(peer, buf, total);
        if (sent < 0) {
            k68_free(buf);
            if (sent == -EAGAIN && !(u->nonblock || (of->flags & L_O_NONBLOCK) || (flags & L_MSG_DONTWAIT)) && wb)
                *wb = true;
            return sent;
        }
    }
    k68_free(buf);

    /* Process SCM_RIGHTS ancillary FDs */
    if (ctl_uva && ctl_len >= 12) {
        uint32_t off = 0;
        fd_table_t *ft = proc_fdtbl(p);
        while (off + 12 <= ctl_len) {
            uint8_t chdr[12];
            if (u_copy_from(p, chdr, ctl_uva + off, 12) != 0) break;
            uint32_t clen = fs_rd32be(chdr + 0);
            uint32_t clvl = fs_rd32be(chdr + 4);
            uint32_t ctyp = fs_rd32be(chdr + 8);
            if (clen < 12 || off + clen > ctl_len) break;
            if (clvl == L_SOL_SOCKET && ctyp == L_SCM_RIGHTS && ft) {
                uint32_t nfds = (clen - 12U) / 4U;
                for (uint32_t k = 0; k < nfds && peer->fd_cnt < 16; k++) {
                    int32_t ufd = -1;
                    if (u_copy_from(p, &ufd, ctl_uva + off + 12U + k * 4U, 4) != 0) break;
                    if (ufd < 0 || ufd >= MAX_PROC_FDS || ft->fds[ufd] < 0) return -EBADF;
                    int ofi = ft->fds[ufd];
                    g_ofiles[ofi].refcnt++;
                    int tail = (peer->fd_head + peer->fd_cnt) % 16;
                    peer->fd_q[tail] = ofi;
                    peer->fd_cnt++;
                }
                wake_io_waiters();
            }
            off += (clen + 3U) & ~3U;
        }
    }
    return sent;
}

static int do_unix_recvmsg(proc_t *p, ofile_t *of, uint32_t msg_uva, uint32_t flags, bool *wb) {
    unix_sock_t *u = usock_get(of->sock_id);
    if (!u) return -EBADF;
    uint8_t mh[28];
    if (u_copy_from(p, mh, msg_uva, sizeof(mh)) != 0) return -EFAULT;
    uint32_t name_uva = fs_rd32be(mh + 0), name_len = fs_rd32be(mh + 4);
    uint32_t iov_uva  = fs_rd32be(mh + 8), iov_len  = fs_rd32be(mh + 12);
    uint32_t ctl_uva  = fs_rd32be(mh + 16), ctl_len = fs_rd32be(mh + 20);

    bool nb = u->nonblock || (of->flags & L_O_NONBLOCK) || (flags & L_MSG_DONTWAIT);
    bool peek = (flags & L_MSG_PEEK) != 0;
    if (u->rx_cnt == 0 && u->fd_cnt == 0) {
        if (u->peer_fin || u->shut_rd) return 0;
        if (nb) return -EAGAIN;
        if (wb) *wb = true;
        return -EAGAIN;
    }

    uint32_t cap = 0;
    for (uint32_t i = 0; i < iov_len && i < 32; i++) {
        uint32_t iov[2];
        if (u_copy_from(p, iov, iov_uva + i * 8U, 8) != 0) return -EFAULT;
        cap += iov[1];
    }
    if (cap > 4096U) cap = 4096U;
    uint8_t *buf = (uint8_t *)k68_malloc(cap ? cap : 1);
    if (!buf) return -ENOMEM;

    int from_id = u->peer;
    int got = 0;
    if (cap > 0 && u->rx_cnt > 0) {
        if (u->type != L_SOCK_STREAM) {
            got = usock_dgram_pop(u, &from_id, buf, cap, peek);
            if (got < 0) { k68_free(buf); return got; }
        } else {
            got = (int)usock_rx_pop(u, buf, cap, peek);
        }
    }
    uint32_t rem = (uint32_t)got, boff = 0;
    for (uint32_t i = 0; i < iov_len && i < 32 && rem > 0; i++) {
        uint32_t iov[2];
        if (u_copy_from(p, iov, iov_uva + i * 8U, 8) != 0) { k68_free(buf); return -EFAULT; }
        uint32_t ch = iov[1] < rem ? iov[1] : rem;
        if (ch && u_copy_to(p, iov[0], buf + boff, ch) != 0) { k68_free(buf); return -EFAULT; }
        boff += ch; rem -= ch;
    }
    k68_free(buf);

    if (name_uva && name_len >= 2) {
        uint8_t sa[110];
        uint32_t sl = usock_build_sa(usock_get(from_id), sa);
        uint32_t wlen = sl < name_len ? sl : name_len;
        u_copy_to(p, name_uva, sa, wlen);
        fs_wr32be(mh + 4, sl);
    }

    uint32_t out_ctl = 0;
    if (ctl_uva && ctl_len >= 16 && u->fd_cnt > 0 && !peek) {
        fd_table_t *ft = proc_fdtbl(p);
        uint32_t max_fds = (ctl_len - 12U) / 4U;
        if (max_fds > 16) max_fds = 16;
        uint32_t n_sent = 0;
        int32_t rfds[16];
        while (n_sent < max_fds && u->fd_cnt > 0 && ft) {
            int nfd = proc_alloc_fd(p, 0);
            if (nfd < 0) break;
            int ofi = u->fd_q[u->fd_head];
            u->fd_head = (u->fd_head + 1) % 16;
            u->fd_cnt--;
            ft->fds[nfd] = (int16_t)ofi;
            ft->fd_cloexec[nfd] = (flags & L_MSG_CMSG_CLOEXEC) ? 1 : 0;
            rfds[n_sent++] = nfd;
        }
        if (n_sent > 0) {
            uint8_t chdr[12];
            uint32_t clen = 12U + n_sent * 4U;
            fs_wr32be(chdr + 0, clen);
            fs_wr32be(chdr + 4, L_SOL_SOCKET);
            fs_wr32be(chdr + 8, L_SCM_RIGHTS);
            u_copy_to(p, ctl_uva, chdr, 12);
            u_copy_to(p, ctl_uva + 12U, rfds, n_sent * 4U);
            out_ctl = (clen + 3U) & ~3U;
            if (out_ctl > ctl_len) out_ctl = clen;
        }
    }
    fs_wr32be(mh + 20, out_ctl);
    fs_wr32be(mh + 24, 0);
    u_copy_to(p, msg_uva, mh, sizeof(mh));
    return got;
}

/* ==================== AF_NETLINK (RTNETLINK) Helpers ==================== */
#define L_NLMSG_DONE   3U
#define L_NLM_F_MULTI  2U
#define L_RTM_NEWLINK  16U
#define L_RTM_GETLINK  18U
#define L_RTM_NEWADDR  20U
#define L_RTM_GETADDR  22U
#define L_IFLA_ADDRESS 1U
#define L_IFLA_IFNAME  3U
#define L_IFA_ADDRESS  1U
#define L_IFA_LOCAL    2U
#define L_IFA_LABEL    3U
#define NL_ALIGN(x)    (((x) + 3U) & ~3U)

static uint32_t nl_append_rta(uint8_t *dst, uint32_t off, uint32_t cap,
                              uint16_t rta_type, const void *data, uint32_t dlen) {
    uint32_t raw_len = 4U + dlen;
    uint32_t pad_len = NL_ALIGN(raw_len);
    if (off + pad_len > cap) return off;
    k68_memset(dst + off, 0, pad_len);
    fs_wr16be(dst + off + 0, (uint16_t)raw_len);
    fs_wr16be(dst + off + 2, rta_type);
    if (dlen && data) k68_memcpy(dst + off + 4, data, dlen);
    return off + pad_len;
}

static uint32_t nl_finish_msg(uint8_t *buf, uint32_t msg_off, uint32_t end_off,
                              uint16_t type, uint16_t flags, uint32_t seq, uint32_t pid) {
    uint32_t mlen = end_off - msg_off;
    uint32_t plen = NL_ALIGN(mlen);
    fs_wr32be(buf + msg_off + 0,  mlen);
    fs_wr16be(buf + msg_off + 4,  type);
    fs_wr16be(buf + msg_off + 6,  flags);
    fs_wr32be(buf + msg_off + 8,  seq);
    fs_wr32be(buf + msg_off + 12, pid);
    if (plen > mlen) k68_memset(buf + msg_off + mlen, 0, plen - mlen);
    return msg_off + plen;
}

static uint32_t net_mask_prefixlen(uint32_t mask_be) {
    const uint8_t *b = (const uint8_t *)&mask_be;
    uint32_t bits = 0;
    for (int i = 0; i < 4; i++) {
        uint8_t v = b[i];
        while (v) { bits += (v & 1U); v >>= 1; }
    }
    return bits ? bits : 24U;
}

static int32_t netlink_build_reply(proc_t *p, ofile_t *of, const uint8_t *req, uint32_t req_len) {
    if (!of->vdata || of->vcap < 128U) return -ENOMEM;
    uint16_t req_type = (req_len >= 6U) ? fs_rd16be(req + 4) : 0;
    uint32_t req_seq  = (req_len >= 12U) ? fs_rd32be(req + 8) : 0;
    uint32_t pid = p->tgid;
    uint8_t *out = (uint8_t *)of->vdata;
    uint32_t cap = of->vcap;
    uint32_t off = 0;
    k68_net_info_t ni;
    k68_memset(&ni, 0, sizeof(ni));
    net_get_info(&ni);

    if (req_type == L_RTM_GETLINK) {
        /* lo (index 1, ARPHRD_LOOPBACK=772, IFF_UP|IFF_LOOPBACK|IFF_RUNNING=0x49) */
        if (off + 64U <= cap) {
            uint32_t mo = off;
            k68_memset(out + mo, 0, 32U);
            off = mo + 16U;
            fs_wr16be(out + off + 2, 772U);
            fs_wr32be(out + off + 4, 1U);
            fs_wr32be(out + off + 8, 0x49U);
            off += 16U;
            off = nl_append_rta(out, off, cap, L_IFLA_IFNAME, "lo", 3U);
            off = nl_finish_msg(out, mo, off, L_RTM_NEWLINK, L_NLM_F_MULTI, req_seq, pid);
        }
        /* eth0 (index 2, ARPHRD_ETHER=1, IFF_UP|BROADCAST|RUNNING|MULTICAST=0x1043) */
        if (off + 80U <= cap) {
            uint32_t mo = off;
            k68_memset(out + mo, 0, 32U);
            off = mo + 16U;
            fs_wr16be(out + off + 2, 1U);
            fs_wr32be(out + off + 4, 2U);
            fs_wr32be(out + off + 8, ni.present ? 0x1043U : 0x1002U);
            off += 16U;
            off = nl_append_rta(out, off, cap, L_IFLA_IFNAME, "eth0", 5U);
            off = nl_append_rta(out, off, cap, L_IFLA_ADDRESS, ni.mac, 6U);
            off = nl_finish_msg(out, mo, off, L_RTM_NEWLINK, L_NLM_F_MULTI, req_seq, pid);
        }
    } else if (req_type == L_RTM_GETADDR) {
        /* 127.0.0.1/8 on lo */
        if (off + 80U <= cap) {
            uint32_t mo = off;
            uint8_t lo_ip[4] = { 127, 0, 0, 1 };
            k68_memset(out + mo, 0, 24U);
            off = mo + 16U;
            out[off + 0] = 2U;   /* AF_INET */
            out[off + 1] = 8U;   /* /8 */
            out[off + 2] = 0x80U;/* IFA_F_PERMANENT */
            out[off + 3] = 254U; /* RT_SCOPE_HOST */
            fs_wr32be(out + off + 4, 1U);
            off += 8U;
            off = nl_append_rta(out, off, cap, L_IFA_ADDRESS, lo_ip, 4U);
            off = nl_append_rta(out, off, cap, L_IFA_LOCAL, lo_ip, 4U);
            off = nl_append_rta(out, off, cap, L_IFA_LABEL, "lo", 3U);
            off = nl_finish_msg(out, mo, off, L_RTM_NEWADDR, L_NLM_F_MULTI, req_seq, pid);
        }
        /* DHCP/static IPv4 on eth0 */
        if (ni.ip_be != 0 && off + 80U <= cap) {
            uint32_t mo = off;
            k68_memset(out + mo, 0, 24U);
            off = mo + 16U;
            out[off + 0] = 2U;
            out[off + 1] = (uint8_t)net_mask_prefixlen(ni.mask_be);
            out[off + 2] = 0x80U;
            out[off + 3] = 0U;   /* RT_SCOPE_UNIVERSE */
            fs_wr32be(out + off + 4, 2U);
            off += 8U;
            off = nl_append_rta(out, off, cap, L_IFA_ADDRESS, &ni.ip_be, 4U);
            off = nl_append_rta(out, off, cap, L_IFA_LOCAL, &ni.ip_be, 4U);
            off = nl_append_rta(out, off, cap, L_IFA_LABEL, "eth0", 5U);
            off = nl_finish_msg(out, mo, off, L_RTM_NEWADDR, L_NLM_F_MULTI, req_seq, pid);
        }
    }

    if (off + 20U <= cap) {
        uint32_t mo = off;
        k68_memset(out + mo, 0, 20U);
        off = mo + 20U;
        off = nl_finish_msg(out, mo, off, L_NLMSG_DONE, L_NLM_F_MULTI, req_seq, pid);
    }
    of->vlen = off;
    of->pos = 0U;
    return (int32_t)req_len;
}

static int32_t netlink_handle_req(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len) {
    uint8_t req[64];
    uint32_t cl = len < sizeof(req) ? len : (uint32_t)sizeof(req);
    k68_memset(req, 0, sizeof(req));
    if (cl && u_copy_from(p, req, buf_uva, cl) != 0) return -EFAULT;
    return netlink_build_reply(p, of, req, len);
}

static int32_t netlink_pop_buf(proc_t *p, ofile_t *of, uint32_t buf_uva, uint32_t len, bool peek) {
    if (!of->vdata || of->pos >= of->vlen) {
        return (of->flags & L_O_NONBLOCK) ? -EAGAIN : 0;
    }
    uint32_t avail = of->vlen - (uint32_t)of->pos;
    uint32_t n = len < avail ? len : avail;
    if (n && u_copy_to(p, buf_uva, of->vdata + of->pos, n) != 0) return -EFAULT;
    if (!peek) of->pos += n;
    return (int32_t)n;
}

static int32_t do_netlink_sendmsg(proc_t *p, ofile_t *of, uint32_t msg_uva) {
    uint8_t mh[28];
    if (u_copy_from(p, mh, msg_uva, sizeof(mh)) != 0) return -EFAULT;
    uint32_t iov_uva = fs_rd32be(mh + 8), iov_len = fs_rd32be(mh + 12);
    uint8_t req[64];
    k68_memset(req, 0, sizeof(req));
    uint32_t total = 0, got = 0;
    for (uint32_t i = 0; i < iov_len && i < 16; i++) {
        uint32_t iov[2];
        if (u_copy_from(p, iov, iov_uva + i * 8U, 8) != 0) return -EFAULT;
        if (iov[1] && got < sizeof(req)) {
            uint32_t ch = sizeof(req) - got;
            if (ch > iov[1]) ch = iov[1];
            if (u_copy_from(p, req + got, iov[0], ch) != 0) return -EFAULT;
            got += ch;
        }
        total += iov[1];
    }
    netlink_build_reply(p, of, req, total ? total : got);
    return (int32_t)total;
}

static int32_t do_netlink_recvmsg(proc_t *p, ofile_t *of, uint32_t msg_uva, uint32_t flags) {
    uint8_t mh[28];
    if (u_copy_from(p, mh, msg_uva, sizeof(mh)) != 0) return -EFAULT;
    uint32_t name_uva = fs_rd32be(mh + 0), name_len = fs_rd32be(mh + 4);
    uint32_t iov_uva  = fs_rd32be(mh + 8), iov_len  = fs_rd32be(mh + 12);
    bool peek = (flags & L_MSG_PEEK) != 0;
    if (!of->vdata || of->pos >= of->vlen) {
        return (of->flags & L_O_NONBLOCK) ? -EAGAIN : 0;
    }
    uint32_t avail = of->vlen - (uint32_t)of->pos;
    uint32_t copied = 0;
    for (uint32_t i = 0; i < iov_len && i < 16 && copied < avail; i++) {
        uint32_t iov[2];
        if (u_copy_from(p, iov, iov_uva + i * 8U, 8) != 0) return -EFAULT;
        if (!iov[1]) continue;
        uint32_t ch = avail - copied;
        if (ch > iov[1]) ch = iov[1];
        if (u_copy_to(p, iov[0], of->vdata + of->pos + copied, ch) != 0) return -EFAULT;
        copied += ch;
    }
    if (!peek) of->pos += copied;
    if (name_uva && name_len >= 12U) {
        uint8_t sa[12];
        k68_memset(sa, 0, sizeof(sa));
        fs_wr16be(sa + 0, L_AF_NETLINK);
        u_copy_to(p, name_uva, sa, 12U);
        fs_wr32be(mh + 4, 12U);
    }
    fs_wr32be(mh + 20, 0U);
    fs_wr32be(mh + 24, 0U);
    u_copy_to(p, msg_uva, mh, sizeof(mh));
    return (int32_t)copied;
}

/* ==================== SysV IPC Helpers (SHM / SEM / MSG) ==================== */
#define L_IPC_PRIVATE  0
#define L_IPC_CREAT    01000
#define L_IPC_EXCL     02000
#define L_IPC_NOWAIT   04000
#define L_IPC_RMID     0
#define L_IPC_SET      1
#define L_IPC_STAT     2
#define L_MSG_NOERROR  010000
#define L_SHM_RDONLY   010000

static void sysv_write_perm64(uint8_t *ds, int32_t key, uint32_t uid, uint32_t gid, uint32_t mode) {
    fs_wr32be(ds + 0,  (uint32_t)key);
    fs_wr32be(ds + 4,  uid);
    fs_wr32be(ds + 8,  gid);
    fs_wr32be(ds + 12, uid);
    fs_wr32be(ds + 16, gid);
    fs_wr16be(ds + 20, (uint16_t)(mode & 0777U)); /* m68k ipc64_perm.mode is 16-bit big-endian! */
}

static void sysv_shm_free_seg(sysv_shm_t *s) {
    for (uint32_t i = 0; i < s->npages; i++) {
        if (s->frames[i]) mmu68_free_frame(s->frames[i]);
        s->frames[i] = 0;
    }
    k68_memset(s, 0, sizeof(*s));
}

static int32_t sysv_shmget(proc_t *p, int32_t key, uint32_t size, int32_t flg) {
    if (key != L_IPC_PRIVATE) {
        for (int i = 0; i < MAX_SYSV_SHM; i++) {
            if (g_sysv_shm[i].used && !g_sysv_shm[i].rmid && g_sysv_shm[i].key == key) {
                if ((flg & (L_IPC_CREAT | L_IPC_EXCL)) == (L_IPC_CREAT | L_IPC_EXCL)) return -EEXIST;
                if (size > g_sysv_shm[i].size) return -EINVAL;
                return i + 1;
            }
        }
        if (!(flg & L_IPC_CREAT)) return -ENOENT;
    }
    uint32_t npages = PAGE_ALIGN_UP(size) / PAGE_SZ;
    if (npages == 0 || npages > SYSV_SHM_MAX_PAGES) return -EINVAL;
    int slot = -1;
    for (int i = 0; i < MAX_SYSV_SHM; i++) if (!g_sysv_shm[i].used) { slot = i; break; }
    if (slot < 0) return -ENOSPC;
    sysv_shm_t *s = &g_sysv_shm[slot];
    k68_memset(s, 0, sizeof(*s));
    for (uint32_t i = 0; i < npages; i++) {
        uint32_t pa = mmu68_alloc_frame();
        if (!pa) { sysv_shm_free_seg(s); return -ENOMEM; }
        s->frames[i] = pa;
    }
    s->used = 1;
    s->key = key;
    s->size = size;
    s->npages = npages;
    s->uid = p->uid; s->gid = p->gid;
    s->cpid = p->tgid;
    s->ctime = (uint64_t)k68_rtc_now_sec();
    s->mode = (uint32_t)(flg & 0777);
    return slot + 1;
}

static int32_t sysv_shmat(proc_t *p, int shmid, uint32_t shmaddr, int32_t shmflg, uint32_t *out_va) {
    int slot = shmid - 1;
    if (slot < 0 || slot >= MAX_SYSV_SHM || !g_sysv_shm[slot].used) return -EINVAL;
    sysv_shm_t *s = &g_sysv_shm[slot];
    int aslot = -1;
    for (int i = 0; i < MAX_SHM_ATT; i++) if (!g_sysv_att[i].used) { aslot = i; break; }
    if (aslot < 0) return -ENOMEM;
    uint32_t bytes = s->npages * PAGE_SZ;
    uint32_t va = shmaddr ? PAGE_ALIGN_DOWN(shmaddr) : vma_find_free_range(p, bytes);
    if (!va) return -ENOMEM;
    bool wr = !(shmflg & L_SHM_RDONLY);
    for (uint32_t i = 0; i < s->npages; i++) {
        mmu68_ref_frame(s->frames[i]);
        if (mmu68_map_user_page_shared(p->urp, va + i * PAGE_SZ, s->frames[i], wr) != 0) {
            mmu68_free_frame(s->frames[i]);
            for (uint32_t j = 0; j < i; j++) mmu68_unmap_user_page(p->urp, va + j * PAGE_SZ);
            return -ENOMEM;
        }
    }
    uint8_t prot = (uint8_t)(L_PROT_READ | (wr ? L_PROT_WRITE : 0));
    vma_add(p, va, va + bytes, prot, (uint8_t)(VMA_FLAG_ANON | VMA_FLAG_SHARED), 0, -1);
    g_sysv_att[aslot].used = 1;
    g_sysv_att[aslot].shmid = shmid;
    g_sysv_att[aslot].urp = p->urp;
    g_sysv_att[aslot].va = va;
    g_sysv_att[aslot].size = bytes;
    s->nattch++;
    s->lpid = p->tgid;
    s->atime = (uint64_t)k68_rtc_now_sec();
    if (out_va) *out_va = va;
    return 0;
}

static int32_t sysv_shmdt(proc_t *p, uint32_t shmaddr) {
    for (int i = 0; i < MAX_SHM_ATT; i++) {
        sysv_shm_att_t *a = &g_sysv_att[i];
        if (a->used && a->urp == p->urp && a->va == shmaddr) {
            uint32_t np = a->size / PAGE_SZ;
            for (uint32_t j = 0; j < np; j++) mmu68_unmap_user_page(p->urp, a->va + j * PAGE_SZ);
            vma_remove_range(p, a->va, a->va + a->size);
            int slot = a->shmid - 1;
            k68_memset(a, 0, sizeof(*a));
            if (slot >= 0 && slot < MAX_SYSV_SHM && g_sysv_shm[slot].used) {
                if (g_sysv_shm[slot].nattch > 0) g_sysv_shm[slot].nattch--;
                g_sysv_shm[slot].lpid = p->tgid;
                g_sysv_shm[slot].dtime = (uint64_t)k68_rtc_now_sec();
                if (g_sysv_shm[slot].rmid && g_sysv_shm[slot].nattch == 0) sysv_shm_free_seg(&g_sysv_shm[slot]);
            }
            return 0;
        }
    }
    return -EINVAL;
}

static int32_t sysv_shmctl(proc_t *p, int shmid, int cmd, uint32_t buf_uva) {
    int slot = shmid - 1;
    if (slot < 0 || slot >= MAX_SYSV_SHM || !g_sysv_shm[slot].used) return -EINVAL;
    sysv_shm_t *s = &g_sysv_shm[slot];
    cmd &= ~0x100; /* strip IPC_64 */
    if (cmd == L_IPC_RMID) {
        s->rmid = 1;
        if (s->nattch == 0) sysv_shm_free_seg(s);
        return 0;
    }
    if (cmd == L_IPC_STAT) {
        uint8_t ds[84];
        k68_memset(ds, 0, sizeof(ds));
        sysv_write_perm64(ds, s->key, s->uid, s->gid, s->mode);
        fs_wr32be(ds + 36, s->size);
        wr_be64(ds + 40, s->atime);
        wr_be64(ds + 48, s->dtime);
        wr_be64(ds + 56, s->ctime);
        fs_wr32be(ds + 64, s->cpid);
        fs_wr32be(ds + 68, s->lpid);
        fs_wr32be(ds + 72, s->nattch);
        return buf_uva ? u_copy_to(p, buf_uva, ds, sizeof(ds)) : -EFAULT;
    }
    if (cmd == L_IPC_SET) {
        uint8_t ds[84];
        if (!buf_uva || u_copy_from(p, ds, buf_uva, sizeof(ds)) != 0) return -EFAULT;
        s->uid = fs_rd32be(ds + 4);
        s->gid = fs_rd32be(ds + 8);
        s->mode = fs_rd16be(ds + 20) & 0777U;
        s->ctime = (uint64_t)k68_rtc_now_sec();
        return 0;
    }
    return 0;
}

static int32_t sysv_semget(proc_t *p, int32_t key, int32_t nsems, int32_t flg) {
    if (key != L_IPC_PRIVATE) {
        for (int i = 0; i < MAX_SYSV_SEM; i++) {
            if (g_sysv_sem[i].used && g_sysv_sem[i].key == key) {
                if ((flg & (L_IPC_CREAT | L_IPC_EXCL)) == (L_IPC_CREAT | L_IPC_EXCL)) return -EEXIST;
                if (nsems > 0 && (uint32_t)nsems > g_sysv_sem[i].nsems) return -EINVAL;
                return i + 1;
            }
        }
        if (!(flg & L_IPC_CREAT)) return -ENOENT;
    }
    if (nsems <= 0 || nsems > SYSV_SEM_MAX) return -EINVAL;
    int slot = -1;
    for (int i = 0; i < MAX_SYSV_SEM; i++) if (!g_sysv_sem[i].used) { slot = i; break; }
    if (slot < 0) return -ENOSPC;
    k68_memset(&g_sysv_sem[slot], 0, sizeof(sysv_sem_t));
    g_sysv_sem[slot].used = 1;
    g_sysv_sem[slot].key = key;
    g_sysv_sem[slot].nsems = (uint32_t)nsems;
    g_sysv_sem[slot].uid = p->uid; g_sysv_sem[slot].gid = p->gid;
    g_sysv_sem[slot].ctime = (uint64_t)k68_rtc_now_sec();
    g_sysv_sem[slot].mode = (uint32_t)(flg & 0777);
    return slot + 1;
}

static int32_t sysv_semop(int ci, int semid, uint32_t sops_uva, int nsops, uint32_t ts_uva, bool is64, trapframe_t **ntf_out) {
    proc_t *p = &g_procs[ci];
    if (ntf_out) *ntf_out = NULL;
    int slot = semid - 1;
    if (slot < 0 || slot >= MAX_SYSV_SEM || !g_sysv_sem[slot].used) return p->io_waiting ? -EIDRM : -EINVAL;
    if (nsops <= 0 || nsops > SYSV_SEM_MAX) return -EINVAL;
    sysv_sem_t *s = &g_sysv_sem[slot];
    uint16_t nums[SYSV_SEM_MAX];
    int16_t  ops[SYSV_SEM_MAX];
    uint16_t flgs[SYSV_SEM_MAX];
    int32_t  tmp[SYSV_SEM_MAX];
    for (int i = 0; i < nsops; i++) {
        uint8_t sb[6];
        if (u_copy_from(p, sb, sops_uva + (uint32_t)i * 6U, 6U) != 0) return -EFAULT;
        nums[i] = fs_rd16be(sb + 0);
        ops[i]  = (int16_t)fs_rd16be(sb + 2);
        flgs[i] = fs_rd16be(sb + 4);
        if (nums[i] >= s->nsems) return -EINVAL;
    }
    if (ts_uva && !p->io_waiting) {
        uint64_t sec = 0, nsec = 0;
        if (parse_timespec_uva(p, ts_uva, is64, &sec, &nsec) != 0) return -EINVAL;
        p->io_deadline_ms = k68_now_ms() + ts_to_ms_ceil(sec, nsec);
    }
    for (;;) {
        if (!s->used) { p->io_waiting = 0; p->io_deadline_ms = 0; return -EIDRM; }
        for (uint32_t i = 0; i < s->nsems; i++) tmp[i] = s->vals[i];
        bool would_wait = false, nowait = false;
        for (int i = 0; i < nsops; i++) {
            int n = nums[i], op = ops[i];
            if (flgs[i] & L_IPC_NOWAIT) nowait = true;
            if ((op < 0 && tmp[n] + op < 0) || (op == 0 && tmp[n] != 0)) {
                would_wait = true;
                if (flgs[i] & L_IPC_NOWAIT) { p->io_waiting = 0; p->io_deadline_ms = 0; return -EAGAIN; }
            }
            tmp[n] += op;
            if (tmp[n] > 32767) { p->io_waiting = 0; p->io_deadline_ms = 0; return -ERANGE; }
        }
        if (!would_wait) break;
        if (nowait) { p->io_waiting = 0; p->io_deadline_ms = 0; return -EAGAIN; }
        if (p->io_deadline_ms && k68_now_ms() >= p->io_deadline_ms) { p->io_waiting = 0; p->io_deadline_ms = 0; return -EAGAIN; }
        if (proc_has_unmasked_pending(p)) { p->io_waiting = 0; p->io_deadline_ms = 0; return -EINTR; }
        if (pick_runnable_other(ci) >= 0 || has_timed_sleeper_other(ci)) {
            p->io_waiting = 1;
            trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
            if (ntf) { if (ntf_out) *ntf_out = ntf; return -EAGAIN; }
            p->io_waiting = 0; p->io_deadline_ms = 0;
            return -EINTR;
        }
        if (p->io_deadline_ms) {
            net_poll(); check_timers_and_sleepers();
            continue;
        }
        p->io_waiting = 0; p->io_deadline_ms = 0;
        return -EAGAIN;
    }
    p->io_waiting = 0; p->io_deadline_ms = 0;
    for (uint32_t i = 0; i < s->nsems; i++) s->vals[i] = (int16_t)tmp[i];
    for (int i = 0; i < nsops; i++) {
        s->pids[nums[i]] = p->tgid;
        if (flgs[i] & L_SEM_UNDO) sem_undo_record(p->tgid, slot, nums[i], ops[i]);
    }
    s->otime = (uint64_t)k68_rtc_now_sec();
    wake_io_waiters();
    return 0;
}

static int32_t sysv_semctl(proc_t *p, int semid, int semnum, int cmd, uint32_t arg) {
    int slot = semid - 1;
    if (slot < 0 || slot >= MAX_SYSV_SEM || !g_sysv_sem[slot].used) return -EINVAL;
    sysv_sem_t *s = &g_sysv_sem[slot];
    cmd &= ~0x100; /* strip IPC_64 */
    switch (cmd) {
        case L_IPC_RMID:
            sem_undo_clear_slot(slot);
            k68_memset(s, 0, sizeof(*s));
            wake_io_waiters();
            return 0;
        case L_IPC_STAT: {
            uint8_t ds[64];
            k68_memset(ds, 0, sizeof(ds));
            sysv_write_perm64(ds, s->key, s->uid, s->gid, s->mode);
            wr_be64(ds + 36, s->otime);
            wr_be64(ds + 44, s->ctime);
            fs_wr32be(ds + 52, s->nsems);
            return arg ? u_copy_to(p, arg, ds, sizeof(ds)) : -EFAULT;
        }
        case L_IPC_SET: {
            uint8_t ds[64];
            if (!arg || u_copy_from(p, ds, arg, sizeof(ds)) != 0) return -EFAULT;
            s->uid = fs_rd32be(ds + 4);
            s->gid = fs_rd32be(ds + 8);
            s->mode = fs_rd16be(ds + 20) & 0777U;
            s->ctime = (uint64_t)k68_rtc_now_sec();
            return 0;
        }
        case 11 /* GETPID */: return (semnum >= 0 && (uint32_t)semnum < s->nsems) ? (int32_t)s->pids[semnum] : -EINVAL;
        case 12 /* GETVAL */: return (semnum >= 0 && (uint32_t)semnum < s->nsems) ? (int32_t)s->vals[semnum] : -EINVAL;
        case 13 /* GETALL */: {
            uint16_t arr[SYSV_SEM_MAX];
            for (uint32_t i = 0; i < s->nsems; i++) arr[i] = (uint16_t)s->vals[i];
            return arg ? u_copy_to(p, arg, arr, s->nsems * 2U) : -EFAULT;
        }
        case 14 /* GETNCNT */:
        case 15 /* GETZCNT */: return 0;
        case 16 /* SETVAL */:
            if (semnum < 0 || (uint32_t)semnum >= s->nsems) return -EINVAL;
            s->vals[semnum] = (int16_t)(int32_t)arg;
            s->pids[semnum] = p->tgid;
            s->ctime = (uint64_t)k68_rtc_now_sec();
            wake_io_waiters();
            return 0;
        case 17 /* SETALL */: {
            uint16_t arr[SYSV_SEM_MAX];
            if (!arg || u_copy_from(p, arr, arg, s->nsems * 2U) != 0) return -EFAULT;
            for (uint32_t i = 0; i < s->nsems; i++) { s->vals[i] = (int16_t)arr[i]; s->pids[i] = p->tgid; }
            s->ctime = (uint64_t)k68_rtc_now_sec();
            wake_io_waiters();
            return 0;
        }
        default: return 0;
    }
}

static void sysv_msg_free_queue(sysv_msg_t *q) {
    for (uint32_t i = 0; i < q->count; i++) {
        if (q->msgs[i].data) k68_free(q->msgs[i].data);
        q->msgs[i].data = NULL;
    }
    k68_memset(q, 0, sizeof(*q));
}

static int32_t sysv_msgget(proc_t *p, int32_t key, int32_t flg) {
    if (key != L_IPC_PRIVATE) {
        for (int i = 0; i < MAX_SYSV_MSG; i++) {
            if (g_sysv_msg[i].used && g_sysv_msg[i].key == key) {
                if ((flg & (L_IPC_CREAT | L_IPC_EXCL)) == (L_IPC_CREAT | L_IPC_EXCL)) return -EEXIST;
                return i + 1;
            }
        }
        if (!(flg & L_IPC_CREAT)) return -ENOENT;
    }
    int slot = -1;
    for (int i = 0; i < MAX_SYSV_MSG; i++) if (!g_sysv_msg[i].used) { slot = i; break; }
    if (slot < 0) return -ENOSPC;
    k68_memset(&g_sysv_msg[slot], 0, sizeof(sysv_msg_t));
    g_sysv_msg[slot].used = 1;
    g_sysv_msg[slot].key = key;
    g_sysv_msg[slot].uid = p->uid; g_sysv_msg[slot].gid = p->gid;
    g_sysv_msg[slot].qbytes = 16384U;
    g_sysv_msg[slot].ctime = (uint64_t)k68_rtc_now_sec();
    g_sysv_msg[slot].mode = (uint32_t)(flg & 0777);
    return slot + 1;
}

static int32_t sysv_msgsnd(int ci, int msqid, uint32_t msgp_uva, uint32_t msgsz, int32_t msgflg, trapframe_t **ntf_out) {
    proc_t *p = &g_procs[ci];
    if (ntf_out) *ntf_out = NULL;
    int slot = msqid - 1;
    if (slot < 0 || slot >= MAX_SYSV_MSG || !g_sysv_msg[slot].used) return p->io_waiting ? -EIDRM : -EINVAL;
    if (msgsz > 65536U) return -EINVAL;
    sysv_msg_t *q = &g_sysv_msg[slot];
    if (q->count >= SYSV_MSG_MAX || (q->qbytes && q->cbytes + msgsz > q->qbytes)) {
        if (msgflg & L_IPC_NOWAIT) { p->io_waiting = 0; return -EAGAIN; }
        if (proc_has_unmasked_pending(p)) { p->io_waiting = 0; return -EINTR; }
        if (pick_runnable_other(ci) >= 0 || has_timed_sleeper_other(ci)) {
            p->io_waiting = 1;
            trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
            if (ntf) { if (ntf_out) *ntf_out = ntf; return -EAGAIN; }
            p->io_waiting = 0;
            return -EINTR;
        }
        p->io_waiting = 0;
        return -EAGAIN;
    }
    p->io_waiting = 0;
    int32_t mtype = 0;
    if (u_copy_from(p, &mtype, msgp_uva, 4U) != 0) return -EFAULT;
    if (mtype <= 0) return -EINVAL;
    uint8_t *data = NULL;
    if (msgsz > 0) {
        data = (uint8_t *)k68_malloc(msgsz);
        if (!data) return -ENOMEM;
        if (u_copy_from(p, data, msgp_uva + 4U, msgsz) != 0) { k68_free(data); return -EFAULT; }
    }
    q->msgs[q->count].mtype = mtype;
    q->msgs[q->count].len = msgsz;
    q->msgs[q->count].data = data;
    q->count++;
    q->cbytes += msgsz;
    q->lspid = p->tgid;
    q->stime = (uint64_t)k68_rtc_now_sec();
    wake_io_waiters();
    return 0;
}

static int32_t sysv_msgrcv(int ci, int msqid, uint32_t msgp_uva, uint32_t msgsz, int32_t msgtyp, int32_t msgflg, trapframe_t **ntf_out) {
    proc_t *p = &g_procs[ci];
    if (ntf_out) *ntf_out = NULL;
    int slot = msqid - 1;
    if (slot < 0 || slot >= MAX_SYSV_MSG || !g_sysv_msg[slot].used) return p->io_waiting ? -EIDRM : -EINVAL;
    sysv_msg_t *q = &g_sysv_msg[slot];
    int match = -1;
    if (msgtyp == 0) {
        if (q->count > 0) match = 0;
    } else if (msgtyp > 0) {
        for (uint32_t i = 0; i < q->count; i++) {
            if (q->msgs[i].mtype == msgtyp) { match = (int)i; break; }
        }
    } else {
        int32_t lim = -msgtyp;
        int32_t best = 0;
        for (uint32_t i = 0; i < q->count; i++) {
            if (q->msgs[i].mtype <= lim && (match < 0 || q->msgs[i].mtype < best)) {
                match = (int)i;
                best = q->msgs[i].mtype;
            }
        }
    }
    if (match < 0) {
        if (msgflg & L_IPC_NOWAIT) { p->io_waiting = 0; return -ENOMSG; }
        if (proc_has_unmasked_pending(p)) { p->io_waiting = 0; return -EINTR; }
        if (pick_runnable_other(ci) >= 0 || has_timed_sleeper_other(ci)) {
            p->io_waiting = 1;
            trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
            if (ntf) { if (ntf_out) *ntf_out = ntf; return -ENOMSG; }
            p->io_waiting = 0;
            return -EINTR;
        }
        p->io_waiting = 0;
        return -ENOMSG;
    }
    p->io_waiting = 0;
    sysv_msg_ent_t *m = &q->msgs[match];
    if (m->len > msgsz && !(msgflg & L_MSG_NOERROR)) return -E2BIG;
    uint32_t copy_n = m->len < msgsz ? m->len : msgsz;
    if (u_copy_to(p, msgp_uva, &m->mtype, 4U) != 0) return -EFAULT;
    if (copy_n && u_copy_to(p, msgp_uva + 4U, m->data, copy_n) != 0) return -EFAULT;
    if (q->cbytes >= m->len) q->cbytes -= m->len; else q->cbytes = 0;
    if (m->data) k68_free(m->data);
    for (uint32_t i = (uint32_t)match; i + 1U < q->count; i++) q->msgs[i] = q->msgs[i + 1U];
    q->count--;
    q->msgs[q->count].data = NULL;
    q->lrpid = p->tgid;
    q->rtime = (uint64_t)k68_rtc_now_sec();
    wake_io_waiters();
    return (int32_t)copy_n;
}

static int32_t sysv_msgctl(proc_t *p, int msqid, int cmd, uint32_t buf_uva) {
    int slot = msqid - 1;
    if (slot < 0 || slot >= MAX_SYSV_MSG || !g_sysv_msg[slot].used) return -EINVAL;
    sysv_msg_t *q = &g_sysv_msg[slot];
    cmd &= ~0x100; /* strip IPC_64 */
    if (cmd == L_IPC_RMID) { sysv_msg_free_queue(q); wake_io_waiters(); return 0; }
    if (cmd == L_IPC_STAT) {
        uint8_t ds[88];
        k68_memset(ds, 0, sizeof(ds));
        sysv_write_perm64(ds, q->key, q->uid, q->gid, q->mode);
        wr_be64(ds + 36, q->stime);
        wr_be64(ds + 44, q->rtime);
        wr_be64(ds + 52, q->ctime);
        fs_wr32be(ds + 60, q->cbytes);
        fs_wr32be(ds + 64, q->count);
        fs_wr32be(ds + 68, q->qbytes);
        fs_wr32be(ds + 72, q->lspid);
        fs_wr32be(ds + 76, q->lrpid);
        return buf_uva ? u_copy_to(p, buf_uva, ds, sizeof(ds)) : -EFAULT;
    }
    if (cmd == L_IPC_SET) {
        uint8_t ds[88];
        if (!buf_uva || u_copy_from(p, ds, buf_uva, sizeof(ds)) != 0) return -EFAULT;
        q->uid = fs_rd32be(ds + 4);
        q->gid = fs_rd32be(ds + 8);
        q->mode = fs_rd16be(ds + 20) & 0777U;
        uint32_t qb = fs_rd32be(ds + 68);
        if (qb > 0 && qb <= 1048576U) q->qbytes = qb;
        q->ctime = (uint64_t)k68_rtc_now_sec();
        return 0;
    }
    return 0;
}

/* ==================== Main TRAP #0 Syscall Dispatcher (User Mode) ==================== */
#define MAX_EXT_WINS      16
#define EXT_WIN_EV_CAP    64
#define EXT_EV_NONE       0U
#define EXT_EV_CLOSE      1U
#define EXT_EV_MOUSE_DOWN 2U
#define EXT_EV_MOUSE_UP   3U
#define EXT_EV_MOUSE_MOVE 4U
#define EXT_EV_KEY        5U
#define EXT_EV_RAWKEY     6U
#define EXT_EV_RESIZE     7U
#define EXT_EV_MENUPICK   8U
#define EXT_EV_TOOLBAR    9U

typedef struct ext_win_chrome {
    struct Menu     menus[8];
    char            menu_titles[8][24];
    struct MenuItem items[48];
    char            item_labels[48][40];
    APTR            tb_strips[4];
    ULONG          *tb_gfx[4][24];
} ext_win_chrome_t;

typedef struct ext_wb_ev {
    uint32_t type;
    int32_t  x;
    int32_t  y;
    uint32_t code;
    uint32_t qual;
    uint32_t w;
    uint32_t h;
} ext_wb_ev_t;

typedef struct wb_ext_win {
    bool              used;
    bool              scaled;
    uint32_t          owner_pid;
    struct Window    *win;
    ULONG            *buf;
    ULONG             buf_cap;
    ULONG             w;
    ULONG             h;
    ext_win_chrome_t *chrome;
    ext_wb_ev_t       evq[EXT_WIN_EV_CAP];
    int               ev_h;
    int               ev_t;
    int               ev_cnt;
} wb_ext_win_t;

static wb_ext_win_t g_ext_wins[MAX_EXT_WINS];

static void ext_win_free_tb_edge(ext_win_chrome_t *ch, ULONG edge) {
    if (!ch || edge > 3U) return;
    if (ch->tb_strips[edge]) {
        if (win_rb_is_ribbon(ch->tb_strips[edge]))
            win_rb_dispose(ch->tb_strips[edge]);
        else
            win_tb_dispose(ch->tb_strips[edge]);
        ch->tb_strips[edge] = NULL;
    }
    for (int i = 0; i < 24; i++) {
        if (ch->tb_gfx[edge][i]) {
            exec_free_vec(ch->tb_gfx[edge][i]);
            ch->tb_gfx[edge][i] = NULL;
        }
    }
}

static void ext_win_push_ev(wb_ext_win_t *ew, const ext_wb_ev_t *ev) {
    if (!ew || !ew->used) return;
    if (ew->ev_cnt >= EXT_WIN_EV_CAP) return;
    ew->evq[ew->ev_t] = *ev;
    ew->ev_t = (ew->ev_t + 1) % EXT_WIN_EV_CAP;
    ew->ev_cnt++;
}

static void ext_win_on_redraw(struct Window *w, struct RastPort *rp) {
    wb_ext_win_t *ew = w ? (wb_ext_win_t *)w->UserData : NULL;
    if (!ew || !ew->used || !ew->buf || !ew->w || !ew->h) return;
    LONG cw = (LONG)w->Width - (LONG)w->BorderLeft - (LONG)w->BorderRight;
    LONG ch = (LONG)w->Height - (LONG)w->BorderTop - (LONG)w->BorderBottom;
    if (cw <= 0 || ch <= 0) return;
    if (!ew->scaled || (cw == (LONG)ew->w && ch == (LONG)ew->h)) {
        gfx_blit_argb_opaque(rp, 0, 0, (LONG)ew->w, (LONG)ew->h, ew->buf, (LONG)ew->w);
        return;
    }
    if (cw > 1280) cw = 1280;
    ULONG *row_buf = (ULONG *)k68_malloc((size_t)cw * 4U);
    if (!row_buf) {
        gfx_blit_argb_opaque(rp, 0, 0, (LONG)ew->w, (LONG)ew->h, ew->buf, (LONG)ew->w);
        return;
    }
    uint32_t sx_step = (uint32_t)(((uint32_t)ew->w << 16) / (uint32_t)cw);
    uint32_t sy_step = (uint32_t)(((uint32_t)ew->h << 16) / (uint32_t)ch);
    uint32_t sy_fp = 0;
    for (LONG dy = 0; dy < ch; dy++) {
        uint32_t sy = sy_fp >> 16;
        if (sy >= ew->h) sy = ew->h - 1U;
        const ULONG *src_row = ew->buf + sy * ew->w;
        uint32_t sx_fp = 0;
        for (LONG dx = 0; dx < cw; dx++) {
            uint32_t sx = sx_fp >> 16;
            if (sx >= ew->w) sx = ew->w - 1U;
            row_buf[dx] = src_row[sx];
            sx_fp += sx_step;
        }
        gfx_blit_argb_opaque(rp, 0, dy, cw, 1, row_buf, cw);
        sy_fp += sy_step;
    }
    k68_free(row_buf);
}

static void ext_win_on_event(struct Window *w, struct IntuiMessage *m) {
    wb_ext_win_t *ew = w ? (wb_ext_win_t *)w->UserData : NULL;
    if (!ew || !ew->used || !m) return;
    ext_wb_ev_t ev;
    k68_memset(&ev, 0, sizeof(ev));
    ev.x = (int32_t)m->MouseX - (int32_t)w->BorderLeft;
    ev.y = (int32_t)m->MouseY - (int32_t)w->BorderTop;
    ev.code = (uint32_t)m->Code;
    ev.qual = (uint32_t)m->Qualifier;
    ev.w = (uint32_t)(w->Width > (w->BorderLeft + w->BorderRight) ? (w->Width - w->BorderLeft - w->BorderRight) : 0);
    ev.h = (uint32_t)(w->Height > (w->BorderTop + w->BorderBottom) ? (w->Height - w->BorderTop - w->BorderBottom) : 0);
    if (ew->scaled && ev.w > 0 && ev.h > 0 && ew->w > 0 && ew->h > 0) {
        if (ev.x < 0) ev.x = 0;
        if (ev.y < 0) ev.y = 0;
        ev.x = (ev.x * (int32_t)ew->w) / (int32_t)ev.w;
        ev.y = (ev.y * (int32_t)ew->h) / (int32_t)ev.h;
        if (ev.x >= (int32_t)ew->w) ev.x = (int32_t)ew->w - 1;
        if (ev.y >= (int32_t)ew->h) ev.y = (int32_t)ew->h - 1;
    }
    if (m->Class == IDCMP_CLOSEWINDOW) {
        ev.type = EXT_EV_CLOSE;
    } else if (m->Class == IDCMP_MOUSEBUTTONS) {
        ev.type = (m->Code == SELECTUP || m->Code == MENUUP || m->Code == MIDDLEUP) ? EXT_EV_MOUSE_UP : EXT_EV_MOUSE_DOWN;
    } else if (m->Class == IDCMP_MOUSEMOVE) {
        ev.type = EXT_EV_MOUSE_MOVE;
    } else if (m->Class == IDCMP_VANILLAKEY) {
        ev.type = EXT_EV_KEY;
    } else if (m->Class == IDCMP_RAWKEY) {
        ev.type = EXT_EV_RAWKEY;
    } else if (m->Class == IDCMP_NEWSIZE) {
        ev.type = EXT_EV_RESIZE;
    } else if (m->Class == IDCMP_MENUPICK) {
        ev.type = EXT_EV_MENUPICK;
    } else if (m->Class == IDCMP_GADGETUP) {
        ev.type = EXT_EV_TOOLBAR;
    } else {
        return;
    }
    ext_win_push_ev(ew, &ev);
}

static void ext_win_on_close(struct Window *w) {
    wb_ext_win_t *ew = w ? (wb_ext_win_t *)w->UserData : NULL;
    if (!ew || !ew->used) return;
    ext_wb_ev_t ev;
    k68_memset(&ev, 0, sizeof(ev));
    ev.type = EXT_EV_CLOSE;
    ext_win_push_ev(ew, &ev);
}

static void wb_ext_win_close_slot(int h) {
    if (h < 0 || h >= MAX_EXT_WINS) return;
    wb_ext_win_t *ew = &g_ext_wins[h];
    if (!ew->used) return;
    if (ew->win) { CloseWindow(ew->win); ew->win = NULL; }
    if (ew->chrome) {
        for (ULONG e = 0; e < 4U; e++) ext_win_free_tb_edge(ew->chrome, e);
        exec_free_vec(ew->chrome);
        ew->chrome = NULL;
    }
    if (ew->buf) { exec_free_vec(ew->buf); ew->buf = NULL; }
    k68_memset(ew, 0, sizeof(*ew));
}

#define MAX_POSIX_REXX_PORTS 16
typedef struct {
    int             in_use;
    uint32_t        owner_pid;
    struct MsgPort *mp;
    APTR            pending[4];
    uint32_t        pending_ids[4];
    uint32_t        next_id;
    char            name[32];
} posix_rexx_port_t;

static posix_rexx_port_t g_posix_rx_ports[MAX_POSIX_REXX_PORTS];

static void posix_rexx_port_close_slot(int h) {
    if (h < 0 || h >= MAX_POSIX_REXX_PORTS || !g_posix_rx_ports[h].in_use) return;
    posix_rexx_port_t *rp = &g_posix_rx_ports[h];
    for (int k = 0; k < 4; k++) {
        if (rp->pending[k]) {
            struct RexxMsg *rm = (struct RexxMsg *)rp->pending[k];
            rm->rm_Result1 = 10;
            rm->rm_Result2 = 0;
            exec_reply_msg(&rm->rm_Node);
            rp->pending[k] = NULL;
            rp->pending_ids[k] = 0;
        }
    }
    if (rp->mp) {
        struct Message *m;
        while ((m = exec_get_msg(rp->mp)) != NULL) {
            if (rxs_IsRexxMsg((struct RexxMsg *)m)) {
                struct RexxMsg *rm = (struct RexxMsg *)m;
                rm->rm_Result1 = 10;
                rm->rm_Result2 = 0;
            }
            exec_reply_msg(m);
        }
        arexx_unregister_async_port(rp->mp);
        exec_delete_port(rp->mp);
        rp->mp = NULL;
    }
    k68_memset(rp, 0, sizeof(*rp));
}

static void wb_ext_win_close_owner(uint32_t owner_pid) {
    for (int i = 0; i < MAX_EXT_WINS; i++) {
        if (g_ext_wins[i].used && g_ext_wins[i].owner_pid == owner_pid) {
            wb_ext_win_close_slot(i);
        }
    }
    for (int i = 0; i < MAX_POSIX_REXX_PORTS; i++) {
        if (g_posix_rx_ports[i].in_use && g_posix_rx_ports[i].owner_pid == owner_pid) {
            posix_rexx_port_close_slot(i);
        }
    }
}

/* ================= Phase 3: Complete Linux m68k syscall tables (compact) ================= */
static char g_p3_klog[512] = "<6>AmigaOS68k 6.6.0-amiga060 POSIX+Exec ready\n";
static uint32_t g_p3_klog_len = 46U;
static uint16_t g_p3_ioprio[MAX_PROCS];
static uint8_t  g_p3_seccomp[MAX_PROCS];

typedef struct {
    uint8_t used;
    uint32_t id;
    char type[12];
    char desc[24];
    uint8_t data[48];
    uint16_t len;
} p3_key_t;
static p3_key_t g_p3_keys[8];
static uint32_t g_p3_next_key = 1U;

typedef struct {
    uint8_t used;
    uint32_t handle_id;
    char path[96];
} p3_fhandle_t;
static p3_fhandle_t g_p3_fhandles[8];
static uint32_t g_p3_next_fh = 1U;

typedef struct {
    uint64_t data;
    uint64_t obj;
    int64_t  res;
    int64_t  res2;
} p3_io_event_t;
typedef struct {
    uint8_t used;
    uint32_t nr_max;
    uint32_t head, tail;
    p3_io_event_t ev[8];
} p3_aio_ctx_t;
static p3_aio_ctx_t g_p3_aio[4];

typedef struct {
    uint8_t used;
    int     fd;
    uint32_t sq_entries;
    uint32_t cq_entries;
} p3_uring_t;
static p3_uring_t g_p3_uring[4];

static const char *const g_p3_fstypes[6] = {
    "pfs3", "ramfs", "proc", "sysfs", "tmpfs", "devtmpfs"
};

static proc_t *p3_find_proc(uint32_t pid) {
    if (pid == 0 && g_cur_proc >= 0 && g_cur_proc < MAX_PROCS) return &g_procs[g_cur_proc];
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == pid || g_procs[i].tgid == pid))
            return &g_procs[i];
    }
    return NULL;
}

#ifndef ESTALE
#define ESTALE 116
#endif
#ifndef ENOKEY
#define ENOKEY 126
#endif

static void p3_fill_old_kstat(uint8_t *b, const fs_stat_t *st, uint64_t rdev) {
    k68_memset(b, 0, 32);
    uint32_t mt = st->mtime ? (uint32_t)st->mtime : k68_rtc_now_sec();
    fs_wr16be(b + 0,  1U);
    fs_wr16be(b + 2,  (uint16_t)(st->ino ? st->ino : 1U));
    fs_wr16be(b + 4,  (uint16_t)st->mode);
    fs_wr16be(b + 6,  (uint16_t)((st->mode & FS_MODE_IFDIR) ? 2U : 1U));
    fs_wr16be(b + 8,  (uint16_t)st->uid);
    fs_wr16be(b + 10, (uint16_t)st->gid);
    fs_wr16be(b + 12, (uint16_t)rdev);
    fs_wr32be(b + 16, (uint32_t)st->size);
    fs_wr32be(b + 20, mt);
    fs_wr32be(b + 24, mt);
    fs_wr32be(b + 28, mt);
}

trapframe_t *posix_syscall_trap(trapframe_t *tf) {
    int ci = g_cur_proc;
    if (ci < 0 || ci >= MAX_PROCS || g_procs[ci].state == PROC_FREE) {
        g_last_user_rc = 1;
        return NULL;
    }
    proc_t *p = &g_procs[ci];
    p->tf = *tf;

    uint32_t nr = tf->d[0];
    uint32_t d1 = tf->d[1], d2 = tf->d[2], d3 = tf->d[3], d4 = tf->d[4], d5 = tf->d[5];
    uint32_t a0 = tf->a[0];
    int32_t  res = 0;
    p->restartable_syscall = 0;

    switch (nr) {
        case SYS_EXIT:
            return proc_do_exit(ci, (int)d1, 0, false);
        case SYS_EXIT_GROUP:
            return proc_do_exit(ci, (int)d1, 0, true);

        case SYS_GETPID:  res = (int32_t)p->tgid; break;
        case SYS_GETTID:  res = (int32_t)p->pid; break;
        case SYS_GETPPID: res = (int32_t)p->ppid; break;
        case SYS_GETUID: case SYS_GETUID32: res = (int32_t)p->uid; break;
        case SYS_GETEUID: case SYS_GETEUID32: res = (int32_t)p->euid; break;
        case SYS_GETGID: case SYS_GETGID32: res = (int32_t)p->gid; break;
        case SYS_GETEGID: case SYS_GETEGID32: res = (int32_t)p->egid; break;
        case SYS_SETUID:    { uint32_t v = d1 & 0xFFFFU; p->uid = p->euid = p->suid = v; res = 0; break; }
        case SYS_SETGID:    { uint32_t v = d1 & 0xFFFFU; p->gid = p->egid = p->sgid = v; res = 0; break; }
        case SYS_SETREUID:  { uint32_t r = d1 & 0xFFFFU, e = d2 & 0xFFFFU; if (r != 0xFFFFU) p->uid = r; if (e != 0xFFFFU) { p->euid = e; p->suid = e; } res = 0; break; }
        case SYS_SETREGID:  { uint32_t r = d1 & 0xFFFFU, e = d2 & 0xFFFFU; if (r != 0xFFFFU) p->gid = r; if (e != 0xFFFFU) { p->egid = e; p->sgid = e; } res = 0; break; }
        case SYS_NICE:      { int32_t np = p->priority + (int32_t)d1; if (np < -20) np = -20; if (np > 19) np = 19; p->priority = np; res = 0; break; }
        case SYS_SETUID32:  p->uid = p->euid = p->suid = d1; res = 0; break;
        case SYS_SETGID32:  p->gid = p->egid = p->sgid = d1; res = 0; break;
        case SYS_SETREUID32: if (d1 != 0xFFFFFFFFU) p->uid = d1; if (d2 != 0xFFFFFFFFU) { p->euid = d2; p->suid = d2; } res = 0; break;
        case SYS_SETREGID32: if (d1 != 0xFFFFFFFFU) p->gid = d1; if (d2 != 0xFFFFFFFFU) { p->egid = d2; p->sgid = d2; } res = 0; break;
        case SYS_SETRESUID: if ((d1 & 0xFFFFU) != 0xFFFFU) p->uid = d1 & 0xFFFFU; if ((d2 & 0xFFFFU) != 0xFFFFU) p->euid = d2 & 0xFFFFU; if ((d3 & 0xFFFFU) != 0xFFFFU) p->suid = d3 & 0xFFFFU; res = 0; break;
        case SYS_SETRESGID: if ((d1 & 0xFFFFU) != 0xFFFFU) p->gid = d1 & 0xFFFFU; if ((d2 & 0xFFFFU) != 0xFFFFU) p->egid = d2 & 0xFFFFU; if ((d3 & 0xFFFFU) != 0xFFFFU) p->sgid = d3 & 0xFFFFU; res = 0; break;
        case SYS_SETRESUID32: if (d1 != 0xFFFFFFFFU) p->uid = d1; if (d2 != 0xFFFFFFFFU) p->euid = d2; if (d3 != 0xFFFFFFFFU) p->suid = d3; res = 0; break;
        case SYS_SETRESGID32: if (d1 != 0xFFFFFFFFU) p->gid = d1; if (d2 != 0xFFFFFFFFU) p->egid = d2; if (d3 != 0xFFFFFFFFU) p->sgid = d3; res = 0; break;
        case SYS_GETRESUID: {
            uint16_t u = (uint16_t)p->uid, e = (uint16_t)p->euid, s = (uint16_t)p->suid;
            if (d1) u_copy_to(p, d1, &u, 2);
            if (d2) u_copy_to(p, d2, &e, 2);
            if (d3) u_copy_to(p, d3, &s, 2);
            res = 0; break;
        }
        case SYS_GETRESGID: {
            uint16_t g = (uint16_t)p->gid, e = (uint16_t)p->egid, s = (uint16_t)p->sgid;
            if (d1) u_copy_to(p, d1, &g, 2);
            if (d2) u_copy_to(p, d2, &e, 2);
            if (d3) u_copy_to(p, d3, &s, 2);
            res = 0; break;
        }
        case SYS_GETRESUID32:
            if (d1) u_copy_to(p, d1, &p->uid, 4);
            if (d2) u_copy_to(p, d2, &p->euid, 4);
            if (d3) u_copy_to(p, d3, &p->suid, 4);
            res = 0; break;
        case SYS_GETRESGID32:
            if (d1) u_copy_to(p, d1, &p->gid, 4);
            if (d2) u_copy_to(p, d2, &p->egid, 4);
            if (d3) u_copy_to(p, d3, &p->sgid, 4);
            res = 0; break;
        case SYS_SETFSUID:
        case SYS_SETFSUID32: {
            res = (int32_t)p->fsuid;
            uint32_t v = (nr == SYS_SETFSUID) ? ((d1 == 0xFFFFU) ? (uint32_t)-1 : (d1 & 0xFFFFU)) : d1;
            if ((int32_t)v != -1) p->fsuid = v;
            break;
        }
        case SYS_SETFSGID:
        case SYS_SETFSGID32: {
            res = (int32_t)p->fsgid;
            uint32_t v = (nr == SYS_SETFSGID) ? ((d1 == 0xFFFFU) ? (uint32_t)-1 : (d1 & 0xFFFFU)) : d1;
            if ((int32_t)v != -1) p->fsgid = v;
            break;
        }
        case SYS_GETGROUPS:
        case SYS_GETGROUPS32: {
            if ((int32_t)d1 < 0) { res = -EINVAL; break; }
            if (d1 == 0) { res = (int32_t)p->ngroups; break; }
            if (d1 < p->ngroups) { res = -EINVAL; break; }
            if (p->ngroups > 0 && d2) {
                if (nr == SYS_GETGROUPS) {
                    uint16_t tmp[16];
                    for (uint8_t i = 0; i < p->ngroups; i++) tmp[i] = (uint16_t)p->groups[i];
                    if (u_copy_to(p, d2, tmp, p->ngroups * 2U) != 0) { res = -EFAULT; break; }
                } else {
                    if (u_copy_to(p, d2, p->groups, p->ngroups * 4U) != 0) { res = -EFAULT; break; }
                }
            }
            res = (int32_t)p->ngroups; break;
        }
        case SYS_SETGROUPS:
        case SYS_SETGROUPS32: {
            if (d1 > 16U) { res = -EINVAL; break; }
            if (d1 > 0) {
                if (!d2) { res = -EFAULT; break; }
                if (nr == SYS_SETGROUPS) {
                    uint16_t tmp[16];
                    if (u_copy_from(p, tmp, d2, d1 * 2U) != 0) { res = -EFAULT; break; }
                    for (uint32_t i = 0; i < d1; i++) p->groups[i] = tmp[i];
                } else {
                    if (u_copy_from(p, p->groups, d2, d1 * 4U) != 0) { res = -EFAULT; break; }
                }
            }
            p->ngroups = (uint8_t)d1;
            res = 0; break;
        }
        case SYS_GETPGRP: res = (int32_t)p->pgid; break;
        case SYS_GETPGID: {
            if (d1 == 0 || d1 == p->tgid) { res = (int32_t)p->pgid; break; }
            res = -ESRCH;
            for (int i = 0; i < MAX_PROCS; i++)
                if (g_procs[i].state != PROC_FREE && g_procs[i].tgid == d1) { res = (int32_t)g_procs[i].pgid; break; }
            break;
        }
        case SYS_GETSID: {
            if (d1 == 0 || d1 == p->tgid) { res = (int32_t)p->sid; break; }
            res = -ESRCH;
            for (int i = 0; i < MAX_PROCS; i++)
                if (g_procs[i].state != PROC_FREE && g_procs[i].tgid == d1) { res = (int32_t)g_procs[i].sid; break; }
            break;
        }
        case SYS_SETPGID: {
            if ((int32_t)d2 < 0) { res = -EINVAL; break; }
            proc_t *t = (d1 == 0 || d1 == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE && g_procs[i].tgid == d1) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            if (!t) { res = -ESRCH; break; }
            t->pgid = d2 ? d2 : t->tgid;
            res = 0; break;
        }
        case SYS_SETSID:  p->sid = p->pgid = p->tgid; res = (int32_t)p->sid; break;
        case SYS_UMASK:   res = (int32_t)p->umask_val; p->umask_val = d1 & 0777U; break;
        case SYS_GETPRIORITY: {
            uint32_t which = d1, who = d2;
            if (which > 2U) { res = -EINVAL; break; }
            bool found = false;
            int32_t best = 20;
            for (int i = 0; i < MAX_PROCS; i++) {
                proc_t *t = &g_procs[i];
                if (t->state == PROC_FREE || t->state == PROC_ZOMBIE) continue;
                bool m = (which == 0) ? (t->tgid == (who ? who : p->tgid))
                       : (which == 1) ? (t->pgid == (who ? who : p->pgid))
                                      : (t->uid  == (who ? who : p->uid));
                if (!m) continue;
                found = true;
                if (t->priority < best) best = t->priority;
            }
            res = found ? (20 - best) : -ESRCH;
            break;
        }
        case SYS_SETPRIORITY: {
            uint32_t which = d1, who = d2;
            int32_t val = (int32_t)d3;
            if (which > 2U) { res = -EINVAL; break; }
            if (val < -20) val = -20;
            if (val > 19) val = 19;
            bool found = false;
            for (int i = 0; i < MAX_PROCS; i++) {
                proc_t *t = &g_procs[i];
                if (t->state == PROC_FREE || t->state == PROC_ZOMBIE) continue;
                bool m = (which == 0) ? (t->tgid == (who ? who : p->tgid))
                       : (which == 1) ? (t->pgid == (who ? who : p->pgid))
                                      : (t->uid  == (who ? who : p->uid));
                if (!m) continue;
                t->priority = val;
                found = true;
            }
            res = found ? 0 : -ESRCH;
            break;
        }
        case SYS_SCHED_SETPARAM:
        case SYS_SCHED_SETSCHED: {
            proc_t *t = (d1 == 0 || d1 == p->pid || d1 == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == d1 || g_procs[i].tgid == d1)) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            if (!t) { res = -ESRCH; break; }
            uint32_t param_uva = (nr == SYS_SCHED_SETSCHED) ? d3 : d2;
            int32_t pol = (nr == SYS_SCHED_SETSCHED) ? (int32_t)(d2 & ~0x40000000U) : t->sched_policy;
            if (pol != 0 && pol != 1 && pol != 2 && pol != 3 && pol != 5) { res = -EINVAL; break; }
            int32_t sprio = 0;
            if (!param_uva || u_copy_from(p, &sprio, param_uva, 4) != 0) { res = param_uva ? -EFAULT : -EINVAL; break; }
            if ((pol == 1 || pol == 2) ? (sprio < 1 || sprio > 99) : (sprio != 0)) { res = -EINVAL; break; }
            t->sched_policy = pol;
            t->sched_priority = sprio;
            res = 0; break;
        }
        case SYS_SCHED_GETPARAM: {
            proc_t *t = (d1 == 0 || d1 == p->pid || d1 == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == d1 || g_procs[i].tgid == d1)) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            if (!t) { res = -ESRCH; break; }
            if (!d2) { res = -EINVAL; break; }
            res = u_copy_to(p, d2, &t->sched_priority, 4);
            break;
        }
        case SYS_SCHED_GETSCHED: {
            proc_t *t = (d1 == 0 || d1 == p->pid || d1 == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == d1 || g_procs[i].tgid == d1)) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            res = t ? t->sched_policy : -ESRCH;
            break;
        }
        case SYS_SCHED_SETATTR: {
            proc_t *t = (d1 == 0 || d1 == p->pid || d1 == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == d1 || g_procs[i].tgid == d1)) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            if (!t) { res = -ESRCH; break; }
            uint8_t sa[56]; k68_memset(sa, 0, sizeof(sa));
            if (!d2 || u_copy_from(p, sa, d2, 4) != 0) { res = -EFAULT; break; }
            uint32_t sz = fs_rd32be(sa + 0);
            if (sz < 48U || sz > 4096U) { res = -EINVAL; break; }
            if (u_copy_from(p, sa, d2, sz < sizeof(sa) ? sz : sizeof(sa)) != 0) { res = -EFAULT; break; }
            int32_t pol = (int32_t)fs_rd32be(sa + 4);
            int32_t nice_v = (int32_t)fs_rd32be(sa + 16);
            int32_t sprio = (int32_t)fs_rd32be(sa + 20);
            if (pol != 0 && pol != 1 && pol != 2 && pol != 3 && pol != 5) { res = -EINVAL; break; }
            if ((pol == 1 || pol == 2) ? (sprio < 1 || sprio > 99) : (sprio != 0)) { res = -EINVAL; break; }
            t->sched_policy = pol;
            t->sched_priority = sprio;
            if (nice_v < -20) nice_v = -20;
            if (nice_v > 19) nice_v = 19;
            t->priority = nice_v;
            res = 0; break;
        }
        case SYS_SCHED_GETATTR: {
            proc_t *t = (d1 == 0 || d1 == p->pid || d1 == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == d1 || g_procs[i].tgid == d1)) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            if (!t) { res = -ESRCH; break; }
            if (!d2 || d3 < 48U) { res = -EINVAL; break; }
            uint8_t sa[56]; k68_memset(sa, 0, sizeof(sa));
            wr_be32(sa + 0, 56U);
            wr_be32(sa + 4, (uint32_t)t->sched_policy);
            wr_be32(sa + 16, (uint32_t)t->priority);
            wr_be32(sa + 20, (uint32_t)t->sched_priority);
            uint32_t wsz = d3 < sizeof(sa) ? d3 : sizeof(sa);
            res = u_copy_to(p, d2, sa, wsz);
            break;
        }
        case SYS_SCHED_PRIO_MAX: res = (d1 == 0) ? 0 : 99; break;
        case SYS_SCHED_PRIO_MIN: res = (d1 == 0) ? 0 : 1; break;
        case SYS_SCHED_RR_INT:
        case SYS_SCHED_RR_INT64:
            write_timespec_uva(p, d2, nr == SYS_SCHED_RR_INT64, 0, 20000000ULL);
            res = 0; break;
        case SYS_SCHED_SETAFF: {
            proc_t *t = (d1 == 0 || d1 == p->pid || d1 == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == d1 || g_procs[i].tgid == d1)) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            if (!t) { res = -ESRCH; break; }
            if (d2 < 4U) { res = -EINVAL; break; }
            uint32_t mask = 0;
            if (u_copy_from(p, &mask, d3, 4) != 0) { res = -EFAULT; break; }
            if ((mask & 1U) == 0) { res = -EINVAL; break; }
            t->cpu_affinity = mask & 1U;
            res = 0; break;
        }
        case SYS_SCHED_GETAFF: {
            proc_t *t = (d1 == 0 || d1 == p->pid || d1 == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == d1 || g_procs[i].tgid == d1)) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            if (!t) { res = -ESRCH; break; }
            if (d2 < 4U) { res = -EINVAL; break; }
            uint32_t aff = t->cpu_affinity ? t->cpu_affinity : 1U;
            if (u_copy_to(p, d3, &aff, 4) != 0) { res = -EFAULT; break; }
            res = 4; break;
        }
        case SYS_GETPAGESIZE:  res = (int32_t)PAGE_SZ; break;
        case SYS_CACHEFLUSH:
            k68_pflusha_asm();
            pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_FLUSH, 3U);
            res = 0;
            break;
        case SYS_MLOCK: case SYS_MUNLOCK: case SYS_MLOCKALL: case SYS_MUNLOCKALL: case SYS_MLOCK2: res = 0; break;
        case SYS_CHROOT: {
            char path[256], px[512];
            if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
            fs_stat_t st;
            int src = vfs_stat_posix(px, &st, true);
            if (src != 0) { res = src; break; }
            if (!(st.mode & FS_MODE_IFDIR)) { res = -ENOTDIR; break; }
            if (k68_strcmp(px, "/") == 0) {
                p->root_dir[0] = '\0';
                k68_strcpy(p->cwd, "/");
            } else {
                k68_strncpy(p->root_dir, px, sizeof(p->root_dir) - 1);
                p->root_dir[sizeof(p->root_dir) - 1] = '\0';
                k68_strncpy(p->cwd, px, sizeof(p->cwd) - 1);
            }
            res = 0; break;
        }
        case SYS_SETHOSTNAME: {
            if (d2 > 64) { res = -EINVAL; break; }
            char hn[65]; k68_memset(hn, 0, sizeof(hn));
            if (u_copy_from(p, hn, d1, d2) != 0) { res = -EFAULT; break; }
            k68_strncpy(g_hostname, hn, 64);
            res = 0; break;
        }
        case SYS_SETDOMAINNAME: {
            if (d2 > 64) { res = -EINVAL; break; }
            char dn[65]; k68_memset(dn, 0, sizeof(dn));
            if (u_copy_from(p, dn, d1, d2) != 0) { res = -EFAULT; break; }
            k68_strncpy(g_domainname, dn, 64);
            res = 0; break;
        }
        case SYS_PERSONALITY: {
            res = (int32_t)p->personality;
            if (d1 != 0xFFFFFFFFU) p->personality = d1;
            break;
        }
        case SYS_CAPGET:
        case SYS_CAPSET: {
            uint8_t hdr[8];
            if (!d1 || u_copy_from(p, hdr, d1, 8) != 0) { res = -EFAULT; break; }
            uint32_t ver = fs_rd32be(hdr + 0);
            uint32_t pid = fs_rd32be(hdr + 4);
            bool valid_ver = (ver == 0x19980330U || ver == 0x20071026U || ver == 0x20080522U);
            if (!valid_ver) {
                wr_be32(hdr + 0, 0x20080522U);
                u_copy_to(p, d1, hdr, 8);
                res = d2 ? -EINVAL : 0;
                break;
            }
            proc_t *t = (pid == 0 || pid == p->pid || pid == p->tgid) ? p : NULL;
            if (!t) {
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && (g_procs[i].pid == pid || g_procs[i].tgid == pid)) {
                        t = &g_procs[i]; break;
                    }
                }
            }
            if (!t) { res = -ESRCH; break; }
            if (!d2) { res = 0; break; }
            int words = (ver == 0x19980330U) ? 1 : 2;
            uint8_t data[24]; k68_memset(data, 0, sizeof(data));
            if (nr == SYS_CAPGET) {
                wr_be32(data + 0, t->cap_eff);
                wr_be32(data + 4, t->cap_prm);
                wr_be32(data + 8, t->cap_inh);
                res = u_copy_to(p, d2, data, (size_t)words * 12U);
            } else {
                if (u_copy_from(p, data, d2, (size_t)words * 12U) != 0) { res = -EFAULT; break; }
                t->cap_eff = fs_rd32be(data + 0);
                t->cap_prm = fs_rd32be(data + 4);
                t->cap_inh = fs_rd32be(data + 8);
                res = 0;
            }
            break;
        }
        case SYS_PRCTL:
            switch (d1) {
                case 1: /* PR_SET_PDEATHSIG */
                    if (d2 > 64U) { res = -EINVAL; break; }
                    p->pdeathsig = (uint8_t)d2; res = 0; break;
                case 2: { /* PR_GET_PDEATHSIG */
                    int32_t s = (int32_t)p->pdeathsig;
                    res = d2 ? u_copy_to(p, d2, &s, 4) : -EFAULT; break;
                }
                case 3: /* PR_GET_DUMPABLE */
                    res = (int32_t)p->dumpable; break;
                case 4: /* PR_SET_DUMPABLE */
                    if (d2 > 1U) { res = -EINVAL; break; }
                    p->dumpable = (uint8_t)d2; res = 0; break;
                case 7: /* PR_GET_KEEPCAPS */
                    res = (int32_t)p->keepcaps; break;
                case 8: /* PR_SET_KEEPCAPS */
                    if (d2 > 1U) { res = -EINVAL; break; }
                    p->keepcaps = (uint8_t)d2; res = 0; break;
                case 15: { /* PR_SET_NAME */
                    char nm[17]; nm[16] = '\0';
                    if (u_copy_from(p, nm, d2, 16) != 0) { res = -EFAULT; break; }
                    k68_strncpy(p->comm, nm, 15);
                    res = 0; break;
                }
                case 16: { /* PR_GET_NAME */
                    char nm[16]; k68_memset(nm, 0, sizeof(nm));
                    k68_strncpy(nm, p->comm, 15);
                    res = u_copy_to(p, d2, nm, 16); break;
                }
                case 29: /* PR_SET_TIMERSLACK */
                    p->timerslack_ns = d2 ? (uint64_t)d2 : 50000ULL; res = 0; break;
                case 30: /* PR_GET_TIMERSLACK */
                    res = (int32_t)p->timerslack_ns; break;
                case 36: /* PR_SET_CHILD_SUBREAPER */
                    p->child_subreaper = d2 ? 1 : 0; res = 0; break;
                case 37: { /* PR_GET_CHILD_SUBREAPER */
                    int32_t sr = p->child_subreaper ? 1 : 0;
                    res = d2 ? u_copy_to(p, d2, &sr, 4) : -EFAULT; break;
                }
                case 38: /* PR_SET_NO_NEW_PRIVS */
                    if (d2 != 1U || d3 != 0 || d4 != 0 || d5 != 0) { res = -EINVAL; break; }
                    p->no_new_privs = 1; res = 0; break;
                case 39: /* PR_GET_NO_NEW_PRIVS */
                    res = p->no_new_privs ? 1 : 0; break;
                case 40: /* PR_GET_TID_ADDRESS */
                    res = d2 ? u_copy_to(p, d2, &p->clear_child_tid, 4) : -EFAULT; break;
                default:
                    res = 0; break;
            }
            break;
        case SYS_PTRACE: {
            /* Linux/m68k ptrace ABI for native GDB 14.2 */
            extern void k68_pflusha_asm(void);
            uint32_t req = d1, pid = d2, addr = d3, data = d4;
            if (req == 0 /* PTRACE_TRACEME */) { p->ptraced = 1; res = 0; break; }
            proc_t *tr = NULL;
            for (int i = 0; i < MAX_PROCS; i++)
                if (g_procs[i].state != PROC_FREE && g_procs[i].tgid == pid) { tr = &g_procs[i]; break; }
            if (!tr) { res = -ESRCH; break; }
            if (req == 1 || req == 2 /* PEEKTEXT/PEEKDATA */) {
                uint32_t val = 0;
                if (u_copy_from(tr, &val, addr, 4) != 0) { res = -EIO; break; }
                res = data ? u_copy_to(p, data, &val, 4) : 0;
            } else if (req == 4 || req == 5 /* POKETEXT/POKEDATA */) {
                uint8_t wb[4];
                wr_be32(wb, data);
                bool ok = true;
                for (uint32_t i = 0; i < 4; i++) {
                    uint32_t pa = mmu68_translate_pa(tr->urp, addr + i);
                    if (!pa) { ok = false; break; }
                    uint8_t *kva = (pa >= K68_POSIX_POOL_PA)
                        ? (uint8_t *)(uintptr_t)(K68_PHYS_WIN_VA + pa)
                        : (uint8_t *)(uintptr_t)pa;
                    *(volatile uint8_t *)kva = wb[i];
                }
                if (ok) k68_pflusha_asm();
                res = ok ? 0 : -EIO;
            } else if (req == 8 /* PTRACE_KILL */) {
                proc_set_sig_pending(tr, 9);
                if (tr->state == PROC_STOPPED) tr->state = PROC_RUNNABLE;
                res = 0;
            } else if (req == 12 /* PTRACE_GETREGS */ && data) {
                uint32_t regs[20];
                k68_memset(regs, 0, sizeof(regs));
                for (int r = 0; r < 7; r++) regs[r] = tr->tf.d[r + 1]; /* d1..d7 */
                for (int r = 0; r < 7; r++) regs[7 + r] = tr->tf.a[r]; /* a0..a6 */
                regs[14] = tr->tf.d[0];
                regs[15] = tr->tf.usp;
                regs[16] = tr->tf.d[0]; /* orig_d0 */
                regs[17] = (uint32_t)(tr->tf.sr & 0xFFFFU); /* stkadj=0 | sr */
                regs[18] = tr->tf.pc;
                regs[19] = 0;
                res = u_copy_to(p, data, regs, 80);
            } else if (req == 13 /* PTRACE_SETREGS */ && data) {
                uint32_t regs[20];
                if (u_copy_from(p, regs, data, sizeof(regs)) != 0) { res = -EFAULT; break; }
                for (int r = 0; r < 7; r++) tr->tf.d[r + 1] = regs[r];
                for (int r = 0; r < 7; r++) tr->tf.a[r] = regs[7 + r];
                tr->tf.d[0] = regs[14];
                tr->tf.usp = regs[15];
                tr->tf.sr = (uint16_t)(regs[17] & 0x00FFU);
                tr->tf.pc = regs[18];
                res = 0;
            } else if (req == 14 /* PTRACE_GETFPREGS */ && data) {
                res = u_copy_to(p, data, tr->fpu_state, 108);
            } else if (req == 15 /* PTRACE_SETFPREGS */ && data) {
                res = (u_copy_from(p, tr->fpu_state, data, 108) == 0) ? 0 : -EFAULT;
            } else if (req == 7 || req == 9 || req == 17) {
                if (req == 17) tr->ptraced = 0;
                if (req == 9) tr->tf.sr |= 0x8000U; else tr->tf.sr &= ~0x8000U;
                if (data) proc_set_sig_pending(tr, (int)data);
                if (tr->state == PROC_STOPPED) tr->state = PROC_RUNNABLE;
                res = 0;
            } else if (req == 0x4200U /* PTRACE_SETOPTIONS */) {
                res = 0;
            } else if (req == 0x4202U /* PTRACE_GETSIGINFO */ && data) {
                uint8_t si[128];
                k68_memset(si, 0, sizeof(si));
                fs_wr32be(si + 0, tr->stopped_sig ? (uint32_t)tr->stopped_sig : 5U);
                res = u_copy_to(p, data, si, sizeof(si));
            } else {
                res = -EIO;
            }
            break;
        }
        case SYS_SET_TID_ADDRESS:
            p->clear_child_tid = d1;
            res = (int32_t)p->pid; break;
        case SYS_SET_ROBUST_LIST:
            p->robust_list = d1;
            res = 0; break;
        case SYS_RSEQ: {
            uint32_t ruva = d1, rlen = d2, rfl = d3, rsig = d4;
            if (rfl == 1U /* RSEQ_FLAG_UNREGISTER */) {
                if (ruva != p->rseq_uva || rsig != p->rseq_sig || rlen < 32U) { res = -EINVAL; break; }
                p->rseq_uva = 0; p->rseq_sig = 0; res = 0; break;
            }
            if (rfl != 0) { res = -EINVAL; break; }
            if (p->rseq_uva != 0) { res = -EBUSY; break; }
            if (!ruva || (ruva & 31U) || rlen < 32U) { res = -EINVAL; break; }
            uint32_t z[2] = { 0U, 0U }; /* cpu_id_start=0, cpu_id=0 */
            if (u_copy_to(p, ruva, z, 8) != 0) { res = -EFAULT; break; }
            p->rseq_uva = ruva;
            p->rseq_sig = rsig;
            res = 0; break;
        }
        case SYS_GET_THREAD_AREA:
            res = (int32_t)p->tls_tp; break;
        case SYS_SET_THREAD_AREA:
            p->tls_tp = d1; res = 0; break;
        case SYS_ATOMIC_CMPXCHG: {
            uint32_t cur = 0;
            if (u_copy_from(p, &cur, a0, 4) != 0) { res = -EFAULT; break; }
            if (cur == d2) {
                if (u_copy_to(p, a0, &d1, 4) != 0) { res = -EFAULT; break; }
            }
            res = (int32_t)cur;
            break;
        }
        case SYS_ATOMIC_BARRIER:
            res = 0; break;

        case SYS_UNAME: {
            char uts[390];
            k68_memset(uts, 0, sizeof(uts));
            k68_strcpy(uts + 0,   "Linux");
            k68_strncpy(uts + 65, g_hostname, 64);
            k68_strcpy(uts + 130, "6.6.0-amiga060");
            k68_strcpy(uts + 195, "#1 AmigaOS68k Clean-Room MC68060 POSIX+Exec");
            k68_strcpy(uts + 260, "m68k");
            k68_strncpy(uts + 325, g_domainname, 64);
            res = u_copy_to(p, d1, uts, sizeof(uts));
            break;
        }

        case SYS_BRK: {
            if (d1 == 0 || d1 < p->brk_base) { res = (int32_t)p->brk_cur; break; }
            uint32_t nend = PAGE_ALIGN_UP(d1);
            uint32_t brk_lim = (p->brk_base < K68_MMAP_BASE) ? K68_MMAP_BASE : K68_STACK_GROW_LIMIT;
            if (nend >= brk_lim) { res = (int32_t)p->brk_cur; break; }
            uint32_t oend = PAGE_ALIGN_UP(p->brk_cur);
            if (nend > oend) {
                for (uint32_t va = oend; va < nend; va += PAGE_SZ) {
                    uint32_t pa = mmu68_alloc_frame();
                    if (!pa) {
                        if (p->urp == mmu68_current_urp()) mmu68_flush_all();
                        res = (int32_t)p->brk_cur; goto out_res;
                    }
                    mmu68_map_user_page_noflush(p->urp, va, pa, true);
                }
                vma_add(p, oend, nend, L_PROT_READ | L_PROT_WRITE, VMA_FLAG_ANON, 0, -1);
            } else if (nend < oend) {
                for (uint32_t va = nend; va < oend; va += PAGE_SZ) {
                    mmu68_unmap_user_page_noflush(p->urp, va);
                }
                if (p->urp == mmu68_current_urp()) mmu68_flush_all();
                vma_remove_range(p, nend, oend);
            }
            p->brk_cur = d1;
            sync_vm_siblings(p);
            res = (int32_t)p->brk_cur;
            break;
        }

        case SYS_MMAP2:
            res = do_mmap_common(p, d1, d2, d3, d4, (int32_t)d5, (uint64_t)a0 * 4096ULL);
            break;
        case SYS_MMAP: {
            uint32_t args[6];
            if (u_copy_from(p, args, d1, sizeof(args)) != 0) { res = -EFAULT; break; }
            res = do_mmap_common(p, args[0], args[1], args[2], args[3], (int32_t)args[4], (uint64_t)args[5]);
            break;
        }
        case SYS_MUNMAP: {
            if (!d2) { res = -EINVAL; break; }
            uint32_t s = PAGE_ALIGN_DOWN(d1), e = PAGE_ALIGN_UP(d1 + d2);
            if (s >= K68_POSIX_VA_BASE && e <= K68_POSIX_VA_END) {
                smap_sync_vma(p, s, e);
                for (uint32_t va = s; va < e; va += PAGE_SZ) mmu68_unmap_user_page_noflush(p->urp, va);
                mmu68_flush_all();
                vma_remove_range(p, s, e);
            }
            res = 0; break;
        }
        case SYS_MSYNC: {
            uint32_t s = PAGE_ALIGN_DOWN(d1), e = PAGE_ALIGN_UP(d1 + d2);
            if (s >= K68_POSIX_VA_BASE && e <= K68_POSIX_VA_END) smap_sync_vma(p, s, e);
            res = 0; break;
        }
        case SYS_MPROTECT: {
            uint32_t s = PAGE_ALIGN_DOWN(d1), e = PAGE_ALIGN_UP(d1 + d2);
            uint8_t prot = (uint8_t)(d3 & 7U);
            bool rd = (prot & L_PROT_READ) != 0 || (prot & L_PROT_EXEC) != 0;
            bool wr = (prot & L_PROT_WRITE) != 0;
            vma_set_prot(p, s, e, prot);
            bool touched = false;
            for (uint32_t va = s; va < e; va += PAGE_SZ) {
                if (mmu68_translate_pa(p->urp, va) != 0) {
                    mmu68_protect_user_page_prot_noflush(p->urp, va, rd, wr);
                    touched = true;
                }
            }
            if (touched && p->urp == mmu68_current_urp()) mmu68_flush_all();
            res = 0; break;
        }
        case SYS_MREMAP: {
            uint32_t old_a = PAGE_ALIGN_DOWN(d1), old_sz = PAGE_ALIGN_UP(d2), new_sz = PAGE_ALIGN_UP(d3);
            uint32_t mflags = d4, new_hint = d5;
            if (!new_sz) { res = -EINVAL; break; }
            vma_t *ov = vma_find(p, old_a);
            uint8_t oprot = ov ? ov->prot : (L_PROT_READ | L_PROT_WRITE);
            uint8_t oflags = ov ? ov->flags : VMA_FLAG_ANON;
            if (new_sz <= old_sz && !(mflags & L_MREMAP_FIXED)) {
                for (uint32_t va = old_a + new_sz; va < old_a + old_sz; va += PAGE_SZ)
                    mmu68_unmap_user_page_noflush(p->urp, va);
                if (p->urp == mmu68_current_urp()) mmu68_flush_all();
                vma_remove_range(p, old_a + new_sz, old_a + old_sz);
                res = (int32_t)old_a;
                break;
            }
            if (!(mflags & (L_MREMAP_MAYMOVE | L_MREMAP_FIXED))) {
                res = -ENOMEM; break;
            }
            uint32_t m_fl = L_MAP_ANON | ((oflags & VMA_FLAG_SHARED) ? L_MAP_SHARED : L_MAP_PRIVATE);
            if (mflags & L_MREMAP_FIXED) m_fl |= L_MAP_FIXED;
            int na = do_mmap_common(p, (mflags & L_MREMAP_FIXED) ? new_hint : 0, new_sz,
                                    L_PROT_READ | L_PROT_WRITE, m_fl, -1, 0);
            if (na < 0) { res = na; break; }
            uint32_t copy_sz = old_sz < new_sz ? old_sz : new_sz;
            for (uint32_t off = 0; off < copy_sz; off += PAGE_SZ) {
                uint32_t spa = mmu68_translate_pa(p->urp, old_a + off);
                if (!spa) continue;
                uint32_t dpa = mmu68_translate_pa(p->urp, (uint32_t)na + off);
                if (!dpa) {
                    dpa = mmu68_alloc_frame();
                    if (!dpa) {
                        if (p->urp == mmu68_current_urp()) mmu68_flush_all();
                        res = -ENOMEM; goto out_res;
                    }
                    if (oflags & VMA_FLAG_SHARED) mmu68_map_user_page_shared_noflush(p->urp, (uint32_t)na + off, dpa, true);
                    else mmu68_map_user_page_noflush(p->urp, (uint32_t)na + off, dpa, true);
                }
                k68_memcpy(k68_phys_to_kva(dpa), k68_phys_to_kva(spa), PAGE_SZ);
            }
            for (uint32_t off = 0; off < old_sz; off += PAGE_SZ) mmu68_unmap_user_page_noflush(p->urp, old_a + off);
            vma_remove_range(p, old_a, old_a + old_sz);
            if (oprot != (L_PROT_READ | L_PROT_WRITE)) {
                bool rd = (oprot & L_PROT_READ) != 0 || (oprot & L_PROT_EXEC) != 0;
                bool wr = (oprot & L_PROT_WRITE) != 0;
                for (uint32_t off = 0; off < new_sz; off += PAGE_SZ) {
                    if (mmu68_translate_pa(p->urp, (uint32_t)na + off) != 0)
                        mmu68_protect_user_page_prot_noflush(p->urp, (uint32_t)na + off, rd, wr);
                }
                vma_set_prot(p, (uint32_t)na, (uint32_t)na + new_sz, oprot);
            }
            if (p->urp == mmu68_current_urp()) mmu68_flush_all();
            res = na;
            break;
        }
        case SYS_MADVISE: {
            if (d1 & 0xFFFU) { res = -EINVAL; break; }
            if (d3 == L_MADV_DONTNEED && d2 > 0) {
                uint32_t s = d1, e = PAGE_ALIGN_UP(d1 + d2);
                bool touched = false;
                for (uint32_t va = s; va < e; va += PAGE_SZ) {
                    vma_t *v = vma_find(p, va);
                    if (v && (v->flags & VMA_FLAG_ANON) && !(v->flags & VMA_FLAG_SHARED)) {
                        mmu68_unmap_user_page_noflush(p->urp, va);
                        touched = true;
                    }
                }
                if (touched && p->urp == mmu68_current_urp()) mmu68_flush_all();
            }
            res = 0; break;
        }
        case SYS_MINCORE: {
            if (d1 & 0xFFFU) { res = -EINVAL; break; }
            if (d2 == 0) { res = 0; break; }
            uint32_t np = PAGE_ALIGN_UP(d2) / PAGE_SZ;
            for (uint32_t i = 0; i < np; i++) {
                uint32_t va = d1 + i * PAGE_SZ;
                if (!vma_find(p, va)) { res = -ENOMEM; goto out_res; }
                uint8_t bit = (mmu68_translate_pa(p->urp, va) != 0) ? 1U : 0U;
                if (u_copy_to(p, d3 + i, &bit, 1) != 0) { res = -EFAULT; goto out_res; }
            }
            res = 0; break;
        }
        case SYS_MEMBARRIER: {
            const uint32_t sup = 0x7EU;
            if (d1 == 0) { res = (d2 == 0) ? (int32_t)sup : -EINVAL; break; }
            if ((d1 & sup) && !(d1 & (d1 - 1U))) { res = 0; break; }
            res = -EINVAL; break;
        }
        case SYS_GETCPU: {
            uint32_t z = 0;
            if (d1 && u_copy_to(p, d1, &z, 4) != 0) { res = -EFAULT; break; }
            if (d2 && u_copy_to(p, d2, &z, 4) != 0) { res = -EFAULT; break; }
            res = 0; break;
        }
        case SYS_FADVISE64: case SYS_FADVISE64_64: res = 0; break;

        case SYS_OPEN:
        case SYS_CREAT:
        case SYS_OPENAT: {
            char path[256];
            int dfd = L_AT_FDCWD;
            uint32_t pu = d1, fl = d2, md = d3;
            if (nr == SYS_CREAT) {
                fl = L_O_CREAT | L_O_WRONLY | L_O_TRUNC;
                md = d2;
            } else if (nr == SYS_OPENAT) {
                dfd = (int32_t)d1;
                pu = d2;
                fl = d3;
                md = d4;
            }
            if (u_copy_str(p, path, pu, sizeof(path)) < 0) { res = -EFAULT; break; }
            bool wb = false;
            int bpidx = -1;
            int r = do_open_path(p, dfd, path, fl, md, &wb, &bpidx);
            if (wb) {
                trapframe_t *ntf = cooperative_io_block(ci, WAIT_PIPE, bpidx);
                if (ntf) return ntf;
                if (p->wait_fifo_slot_plus1 > 0) {
                    int fi = (int)p->wait_fifo_slot_plus1 - 1;
                    if (fi >= 0 && fi < MAX_NAMED_FIFOS) {
                        if (p->wait_fifo_dir == 1 && g_named_fifos[fi].waiting_readers > 0) g_named_fifos[fi].waiting_readers--;
                        if (p->wait_fifo_dir == 2 && g_named_fifos[fi].waiting_writers > 0) g_named_fifos[fi].waiting_writers--;
                    }
                    p->wait_fifo_slot_plus1 = 0;
                    p->wait_fifo_dir = 0;
                }
                res = -EINTR;
                break;
            }
            res = r;
            break;
        }
        case SYS_CLOSE: {
            fd_table_t *ft = proc_fdtbl(p);
            if (!ft || d1 >= MAX_PROC_FDS || ft->fds[d1] < 0) res = -EBADF;
            else { proc_close_fd(p, (int)d1); res = 0; }
            break;
        }
        case SYS_CLOSE_RANGE: {
            uint32_t lo = d1, hi = d2;
            if (lo > hi) { res = -EINVAL; break; }
            if (hi >= MAX_PROC_FDS) hi = MAX_PROC_FDS - 1;
            fd_table_t *ft = proc_fdtbl(p);
            for (uint32_t fd = lo; fd <= hi; fd++) {
                if (d3 & 4U /* CLOSE_RANGE_CLOEXEC */) { if (ft && ft->fds[fd] >= 0) ft->fd_cloexec[fd] = 1; }
                else proc_close_fd(p, (int)fd);
            }
            res = 0; break;
        }
        case SYS_MEMFD_CREATE: {
            if (d2 & ~(L_MFD_CLOEXEC | L_MFD_ALLOW_SEALING)) { res = -EINVAL; break; }
            fd_table_t *ft = proc_fdtbl(p);
            int fd = proc_alloc_fd(p, 0);
            if (!ft || fd < 0) { res = fd < 0 ? fd : -EMFILE; break; }
            int o = ofile_alloc(OF_MEMFD);
            if (o < 0) { res = -ENFILE; break; }
            g_ofiles[o].flags = L_O_RDWR | ((d2 & L_MFD_CLOEXEC) ? L_O_CLOEXEC : 0);
            g_ofiles[o].memfd_seals = (d2 & L_MFD_ALLOW_SEALING) ? 0U : L_F_SEAL_SEAL;
            ft->fds[fd] = (int16_t)o;
            ft->fd_cloexec[fd] = (d2 & L_MFD_CLOEXEC) ? 1 : 0;
            res = fd; break;
        }
        case SYS_MKNOD:
        case SYS_MKNODAT: {
            char path[256], px[512];
            int dfd = (nr == SYS_MKNOD) ? L_AT_FDCWD : (int32_t)d1;
            uint32_t pu = (nr == SYS_MKNOD) ? d1 : d2;
            uint32_t mode = (nr == SYS_MKNOD) ? d2 : d3;
            if (u_copy_str(p, path, pu, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, dfd, path, px, sizeof(px));
            if ((mode & 0170000U) != 0010000U /* S_IFIFO */) { res = -EPERM; break; }
            if (fifo_find_by_path(px) >= 0) { res = -EEXIST; break; }
            fs_stat_t st;
            if (vfs_stat_posix(px, &st, false) == 0) { res = -EEXIST; break; }
            int fidx = -1, pidx = -1;
            for (int i = 0; i < MAX_NAMED_FIFOS; i++) if (!g_named_fifos[i].used) { fidx = i; break; }
            for (int i = 0; i < MAX_PIPES; i++) if (!g_pipes[i].used) { pidx = i; break; }
            if (fidx < 0 || pidx < 0) { res = -ENOSPC; break; }
            uint8_t *pbuf = (uint8_t *)k68_zalloc(PIPE_BUF_SZ);
            if (!pbuf) { res = -ENOMEM; break; }
            g_pipes[pidx].used = true;
            g_pipes[pidx].buf = pbuf;
            g_pipes[pidx].rpos = g_pipes[pidx].wpos = g_pipes[pidx].count = 0;
            g_pipes[pidx].readers = g_pipes[pidx].writers = 0;
            k68_memset(&g_named_fifos[fidx], 0, sizeof(named_fifo_t));
            g_named_fifos[fidx].used = true;
            k68_strncpy(g_named_fifos[fidx].path, px, sizeof(g_named_fifos[fidx].path) - 1);
            g_named_fifos[fidx].pipe_idx = pidx;
            g_named_fifos[fidx].mode = (mode & ~p->umask_val) & 07777U;
            vfs_write_all(px, "", 0);
            res = 0; break;
        }

        case SYS_READ:
        case SYS_PREAD64: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            bool use_pos = (nr == SYS_PREAD64);
            uint64_t off = use_pos ? (((uint64_t)d4 << 32) | d5) : 0;
            bool wb = false;
            res = do_read_ofile(p, of, d2, d3, use_pos, off, &wb);
            if (wb) {
                trapframe_t *ntf = cooperative_io_block(ci, (of->pipe_idx >= 0) ? WAIT_PIPE : WAIT_IO, of->pipe_idx);
                if (ntf) return ntf;
                if (proc_has_unmasked_pending(p)) {
                    p->restart_d0 = nr;
                    p->restartable_syscall = is_restartable_syscall(nr) ? 1 : 0;
                    res = -EINTR;
                }
            }
            break;
        }
        case SYS_WRITE:
        case SYS_PWRITE64: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            bool use_pos = (nr == SYS_PWRITE64);
            uint64_t off = use_pos ? (((uint64_t)d4 << 32) | d5) : 0;
            bool wb = false;
            res = do_write_ofile(p, of, d2, d3, use_pos, off, &wb);
            if (wb) {
                trapframe_t *ntf = cooperative_io_block(ci, (of->pipe_idx >= 0) ? WAIT_PIPE : WAIT_IO, of->pipe_idx);
                if (ntf) return ntf;
                if (proc_has_unmasked_pending(p)) {
                    p->restart_d0 = nr;
                    p->restartable_syscall = is_restartable_syscall(nr) ? 1 : 0;
                    res = -EINTR;
                }
            }
            break;
        }
        case SYS_READV: case SYS_PREADV: case SYS_PREADV2:
        case SYS_WRITEV: case SYS_PWRITEV: case SYS_PWRITEV2: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            bool is_rd = (nr == SYS_READV || nr == SYS_PREADV || nr == SYS_PREADV2);
            bool use_pos = (nr == SYS_PREADV || nr == SYS_PWRITEV || nr == SYS_PREADV2 || nr == SYS_PWRITEV2);
            uint64_t off = use_pos ? (((uint64_t)d5 << 32) | d4) : 0;
            if (nr == SYS_PREADV2 || nr == SYS_PWRITEV2) {
                if ((int32_t)d4 == -1 && (int32_t)d5 == -1) use_pos = false;
            }
            int32_t tot = 0;
            bool any_wb = false;
            for (uint32_t i = 0; i < d3 && i < 64; i++) {
                uint32_t iov[2];
                if (u_copy_from(p, iov, d2 + i * 8U, 8) != 0) { tot = -EFAULT; break; }
                if (!iov[1]) continue;
                bool wb = false;
                int32_t r = is_rd ? do_read_ofile(p, of, iov[0], iov[1], use_pos, off + (uint64_t)tot, &wb)
                                  : do_write_ofile(p, of, iov[0], iov[1], use_pos, off + (uint64_t)tot, &wb);
                if (r < 0) { if (tot == 0) { tot = r; any_wb = wb; } break; }
                tot += r;
                if ((uint32_t)r < iov[1]) break;
            }
            if (tot == -EAGAIN && any_wb) {
                trapframe_t *ntf = cooperative_io_block(ci, (of->pipe_idx >= 0) ? WAIT_PIPE : WAIT_IO, of->pipe_idx);
                if (ntf) return ntf;
                if (proc_has_unmasked_pending(p)) {
                    p->restart_d0 = nr;
                    p->restartable_syscall = is_restartable_syscall(nr) ? 1 : 0;
                    tot = -EINTR;
                }
            }
            res = tot;
            break;
        }

        case SYS_LSEEK: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            if (of->kind == OF_PIPE_R || of->kind == OF_PIPE_W || of->kind == OF_FIFO_R || of->kind == OF_FIFO_W ||
                of->kind == OF_TTY || of->kind == OF_SOCKET || of->kind == OF_UNIX_SOCK ||
                of->kind == OF_PTY_MASTER || of->kind == OF_PTY_SLAVE || of->kind == OF_NETLINK ||
                of->kind == OF_SIGNALFD || of->kind == OF_INOTIFY) { res = -ESPIPE; break; }
            int64_t off = (int64_t)(int32_t)d2;
            int64_t np = (int64_t)of->pos;
            if (d3 == 0) np = off;
            else if (d3 == 1) np += off;
            else if (d3 == 2) {
                fs_stat_t st;
                if (fstat_ofile(p, of, &st, NULL) != 0) { res = -EIO; break; }
                np = (int64_t)st.size + off;
            }
            if (np < 0) { res = -EINVAL; break; }
            of->pos = (uint64_t)np;
            res = (int32_t)np;
            break;
        }
        case SYS_LLSEEK: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            if (of->kind == OF_PIPE_R || of->kind == OF_PIPE_W || of->kind == OF_FIFO_R || of->kind == OF_FIFO_W ||
                of->kind == OF_TTY || of->kind == OF_SOCKET || of->kind == OF_UNIX_SOCK ||
                of->kind == OF_PTY_MASTER || of->kind == OF_PTY_SLAVE || of->kind == OF_NETLINK ||
                of->kind == OF_SIGNALFD || of->kind == OF_INOTIFY) { res = -ESPIPE; break; }
            int64_t off = (int64_t)(((uint64_t)d2 << 32) | d3);
            int64_t np = (int64_t)of->pos;
            if (d5 == 0) np = off;
            else if (d5 == 1) np += off;
            else if (d5 == 2) {
                fs_stat_t st;
                if (fstat_ofile(p, of, &st, NULL) != 0) { res = -EIO; break; }
                np = (int64_t)st.size + off;
            }
            if (np < 0) { res = -EINVAL; break; }
            of->pos = (uint64_t)np;
            if (d4) u_copy_to(p, d4, &of->pos, 8);
            res = 0;
            break;
        }

        case SYS_DUP: {
            fd_table_t *ft = proc_fdtbl(p);
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!ft || !of) { res = -EBADF; break; }
            int nf = proc_alloc_fd(p, 0);
            if (nf < 0) { res = nf; break; }
            ft->fds[nf] = ft->fds[d1];
            ft->fd_cloexec[nf] = 0;
            of->refcnt++;
            res = nf; break;
        }
        case SYS_DUP2:
        case SYS_DUP3: {
            fd_table_t *ft = proc_fdtbl(p);
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!ft || !of || d2 >= MAX_PROC_FDS) { res = -EBADF; break; }
            if (d1 == d2) {
                if (nr == SYS_DUP3) { res = -EINVAL; break; }
                res = (int32_t)d2; break;
            }
            proc_close_fd(p, (int)d2);
            ft->fds[d2] = ft->fds[d1];
            ft->fd_cloexec[d2] = (nr == SYS_DUP3 && (d3 & L_O_CLOEXEC)) ? 1 : 0;
            of->refcnt++;
            res = (int32_t)d2; break;
        }

        case SYS_PIPE:
        case SYS_PIPE2: {
            fd_table_t *ft = proc_fdtbl(p);
            if (!ft) { res = -EMFILE; break; }
            int pidx = -1;
            for (int i = 0; i < MAX_PIPES; i++) if (!g_pipes[i].used) { pidx = i; break; }
            if (pidx < 0) { res = -ENFILE; break; }
            uint8_t *pbuf = (uint8_t *)k68_zalloc(PIPE_BUF_SZ);
            if (!pbuf) { res = -ENOMEM; break; }
            int rfd = proc_alloc_fd(p, 0);
            if (rfd < 0) { k68_free(pbuf); res = rfd; break; }
            ft->fds[rfd] = 999;
            int wfd = proc_alloc_fd(p, 0);
            if (wfd < 0) { ft->fds[rfd] = -1; k68_free(pbuf); res = wfd; break; }
            int ro = ofile_alloc(OF_PIPE_R), wo = ofile_alloc(OF_PIPE_W);
            if (ro < 0 || wo < 0) {
                ft->fds[rfd] = ft->fds[wfd] = -1;
                if (ro >= 0) ofile_put(ro);
                if (wo >= 0) ofile_put(wo);
                k68_free(pbuf); res = -ENFILE; break;
            }
            g_pipes[pidx].used = true;
            g_pipes[pidx].buf = pbuf;
            g_pipes[pidx].rpos = g_pipes[pidx].wpos = g_pipes[pidx].count = 0;
            g_pipes[pidx].readers = g_pipes[pidx].writers = 1;
            g_ofiles[ro].pipe_idx = g_ofiles[wo].pipe_idx = pidx;
            uint32_t pf = (nr == SYS_PIPE2) ? d2 : 0;
            g_ofiles[ro].flags = L_O_RDONLY | (pf & L_O_NONBLOCK);
            g_ofiles[wo].flags = L_O_WRONLY | (pf & L_O_NONBLOCK);
            ft->fds[rfd] = (int16_t)ro;
            ft->fds[wfd] = (int16_t)wo;
            ft->fd_cloexec[rfd] = ft->fd_cloexec[wfd] = (pf & L_O_CLOEXEC) ? 1 : 0;
            int pair[2] = { rfd, wfd };
            res = u_copy_to(p, d1, pair, sizeof(pair));
            if (res < 0) { proc_close_fd(p, rfd); proc_close_fd(p, wfd); }
            break;
        }

        case SYS_FCNTL:
        case SYS_FCNTL64: {
            fd_table_t *ft = proc_fdtbl(p);
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!ft || !of) { res = -EBADF; break; }
            switch (d2) {
                case L_F_DUPFD:
                case L_F_DUPFD_CLOEXEC: {
                    int nf = proc_alloc_fd(p, (int)d3);
                    if (nf < 0) { res = nf; break; }
                    ft->fds[nf] = ft->fds[d1];
                    ft->fd_cloexec[nf] = (d2 == L_F_DUPFD_CLOEXEC) ? 1 : 0;
                    of->refcnt++;
                    res = nf; break;
                }
                case L_F_GETFD: res = ft->fd_cloexec[d1] ? 1 : 0; break;
                case L_F_SETFD: ft->fd_cloexec[d1] = (d3 & 1U) ? 1 : 0; res = 0; break;
                case L_F_GETFL: res = (int32_t)of->flags; break;
                case L_F_SETFL:
                    of->flags = (of->flags & L_O_ACCMODE) | (d3 & ~L_O_ACCMODE);
                    if (of->kind == OF_SOCKET) bsd_set_nonblock(of->sock_id, (of->flags & L_O_NONBLOCK) != 0);
                    if (of->kind == OF_UNIX_SOCK && usock_get(of->sock_id))
                        usock_get(of->sock_id)->nonblock = (of->flags & L_O_NONBLOCK) != 0;
                    res = 0; break;
                case L_F_GETOWN: res = of->f_owner; break;
                case L_F_SETOWN: of->f_owner = (int32_t)d3; res = 0; break;
                case L_F_SETOWN_EX: {
                    uint8_t eb[8];
                    if (!d3 || u_copy_from(p, eb, d3, 8) != 0) { res = -EFAULT; break; }
                    uint32_t tp = fs_rd32be(eb + 0);
                    int32_t pid = rd_be32s(eb + 4);
                    if (tp > 2U) { res = -EINVAL; break; }
                    of->f_owner = (tp == 2U) ? -pid : pid;
                    res = 0; break;
                }
                case L_F_GETOWN_EX: {
                    uint8_t eb[8];
                    uint32_t tp = (of->f_owner < 0) ? 2U : 1U;
                    uint32_t pid = (of->f_owner < 0) ? (uint32_t)(-of->f_owner) : (uint32_t)of->f_owner;
                    wr_be32(eb + 0, tp);
                    wr_be32(eb + 4, pid);
                    res = d3 ? u_copy_to(p, d3, eb, 8) : -EFAULT;
                    break;
                }
                case L_F_GETLK: case L_F_SETLK: case L_F_SETLKW:
                case L_F_GETLK64: case L_F_SETLK64: case L_F_SETLKW64:
                case L_F_OFD_GETLK: case L_F_OFD_SETLK: case L_F_OFD_SETLKW: {
                    int r = do_fcntl_lock(p, of, ft->fds[d1], d2, d3);
                    bool is_wait = (d2 == L_F_SETLKW || d2 == L_F_SETLKW64 || d2 == L_F_OFD_SETLKW);
                    if (r == -EAGAIN && is_wait) {
                        trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                        if (ntf) return ntf;
                        if (proc_has_unmasked_pending(p)) r = -EINTR;
                    }
                    res = r; break;
                }
                case L_F_GETPIPE_SZ:
                case L_F_SETPIPE_SZ:
                    if (of->kind != OF_PIPE_R && of->kind != OF_PIPE_W && of->kind != OF_FIFO_R && of->kind != OF_FIFO_W) {
                        res = -EINVAL; break;
                    }
                    res = (int32_t)PIPE_BUF_SZ;
                    break;
                case L_F_GET_SEALS:
                    if (of->kind != OF_MEMFD) { res = -EINVAL; break; }
                    res = (int32_t)of->memfd_seals; break;
                case L_F_ADD_SEALS:
                    if (of->kind != OF_MEMFD) { res = -EINVAL; break; }
                    if ((of->memfd_seals & L_F_SEAL_SEAL) || (of->flags & L_O_ACCMODE) == L_O_RDONLY) { res = -EPERM; break; }
                    if (d3 & ~0x3FU) { res = -EINVAL; break; }
                    of->memfd_seals |= d3;
                    res = 0; break;
                default: res = -EINVAL; break;
            }
            break;
        }
        case SYS_FLOCK: {
            fd_table_t *ft = proc_fdtbl(p);
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!ft || !of) { res = -EBADF; break; }
            int of_idx = ft->fds[d1];
            if (!of->path[0]) { res = 0; break; }
            if (d2 & L_LOCK_UN) { flock_release_ofile(of_idx); res = 0; break; }
            int16_t lt = (d2 & L_LOCK_EX) ? L_F_WRLCK : L_F_RDLCK;
            file_lock_t req; k68_memset(&req, 0, sizeof(req));
            k68_strncpy(req.path, of->path, sizeof(req.path) - 1);
            req.pid = 0U; req.ofile_idx = (int16_t)of_idx; req.lock_type = lt; req.is_flock = true; req.start = 0; req.len = 0;
            bool conflict = false;
            for (int i = 0; i < MAX_FLOCKS; i++) {
                if (g_flocks[i].used && flocks_overlap(&g_flocks[i], &req)) { conflict = true; break; }
            }
            if (conflict) {
                if (!(d2 & L_LOCK_NB)) {
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                    if (proc_has_unmasked_pending(p)) { res = -EINTR; break; }
                }
                res = -EAGAIN; break;
            }
            flock_release_ofile(of_idx);
            for (int i = 0; i < MAX_FLOCKS; i++) {
                if (!g_flocks[i].used) { g_flocks[i] = req; g_flocks[i].used = true; res = 0; goto out_res; }
            }
            res = -ENFILE; break;
        }

        case SYS_IOCTL: {
            fd_table_t *ft = proc_fdtbl(p);
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!ft || !of) { res = -EBADF; break; }
            if (d2 == L_FIOCLEX)  { ft->fd_cloexec[d1] = 1; res = 0; break; }
            if (d2 == L_FIONCLEX) { ft->fd_cloexec[d1] = 0; res = 0; break; }
            if (d2 == L_FIONREAD && of->kind == OF_INOTIFY) {
                int ii = of->aux_idx;
                uint32_t cnt = (ii >= 0 && ii < MAX_INOTIFY_INST && g_inotify[ii].used) ? g_inotify[ii].ev_cnt : 0U;
                res = u_copy_to(p, d3, &cnt, 4); break;
            }
            if (d2 == L_FIONREAD && of->kind == OF_MQUEUE) {
                int mi = of->aux_idx;
                uint32_t cnt = (mi >= 0 && mi < MAX_POSIX_MQ && g_posix_mq[mi].used) ? g_posix_mq[mi].curmsgs : 0U;
                res = u_copy_to(p, d3, &cnt, 4); break;
            }
            if (d2 == L_FIONREAD && (of->kind == OF_PIPE_R || of->kind == OF_FIFO_R)) {
                uint32_t cnt = g_pipes[of->pipe_idx].count;
                res = u_copy_to(p, d3, &cnt, 4); break;
            }
            if (d2 == L_FIONREAD && of->kind == OF_UNIX_SOCK) {
                unix_sock_t *u = usock_get(of->sock_id);
                uint32_t cnt = u ? ((u->type != L_SOCK_STREAM) ? usock_dgram_peek_len(u) : u->rx_cnt) : 0;
                res = u_copy_to(p, d3, &cnt, 4); break;
            }
            if (d2 == L_FIONBIO && of->kind == OF_UNIX_SOCK) {
                unix_sock_t *u = usock_get(of->sock_id);
                uint32_t v = 0;
                if (u_copy_from(p, &v, d3, 4) != 0) { res = -EFAULT; break; }
                if (u) u->nonblock = (v != 0);
                if (v) of->flags |= L_O_NONBLOCK; else of->flags &= ~L_O_NONBLOCK;
                res = 0; break;
            }
            if (of->kind == OF_SOCKET && (d2 == L_FIONREAD || d2 == L_FIONBIO)) {
                uint32_t v = 0;
                if (d2 == L_FIONBIO && u_copy_from(p, &v, d3, 4) != 0) { res = -EFAULT; break; }
                int rc = bsd_ioctl_socket(of->sock_id, d2, &v);
                if (d2 == L_FIONREAD && rc == 0) res = u_copy_to(p, d3, &v, 4);
                else res = rc;
                break;
            }
            if (of->kind == OF_PTY_MASTER || of->kind == OF_PTY_SLAVE) {
                int pi = of->aux_idx;
                if (pi < 0 || pi >= MAX_PTYS || !g_ptys[pi].used) { res = -EIO; break; }
                pty_pair_t *pt = &g_ptys[pi];
                if (d2 == L_TIOCGPTN) {
                    if (of->kind != OF_PTY_MASTER) { res = -EINVAL; break; }
                    uint32_t idx = (uint32_t)pi;
                    res = u_copy_to(p, d3, &idx, 4);
                } else if (d2 == L_TIOCSPTLCK) {
                    if (of->kind != OF_PTY_MASTER) { res = -EINVAL; break; }
                    int32_t lk = 0;
                    if (u_copy_from(p, &lk, d3, 4) != 0) { res = -EFAULT; break; }
                    pt->locked = (lk != 0);
                    res = 0;
                } else if (d2 == L_TCGETS) {
                    uint8_t tio[36]; k68_memset(tio, 0, sizeof(tio));
                    wr_be32(tio + 0, pt->iflag); wr_be32(tio + 4, pt->oflag);
                    wr_be32(tio + 8, pt->cflag); wr_be32(tio + 12, pt->lflag);
                    k68_memcpy(tio + 17, pt->cc, 19);
                    res = u_copy_to(p, d3, tio, sizeof(tio));
                } else if (d2 == L_TCSETS || d2 == L_TCSETSW || d2 == L_TCSETSF) {
                    uint8_t tio[36];
                    if (u_copy_from(p, tio, d3, sizeof(tio)) != 0) { res = -EFAULT; break; }
                    pt->iflag = fs_rd32be(tio + 0); pt->oflag = fs_rd32be(tio + 4);
                    pt->cflag = fs_rd32be(tio + 8); pt->lflag = fs_rd32be(tio + 12);
                    k68_memcpy(pt->cc, tio + 17, 19);
                    if (d2 == L_TCSETSF) { pt->m2s_r = pt->m2s_w = pt->m2s_cnt = 0; }
                    res = 0;
                } else if (d2 == L_TIOCGWINSZ) {
                    uint16_t ws[4] = { pt->ws_row, pt->ws_col, pt->ws_xpx, pt->ws_ypx };
                    res = u_copy_to(p, d3, ws, sizeof(ws));
                } else if (d2 == L_TIOCSWINSZ) {
                    uint16_t ws[4];
                    if (u_copy_from(p, ws, d3, sizeof(ws)) != 0) { res = -EFAULT; break; }
                    pt->ws_row = ws[0]; pt->ws_col = ws[1]; pt->ws_xpx = ws[2]; pt->ws_ypx = ws[3];
                    res = 0;
                } else if (d2 == L_TIOCGPGRP) {
                    uint32_t pg = pt->pgrp ? pt->pgrp : p->pgid;
                    res = u_copy_to(p, d3, &pg, 4);
                } else if (d2 == L_TIOCSPGRP) {
                    uint32_t pg = 0;
                    if (u_copy_from(p, &pg, d3, 4) == 0) pt->pgrp = pg;
                    res = 0;
                } else if (d2 == L_FIONREAD) {
                    uint32_t cnt = (of->kind == OF_PTY_MASTER) ? pt->s2m_cnt : pt->m2s_cnt;
                    res = u_copy_to(p, d3, &cnt, 4);
                } else if (d2 == L_TCFLSH) {
                    if (d3 == 0 || d3 == 2) { pt->m2s_r = pt->m2s_w = pt->m2s_cnt = 0; }
                    if (d3 == 1 || d3 == 2) { pt->s2m_r = pt->s2m_w = pt->s2m_cnt = 0; }
                    res = 0;
                } else if (d2 == L_TIOCSCTTY) {
                    pt->pgrp = p->pgid; res = 0;
                } else if (d2 == L_TIOCGPTPEER) {
                    if (of->kind != OF_PTY_MASTER) { res = -EINVAL; break; }
                    if (pt->locked) { res = -EIO; break; }
                    fd_table_t *sft = proc_fdtbl(p);
                    if (!sft) { res = -EMFILE; break; }
                    int sfd = proc_alloc_fd(p, 0);
                    if (sfd < 0) { res = sfd; break; }
                    int so = ofile_alloc(OF_PTY_SLAVE);
                    if (so < 0) { res = -ENFILE; break; }
                    pt->slave_refs++;
                    g_ofiles[so].aux_idx = pi;
                    res = finish_open_fd(sft, sfd, so, d3);
                } else if (d2 == L_TIOCNOTTY || d2 == L_TCSBRK || d2 == L_TCSBRKP) {
                    res = 0;
                } else {
                    res = -ENOTTY;
                }
                break;
            }
            if (of->kind != OF_TTY) { res = -ENOTTY; break; }
            if (((d1 == 0 || of->aux_idx == 0) && kcon_input_active()) ||
                ((d1 == 1 || of->aux_idx == 1) && kcon_capture_active())) {
                res = -ENOTTY;
                break;
            }
            if (d2 == L_TCGETS) {
                uint8_t tio[36]; k68_memset(tio, 0, sizeof(tio));
                wr_be32(tio + 0,  g_tty_iflag);
                wr_be32(tio + 4,  g_tty_oflag);
                wr_be32(tio + 8,  g_tty_cflag);
                wr_be32(tio + 12, g_tty_lflag);
                tio[16] = 0;
                k68_memcpy(tio + 17, g_tty_cc, 19);
                res = u_copy_to(p, d3, tio, sizeof(tio));
            } else if (d2 == L_TCSETS || d2 == L_TCSETSW || d2 == L_TCSETSF) {
                uint8_t tio[36];
                if (u_copy_from(p, tio, d3, sizeof(tio)) != 0) { res = -EFAULT; break; }
                g_tty_iflag = fs_rd32be(tio + 0);
                g_tty_oflag = fs_rd32be(tio + 4);
                g_tty_cflag = fs_rd32be(tio + 8);
                g_tty_lflag = fs_rd32be(tio + 12);
                k68_memcpy(g_tty_cc, tio + 17, 19);
                if (d2 == L_TCSETSF) g_tty_lpos = g_tty_llen = 0;
                res = 0;
            } else if (d2 == L_FIONREAD) {
                uint32_t cnt = (g_tty_lpos < g_tty_llen) ? (g_tty_llen - g_tty_lpos) : (kcon_has_key() ? 1U : 0U);
                res = u_copy_to(p, d3, &cnt, 4);
            } else if (d2 == L_TIOCGWINSZ) {
                res = u_copy_to(p, d3, g_tty_ws, sizeof(g_tty_ws));
            } else if (d2 == L_TIOCSWINSZ) {
                uint16_t ws[4];
                if (u_copy_from(p, ws, d3, sizeof(ws)) != 0) { res = -EFAULT; break; }
                k68_memcpy(g_tty_ws, ws, sizeof(ws));
                res = 0;
            } else if (d2 == L_TIOCGPGRP) {
                res = u_copy_to(p, d3, &p->pgid, 4);
            } else if (d2 == L_TIOCSPGRP) {
                uint32_t pg = 0;
                if (u_copy_from(p, &pg, d3, 4) == 0) p->pgid = pg;
                res = 0;
            } else if (d2 == L_TCFLSH) {
                if (d3 == 0 || d3 == 2) g_tty_lpos = g_tty_llen = 0;
                res = 0;
            } else if (d2 == L_TIOCSCTTY || d2 == L_TIOCNOTTY || d2 == L_TCSBRK || d2 == L_TCSBRKP) {
                res = 0;
            } else {
                res = 0;
            }
            break;
        }

        case SYS_GETDENTS:   res = do_getdents(p, (int)d1, d2, d3, false); break;
        case SYS_GETDENTS64: res = do_getdents(p, (int)d1, d2, d3, true); break;

        case SYS_STAT: case SYS_LSTAT: {
            char path[256], px[512];
            if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
            fs_stat_t st; uint64_t rdev = 0;
            int src = stat_virtual_or_vfs_ex(p, px, nr == SYS_LSTAT, &st, &rdev);
            if (src != 0) { res = src; break; }
            uint8_t b[0x40]; fill_old_stat(b, &st, rdev);
            res = u_copy_to(p, d2, b, sizeof(b)); break;
        }
        case SYS_FSTAT: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            fs_stat_t st; uint64_t rdev = 0;
            int src = fstat_ofile(p, of, &st, &rdev);
            if (src != 0) { res = src; break; }
            uint8_t b[0x40]; fill_old_stat(b, &st, rdev);
            res = u_copy_to(p, d2, b, sizeof(b)); break;
        }
        case SYS_STAT64: case SYS_LSTAT64: {
            char path[256], px[512];
            if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
            fs_stat_t st; uint64_t rdev = 0;
            int src = stat_virtual_or_vfs_ex(p, px, nr == SYS_LSTAT64, &st, &rdev);
            if (src != 0) { res = src; break; }
            uint8_t b[0x5C]; fill_stat64(b, &st, rdev);
            res = u_copy_to(p, d2, b, sizeof(b)); break;
        }
        case SYS_FSTAT64: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            fs_stat_t st; uint64_t rdev = 0;
            int src = fstat_ofile(p, of, &st, &rdev);
            if (src != 0) { res = src; break; }
            uint8_t b[0x5C]; fill_stat64(b, &st, rdev);
            res = u_copy_to(p, d2, b, sizeof(b)); break;
        }
        case SYS_FSTATAT64: {
            char path[256], px[512];
            if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
            fs_stat_t st; uint64_t rdev = 0;
            if ((d4 & 0x1000U) && !path[0]) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                int src = fstat_ofile(p, of, &st, &rdev);
                if (src != 0) { res = src; break; }
            } else {
                resolve_proc_path(p, (int32_t)d1, path, px, sizeof(px));
                int src = stat_virtual_or_vfs_ex(p, px, (d4 & L_AT_SYMLINK_NOFOLLOW) != 0, &st, &rdev);
                if (src != 0) { res = src; break; }
            }
            uint8_t b[0x5C]; fill_stat64(b, &st, rdev);
            res = u_copy_to(p, d3, b, sizeof(b)); break;
        }
        case SYS_STATX: {
            char path[256], px[512];
            if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
            fs_stat_t st; uint64_t rdev = 0;
            if ((d3 & 0x1000U) && !path[0]) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                int src = fstat_ofile(p, of, &st, &rdev);
                if (src != 0) { res = src; break; }
            } else {
                resolve_proc_path(p, (int32_t)d1, path, px, sizeof(px));
                int src = stat_virtual_or_vfs_ex(p, px, (d3 & L_AT_SYMLINK_NOFOLLOW) != 0, &st, &rdev);
                if (src != 0) { res = src; break; }
            }
            uint8_t b[0x100]; fill_statx(b, &st, rdev);
            res = u_copy_to(p, d5, b, sizeof(b)); break;
        }
        case SYS_STATFS:
        case SYS_STATFS64: {
            char path[256], px[512];
            if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
            fs_stat_t st; uint64_t rdev = 0;
            if (k68_strcmp(px, "/") != 0 && k68_strcmp(px, "/ram") != 0 && k68_strcmp(px, "/dev/shm") != 0) {
                int src = stat_virtual_or_vfs_ex(p, px, false, &st, &rdev);
                if (src != 0) { res = src; break; }
            }
            if (nr == SYS_STATFS) {
                uint8_t b[64]; fill_statfs32(b, px);
                res = u_copy_to(p, d2, b, 64);
            } else {
                uint8_t b[0x54]; fill_statfs64(b, px);
                res = u_copy_to(p, d3, b, d2 < sizeof(b) ? d2 : sizeof(b));
            }
            break;
        }
        case SYS_FSTATFS:
        case SYS_FSTATFS64: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            const char *sp = of->path[0] ? of->path : "/";
            if (nr == SYS_FSTATFS) {
                uint8_t b[64]; fill_statfs32(b, sp);
                res = u_copy_to(p, d2, b, 64);
            } else {
                uint8_t b[0x54]; fill_statfs64(b, sp);
                res = u_copy_to(p, d3, b, d2 < sizeof(b) ? d2 : sizeof(b));
            }
            break;
        }

        case SYS_ACCESS:
        case SYS_FACCESSAT:
        case SYS_FACCESSAT2: {
            char path[256], px[512];
            uint32_t puva = (nr == SYS_ACCESS) ? d1 : d2;
            uint32_t mode = (nr == SYS_ACCESS) ? d2 : d3;
            uint32_t aflags = (nr == SYS_FACCESSAT2) ? d4 : 0;
            int dfd = (nr == SYS_ACCESS) ? L_AT_FDCWD : (int32_t)d1;
            if (mode & ~7U) { res = -EINVAL; break; }
            if (aflags & ~(L_AT_EACCESS | L_AT_SYMLINK_NOFOLLOW)) { res = -EINVAL; break; }
            if (u_copy_str(p, path, puva, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, dfd, path, px, sizeof(px));
            fs_stat_t st; uint64_t rdev = 0;
            int src = stat_virtual_or_vfs_ex(p, px, (aflags & L_AT_SYMLINK_NOFOLLOW) != 0, &st, &rdev);
            if (src != 0) { res = src; break; }
            if ((mode & 1U /* X_OK */) && !(st.mode & FS_MODE_IFDIR) && !(st.mode & 0111U) && p->euid != 0) {
                res = -EACCES; break;
            }
            if ((mode & 2U /* W_OK */) && !(st.mode & 0222U) && p->euid != 0) { res = -EACCES; break; }
            if ((mode & 4U /* R_OK */) && !(st.mode & 0444U) && p->euid != 0) { res = -EACCES; break; }
            res = 0; break;
        }

        case SYS_CHDIR: {
            char path[256], px[512];
            if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
            fs_stat_t st;
            int src = vfs_stat_posix(px, &st, true);
            if (src != 0) { res = src; break; }
            if (!(st.mode & FS_MODE_IFDIR)) { res = -ENOTDIR; break; }
            k68_strncpy(p->cwd, px, sizeof(p->cwd) - 1);
            res = 0; break;
        }
        case SYS_FCHDIR: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_DIR) { res = -ENOTDIR; break; }
            k68_strncpy(p->cwd, of->path, sizeof(p->cwd) - 1);
            res = 0; break;
        }
        case SYS_GETCWD: {
            const char *cwd = p->cwd;
            if (p->root_dir[0]) {
                size_t rl = k68_strlen(p->root_dir);
                if (k68_strcmp(cwd, p->root_dir) == 0) cwd = "/";
                else if (k68_strncmp(cwd, p->root_dir, rl) == 0 && cwd[rl] == '/') cwd += rl;
            }
            size_t cl = k68_strlen(cwd) + 1U;
            if (d2 < cl) { res = -ERANGE; break; }
            if (u_copy_to(p, d1, cwd, cl) != 0) { res = -EFAULT; break; }
            res = (int32_t)cl; break;
        }

        case SYS_MKDIR:
        case SYS_MKDIRAT: {
            char path[256], px[512];
            int dfd = (nr == SYS_MKDIR) ? L_AT_FDCWD : (int32_t)d1;
            uint32_t puva = (nr == SYS_MKDIR) ? d1 : d2;
            uint32_t mode = (nr == SYS_MKDIR) ? d2 : d3;
            if (u_copy_str(p, path, puva, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, dfd, path, px, sizeof(px));
            int mrc = vfs_mkdir(px);
            if (mrc != 0) { res = (mrc < 0) ? mrc : -EEXIST; break; }
            if (mode & 07777U) vfs_chmod(px, (mode & ~p->umask_val) & 07777U);
            inotify_emit(px, L_IN_CREATE, 0U, true);
            res = 0; break;
        }
        case SYS_UNLINK:
        case SYS_RMDIR:
        case SYS_UNLINKAT: {
            char path[256], px[512];
            int dfd = (nr == SYS_UNLINKAT) ? (int32_t)d1 : L_AT_FDCWD;
            uint32_t puva = (nr == SYS_UNLINKAT) ? d2 : d1;
            bool is_dir = (nr == SYS_RMDIR) || (nr == SYS_UNLINKAT && (d3 & L_AT_REMOVEDIR));
            if (u_copy_str(p, path, puva, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, dfd, path, px, sizeof(px));
            if (!is_dir) {
                int fidx = fifo_find_by_path(px);
                if (fidx >= 0) {
                    int pidx = g_named_fifos[fidx].pipe_idx;
                    g_named_fifos[fidx].used = false;
                    if (pidx >= 0 && g_pipes[pidx].readers == 0 && g_pipes[pidx].writers == 0) {
                        if (g_pipes[pidx].buf) k68_free(g_pipes[pidx].buf);
                        k68_memset(&g_pipes[pidx], 0, sizeof(pipe_t));
                    }
                    vfs_unlink(px);
                    res = 0; break;
                }
                int uid = usock_find_by_path(px);
                if (uid >= 0) { g_unix_socks[uid].path[0] = '\0'; vfs_unlink(px); res = 0; break; }
                detach_open_files_for_path(px);
            }
            res = is_dir ? vfs_rmdir(px) : vfs_unlink(px);
            if (res == 0) {
                xattr_cleanup_path(px);
                inotify_emit(px, L_IN_DELETE, 0U, is_dir);
                inotify_emit(px, L_IN_DELETE_SELF, 0U, is_dir);
            }
            break;
        }
        case SYS_RENAME:
        case SYS_RENAMEAT:
        case SYS_RENAMEAT2: {
            char op[256], np[256], opx[512], npx[512];
            int od = (nr == SYS_RENAME) ? L_AT_FDCWD : (int32_t)d1;
            uint32_t ou = (nr == SYS_RENAME) ? d1 : d2;
            int nd = (nr == SYS_RENAME) ? L_AT_FDCWD : (int32_t)d3;
            uint32_t nu = (nr == SYS_RENAME) ? d2 : d4;
            uint32_t rflags = (nr == SYS_RENAMEAT2) ? d5 : 0;
            if (u_copy_str(p, op, ou, sizeof(op)) < 0 || u_copy_str(p, np, nu, sizeof(np)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, od, op, opx, sizeof(opx));
            resolve_proc_path(p, nd, np, npx, sizeof(npx));
            res = vfs_rename_posix(opx, npx, rflags);
            if (res == 0) {
                fs_stat_t rst; bool rdir = (vfs_stat_posix(npx, &rst, false) == 0 && (rst.mode & FS_MODE_IFDIR));
                uint32_t ck = g_inotify_cookie++;
                xattr_rename_path(opx, npx);
                inotify_emit(opx, L_IN_MOVED_FROM, ck, rdir);
                inotify_emit(npx, L_IN_MOVED_TO, ck, rdir);
                inotify_emit(opx, L_IN_MOVE_SELF, 0U, rdir);
            }
            break;
        }
        case SYS_SYMLINK:
        case SYS_SYMLINKAT: {
            char tgt[256], lp[256], lpx[512];
            int lfd = (nr == SYS_SYMLINK) ? L_AT_FDCWD : (int32_t)d2;
            uint32_t lu = (nr == SYS_SYMLINK) ? d2 : d3;
            if (u_copy_str(p, tgt, d1, sizeof(tgt)) < 0 || u_copy_str(p, lp, lu, sizeof(lp)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, lfd, lp, lpx, sizeof(lpx));
            res = vfs_symlink(tgt, lpx);
            break;
        }
        case SYS_READLINK:
        case SYS_READLINKAT: {
            char path[256], px[512], out[256];
            int dfd = (nr == SYS_READLINK) ? L_AT_FDCWD : (int32_t)d1;
            uint32_t pu = (nr == SYS_READLINK) ? d1 : d2;
            uint32_t bu = (nr == SYS_READLINK) ? d2 : d3;
            uint32_t bs = (nr == SYS_READLINK) ? d3 : d4;
            if (u_copy_str(p, path, pu, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, dfd, path, px, sizeof(px));
            const char *vtarget = NULL;
            const char *sub = NULL;
            proc_t *ptgt = NULL;
            if (match_proc_self_prefix(p, px, &sub)) {
                ptgt = p;
            } else if (k68_strncmp(px, "/proc/", 6) == 0 && px[6] >= '0' && px[6] <= '9') {
                uint32_t tpid = 0; const char *q = px + 6;
                while (*q >= '0' && *q <= '9') { tpid = tpid * 10U + (uint32_t)(*q - '0'); q++; }
                if (*q == '/') {
                    for (int i = 0; i < MAX_PROCS; i++) {
                        if (g_procs[i].state != PROC_FREE && g_procs[i].tgid == tpid) { ptgt = &g_procs[i]; sub = q + 1; break; }
                    }
                }
            }
            if (ptgt && sub) {
                if (k68_strcmp(sub, "exe") == 0) vtarget = ptgt->exe_path;
                else if (k68_strcmp(sub, "cwd") == 0) vtarget = ptgt->cwd;
                else if (k68_strncmp(sub, "fd/", 3) == 0) {
                    int fdn = parse_fd_num(sub + 3);
                    ofile_t *fof = (fdn >= 0) ? proc_get_of(ptgt, fdn) : NULL;
                    if (!fof) { res = -ENOENT; break; }
                    switch (fof->kind) {
                        case OF_TTY: vtarget = "/dev/tty"; break;
                        case OF_PTY_MASTER: vtarget = "/dev/ptmx"; break;
                        case OF_PTY_SLAVE: k68_snprintf(out, sizeof(out), "/dev/pts/%d", fof->aux_idx >= 0 ? fof->aux_idx : 0); vtarget = out; break;
                        case OF_DEV_NULL: vtarget = "/dev/null"; break;
                        case OF_DEV_ZERO: vtarget = "/dev/zero"; break;
                        case OF_DEV_FULL: vtarget = "/dev/full"; break;
                        case OF_DEV_URANDOM: vtarget = "/dev/urandom"; break;
                        case OF_PIPE_R: case OF_PIPE_W: case OF_FIFO_R: case OF_FIFO_W:
                            k68_snprintf(out, sizeof(out), "pipe:[%d]", fof->pipe_idx); vtarget = out; break;
                        case OF_SOCKET: case OF_UNIX_SOCK:
                            k68_snprintf(out, sizeof(out), "socket:[%d]", fof->sock_id); vtarget = out; break;
                        case OF_EPOLL: vtarget = "anon_inode:[eventpoll]"; break;
                        case OF_EVENTFD: vtarget = "anon_inode:[eventfd]"; break;
                        case OF_TIMERFD: vtarget = "anon_inode:[timerfd]"; break;
                        case OF_SIGNALFD: vtarget = "anon_inode:[signalfd]"; break;
                        case OF_INOTIFY: vtarget = "anon_inode:inotify"; break;
                        case OF_MQUEUE:
                            if (fof->aux_idx >= 0 && fof->aux_idx < MAX_POSIX_MQ)
                                k68_snprintf(out, sizeof(out), "/%s", g_posix_mq[fof->aux_idx].name);
                            else k68_strcpy(out, "/mqueue");
                            vtarget = out; break;
                        case OF_PIDFD: vtarget = "anon_inode:[pidfd]"; break;
                        default: vtarget = fof->path[0] ? fof->path : "/memfd"; break;
                    }
                }
            }
            if (!vtarget) {
                if (k68_strcmp(px, "/dev/stdin") == 0) vtarget = "/proc/self/fd/0";
                else if (k68_strcmp(px, "/dev/stdout") == 0) vtarget = "/proc/self/fd/1";
                else if (k68_strcmp(px, "/dev/stderr") == 0) vtarget = "/proc/self/fd/2";
                else if (k68_strcmp(px, "/dev/fd") == 0) vtarget = "/proc/self/fd";
                else if (k68_strcmp(px, "/proc/self") == 0) { k68_snprintf(out, sizeof(out), "%u", p->tgid); vtarget = out; }
            }
            if (vtarget) {
                uint32_t n = (uint32_t)k68_strlen(vtarget);
                if (n > bs) n = bs;
                res = (u_copy_to(p, bu, vtarget, n) == 0) ? (int32_t)n : -EFAULT;
                break;
            }
            int rl = vfs_readlink(px, out, sizeof(out));
            if (rl < 0) { res = rl; break; }
            if ((uint32_t)rl > bs) rl = (int)bs;
            res = (u_copy_to(p, bu, out, (size_t)rl) == 0) ? rl : -EFAULT;
            break;
        }
        case SYS_LINK:
        case SYS_LINKAT: {
            char op[256], np[256], opx[512], npx[512];
            int od = (nr == SYS_LINK) ? L_AT_FDCWD : (int32_t)d1;
            uint32_t ou = (nr == SYS_LINK) ? d1 : d2;
            int nd = (nr == SYS_LINK) ? L_AT_FDCWD : (int32_t)d3;
            uint32_t nu = (nr == SYS_LINK) ? d2 : d4;
            if (u_copy_str(p, op, ou, sizeof(op)) < 0 || u_copy_str(p, np, nu, sizeof(np)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, od, op, opx, sizeof(opx));
            resolve_proc_path(p, nd, np, npx, sizeof(npx));
            fs_stat_t ost, nst;
            int src = vfs_stat_posix(opx, &ost, true);
            if (src != 0) { res = src; break; }
            if (ost.mode & FS_MODE_IFDIR) { res = -EPERM; break; }
            if (vfs_stat_posix(npx, &nst, false) == 0) { res = -EEXIST; break; }
            uint32_t sz = (uint32_t)ost.size;
            uint8_t *buf = sz ? (uint8_t *)k68_malloc(sz) : NULL;
            if (sz && !buf) { res = -ENOMEM; break; }
            uint32_t rd = 0;
            if (sz) vfs_read_at(opx, 0, buf, sz, &rd);
            int wrc = vfs_write_all(npx, buf ? (const void *)buf : "", rd);
            if (buf) k68_free(buf);
            if (wrc == 0) vfs_chmod(npx, ost.mode & 07777U);
            res = wrc; break;
        }
        case SYS_CHMOD:
        case SYS_FCHMODAT:
        case SYS_FCHMODAT2: {
            char path[256], px[512];
            int dfd = (nr == SYS_CHMOD) ? L_AT_FDCWD : (int32_t)d1;
            uint32_t pu = (nr == SYS_CHMOD) ? d1 : d2;
            uint32_t mode = (nr == SYS_CHMOD) ? d2 : d3;
            uint32_t cflags = (nr == SYS_FCHMODAT2) ? d4 : 0;
            if (cflags & ~L_AT_SYMLINK_NOFOLLOW) { res = -EINVAL; break; }
            if (u_copy_str(p, path, pu, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, dfd, path, px, sizeof(px));
            if (cflags & L_AT_SYMLINK_NOFOLLOW) {
                fs_stat_t st; uint64_t rdev = 0;
                int src = stat_virtual_or_vfs_ex(p, px, true, &st, &rdev);
                if (src != 0) { res = src; break; }
                if ((st.mode & 0170000U) == FS_MODE_IFLNK) { res = -EOPNOTSUPP; break; }
            }
            res = vfs_chmod(px, mode);
            if (res == 0) inotify_emit(px, L_IN_ATTRIB, 0U, false);
            break;
        }
        case SYS_FCHMOD: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            res = (of->kind == OF_FILE && !of->detached) || of->kind == OF_DIR ? vfs_chmod(of->path, d2) : 0;
            if (res == 0 && of->path[0]) inotify_emit(of->path, L_IN_ATTRIB, 0U, of->kind == OF_DIR);
            break;
        }
        case SYS_CHOWN: case SYS_LCHOWN:
        case SYS_CHOWN32: case SYS_LCHOWN32: case SYS_FCHOWNAT: {
            char path[256], px[512];
            bool is16 = (nr == SYS_CHOWN || nr == SYS_LCHOWN);
            int dfd = (nr == SYS_FCHOWNAT) ? (int32_t)d1 : L_AT_FDCWD;
            uint32_t pu = (nr == SYS_FCHOWNAT) ? d2 : d1;
            uint32_t uid = (nr == SYS_FCHOWNAT) ? d3 : d2;
            uint32_t gid = (nr == SYS_FCHOWNAT) ? d4 : d3;
            if (is16) {
                if (uid == 0xFFFFU) uid = (uint32_t)-1;
                if (gid == 0xFFFFU) gid = (uint32_t)-1;
            }
            if (u_copy_str(p, path, pu, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, dfd, path, px, sizeof(px));
            res = vfs_set_owner(px, uid, gid);
            if (res == 0) inotify_emit(px, L_IN_ATTRIB, 0U, false);
            break;
        }
        case SYS_FCHOWN:
        case SYS_FCHOWN32: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            uint32_t uid = (nr == SYS_FCHOWN && d2 == 0xFFFFU) ? (uint32_t)-1 : d2;
            uint32_t gid = (nr == SYS_FCHOWN && d3 == 0xFFFFU) ? (uint32_t)-1 : d3;
            res = (of->path[0] && !of->detached) ? vfs_set_owner(of->path, uid, gid) : 0;
            if (res == 0 && of->path[0]) inotify_emit(of->path, L_IN_ATTRIB, 0U, of->kind == OF_DIR);
            break;
        }
        case SYS_UTIME:
        case SYS_UTIMES:
        case SYS_FUTIMESAT:
        case SYS_UTIMENSAT:
        case SYS_UTIMENSAT64: {
            char path[256], px[512];
            px[0] = '\0';
            uint64_t mt = (uint64_t)k68_rtc_now_sec();
            bool skip = false;
            if (nr == SYS_UTIMENSAT || nr == SYS_UTIMENSAT64) {
                if (d2 == 0) {
                    ofile_t *of = proc_get_of(p, (int)d1);
                    if (!of) { res = -EBADF; break; }
                    k68_strncpy(px, of->path, sizeof(px) - 1);
                } else {
                    if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
                    resolve_proc_path(p, (int32_t)d1, path, px, sizeof(px));
                }
                if (d3) {
                    uint64_t s = 0, ns = 0;
                    if (nr == SYS_UTIMENSAT64) {
                        uint8_t b[32];
                        if (u_copy_from(p, b, d3, 32) != 0) { res = -EFAULT; break; }
                        s = fs_rd64be(b + 16); ns = fs_rd64be(b + 24);
                    } else {
                        uint8_t b[16];
                        if (u_copy_from(p, b, d3, 16) != 0) { res = -EFAULT; break; }
                        s = fs_rd32be(b + 8); ns = fs_rd32be(b + 12);
                    }
                    if (ns == 0x3ffffffeULL) skip = true;
                    else if (ns != 0x3fffffffULL) mt = s;
                }
            } else if (nr == SYS_UTIME) {
                if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
                resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
                if (d2) { uint32_t ut[2]; if (u_copy_from(p, ut, d2, 8) != 0) { res = -EFAULT; break; } mt = ut[1]; }
            } else {
                int dfd = (nr == SYS_FUTIMESAT) ? (int32_t)d1 : L_AT_FDCWD;
                uint32_t pu = (nr == SYS_FUTIMESAT) ? d2 : d1;
                uint32_t tvu = (nr == SYS_FUTIMESAT) ? d3 : d2;
                if (u_copy_str(p, path, pu, sizeof(path)) < 0) { res = -EFAULT; break; }
                resolve_proc_path(p, dfd, path, px, sizeof(px));
                if (tvu) { uint32_t tv[4]; if (u_copy_from(p, tv, tvu, 16) != 0) { res = -EFAULT; break; } mt = tv[2]; }
            }
            res = (!skip && px[0]) ? vfs_set_mtime(px, mt) : 0;
            if (res == 0 && !skip && px[0]) inotify_emit(px, L_IN_ATTRIB, 0U, false);
            break;
        }
        case SYS_SYNC: res = vfs_sync_all(); break;
        case SYS_FSYNC:
        case SYS_FDATASYNC:
        case SYS_SYNCFS: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            res = vfs_sync_all(); break;
        }
        case SYS_FALLOCATE: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || (of->kind != OF_FILE && of->kind != OF_MEMFD)) { res = -EBADF; break; }
            uint64_t end = (((uint64_t)d3 << 32) | d4) + (((uint64_t)d5 << 32) | a0);
            fs_stat_t st;
            if (fstat_ofile(p, of, &st, NULL) == 0 && end > st.size) {
                if (of->kind == OF_MEMFD || of->detached) {
                    char *nb = (char *)k68_zalloc((size_t)end);
                    if (!nb) { res = -ENOMEM; break; }
                    if (of->vdata && of->vlen) k68_memcpy(nb, of->vdata, of->vlen);
                    if (of->vdata) k68_free(of->vdata);
                    of->vdata = nb; of->vlen = of->vcap = (uint32_t)end;
                } else {
                    res = vfs_truncate(of->path, end); break;
                }
            }
            res = 0; break;
        }
        case SYS_TRUNCATE:
        case SYS_TRUNCATE64: {
            char path[256], px[512];
            if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
            uint64_t sz = (nr == SYS_TRUNCATE64) ? (((uint64_t)d2 << 32) | d3) : d2;
            res = vfs_truncate(px, sz); break;
        }
        case SYS_FTRUNCATE:
        case SYS_FTRUNCATE64: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || (of->kind != OF_FILE && of->kind != OF_MEMFD)) { res = -EBADF; break; }
            if ((of->flags & L_O_ACCMODE) == L_O_RDONLY) { res = -EINVAL; break; }
            uint64_t sz = (nr == SYS_FTRUNCATE64) ? (((uint64_t)d2 << 32) | d3) : d2;
            if (of->kind == OF_MEMFD || of->detached) {
                if (of->kind == OF_MEMFD) {
                    if (of->memfd_seals & (L_F_SEAL_WRITE | L_F_SEAL_FUTURE_WRITE)) { res = -EPERM; break; }
                    if ((of->memfd_seals & L_F_SEAL_GROW) && sz > of->vlen) { res = -EPERM; break; }
                    if ((of->memfd_seals & L_F_SEAL_SHRINK) && sz < of->vlen) { res = -EPERM; break; }
                }
                if (sz > 16U * 1024U * 1024U) { res = -ENOSPC; break; }
                if (sz > of->vcap) {
                    char *nb = (char *)k68_zalloc((size_t)sz);
                    if (!nb) { res = -ENOMEM; break; }
                    if (of->vdata && of->vlen) k68_memcpy(nb, of->vdata, of->vlen);
                    if (of->vdata) k68_free(of->vdata);
                    of->vdata = nb; of->vcap = (uint32_t)sz;
                } else if (sz > of->vlen && of->vdata) {
                    k68_memset(of->vdata + of->vlen, 0, (size_t)(sz - of->vlen));
                }
                of->vlen = (uint32_t)sz;
                res = 0; break;
            }
            res = vfs_truncate(of->path, sz); break;
        }

        case SYS_TIME: {
            uint32_t ep = posix_rt_now_sec();
            if (d1) u_copy_to(p, d1, &ep, 4);
            res = (int32_t)ep; break;
        }
        case SYS_STIME: {
            uint32_t ts = 0;
            if (!d1 || u_copy_from(p, &ts, d1, 4) != 0) { res = -EFAULT; break; }
            g_rt_offset_sec = (int64_t)ts - (int64_t)k68_rtc_now_sec();
            res = 0; break;
        }
        case SYS_GETTIMEOFDAY: {
            uint64_t ms = k68_now_ms();
            uint32_t tv[2] = { posix_rt_now_sec(), (uint32_t)((ms % 1000ULL) * 1000ULL) };
            if (d1) u_copy_to(p, d1, tv, 8);
            res = 0; break;
        }
        case SYS_SETTIMEOFDAY: {
            if (d1) {
                uint32_t tv[2];
                if (u_copy_from(p, tv, d1, 8) != 0) { res = -EFAULT; break; }
                if (tv[1] >= 1000000U) { res = -EINVAL; break; }
                g_rt_offset_sec = (int64_t)tv[0] - (int64_t)k68_rtc_now_sec();
            }
            res = 0; break;
        }
        case SYS_CLOCK_GETTIME:
        case SYS_CLOCK_GETTIME64: {
            uint64_t sec, nsec;
            uint64_t ms = k68_now_ms();
            if (d1 == 1 || d1 == 4 || d1 == 6 || d1 == 7) {
                sec = ms / 1000ULL;
                nsec = (ms % 1000ULL) * 1000000ULL;
            } else {
                sec = (uint64_t)posix_rt_now_sec();
                nsec = (ms % 1000ULL) * 1000000ULL;
            }
            write_timespec_uva(p, d2, nr == SYS_CLOCK_GETTIME64, sec, nsec);
            res = 0; break;
        }
        case SYS_CLOCK_GETRES:
        case SYS_CLOCK_GETRES64:
            if (d2) write_timespec_uva(p, d2, nr == SYS_CLOCK_GETRES64, 0, 1000000ULL);
            res = 0; break;
        case SYS_CLOCK_SETTIME:
        case SYS_CLOCK_SETTIME64: {
            if (d1 != 0U) { res = -EINVAL; break; }
            uint64_t s = 0, ns = 0;
            int prc = parse_timespec_uva(p, d2, nr == SYS_CLOCK_SETTIME64, &s, &ns);
            if (prc != 0) { res = prc; break; }
            g_rt_offset_sec = (int64_t)s - (int64_t)k68_rtc_now_sec();
            res = 0; break;
        }

        case SYS_NANOSLEEP:
        case SYS_CLOCK_NANOSLEEP:
        case SYS_CLOCK_NSLEEP64: {
            bool is64 = (nr == SYS_CLOCK_NSLEEP64);
            uint32_t clk     = (nr == SYS_NANOSLEEP) ? 1U : d1;
            uint32_t req_uva = (nr == SYS_NANOSLEEP) ? d1 : d3;
            uint32_t rem_uva = (nr == SYS_NANOSLEEP) ? d2 : d4;
            uint32_t cflags  = (nr == SYS_NANOSLEEP) ? 0 : d2;
            if (nr != SYS_NANOSLEEP && (clk == 3U || clk > 7U)) { res = -EINVAL; break; }
            uint64_t s = 0, ns = 0;
            int prc = parse_timespec_uva(p, req_uva, is64, &s, &ns);
            if (prc != 0) { res = prc; break; }
            uint64_t now = k68_now_ms();
            uint64_t target_ms = ts_to_ms_ceil(s, ns);
            uint64_t deadline = (cflags & 1U /* TIMER_ABSTIME */)
                ? abs_ms_to_mono_deadline(clk, target_ms, now)
                : (now + target_ms);
            if (deadline <= now) { res = 0; break; }
            for (;;) {
                int other = pick_runnable_other(ci);
                if (other >= 0) {
                    p->wait_kind = WAIT_SLEEP;
                    p->sleep_until_ms = deadline;
                    p->state = PROC_SLEEPING;
                    p->tf.d[0] = 0;
                    switch_to_proc(other);
                    return deliver_pending_signals(other);
                }
                bool got_sig = single_proc_sleep_until(p, deadline);
                if (got_sig) {
                    uint64_t cur = k68_now_ms();
                    if (!(cflags & 1U) && rem_uva && cur < deadline) {
                        uint64_t left = deadline - cur;
                        write_timespec_uva(p, rem_uva, is64, left / 1000ULL, (left % 1000ULL) * 1000000ULL);
                    }
                    res = -EINTR;
                    break;
                }
                if (k68_now_ms() >= deadline) {
                    res = 0;
                    break;
                }
            }
            break;
        }
        case SYS_TIMER_CREATE: {
            if (d1 > 7U) { res = -EINVAL; break; }
            if (!d3) { res = -EFAULT; break; }
            int slot = -1;
            for (int i = 0; i < MAX_PTIMERS; i++) if (!g_ptimers[i].used) { slot = i; break; }
            if (slot < 0) { res = -EAGAIN; break; }
            posix_timer_t *pt = &g_ptimers[slot];
            k68_memset(pt, 0, sizeof(*pt));
            pt->owner_tgid = p->tgid;
            pt->target_tid = p->pid;
            pt->clockid = d1;
            pt->sigev_notify = L_SIGEV_SIGNAL;
            pt->signo = 14; /* SIGALRM */
            pt->sigev_val = (uint32_t)(slot + 1);
            if (d2) {
                uint8_t sev[16];
                if (u_copy_from(p, sev, d2, sizeof(sev)) != 0) { res = -EFAULT; break; }
                pt->sigev_val = fs_rd32be(sev + 0);
                pt->signo = (int32_t)fs_rd32be(sev + 4);
                pt->sigev_notify = (int32_t)fs_rd32be(sev + 8);
                if (pt->sigev_notify == L_SIGEV_THREAD_ID) pt->target_tid = fs_rd32be(sev + 12);
                else if (pt->sigev_notify != L_SIGEV_SIGNAL && pt->sigev_notify != L_SIGEV_NONE) { res = -EINVAL; break; }
                if (pt->sigev_notify != L_SIGEV_NONE && (pt->signo < 1 || pt->signo > 64)) { res = -EINVAL; break; }
            }
            int32_t tid = slot + 1;
            if (u_copy_to(p, d3, &tid, 4) != 0) { res = -EFAULT; break; }
            pt->used = true;
            res = 0; break;
        }
        case SYS_TIMER_SETTIME:
        case SYS_TIMER_SETTIME64:
        case SYS_TIMER_GETTIME:
        case SYS_TIMER_GETTIME64: {
            bool is64 = (nr == SYS_TIMER_SETTIME64 || nr == SYS_TIMER_GETTIME64);
            int slot = (int32_t)d1 - 1;
            if (slot < 0 || slot >= MAX_PTIMERS || !g_ptimers[slot].used || g_ptimers[slot].owner_tgid != p->tgid) {
                res = -EINVAL; break;
            }
            posix_timer_t *pt = &g_ptimers[slot];
            uint64_t now = k68_now_ms();
            uint32_t old_uva = (nr == SYS_TIMER_GETTIME || nr == SYS_TIMER_GETTIME64) ? d2 : d4;
            if (old_uva) {
                uint64_t rem = (pt->next_ms > now) ? (pt->next_ms - now) : 0ULL;
                write_timespec_uva(p, old_uva, is64, pt->int_ms / 1000ULL, (pt->int_ms % 1000ULL) * 1000000ULL);
                write_timespec_uva(p, old_uva + (is64 ? 16U : 8U), is64, rem / 1000ULL, (rem % 1000ULL) * 1000000ULL);
            }
            if (nr == SYS_TIMER_SETTIME || nr == SYS_TIMER_SETTIME64) {
                uint64_t isec = 0, insec = 0, vsec = 0, vnsec = 0;
                if (parse_timespec_uva(p, d3, is64, &isec, &insec) != 0 ||
                    parse_timespec_uva(p, d3 + (is64 ? 16U : 8U), is64, &vsec, &vnsec) != 0) { res = -EINVAL; break; }
                uint64_t iv = ts_to_ms_ceil(isec, insec), val = ts_to_ms_ceil(vsec, vnsec);
                pt->int_ms = iv;
                pt->overrun = 0;
                if (val == 0) pt->next_ms = 0;
                else if (d2 & 1U /* TIMER_ABSTIME */) pt->next_ms = abs_ms_to_mono_deadline(pt->clockid, val, now);
                else pt->next_ms = now + val;
            }
            res = 0; break;
        }
        case SYS_TIMER_GETOVERRUN: {
            int slot = (int32_t)d1 - 1;
            if (slot < 0 || slot >= MAX_PTIMERS || !g_ptimers[slot].used || g_ptimers[slot].owner_tgid != p->tgid) {
                res = -EINVAL; break;
            }
            res = g_ptimers[slot].overrun; break;
        }
        case SYS_TIMER_DELETE: {
            int slot = (int32_t)d1 - 1;
            if (slot < 0 || slot >= MAX_PTIMERS || !g_ptimers[slot].used || g_ptimers[slot].owner_tgid != p->tgid) {
                res = -EINVAL; break;
            }
            g_ptimers[slot].used = false;
            res = 0; break;
        }
        case SYS_ALARM: {
            uint64_t now = k68_now_ms();
            uint32_t prev = (p->itimer_real_next_ms > now) ? (uint32_t)((p->itimer_real_next_ms - now + 999ULL) / 1000ULL) : 0U;
            p->itimer_real_int_ms = 0;
            p->itimer_real_next_ms = d1 ? (now + (uint64_t)d1 * 1000ULL) : 0ULL;
            res = (int32_t)prev; break;
        }
        case SYS_SETITIMER: {
            uint64_t now = k68_now_ms();
            if (d1 != 0 /* ITIMER_REAL */) { res = 0; break; }
            if (d3) {
                uint32_t oldv[4];
                oldv[0] = (uint32_t)(p->itimer_real_int_ms / 1000ULL);
                oldv[1] = (uint32_t)((p->itimer_real_int_ms % 1000ULL) * 1000ULL);
                uint64_t rem = (p->itimer_real_next_ms > now) ? (p->itimer_real_next_ms - now) : 0ULL;
                oldv[2] = (uint32_t)(rem / 1000ULL);
                oldv[3] = (uint32_t)((rem % 1000ULL) * 1000ULL);
                u_copy_to(p, d3, oldv, 16);
            }
            if (d2) {
                uint32_t nv[4];
                if (u_copy_from(p, nv, d2, 16) != 0) { res = -EFAULT; break; }
                uint64_t iv = (uint64_t)nv[0] * 1000ULL + ((uint64_t)nv[1] + 999ULL) / 1000ULL;
                uint64_t val = (uint64_t)nv[2] * 1000ULL + ((uint64_t)nv[3] + 999ULL) / 1000ULL;
                p->itimer_real_int_ms = iv;
                p->itimer_real_next_ms = val ? (now + val) : 0ULL;
            }
            res = 0; break;
        }
        case SYS_GETITIMER: {
            uint64_t now = k68_now_ms();
            if (d2) {
                uint32_t oldv[4] = {0,0,0,0};
                if (d1 == 0) {
                    oldv[0] = (uint32_t)(p->itimer_real_int_ms / 1000ULL);
                    oldv[1] = (uint32_t)((p->itimer_real_int_ms % 1000ULL) * 1000ULL);
                    uint64_t rem = (p->itimer_real_next_ms > now) ? (p->itimer_real_next_ms - now) : 0ULL;
                    oldv[2] = (uint32_t)(rem / 1000ULL);
                    oldv[3] = (uint32_t)((rem % 1000ULL) * 1000ULL);
                }
                u_copy_to(p, d2, oldv, 16);
            }
            res = 0; break;
        }
        case SYS_PAUSE: {
            if (proc_has_unmasked_pending(p)) { res = -EINTR; break; }
            int other = pick_runnable_other(ci);
            if (other >= 0) {
                p->wait_kind = WAIT_SIG;
                p->sleep_until_ms = 0;
                p->state = PROC_SLEEPING;
                p->tf.d[0] = (uint32_t)-EINTR;
                switch_to_proc(other);
                return deliver_pending_signals(other);
            }
            uint64_t lim = p->itimer_real_next_ms ? (p->itimer_real_next_ms + 200ULL) : (k68_now_ms() + 5000ULL);
            single_proc_sleep_until(p, lim);
            res = -EINTR; break;
        }
        case SYS_TIMES: {
            uint32_t t = (uint32_t)((k68_now_ms() - p->ru_start_ms) / 10ULL);
            if (d1) {
                uint32_t tms[4] = { t, t / 4U, 0, 0 };
                u_copy_to(p, d1, tms, 16);
            }
            res = (int32_t)g_timer_ticks; break;
        }
        case SYS_GETRUSAGE: {
            int32_t who = (int32_t)d1;
            if (who != 0 && who != -1 && who != 1) { res = -EINVAL; break; }
            if (d2) {
                uint8_t ru[72];
                if (who == -1 /* RUSAGE_CHILDREN */) {
                    k68_memset(ru, 0, sizeof(ru));
                    uint64_t el = p->child_ru_ms;
                    wr_be32(ru + 0, (uint32_t)(el / 1000ULL));
                    wr_be32(ru + 4, (uint32_t)((el % 1000ULL) * 1000ULL));
                    wr_be32(ru + 12, (uint32_t)((el % 1000ULL) * 100U));
                    wr_be32(ru + 16, 4096U);
                } else {
                    fill_rusage(ru, p);
                }
                res = u_copy_to(p, d2, ru, sizeof(ru));
            } else res = 0;
            break;
        }

        case SYS_SYSINFO: {
            uint8_t si[64]; k68_memset(si, 0, sizeof(si));
            uint16_t live = 0;
            for (int i = 0; i < MAX_PROCS; i++) if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE) live++;
            if (!live) live = 1;
            wr_be32(si + 0,  (uint32_t)(k68_now_ms() / 1000ULL));
            wr_be32(si + 4,  (uint32_t)live << 14); /* 1-min load (SI_LOAD_SHIFT=16) */
            wr_be32(si + 8,  (uint32_t)live << 13); /* 5-min load */
            wr_be32(si + 12, (uint32_t)live << 12); /* 15-min load */
            wr_be32(si + 16, mmu68_total_frames() * 4096U);
            wr_be32(si + 20, mmu68_free_frames() * 4096U);
            wr_be16(si + 40, live); /* Exact m68k offsetof(struct sysinfo, procs) == 40! */
            wr_be32(si + 52, 1U);   /* Exact m68k offsetof(struct sysinfo, mem_unit) == 52! */
            res = u_copy_to(p, d1, si, sizeof(si)); break;
        }

        case SYS_GETRANDOM: {
            uint8_t rb[256];
            uint32_t done = 0;
            while (done < d2) {
                uint32_t ch = (d2 - done) < 256U ? (d2 - done) : 256U;
                csprng_fill(rb, ch);
                if (u_copy_to(p, d1 + done, rb, ch) != 0) { res = -EFAULT; goto out_res; }
                done += ch;
            }
            res = (int32_t)done; break;
        }

        case SYS_GETRLIMIT:
        case SYS_UGETRLIMIT:
        case SYS_SETRLIMIT:
        case SYS_PRLIMIT64: {
            proc_t *tgt = p;
            uint32_t ridx = (nr == SYS_PRLIMIT64) ? d2 : d1;
            if (nr == SYS_PRLIMIT64 && d1 != 0 && d1 != p->tgid) {
                tgt = NULL;
                for (int i = 0; i < MAX_PROCS; i++)
                    if (g_procs[i].state != PROC_FREE && g_procs[i].tgid == d1) { tgt = &g_procs[i]; break; }
                if (!tgt) { res = -ESRCH; break; }
            }
            if (ridx >= 16U) { res = -EINVAL; break; }
            if (nr == SYS_PRLIMIT64) {
                if (d4) {
                    uint64_t rl[2] = { tgt->rlim_cur[ridx], tgt->rlim_max[ridx] };
                    if (u_copy_to(p, d4, rl, 16) != 0) { res = -EFAULT; break; }
                }
                if (d3) {
                    uint64_t nrl[2];
                    if (u_copy_from(p, nrl, d3, 16) != 0) { res = -EFAULT; break; }
                    if (nrl[0] > nrl[1]) { res = -EINVAL; break; }
                    tgt->rlim_cur[ridx] = nrl[0];
                    tgt->rlim_max[ridx] = nrl[1];
                }
            } else if (nr == SYS_SETRLIMIT) {
                uint32_t nrl[2];
                if (!d2 || u_copy_from(p, nrl, d2, 8) != 0) { res = -EFAULT; break; }
                if (nrl[0] > nrl[1]) { res = -EINVAL; break; }
                tgt->rlim_cur[ridx] = (nrl[0] == 0xFFFFFFFFU) ? 0xFFFFFFFFFFFFFFFFULL : (uint64_t)nrl[0];
                tgt->rlim_max[ridx] = (nrl[1] == 0xFFFFFFFFU) ? 0xFFFFFFFFFFFFFFFFULL : (uint64_t)nrl[1];
            } else if (d2) {
                uint32_t rl[2];
                rl[0] = (tgt->rlim_cur[ridx] > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : (uint32_t)tgt->rlim_cur[ridx];
                rl[1] = (tgt->rlim_max[ridx] > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : (uint32_t)tgt->rlim_max[ridx];
                if (u_copy_to(p, d2, rl, 8) != 0) { res = -EFAULT; break; }
            }
            res = 0; break;
        }

        case SYS_RT_SIGACTION: {
            int sig = (int)d1;
            if (sig < 1 || sig > 64) { res = -EINVAL; break; }
            if (d2 && (sig == 9 || sig == 19)) { res = -EINVAL; break; }
            if (d3) u_copy_to(p, d3, p->sig_actions[sig], 20);
            if (d2) {
                uint8_t act[20];
                if (u_copy_from(p, act, d2, 20) != 0) { res = -EFAULT; break; }
                for (int i = 0; i < MAX_PROCS; i++) {
                    if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE &&
                        g_procs[i].tgid == p->tgid) {
                        k68_memcpy(g_procs[i].sig_actions[sig], act, 20);
                    }
                }
            }
            res = 0; break;
        }
        case SYS_RT_SIGPROCMASK: {
            if (d4 != 8U || (d2 && d1 > 2U)) { res = -EINVAL; break; }
            if (d3) u_copy_to(p, d3, p->sig_mask, 8);
            if (d2) {
                uint32_t set[2] = { 0, 0 };
                if (u_copy_from(p, set, d2, 8) != 0) { res = -EFAULT; break; }
                if (d1 == 0) { p->sig_mask[0] |= set[0]; p->sig_mask[1] |= set[1]; }
                else if (d1 == 1) { p->sig_mask[0] &= ~set[0]; p->sig_mask[1] &= ~set[1]; }
                else { p->sig_mask[0] = set[0]; p->sig_mask[1] = set[1]; }
                p->sig_mask[0] &= ~((1U << (9 - 1)) | (1U << (19 - 1)));
            }
            res = 0; break;
        }
        case SYS_RT_SIGPENDING:
            res = u_copy_to(p, d1, p->sig_pending, d2 < 8U ? d2 : 8U);
            break;
        case SYS_RT_SIGSUSPEND: {
            uint32_t nmask[2] = { 0, 0 };
            if (u_copy_from(p, nmask, d1, 8) != 0) { res = -EFAULT; break; }
            p->sigsuspend_saved_mask[0] = p->sig_mask[0];
            p->sigsuspend_saved_mask[1] = p->sig_mask[1];
            p->sigsuspend_active = 1;
            p->sig_mask[0] = nmask[0] & ~((1U << (9 - 1)) | (1U << (19 - 1)));
            p->sig_mask[1] = nmask[1];
            while (!proc_has_unmasked_pending(p)) {
                int other = pick_runnable_other(ci);
                if (other >= 0) {
                    p->wait_kind = WAIT_SIG;
                    p->sleep_until_ms = 0;
                    p->state = PROC_SLEEPING;
                    p->tf.d[0] = (uint32_t)-EINTR;
                    switch_to_proc(other);
                    return deliver_pending_signals(other);
                }
                net_poll();
                check_timers_and_sleepers();
            }
            p->tf.d[0] = (uint32_t)-EINTR;
            return deliver_pending_signals(ci);
        }
        case SYS_RT_SIGTIMEDWAIT:
        case SYS_RT_SIGTIMEDWAIT64: {
            if (d4 != 8U) { res = -EINVAL; break; }
            uint32_t want[2] = { 0, 0 };
            if (u_copy_from(p, want, d1, 8) != 0) { res = -EFAULT; break; }
            if (d3 && !p->io_waiting) {
                uint64_t s = 0, ns = 0;
                if (parse_timespec_uva(p, d3, nr == SYS_RT_SIGTIMEDWAIT64, &s, &ns) != 0) { res = -EINVAL; break; }
                uint64_t ms = ts_to_ms_ceil(s, ns);
                p->io_deadline_ms = ms ? (k68_now_ms() + ms) : 1ULL;
            }
            for (;;) {
                for (int sig = 1; sig <= 64; sig++) {
                    int w = (sig - 1) >> 5;
                    uint32_t bit = 1U << ((sig - 1) & 31);
                    if ((want[w] & bit) && (p->sig_pending[w] & bit)) {
                        p->sig_pending[w] &= ~bit;
                        p->io_waiting = 0; p->io_deadline_ms = 0;
                        if (d2) {
                            sigq_ent_t sq;
                            bool has_sq = proc_sigq_pop(p, sig, &sq);
                            uint8_t si[128]; k68_memset(si, 0, sizeof(si));
                            fs_wr32be(si + 0, (uint32_t)sig);
                            if (has_sq) {
                                fs_wr32be(si + 8, (uint32_t)sq.si_code);
                                if (sq.si_code == L_SI_TIMER) {
                                    fs_wr32be(si + 12, (uint32_t)sq.si_timerid);
                                    fs_wr32be(si + 16, (uint32_t)sq.si_overrun);
                                } else {
                                    fs_wr32be(si + 12, sq.si_pid);
                                    fs_wr32be(si + 16, sq.si_uid);
                                }
                                fs_wr32be(si + 20, sq.si_val);
                            }
                            u_copy_to(p, d2, si, 128);
                        }
                        res = sig; goto out_res;
                    }
                }
                if (p->io_deadline_ms == 1ULL || (p->io_deadline_ms > 1ULL && k68_now_ms() >= p->io_deadline_ms)) {
                    p->io_waiting = 0; p->io_deadline_ms = 0;
                    res = -EAGAIN; break;
                }
                if (proc_has_unmasked_pending(p)) {
                    p->io_waiting = 0; p->io_deadline_ms = 0;
                    res = -EINTR; break;
                }
                if (pick_runnable_other(ci) >= 0 || has_timed_sleeper_other(ci)) {
                    p->io_waiting = 1;
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                    p->io_waiting = 0; p->io_deadline_ms = 0;
                    res = -EINTR; break;
                }
                if (p->io_deadline_ms > 1ULL) {
                    net_poll(); check_timers_and_sleepers();
                    continue;
                }
                p->io_waiting = 0; p->io_deadline_ms = 0;
                res = -EAGAIN; break;
            }
            break;
        }
        case SYS_RT_SIGQUEUEINFO:
        case SYS_RT_TGSIGQUEUEINFO: {
            int sig = (nr == SYS_RT_TGSIGQUEUEINFO) ? (int)d3 : (int)d2;
            uint32_t uinfo = (nr == SYS_RT_TGSIGQUEUEINFO) ? d4 : d3;
            if (sig < 0 || sig > 64) { res = -EINVAL; break; }
            proc_t *tgt = NULL;
            for (int i = 0; i < MAX_PROCS; i++) {
                proc_t *q = &g_procs[i];
                if (q->state == PROC_FREE || q->state == PROC_ZOMBIE) continue;
                if (nr == SYS_RT_TGSIGQUEUEINFO) {
                    if (q->tgid == d1 && q->pid == d2) { tgt = q; break; }
                } else {
                    if (q->tgid == d1) { tgt = q; break; }
                }
            }
            if (!tgt) { res = -ESRCH; break; }
            if (sig == 0) { res = 0; break; }
            uint8_t si[24]; k68_memset(si, 0, sizeof(si));
            if (uinfo && u_copy_from(p, si, uinfo, sizeof(si)) != 0) { res = -EFAULT; break; }
            int32_t code = (int32_t)fs_rd32be(si + 8);
            uint32_t spid = fs_rd32be(si + 12);
            uint32_t suid = fs_rd32be(si + 16);
            uint32_t sval = fs_rd32be(si + 20);
            if (!spid) spid = p->tgid;
            if (!suid) suid = p->uid;
            proc_sigq_push(tgt, sig, code ? code : L_SI_QUEUE, spid, suid, sval, 0, 0);
            proc_set_sig_pending(tgt, sig);
            proc_wake_for_signal(tgt, sig);
            res = 0; break;
        }
        case SYS_GET_ROBUST_LIST: {
            proc_t *tgt = p;
            if (d1 != 0 && d1 != p->pid) {
                tgt = NULL;
                for (int i = 0; i < MAX_PROCS; i++)
                    if (g_procs[i].state != PROC_FREE && g_procs[i].pid == d1) { tgt = &g_procs[i]; break; }
                if (!tgt) { res = -ESRCH; break; }
            }
            uint32_t h = tgt->robust_list, l = 12U;
            if (d2 && u_copy_to(p, d2, &h, 4) != 0) { res = -EFAULT; break; }
            if (d3 && u_copy_to(p, d3, &l, 4) != 0) { res = -EFAULT; break; }
            res = 0; break;
        }
        case SYS_SIGALTSTACK: {
            bool onstack = (p->altstack_size > 0 && !(p->altstack_flags & L_SS_DISABLE) &&
                            p->tf.usp >= p->altstack_sp && p->tf.usp < p->altstack_sp + p->altstack_size);
            if (d2) {
                uint32_t oldss[3] = { p->altstack_sp, p->altstack_flags | (onstack ? L_SS_ONSTACK : 0U), p->altstack_size };
                u_copy_to(p, d2, oldss, 12);
            }
            if (d1) {
                if (onstack) { res = -EPERM; break; }
                uint32_t nss[3];
                if (u_copy_from(p, nss, d1, 12) != 0) { res = -EFAULT; break; }
                if (nss[1] & ~(L_SS_DISABLE | 0x80000000U)) { res = -EINVAL; break; }
                if (nss[1] & L_SS_DISABLE) {
                    p->altstack_sp = 0; p->altstack_size = 0; p->altstack_flags = L_SS_DISABLE;
                } else {
                    if (nss[2] < 2048U) { res = -ENOMEM; break; }
                    p->altstack_sp = nss[0]; p->altstack_flags = 0; p->altstack_size = nss[2];
                }
            }
            res = 0; break;
        }
        case SYS_RT_SIGRETURN: {
            uint32_t frame_uva = p->tf.usp - 4U;
            k68_sigframe_t *sf = (k68_sigframe_t *)k68_malloc(sizeof(k68_sigframe_t));
            if (!sf) return proc_do_exit(ci, 0, 11, true);
            if (u_copy_from(p, sf, frame_uva, sizeof(*sf)) != 0 || sf->magic != K68_SIGFRAME_MAGIC) {
                k68_free(sf);
                return proc_do_exit(ci, 0, 11, true);
            }
            p->tf = sf->saved_tf;
            for (int r = 0; r < 8; r++) p->tf.d[r] = fs_rd32be(sf->ucontext + 24 + r * 4);
            for (int r = 0; r < 7; r++) p->tf.a[r] = fs_rd32be(sf->ucontext + 56 + r * 4);
            p->tf.usp = fs_rd32be(sf->ucontext + 84);
            p->tf.pc  = fs_rd32be(sf->ucontext + 88);
            p->sig_mask[0] = fs_rd32be(sf->ucontext + 524) & ~((1U << (9 - 1)) | (1U << (19 - 1)));
            p->sig_mask[1] = fs_rd32be(sf->ucontext + 528);
            k68_memcpy(p->fpu_state, sf->saved_fpu, sizeof(p->fpu_state));
            k68_restore_fpu(p->fpu_state);
            k68_free(sf);
            return deliver_pending_signals(ci);
        }

        case SYS_KILL:
        case SYS_TKILL:
        case SYS_TGKILL: {
            int sig = (nr == SYS_TGKILL) ? (int)d3 : (int)d2;
            if (sig < 0 || sig > 64) { res = -EINVAL; break; }
            int32_t kpid = (int32_t)d1;
            bool found = false, killed_self = false;
            int self_sig = 0;
            for (int i = 0; i < MAX_PROCS; i++) {
                proc_t *t = &g_procs[i];
                if (t->state == PROC_FREE || t->state == PROC_ZOMBIE) continue;
                bool match = false;
                if (nr == SYS_TGKILL)      match = (t->tgid == d1 && t->pid == d2);
                else if (nr == SYS_TKILL)  match = (t->pid == d1);
                else if (kpid > 0)         match = (t->pid == (uint32_t)kpid || t->tgid == (uint32_t)kpid);
                else if (kpid == 0)        match = (t->pgid == p->pgid);
                else if (kpid == -1)       match = (t->tgid != p->tgid);
                else                       match = (t->pgid == (uint32_t)(-kpid));
                if (!match) continue;
                found = true;
                if (sig == 0) continue;
                if (sig == 18 /* SIGCONT */ && t->state == PROC_STOPPED) {
                    t->state = PROC_RUNNABLE;
                    t->continued = 1;
                    wake_parent_for_child(t, t->parent_idx, false, true);
                }
                bool masked = sig_is_masked(t, sig);
                uint32_t handler = fs_rd32be(t->sig_actions[sig] + 0);
                if (i == ci) {
                    if (!masked && (sig == 9 || (handler == 0 && !sig_is_default_ignore(sig) && !sig_is_stop(sig)))) {
                        killed_self = true; self_sig = sig;
                    } else {
                        proc_set_sig_pending(t, sig);
                    }
                    if (nr != SYS_KILL || kpid > 0) break;
                    continue;
                }
                if (!masked && (sig == 9 || (handler == 0 && !sig_is_default_ignore(sig) && !sig_is_stop(sig)))) {
                    proc_kill_other(i, sig);
                } else {
                    proc_set_sig_pending(t, sig);
                    if (t->state == PROC_WAITING && t->wait_kind == WAIT_IO) {
                        t->wait_kind = WAIT_NONE;
                        t->state = PROC_RUNNABLE;
                    } else if (!masked && (t->state == PROC_WAIT_FUTEX || t->state == PROC_SLEEPING ||
                                    (t->state == PROC_WAITING && (t->wait_kind == WAIT_PIPE || t->wait_kind == WAIT_CHILD)))) {
                        bool was_io_wait = (t->state == PROC_WAITING && (t->wait_kind == WAIT_PIPE || t->wait_kind == WAIT_IO));
                        if (was_io_wait) {
                            t->restart_d0 = t->tf.d[0];
                            t->tf.pc += 2; /* undo cooperative_io_block rewind; SA_RESTART rewinds back in deliver_pending_signals */
                            t->io_waiting = 0;
                            t->io_deadline_ms = 0;
                        } else if (t->state == PROC_WAITING && t->wait_kind == WAIT_CHILD) {
                            t->restart_d0 = t->tf.d[0];
                            t->restartable_syscall = 1;
                        }
                        t->wait_pipe_idx = -1;
                        t->wait_kind = WAIT_NONE;
                        t->futex_wait_urp = t->futex_wait_uva = t->futex_wait_pa = 0;
                        t->futex_deadline_ms = 0;
                        t->sleep_until_ms = 0;
                        t->state = PROC_RUNNABLE;
                        t->tf.d[0] = (uint32_t)-EINTR;
                    }
                }
                if (nr != SYS_KILL || kpid > 0) break;
            }
            if (killed_self) return proc_do_exit(ci, 0, self_sig, true);
            res = found ? 0 : -ESRCH; break;
        }

        case SYS_FUTEX:
        case SYS_FUTEX64: {
            bool is64 = (nr == SYS_FUTEX64);
            bool is_priv = (d2 & 0x80U) != 0;
            int op = (int)(d2 & 0x7FU);
            uint32_t fpa = is_priv ? 0 : mmu68_translate_pa(p->urp, d1);
            if (op == 0 /* FUTEX_WAIT */ || op == 9 /* FUTEX_WAIT_BITSET */) {
                uint32_t bitset = (op == 9) ? a0 : 0xFFFFFFFFU;
                if (bitset == 0) { res = -EINVAL; break; }
                uint32_t cur = 0;
                if (u_copy_from(p, &cur, d1, 4) != 0) { res = -EFAULT; break; }
                if (cur != d3) { res = -EAGAIN; break; }
                uint64_t deadline = 0;
                if (d4) {
                    uint64_t s = 0, ns = 0;
                    int prc = parse_timespec_uva(p, d4, is64, &s, &ns);
                    if (prc != 0) { res = prc; break; }
                    uint64_t ms = ts_to_ms_ceil(s, ns);
                    uint64_t now = k68_now_ms();
                    if (op == 9) {
                        deadline = abs_ms_to_mono_deadline((d2 & 0x100U) ? 0U : 1U, ms, now);
                    } else {
                        deadline = now + ms;
                    }
                    if (deadline <= now) { res = -ETIMEDOUT; break; }
                }
                int other = pick_runnable_other(ci);
                if (other < 0) {
                    if (deadline) {
                        bool got_sig = single_proc_sleep_until(p, deadline);
                        res = got_sig ? -EINTR : -ETIMEDOUT;
                    } else res = 0;
                    break;
                }
                p->futex_wait_urp = p->urp;
                p->futex_wait_uva = d1;
                p->futex_wait_pa  = fpa;
                p->futex_wait_mask = bitset;
                p->futex_deadline_ms = deadline;
                p->wait_kind = WAIT_FUTEX;
                p->state = PROC_WAIT_FUTEX;
                p->tf.d[0] = 0;
                switch_to_proc(other);
                return deliver_pending_signals(other);
            } else if (op == 1 /* FUTEX_WAKE */ || op == 10 /* FUTEX_WAKE_BITSET */) {
                uint32_t bitset = (op == 10) ? a0 : 0xFFFFFFFFU;
                if (bitset == 0) { res = -EINVAL; break; }
                res = (int32_t)futex_wake_addr(p->urp, d1, fpa, d3, bitset);
            } else if (op == 3 /* FUTEX_REQUEUE */ || op == 4 /* FUTEX_CMP_REQUEUE */) {
                if (op == 4) {
                    uint32_t cur = 0;
                    if (u_copy_from(p, &cur, d1, 4) != 0) { res = -EFAULT; break; }
                    if (cur != a0) { res = -EAGAIN; break; }
                }
                uint32_t fpa2 = is_priv ? 0 : mmu68_translate_pa(p->urp, d5);
                uint32_t woken = futex_wake_addr(p->urp, d1, fpa, d3, 0xFFFFFFFFU);
                uint32_t req = 0;
                for (int i = 0; i < MAX_PROCS && req < d4; i++) {
                    proc_t *q = &g_procs[i];
                    if (q->state == PROC_WAIT_FUTEX && q->futex_wait_urp == p->urp && q->futex_wait_uva == d1) {
                        q->futex_wait_uva = d5; q->futex_wait_pa = fpa2; req++;
                    }
                }
                res = (int32_t)(woken + req);
            } else if (op == 5 /* FUTEX_WAKE_OP */) {
                uint32_t oldv = 0;
                if (u_copy_from(p, &oldv, d5, 4) != 0) { res = -EFAULT; break; }
                uint32_t opc = (a0 >> 28) & 7U, cmp = (a0 >> 24) & 0xFU;
                uint32_t oparg = (a0 >> 12) & 0xFFFU, cmparg = a0 & 0xFFFU;
                if (oparg & 0x800U) oparg |= 0xFFFFF000U;
                if (cmparg & 0x800U) cmparg |= 0xFFFFF000U;
                if (a0 & 0x80000000U) oparg = 1U << (oparg & 31U);
                uint32_t newv = oldv;
                switch (opc) {
                    case 0: newv = oparg; break; case 1: newv = oldv + oparg; break;
                    case 2: newv = oldv | oparg; break; case 3: newv = oldv & ~oparg; break;
                    case 4: newv = oldv ^ oparg; break; default: break;
                }
                u_copy_to(p, d5, &newv, 4);
                uint32_t fpa2 = is_priv ? 0 : mmu68_translate_pa(p->urp, d5);
                uint32_t woken = futex_wake_addr(p->urp, d1, fpa, d3, 0xFFFFFFFFU);
                bool c_ok = false;
                switch (cmp) {
                    case 0: c_ok = (oldv == cmparg); break; case 1: c_ok = (oldv != cmparg); break;
                    case 2: c_ok = ((int32_t)oldv < (int32_t)cmparg); break;
                    case 3: c_ok = ((int32_t)oldv <= (int32_t)cmparg); break;
                    case 4: c_ok = ((int32_t)oldv > (int32_t)cmparg); break;
                    case 5: c_ok = ((int32_t)oldv >= (int32_t)cmparg); break;
                    default: break;
                }
                if (c_ok) woken += futex_wake_addr(p->urp, d5, fpa2, d4, 0xFFFFFFFFU);
                res = (int32_t)woken;
            } else if (op == 6 /* FUTEX_LOCK_PI */ || op == 8 /* FUTEX_TRYLOCK_PI */ || op == 13 /* FUTEX_LOCK_PI2 */) {
                uint32_t cur = 0;
                if (u_copy_from(p, &cur, d1, 4) != 0) { res = -EFAULT; break; }
                uint32_t owner = cur & L_FUTEX_TID_MASK;
                if (owner == p->pid) { res = -EDEADLK; break; }
                if (owner == 0) {
                    uint32_t nv = p->pid;
                    if (u_copy_to(p, d1, &nv, 4) != 0) { res = -EFAULT; break; }
                    res = 0; break;
                }
                if (op == 8 /* FUTEX_TRYLOCK_PI */) { res = -EAGAIN; break; }
                uint32_t with_w = cur | L_FUTEX_WAITERS;
                u_copy_to(p, d1, &with_w, 4);
                uint64_t deadline = 0;
                if (d4) {
                    uint64_t s = 0, ns = 0;
                    int prc = parse_timespec_uva(p, d4, is64, &s, &ns);
                    if (prc != 0) { res = prc; break; }
                    uint64_t ms = ts_to_ms_ceil(s, ns);
                    uint64_t now = k68_now_ms();
                    uint32_t clk = (op == 13 && !(d2 & 0x100U)) ? 1U : 0U;
                    deadline = abs_ms_to_mono_deadline(clk, ms, now);
                    if (deadline <= now) { res = -ETIMEDOUT; break; }
                }
                int other = pick_runnable_other(ci);
                if (other < 0) {
                    if (deadline) {
                        bool got_sig = single_proc_sleep_until(p, deadline);
                        res = got_sig ? -EINTR : -ETIMEDOUT;
                    } else res = -EDEADLK;
                    break;
                }
                p->futex_wait_urp = p->urp;
                p->futex_wait_uva = d1;
                p->futex_wait_pa  = fpa;
                p->futex_wait_mask = 0xFFFFFFFFU;
                p->futex_deadline_ms = deadline;
                p->wait_kind = WAIT_FUTEX;
                p->state = PROC_WAIT_FUTEX;
                p->tf.d[0] = 0;
                switch_to_proc(other);
                return deliver_pending_signals(other);
            } else if (op == 7 /* FUTEX_UNLOCK_PI */) {
                uint32_t cur = 0;
                if (u_copy_from(p, &cur, d1, 4) != 0) { res = -EFAULT; break; }
                if ((cur & L_FUTEX_TID_MASK) != p->pid) { res = -EPERM; break; }
                int first = -1, count_w = 0;
                for (int i = 0; i < MAX_PROCS; i++) {
                    proc_t *q = &g_procs[i];
                    if (q->state != PROC_WAIT_FUTEX) continue;
                    bool match = (fpa && q->futex_wait_pa) ? (q->futex_wait_pa == fpa)
                                                           : (q->futex_wait_urp == p->urp && q->futex_wait_uva == d1);
                    if (!match) continue;
                    if (first < 0) first = i;
                    count_w++;
                }
                if (first >= 0) {
                    proc_t *w = &g_procs[first];
                    uint32_t nv = w->pid | ((count_w > 1) ? L_FUTEX_WAITERS : 0U);
                    u_copy_to(p, d1, &nv, 4);
                    w->wait_kind = WAIT_NONE;
                    w->futex_wait_urp = w->futex_wait_uva = w->futex_wait_pa = 0;
                    w->futex_deadline_ms = 0;
                    w->state = PROC_RUNNABLE;
                    w->tf.d[0] = 0;
                } else {
                    uint32_t z = 0;
                    u_copy_to(p, d1, &z, 4);
                }
                res = 0;
            } else res = -EINVAL;
            break;
        }

        case SYS_POLL:
        case SYS_PPOLL:
        case SYS_PPOLL64: {
            int64_t tmo_ms = -1;
            if (nr == SYS_POLL) {
                tmo_ms = (int32_t)d3;
            } else if (d3) {
                uint64_t s = 0, ns = 0;
                if (parse_timespec_uva(p, d3, nr == SYS_PPOLL64, &s, &ns) == 0) tmo_ms = (int64_t)ts_to_ms_ceil(s, ns);
            }
            if ((nr == SYS_PPOLL || nr == SYS_PPOLL64) && d4 && !p->sigsuspend_active) {
                uint32_t nmask[2] = { 0, 0 };
                uint32_t msz = (d5 && d5 < 8U) ? d5 : 8U;
                if (u_copy_from(p, nmask, d4, msz) != 0) { res = -EFAULT; break; }
                p->sigsuspend_saved_mask[0] = p->sig_mask[0];
                p->sigsuspend_saved_mask[1] = p->sig_mask[1];
                p->sigsuspend_active = 1;
                p->sig_mask[0] = nmask[0] & ~((1U << (9 - 1)) | (1U << (19 - 1)));
                p->sig_mask[1] = nmask[1];
            }
            if (!p->io_waiting) {
                p->io_deadline_ms = (tmo_ms >= 0) ? (k68_now_ms() + (uint64_t)tmo_ms) : 0ULL;
            }
            int r = (d1 && d2 > 0) ? do_poll_once(p, d1, d2) : 0;
            if (r != 0 || tmo_ms == 0 || (p->io_deadline_ms && k68_now_ms() >= p->io_deadline_ms)) {
                p->io_waiting = 0; p->io_deadline_ms = 0;
                if (p->sigsuspend_active) {
                    p->sig_mask[0] = p->sigsuspend_saved_mask[0];
                    p->sig_mask[1] = p->sigsuspend_saved_mask[1];
                    p->sigsuspend_active = 0;
                }
                res = r; break;
            }
            int other = pick_runnable_other(ci);
            if (other >= 0) {
                p->io_waiting = 1;
                trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                if (ntf) return ntf;
            }
            while (!p->io_deadline_ms || k68_now_ms() < p->io_deadline_ms) {
                net_poll(); check_timers_and_sleepers();
                r = (d1 && d2 > 0) ? do_poll_once(p, d1, d2) : 0;
                if (r != 0) break;
                if (proc_has_unmasked_pending(p)) { r = -EINTR; break; }
                if (pick_runnable_other(ci) >= 0) {
                    p->io_waiting = 1;
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                }
            }
            p->io_waiting = 0; p->io_deadline_ms = 0;
            if (r != -EINTR && p->sigsuspend_active) {
                p->sig_mask[0] = p->sigsuspend_saved_mask[0];
                p->sig_mask[1] = p->sigsuspend_saved_mask[1];
                p->sigsuspend_active = 0;
            }
            res = r; break;
        }
        case SYS_NEWSELECT:
        case SYS_PSELECT6:
        case SYS_PSELECT6_64: {
            uint32_t nfds = d1;
            if (nfds > MAX_PROC_FDS) nfds = MAX_PROC_FDS;
            uint32_t nwords = (nfds + 31U) / 32U;
            uint32_t nbytes = nwords * 4U;
            if (nbytes > 16U) nbytes = 16U;
            uint32_t rin[4], win[4], ein[4];
            k68_memset(rin, 0, sizeof(rin)); k68_memset(win, 0, sizeof(win)); k68_memset(ein, 0, sizeof(ein));
            if (d2 && nbytes && u_copy_from(p, rin, d2, nbytes) != 0) { res = -EFAULT; break; }
            if (d3 && nbytes && u_copy_from(p, win, d3, nbytes) != 0) { res = -EFAULT; break; }
            if (d4 && nbytes && u_copy_from(p, ein, d4, nbytes) != 0) { res = -EFAULT; break; }
            int64_t tmo_ms = -1;
            if (d5) {
                if (nr == SYS_NEWSELECT) {
                    uint32_t tv[2];
                    if (u_copy_from(p, tv, d5, 8) == 0) tmo_ms = (int64_t)tv[0] * 1000LL + ((int64_t)tv[1] + 999LL) / 1000LL;
                } else {
                    uint64_t s = 0, ns = 0;
                    if (parse_timespec_uva(p, d5, nr == SYS_PSELECT6_64, &s, &ns) == 0) tmo_ms = (int64_t)ts_to_ms_ceil(s, ns);
                }
            }
            if ((nr == SYS_PSELECT6 || nr == SYS_PSELECT6_64) && a0 && !p->sigsuspend_active) {
                uint32_t pair[2] = { 0, 0 };
                if (u_copy_from(p, pair, a0, 8) == 0 && pair[0]) {
                    uint32_t nmask[2] = { 0, 0 };
                    uint32_t msz = (pair[1] && pair[1] < 8U) ? pair[1] : 8U;
                    if (u_copy_from(p, nmask, pair[0], msz) != 0) { res = -EFAULT; break; }
                    p->sigsuspend_saved_mask[0] = p->sig_mask[0];
                    p->sigsuspend_saved_mask[1] = p->sig_mask[1];
                    p->sigsuspend_active = 1;
                    p->sig_mask[0] = nmask[0] & ~((1U << (9 - 1)) | (1U << (19 - 1)));
                    p->sig_mask[1] = nmask[1];
                }
            }
            if (!p->io_waiting) p->io_deadline_ms = (tmo_ms >= 0) ? (k68_now_ms() + (uint64_t)tmo_ms) : 0ULL;
            int r = do_select_once(p, nfds, d2, d3, d4, rin, win, ein, nbytes);
            if (r != 0 || tmo_ms == 0 || (p->io_deadline_ms && k68_now_ms() >= p->io_deadline_ms)) {
                p->io_waiting = 0; p->io_deadline_ms = 0;
                if (r == 0) {
                    uint32_t z[4]; k68_memset(z, 0, sizeof(z));
                    if (d2 && nbytes) u_copy_to(p, d2, z, nbytes);
                    if (d3 && nbytes) u_copy_to(p, d3, z, nbytes);
                    if (d4 && nbytes) u_copy_to(p, d4, z, nbytes);
                }
                if (p->sigsuspend_active) {
                    p->sig_mask[0] = p->sigsuspend_saved_mask[0];
                    p->sig_mask[1] = p->sigsuspend_saved_mask[1];
                    p->sigsuspend_active = 0;
                }
                res = r; break;
            }
            int other = pick_runnable_other(ci);
            if (other >= 0) {
                p->io_waiting = 1;
                trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                if (ntf) return ntf;
            }
            while (!p->io_deadline_ms || k68_now_ms() < p->io_deadline_ms) {
                net_poll(); check_timers_and_sleepers();
                r = do_select_once(p, nfds, d2, d3, d4, rin, win, ein, nbytes);
                if (r != 0) break;
                if (proc_has_unmasked_pending(p)) { r = -EINTR; break; }
                if (pick_runnable_other(ci) >= 0) {
                    p->io_waiting = 1;
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                }
            }
            if (r == 0) {
                uint32_t z[4]; k68_memset(z, 0, sizeof(z));
                if (d2 && nbytes) u_copy_to(p, d2, z, nbytes);
                if (d3 && nbytes) u_copy_to(p, d3, z, nbytes);
                if (d4 && nbytes) u_copy_to(p, d4, z, nbytes);
            }
            p->io_waiting = 0; p->io_deadline_ms = 0;
            if (r != -EINTR && p->sigsuspend_active) {
                p->sig_mask[0] = p->sigsuspend_saved_mask[0];
                p->sig_mask[1] = p->sigsuspend_saved_mask[1];
                p->sigsuspend_active = 0;
            }
            res = r; break;
        }

        case SYS_EPOLL_CREATE:
        case SYS_EPOLL_CREATE1: {
            if (nr == SYS_EPOLL_CREATE && (int32_t)d1 <= 0) { res = -EINVAL; break; }
            fd_table_t *ft = proc_fdtbl(p);
            int fd = proc_alloc_fd(p, 0);
            if (!ft || fd < 0) { res = fd < 0 ? fd : -EMFILE; break; }
            int eidx = -1;
            for (int i = 0; i < MAX_EPOLL_SETS; i++) if (!g_epolls[i].used) { eidx = i; break; }
            if (eidx < 0) { res = -EMFILE; break; }
            int o = ofile_alloc(OF_EPOLL);
            if (o < 0) { res = -ENFILE; break; }
            k68_memset(&g_epolls[eidx], 0, sizeof(epoll_set_t));
            g_epolls[eidx].used = true;
            g_ofiles[o].aux_idx = eidx;
            g_ofiles[o].flags = L_O_RDWR;
            ft->fds[fd] = (int16_t)o;
            ft->fd_cloexec[fd] = (nr == SYS_EPOLL_CREATE1 && (d1 & L_O_CLOEXEC)) ? 1 : 0;
            res = fd; break;
        }
        case SYS_EPOLL_CTL: {
            ofile_t *eof = proc_get_of(p, (int)d1);
            if (!eof || eof->kind != OF_EPOLL || eof->aux_idx < 0) { res = -EBADF; break; }
            if (d1 == d3 || !proc_get_of(p, (int)d3)) { res = (d1 == d3) ? -EINVAL : -EBADF; break; }
            epoll_set_t *ep = &g_epolls[eof->aux_idx];
            int found = -1, free_s = -1;
            for (int i = 0; i < MAX_EPOLL_FDS; i++) {
                if (ep->items[i].used && ep->items[i].fd == (int)d3) found = i;
                if (!ep->items[i].used && free_s < 0) free_s = i;
            }
            if (d2 == L_EPOLL_CTL_DEL) {
                if (found < 0) { res = -ENOENT; break; }
                ep->items[found].used = false; res = 0; break;
            }
            uint8_t evb[12];
            if (u_copy_from(p, evb, d4, 12) != 0) { res = -EFAULT; break; }
            uint32_t evs = fs_rd32be(evb + 0);
            uint64_t data = fs_rd64be(evb + 4);
            if (d2 == L_EPOLL_CTL_ADD) {
                if (found >= 0) { res = -EEXIST; break; }
                if (free_s < 0) { res = -ENOSPC; break; }
                ep->items[free_s].used = true; ep->items[free_s].fd = (int)d3;
                ep->items[free_s].events = evs; ep->items[free_s].last_events = 0; ep->items[free_s].data = data;
                res = 0;
            } else if (d2 == L_EPOLL_CTL_MOD) {
                if (found < 0) { res = -ENOENT; break; }
                ep->items[found].events = evs; ep->items[found].last_events = 0; ep->items[found].data = data;
                res = 0;
            } else res = -EINVAL;
            break;
        }
        case SYS_EPOLL_WAIT:
        case SYS_EPOLL_PWAIT:
        case SYS_EPOLL_PWAIT2: {
            ofile_t *eof = proc_get_of(p, (int)d1);
            if (!eof || eof->kind != OF_EPOLL || eof->aux_idx < 0) { res = -EBADF; break; }
            if ((int32_t)d3 <= 0) { res = -EINVAL; break; }
            int64_t tmo_ms = -1;
            if (nr == SYS_EPOLL_PWAIT2) {
                if (d4) {
                    uint64_t s = 0, ns = 0;
                    if (parse_timespec_uva(p, d4, true, &s, &ns) == 0) tmo_ms = (int64_t)ts_to_ms_ceil(s, ns);
                }
            } else tmo_ms = (int32_t)d4;
            if ((nr == SYS_EPOLL_PWAIT || nr == SYS_EPOLL_PWAIT2) && d5 && !p->sigsuspend_active) {
                uint32_t nmask[2] = { 0, 0 };
                uint32_t msz = (a0 && a0 < 8U) ? a0 : 8U;
                if (u_copy_from(p, nmask, d5, msz) != 0) { res = -EFAULT; break; }
                p->sigsuspend_saved_mask[0] = p->sig_mask[0];
                p->sigsuspend_saved_mask[1] = p->sig_mask[1];
                p->sigsuspend_active = 1;
                p->sig_mask[0] = nmask[0] & ~((1U << (9 - 1)) | (1U << (19 - 1)));
                p->sig_mask[1] = nmask[1];
            }
            if (!p->io_waiting) p->io_deadline_ms = (tmo_ms >= 0) ? (k68_now_ms() + (uint64_t)tmo_ms) : 0ULL;
            epoll_set_t *ep = &g_epolls[eof->aux_idx];
            int r = do_epoll_scan(p, ep, d2, (int)d3);
            if (r != 0 || tmo_ms == 0 || (p->io_deadline_ms && k68_now_ms() >= p->io_deadline_ms)) {
                p->io_waiting = 0; p->io_deadline_ms = 0;
                if (p->sigsuspend_active) {
                    p->sig_mask[0] = p->sigsuspend_saved_mask[0];
                    p->sig_mask[1] = p->sigsuspend_saved_mask[1];
                    p->sigsuspend_active = 0;
                }
                res = r; break;
            }
            int other = pick_runnable_other(ci);
            if (other >= 0) {
                p->io_waiting = 1;
                trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                if (ntf) return ntf;
            }
            while (!p->io_deadline_ms || k68_now_ms() < p->io_deadline_ms) {
                net_poll(); check_timers_and_sleepers();
                r = do_epoll_scan(p, ep, d2, (int)d3);
                if (r != 0) break;
                if (proc_has_unmasked_pending(p)) { r = -EINTR; break; }
                if (pick_runnable_other(ci) >= 0) {
                    p->io_waiting = 1;
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                }
            }
            p->io_waiting = 0; p->io_deadline_ms = 0;
            if (r != -EINTR && p->sigsuspend_active) {
                p->sig_mask[0] = p->sigsuspend_saved_mask[0];
                p->sig_mask[1] = p->sigsuspend_saved_mask[1];
                p->sigsuspend_active = 0;
            }
            res = r; break;
        }
        case SYS_EVENTFD:
        case SYS_EVENTFD2: {
            fd_table_t *ft = proc_fdtbl(p);
            int fd = proc_alloc_fd(p, 0);
            if (!ft || fd < 0) { res = fd < 0 ? fd : -EMFILE; break; }
            int o = ofile_alloc(OF_EVENTFD);
            if (o < 0) { res = -ENFILE; break; }
            uint32_t eflags = (nr == SYS_EVENTFD2) ? d2 : 0;
            g_ofiles[o].eventfd_val = d1;
            g_ofiles[o].eventfd_sem = (eflags & L_EFD_SEMAPHORE) ? 1 : 0;
            g_ofiles[o].flags = L_O_RDWR | ((eflags & L_EFD_NONBLOCK) ? L_O_NONBLOCK : 0);
            ft->fds[fd] = (int16_t)o;
            ft->fd_cloexec[fd] = (eflags & L_EFD_CLOEXEC) ? 1 : 0;
            res = fd; break;
        }
        case SYS_TIMERFD_CREATE: {
            if (d1 != 0U && d1 != 1U && d1 != 7U) { res = -EINVAL; break; }
            fd_table_t *ft = proc_fdtbl(p);
            int fd = proc_alloc_fd(p, 0);
            if (!ft || fd < 0) { res = fd < 0 ? fd : -EMFILE; break; }
            int o = ofile_alloc(OF_TIMERFD);
            if (o < 0) { res = -ENFILE; break; }
            g_ofiles[o].timerfd_clock = d1;
            g_ofiles[o].flags = L_O_RDWR | ((d2 & L_TFD_NONBLOCK) ? L_O_NONBLOCK : 0);
            ft->fds[fd] = (int16_t)o;
            ft->fd_cloexec[fd] = (d2 & L_TFD_CLOEXEC) ? 1 : 0;
            res = fd; break;
        }
        case SYS_TIMERFD_SETTIME:
        case SYS_TIMERFD_SETTIME64: {
            bool is64 = (nr == SYS_TIMERFD_SETTIME64);
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_TIMERFD) { res = -EBADF; break; }
            uint64_t now = k68_now_ms();
            if (d4) {
                uint64_t rem = (of->timerfd_next_ms > now) ? (of->timerfd_next_ms - now) : 0ULL;
                write_timespec_uva(p, d4, is64, of->timerfd_int_ms / 1000ULL, (of->timerfd_int_ms % 1000ULL) * 1000000ULL);
                write_timespec_uva(p, d4 + (is64 ? 16U : 8U), is64, rem / 1000ULL, (rem % 1000ULL) * 1000000ULL);
            }
            uint64_t isec = 0, insec = 0, vsec = 0, vnsec = 0;
            if (parse_timespec_uva(p, d3, is64, &isec, &insec) != 0 ||
                parse_timespec_uva(p, d3 + (is64 ? 16U : 8U), is64, &vsec, &vnsec) != 0) { res = -EFAULT; break; }
            uint64_t iv = ts_to_ms_ceil(isec, insec), val = ts_to_ms_ceil(vsec, vnsec);
            of->timerfd_int_ms = iv;
            of->timerfd_exp = 0;
            if (val == 0) of->timerfd_next_ms = 0;
            else if (d2 & L_TFD_TIMER_ABSTIME) {
                of->timerfd_next_ms = abs_ms_to_mono_deadline(of->timerfd_clock, val, now);
            } else of->timerfd_next_ms = now + val;
            res = 0; break;
        }
        case SYS_TIMERFD_GETTIME:
        case SYS_TIMERFD_GETTIME64: {
            bool is64 = (nr == SYS_TIMERFD_GETTIME64);
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_TIMERFD) { res = -EBADF; break; }
            uint64_t now = k68_now_ms();
            uint64_t rem = (of->timerfd_next_ms > now) ? (of->timerfd_next_ms - now) : 0ULL;
            write_timespec_uva(p, d2, is64, of->timerfd_int_ms / 1000ULL, (of->timerfd_int_ms % 1000ULL) * 1000000ULL);
            write_timespec_uva(p, d2 + (is64 ? 16U : 8U), is64, rem / 1000ULL, (rem % 1000ULL) * 1000000ULL);
            res = 0; break;
        }

        case SYS_SENDFILE:
        case SYS_SENDFILE64:
        case SYS_COPY_FILE_RANGE: {
            int out_fd = (int)d1, in_fd = (int)d2;
            uint32_t cnt = (nr == SYS_COPY_FILE_RANGE) ? d5 : d4;
            if (nr == SYS_COPY_FILE_RANGE) { in_fd = (int)d1; out_fd = (int)d3; }
            ofile_t *oin = proc_get_of(p, in_fd), *oout = proc_get_of(p, out_fd);
            if (!oin || !oout) { res = -EBADF; break; }
            uint64_t in_pos = oin->pos, out_pos = oout->pos;
            bool upd_in = true, upd_out = true;
            if (nr == SYS_SENDFILE && d3) { uint32_t o32 = 0; if (u_copy_from(p, &o32, d3, 4) == 0) { in_pos = o32; upd_in = false; } }
            if (nr == SYS_SENDFILE64 && d3) { if (u_copy_from(p, &in_pos, d3, 8) == 0) upd_in = false; }
            if (nr == SYS_COPY_FILE_RANGE && d2) { if (u_copy_from(p, &in_pos, d2, 8) == 0) upd_in = false; }
            if (nr == SYS_COPY_FILE_RANGE && d4) { if (u_copy_from(p, &out_pos, d4, 8) == 0) upd_out = false; }
            uint8_t *tmp = (uint8_t *)k68_malloc(32768);
            if (!tmp) { res = -ENOMEM; break; }
            uint32_t done = 0;
            while (done < cnt) {
                uint32_t ch = (cnt - done) < 32768U ? (cnt - done) : 32768U;
                uint32_t rd = 0;
                if (oin->kind == OF_MEMFD || (oin->kind == OF_FILE && oin->detached)) {
                    if (oin->vdata && in_pos < oin->vlen) {
                        uint32_t avail = oin->vlen - (uint32_t)in_pos;
                        rd = (ch < avail) ? ch : avail;
                        k68_memcpy(tmp, oin->vdata + in_pos, rd);
                    }
                } else if (oin->kind == OF_FILE) {
                    if (vfs_read_at(oin->path, in_pos, tmp, ch, &rd) != 0) break;
                } else {
                    break;
                }
                if (rd == 0) break;
                uint32_t wr = 0;
                if (oout->kind == OF_FILE && !oout->detached) {
                    if (vfs_write_at(oout->path, out_pos, tmp, rd, &wr) != 0 || wr == 0) break;
                } else if (oout->kind == OF_MEMFD || (oout->kind == OF_FILE && oout->detached)) {
                    uint32_t end = (uint32_t)out_pos + rd;
                    if (end > oout->vcap) {
                        uint32_t nc = oout->vcap ? oout->vcap : 256U;
                        while (nc < end) nc *= 2U;
                        char *nb = (char *)k68_zalloc(nc);
                        if (!nb) break;
                        if (oout->vdata && oout->vlen) k68_memcpy(nb, oout->vdata, oout->vlen);
                        if (oout->vdata) k68_free(oout->vdata);
                        oout->vdata = nb; oout->vcap = nc;
                    }
                    k68_memcpy(oout->vdata + out_pos, tmp, rd);
                    if (end > oout->vlen) oout->vlen = end;
                    wr = rd;
                } else if (oout->kind == OF_UNIX_SOCK) {
                    unix_sock_t *u = usock_get(oout->sock_id);
                    unix_sock_t *peer = u ? usock_get(u->peer) : NULL;
                    if (!peer || u->shut_wr || u->peer_fin || peer->shut_rd) {
                        if (done == 0) { k68_free(tmp); res = -EPIPE; goto out_res; }
                        break;
                    }
                    int s = (u->type != L_SOCK_STREAM) ? usock_dgram_push(peer, oout->sock_id, tmp, rd)
                                                      : usock_rx_push(peer, tmp, rd);
                    if (s <= 0) { if (done == 0) { k68_free(tmp); res = s; goto out_res; } break; }
                    wr = (uint32_t)s;
                } else if (oout->kind == OF_SOCKET) {
                    int s = bsd_send(oout->sock_id, tmp, rd, 0);
                    if (s <= 0) { if (done == 0) { k68_free(tmp); res = (s < 0) ? -bsd_errno() : 0; goto out_res; } break; }
                    wake_io_waiters();
                    wr = (uint32_t)s;
                } else if (oout->kind == OF_PIPE_W || oout->kind == OF_FIFO_W) {
                    pipe_t *pp = (oout->pipe_idx >= 0 && oout->pipe_idx < MAX_PIPES) ? &g_pipes[oout->pipe_idx] : NULL;
                    if (!pp || pp->readers == 0) { if (done == 0) { k68_free(tmp); res = -EPIPE; goto out_res; } break; }
                    uint32_t sp = PIPE_BUF_SZ - pp->count;
                    if (sp == 0) break;
                    uint32_t n = (rd < sp) ? rd : sp;
                    for (uint32_t k = 0; k < n; k++) {
                        pp->buf[pp->wpos] = tmp[k];
                        pp->wpos = (pp->wpos + 1U) % PIPE_BUF_SZ;
                    }
                    pp->count += n;
                    wake_pipe_waiters(oout->pipe_idx);
                    wr = n;
                } else {
                    break;
                }
                in_pos += wr; out_pos += wr; done += wr;
                if (wr < rd) break;
            }
            k68_free(tmp);
            if (upd_in) oin->pos = in_pos;
            else if (nr == SYS_SENDFILE) { uint32_t o32 = (uint32_t)in_pos; u_copy_to(p, d3, &o32, 4); }
            else if (nr == SYS_SENDFILE64) u_copy_to(p, d3, &in_pos, 8);
            else if (nr == SYS_COPY_FILE_RANGE && d2) u_copy_to(p, d2, &in_pos, 8);
            if (upd_out) oout->pos = out_pos;
            else if (nr == SYS_COPY_FILE_RANGE && d4) u_copy_to(p, d4, &out_pos, 8);
            res = (int32_t)done; break;
        }
        case SYS_SPLICE: {
            int in_fd = (int)d1, out_fd = (int)d3;
            uint32_t off_in_u = d2, off_out_u = d4, len = d5, sflags = a0;
            bool nonblk_f = (sflags & 2U) != 0;
            ofile_t *oin = proc_get_of(p, in_fd), *oout = proc_get_of(p, out_fd);
            if (!oin || !oout) { res = -EBADF; break; }
            if (oin->kind == OF_PIPE_W || oin->kind == OF_FIFO_W || oin->kind == OF_DIR ||
                oout->kind == OF_PIPE_R || oout->kind == OF_FIFO_R || oout->kind == OF_DIR) {
                res = -EBADF; break;
            }
            bool in_pipe = (oin->kind == OF_PIPE_R || oin->kind == OF_FIFO_R);
            bool out_pipe = (oout->kind == OF_PIPE_W || oout->kind == OF_FIFO_W);
            if (!in_pipe && !out_pipe) { res = -EINVAL; break; }
            if ((in_pipe && off_in_u) || (out_pipe && off_out_u)) { res = -ESPIPE; break; }
            if (in_pipe && out_pipe && oin->pipe_idx == oout->pipe_idx) { res = -EINVAL; break; }
            if ((oin->kind == OF_FILE || oin->kind == OF_MEMFD) && (oin->flags & L_O_ACCMODE) == L_O_WRONLY) {
                res = -EBADF; break;
            }
            if ((oout->kind == OF_FILE || oout->kind == OF_MEMFD) && (oout->flags & L_O_ACCMODE) == L_O_RDONLY) {
                res = -EBADF; break;
            }
            if (len == 0) { res = 0; break; }
            uint64_t in_pos = oin->pos, out_pos = oout->pos;
            if (off_in_u) {
                int64_t so = 0;
                if (u_copy_from(p, &so, off_in_u, 8) != 0) { res = -EFAULT; break; }
                if (so < 0) { res = -EINVAL; break; }
                in_pos = (uint64_t)so;
            }
            if (off_out_u) {
                int64_t so = 0;
                if (u_copy_from(p, &so, off_out_u, 8) != 0) { res = -EFAULT; break; }
                if (so < 0) { res = -EINVAL; break; }
                out_pos = (uint64_t)so;
            }
            pipe_t *pin = NULL, *pout = NULL;
            if (in_pipe) {
                pin = &g_pipes[oin->pipe_idx];
                bool has_pw = (oin->kind == OF_FIFO_R && oin->aux_idx >= 0 &&
                               oin->aux_idx < MAX_NAMED_FIFOS &&
                               g_named_fifos[oin->aux_idx].used &&
                               g_named_fifos[oin->aux_idx].waiting_writers > 0);
                if (pin->count == 0) {
                    if (pin->writers == 0 && !has_pw) { res = 0; break; }
                    if (nonblk_f || (oin->flags & L_O_NONBLOCK)) { res = -EAGAIN; break; }
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_PIPE, oin->pipe_idx);
                    if (ntf) return ntf;
                    if (proc_has_unmasked_pending(p)) {
                        p->restart_d0 = nr;
                        p->restartable_syscall = 1;
                        res = -EINTR;
                    } else {
                        res = -EAGAIN;
                    }
                    break;
                }
            }
            if (out_pipe) {
                pout = &g_pipes[oout->pipe_idx];
                bool has_pr = (oout->kind == OF_FIFO_W && oout->aux_idx >= 0 &&
                               oout->aux_idx < MAX_NAMED_FIFOS &&
                               g_named_fifos[oout->aux_idx].used &&
                               g_named_fifos[oout->aux_idx].waiting_readers > 0);
                if (pout->readers == 0 && !has_pr) {
                    proc_set_sig_pending(p, 13 /* SIGPIPE */);
                    res = -EPIPE; break;
                }
                if (PIPE_BUF_SZ - pout->count == 0) {
                    if (nonblk_f || (oout->flags & L_O_NONBLOCK)) { res = -EAGAIN; break; }
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_PIPE, oout->pipe_idx);
                    if (ntf) return ntf;
                    if (proc_has_unmasked_pending(p)) {
                        p->restart_d0 = nr;
                        p->restartable_syscall = 1;
                        res = -EINTR;
                    } else {
                        res = -EAGAIN;
                    }
                    break;
                }
            }
            uint32_t max_ch = (len < 32768U) ? len : 32768U;
            if (in_pipe && pin->count < max_ch) max_ch = pin->count;
            if (out_pipe && (PIPE_BUF_SZ - pout->count) < max_ch) max_ch = PIPE_BUF_SZ - pout->count;
            uint8_t *tmp = (uint8_t *)k68_malloc(max_ch);
            if (!tmp) { res = -ENOMEM; break; }

            uint32_t rd = 0;
            bool blk_io = false;
            int32_t err = 0;
            if (in_pipe) {
                uint32_t pos = pin->rpos;
                uint32_t done = 0;
                while (done < max_ch) {
                    uint32_t ch = PIPE_BUF_SZ - pos;
                    if (ch > max_ch - done) ch = max_ch - done;
                    k68_memcpy(tmp + done, pin->buf + pos, ch);
                    pos = (pos + ch) % PIPE_BUF_SZ;
                    done += ch;
                }
                rd = done;
            } else if (oin->kind == OF_DEV_NULL) {
                rd = 0;
            } else if (oin->kind == OF_DEV_ZERO) {
                k68_memset(tmp, 0, max_ch);
                rd = max_ch;
            } else if (oin->kind == OF_DEV_URANDOM) {
                csprng_fill(tmp, max_ch);
                rd = max_ch;
            } else if (oin->kind == OF_PROC_MEM || oin->kind == OF_MEMFD || (oin->kind == OF_FILE && oin->detached)) {
                if (oin->vdata && in_pos < oin->vlen) {
                    uint32_t avail = oin->vlen - (uint32_t)in_pos;
                    rd = (max_ch < avail) ? max_ch : avail;
                    k68_memcpy(tmp, oin->vdata + in_pos, rd);
                }
            } else if (oin->kind == OF_FILE) {
                if (vfs_read_at(oin->path, in_pos, tmp, max_ch, &rd) != 0) err = -EIO;
            } else if (oin->kind == OF_SOCKET) {
                uint32_t lim = max_ch < 4096U ? max_ch : 4096U;
                int r = bsd_recvfrom_nb(oin->sock_id, tmp, lim, 0, NULL, NULL);
                if (r < 0) {
                    int e = bsd_errno();
                    if (e == EAGAIN && !nonblk_f && !(oin->flags & L_O_NONBLOCK)) blk_io = true;
                    err = -e;
                } else {
                    rd = (uint32_t)r;
                }
            } else if (oin->kind == OF_UNIX_SOCK) {
                unix_sock_t *u = usock_get(oin->sock_id);
                if (!u) err = -EBADF;
                else if (u->shut_rd) rd = 0;
                else if (u->type != L_SOCK_STREAM) {
                    if (u->rx_cnt < 4U) {
                        if (!nonblk_f && !u->nonblock && !(oin->flags & L_O_NONBLOCK)) blk_io = true;
                        err = -EAGAIN;
                    } else {
                        uint32_t lim = max_ch < 4096U ? max_ch : 4096U;
                        int r = usock_dgram_pop(u, NULL, tmp, lim, false);
                        if (r < 0) err = r;
                        else rd = (uint32_t)r;
                    }
                } else if (u->rx_cnt == 0) {
                    if (u->peer_fin) rd = 0;
                    else {
                        if (!nonblk_f && !u->nonblock && !(oin->flags & L_O_NONBLOCK)) blk_io = true;
                        err = -EAGAIN;
                    }
                } else {
                    uint32_t lim = max_ch < u->rx_cnt ? max_ch : u->rx_cnt;
                    rd = usock_rx_pop(u, tmp, lim, false);
                }
            } else {
                err = -EINVAL;
            }

            if (err != 0) {
                k68_free(tmp);
                if (blk_io) {
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                    if (proc_has_unmasked_pending(p)) {
                        p->restart_d0 = nr;
                        p->restartable_syscall = 1;
                        res = -EINTR;
                    } else {
                        res = -EAGAIN;
                    }
                } else {
                    res = err;
                }
                break;
            }
            if (rd == 0) { k68_free(tmp); res = 0; break; }

            uint32_t wr = 0;
            if (oout->kind == OF_DEV_NULL || oout->kind == OF_DEV_ZERO || oout->kind == OF_DEV_URANDOM) {
                wr = rd;
            } else if (oout->kind == OF_DEV_FULL) {
                err = -ENOSPC;
            } else if (oout->kind == OF_TTY) {
                for (uint32_t k = 0; k < rd; k++) {
                    if ((g_tty_oflag & L_OPOST) && (g_tty_oflag & L_ONLCR) && tmp[k] == '\n') kcon_putc('\n');
                    else kcon_putc((char)tmp[k]);
                }
                wr = rd;
            } else if (out_pipe) {
                uint32_t done = 0;
                while (done < rd) {
                    uint32_t ch = PIPE_BUF_SZ - pout->wpos;
                    if (ch > rd - done) ch = rd - done;
                    k68_memcpy(pout->buf + pout->wpos, tmp + done, ch);
                    pout->wpos = (pout->wpos + ch) % PIPE_BUF_SZ;
                    pout->count += ch;
                    done += ch;
                }
                wake_pipe_waiters(oout->pipe_idx);
                wr = done;
            } else if (oout->kind == OF_FILE && !oout->detached) {
                if (!off_out_u && (oout->flags & L_O_APPEND)) {
                    fs_stat_t st;
                    if (vfs_stat(oout->path, &st) == 0) out_pos = st.size;
                }
                int wrc = vfs_write_at(oout->path, out_pos, tmp, rd, &wr);
                if (wrc != 0 && wr == 0) err = (wrc < 0) ? wrc : -EIO;
            } else if (oout->kind == OF_MEMFD || (oout->kind == OF_FILE && oout->detached)) {
                if (out_pos + rd > 16U * 1024U * 1024U) {
                    err = -ENOSPC;
                } else {
                    uint32_t end = (uint32_t)out_pos + rd;
                    if (end > oout->vcap) {
                        uint32_t nc = oout->vcap ? oout->vcap : 256U;
                        while (nc < end) nc *= 2U;
                        char *nb = (char *)k68_zalloc(nc);
                        if (!nb) err = -ENOMEM;
                        else {
                            if (oout->vdata && oout->vlen) k68_memcpy(nb, oout->vdata, oout->vlen);
                            if (oout->vdata) k68_free(oout->vdata);
                            oout->vdata = nb; oout->vcap = nc;
                        }
                    }
                    if (err == 0) {
                        k68_memcpy(oout->vdata + out_pos, tmp, rd);
                        if (end > oout->vlen) oout->vlen = end;
                        wr = rd;
                    }
                }
            } else if (oout->kind == OF_UNIX_SOCK) {
                unix_sock_t *u = usock_get(oout->sock_id);
                unix_sock_t *peer = u ? usock_get(u->peer) : NULL;
                if (!u) err = -EBADF;
                else if (!peer || u->shut_wr || u->peer_fin || peer->shut_rd) {
                    proc_set_sig_pending(p, 13);
                    err = -EPIPE;
                } else {
                    uint32_t lim = rd < 4096U ? rd : 4096U;
                    int s = (u->type != L_SOCK_STREAM) ? usock_dgram_push(peer, oout->sock_id, tmp, lim)
                                                      : usock_rx_push(peer, tmp, lim);
                    if (s < 0) {
                        if (s == -EAGAIN && !nonblk_f && !u->nonblock && !(oout->flags & L_O_NONBLOCK)) blk_io = true;
                        err = s;
                    } else {
                        wr = (uint32_t)s;
                    }
                }
            } else if (oout->kind == OF_SOCKET) {
                uint32_t lim = rd < 4096U ? rd : 4096U;
                int s = bsd_send(oout->sock_id, tmp, lim, 0);
                if (s < 0) {
                    int e = bsd_errno();
                    if (e == EPIPE) proc_set_sig_pending(p, 13);
                    if (e == EAGAIN && !nonblk_f && !(oout->flags & L_O_NONBLOCK)) blk_io = true;
                    err = -e;
                } else {
                    if (s > 0) wake_io_waiters();
                    wr = (uint32_t)s;
                }
            } else {
                err = -EINVAL;
            }
            k68_free(tmp);

            if (err != 0) {
                if (blk_io) {
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                    if (proc_has_unmasked_pending(p)) {
                        p->restart_d0 = nr;
                        p->restartable_syscall = 1;
                        res = -EINTR;
                    } else {
                        res = -EAGAIN;
                    }
                } else {
                    res = err;
                }
                break;
            }
            if (in_pipe && wr > 0) {
                pin->rpos = (pin->rpos + wr) % PIPE_BUF_SZ;
                pin->count -= wr;
                wake_pipe_waiters(oin->pipe_idx);
            }
            if (!in_pipe) {
                in_pos += wr;
                if (off_in_u) u_copy_to(p, off_in_u, &in_pos, 8);
                else oin->pos = in_pos;
            }
            if (!out_pipe) {
                out_pos += wr;
                if (off_out_u) u_copy_to(p, off_out_u, &out_pos, 8);
                else oout->pos = out_pos;
            }
            res = (int32_t)wr;
            break;
        }
        case SYS_SYNC_FILE_RANGE: {
            if (!proc_get_of(p, (int)d1)) { res = -EBADF; break; }
            res = vfs_sync_all(); break;
        }
        case SYS_TEE: {
            ofile_t *oin = proc_get_of(p, (int)d1), *oout = proc_get_of(p, (int)d2);
            uint32_t len = d3, sflags = d4;
            bool nonblk_f = (sflags & 2U) != 0;
            if (!oin || !oout) { res = -EBADF; break; }
            bool in_pipe = (oin->kind == OF_PIPE_R || oin->kind == OF_FIFO_R);
            bool out_pipe = (oout->kind == OF_PIPE_W || oout->kind == OF_FIFO_W);
            if (!in_pipe || !out_pipe || oin->pipe_idx == oout->pipe_idx) { res = -EINVAL; break; }
            if (len == 0) { res = 0; break; }
            pipe_t *pin = &g_pipes[oin->pipe_idx];
            pipe_t *pout = &g_pipes[oout->pipe_idx];
            bool has_pw = (oin->kind == OF_FIFO_R && oin->aux_idx >= 0 &&
                           oin->aux_idx < MAX_NAMED_FIFOS &&
                           g_named_fifos[oin->aux_idx].used &&
                           g_named_fifos[oin->aux_idx].waiting_writers > 0);
            bool has_pr = (oout->kind == OF_FIFO_W && oout->aux_idx >= 0 &&
                           oout->aux_idx < MAX_NAMED_FIFOS &&
                           g_named_fifos[oout->aux_idx].used &&
                           g_named_fifos[oout->aux_idx].waiting_readers > 0);
            if (pin->count == 0) {
                if (pin->writers == 0 && !has_pw) { res = 0; break; }
                if (nonblk_f || (oin->flags & L_O_NONBLOCK)) { res = -EAGAIN; break; }
                trapframe_t *ntf = cooperative_io_block(ci, WAIT_PIPE, oin->pipe_idx);
                if (ntf) return ntf;
                if (proc_has_unmasked_pending(p)) {
                    p->restart_d0 = nr;
                    p->restartable_syscall = 1;
                    res = -EINTR;
                } else {
                    res = -EAGAIN;
                }
                break;
            }
            if (pout->readers == 0 && !has_pr) {
                proc_set_sig_pending(p, 13 /* SIGPIPE */);
                res = -EPIPE; break;
            }
            uint32_t sp = PIPE_BUF_SZ - pout->count;
            if (sp == 0) {
                if (nonblk_f || (oout->flags & L_O_NONBLOCK)) { res = -EAGAIN; break; }
                trapframe_t *ntf = cooperative_io_block(ci, WAIT_PIPE, oout->pipe_idx);
                if (ntf) return ntf;
                if (proc_has_unmasked_pending(p)) {
                    p->restart_d0 = nr;
                    p->restartable_syscall = 1;
                    res = -EINTR;
                } else {
                    res = -EAGAIN;
                }
                break;
            }
            uint32_t n = len;
            if (pin->count < n) n = pin->count;
            if (sp < n) n = sp;
            uint32_t rpos = pin->rpos;
            for (uint32_t k = 0; k < n; k++) {
                pout->buf[pout->wpos] = pin->buf[rpos];
                rpos = (rpos + 1U) % PIPE_BUF_SZ;
                pout->wpos = (pout->wpos + 1U) % PIPE_BUF_SZ;
            }
            pout->count += n;
            wake_pipe_waiters(oout->pipe_idx);
            res = (int32_t)n;
            break;
        }

        case SYS_SCHED_YIELD: {
            int other = pick_runnable_other(ci);
            if (other >= 0) {
                p->tf.d[0] = 0;
                switch_to_proc(other);
                return deliver_pending_signals(other);
            }
            res = 0; break;
        }
        case SYS_FORK: {
            int child = do_fork_or_clone(ci, 0, 0, 0, 0, 0);
            res = (child < 0) ? child : (int32_t)g_procs[child].pid;
            break;
        }
        case SYS_VFORK: {
            int child = do_fork_or_clone(ci, L_CLONE_VFORK | L_CLONE_VM, 0, 0, 0, 0);
            if (child < 0) { res = child; break; }
            p->tf.d[0] = g_procs[child].pid;
            p->wait_vfork_child = child;
            p->wait_kind = WAIT_VFORK;
            p->state = PROC_WAITING;
            switch_to_proc(child);
            return deliver_pending_signals(child);
        }
        case SYS_CLONE: {
            int child = do_fork_or_clone(ci, d1, d2, d3, d5, d4);
            if (child < 0) { res = child; break; }
            if (d1 & L_CLONE_VFORK) {
                p->tf.d[0] = g_procs[child].pid;
                p->wait_vfork_child = child;
                p->wait_kind = WAIT_VFORK;
                p->state = PROC_WAITING;
                switch_to_proc(child);
                return deliver_pending_signals(child);
            }
            res = (int32_t)g_procs[child].pid;
            break;
        }

        case SYS_EXECVE:
        case SYS_EXECVEAT: {
            char path[256], px[512];
            int dfd = (nr == SYS_EXECVEAT) ? (int32_t)d1 : L_AT_FDCWD;
            uint32_t pu = (nr == SYS_EXECVEAT) ? d2 : d1;
            uint32_t au = (nr == SYS_EXECVEAT) ? d3 : d2;
            uint32_t eu = (nr == SYS_EXECVEAT) ? d4 : d3;
            uint32_t eflags = (nr == SYS_EXECVEAT) ? d5 : 0;
            if (eflags & ~(L_AT_EMPTY_PATH | L_AT_SYMLINK_NOFOLLOW)) { res = -EINVAL; break; }
            if (u_copy_str(p, path, pu, sizeof(path)) < 0) { res = -EFAULT; break; }
            const uint8_t *mem_buf = NULL; uint32_t mem_len = 0;
            if (nr == SYS_EXECVEAT && (eflags & L_AT_EMPTY_PATH) && path[0] == '\0') {
                ofile_t *ef = proc_get_of(p, dfd);
                if (!ef) { res = -EBADF; break; }
                if (ef->kind == OF_MEMFD || (ef->kind == OF_FILE && ef->detached)) {
                    mem_buf = (const uint8_t *)ef->vdata;
                    mem_len = ef->vlen;
                    k68_strncpy(px, ef->path[0] ? ef->path : "/memfd", sizeof(px) - 1);
                } else if (ef->kind == OF_FILE && ef->path[0]) {
                    k68_strncpy(px, ef->path, sizeof(px) - 1);
                } else { res = -EINVAL; break; }
            } else {
                resolve_proc_path(p, dfd, path, px, sizeof(px));
            }

            char **argv_k = (char **)k68_zalloc(1024U * sizeof(char *));
            char **envp_k = (char **)k68_zalloc(512U * sizeof(char *));
            char *tmp = (char *)k68_malloc(32768U);
            if (!argv_k || !envp_k || !tmp) {
                if (argv_k) k68_free(argv_k);
                if (envp_k) k68_free(envp_k);
                if (tmp) k68_free(tmp);
                res = -ENOMEM; break;
            }
            int argc = 0, envc = 0;
            if (au) {
                while (argc < 1023) {
                    uint32_t sp = 0;
                    if (u_copy_from(p, &sp, au + (uint32_t)argc * 4U, 4) != 0 || sp == 0) break;
                    if (u_copy_str(p, tmp, sp, 32768U) < 0) break;
                    size_t l = k68_strlen(tmp) + 1U;
                    argv_k[argc] = (char *)k68_malloc(l);
                    if (argv_k[argc]) k68_memcpy(argv_k[argc], tmp, l);
                    argc++;
                }
            }
            if (argc == 0) {
                size_t l = k68_strlen(px) + 1U;
                argv_k[0] = (char *)k68_malloc(l);
                if (argv_k[0]) k68_memcpy(argv_k[0], px, l);
                argc = 1;
            }
            if (eu) {
                while (envc < 511) {
                    uint32_t sp = 0;
                    if (u_copy_from(p, &sp, eu + (uint32_t)envc * 4U, 4) != 0 || sp == 0) break;
                    if (u_copy_str(p, tmp, sp, 32768U) < 0) break;
                    size_t l = k68_strlen(tmp) + 1U;
                    envp_k[envc] = (char *)k68_malloc(l);
                    if (envp_k[envc]) k68_memcpy(envp_k[envc], tmp, l);
                    envc++;
                }
            }
            k68_free(tmp);

            int erc = load_elf_into_proc_ex(p, px, mem_buf, mem_len, argc, argv_k, envc, envp_k, 0);
            for (int i = 0; i < argc; i++) if (argv_k[i]) k68_free(argv_k[i]);
            for (int i = 0; i < envc; i++) if (envp_k[i]) k68_free(envp_k[i]);
            k68_free(argv_k); k68_free(envp_k);
            if (erc != 0) { res = erc; break; }

            teardown_tgid_siblings(ci, p->tgid);
            /* Reset caught signal handlers to SIG_DFL (keep SIG_IGN!) */
            for (int s = 1; s <= 64; s++) {
                uint32_t h = fs_rd32be(p->sig_actions[s] + 0);
                if (h > 1U) k68_memset(p->sig_actions[s], 0, 20);
            }
            /* Close FD_CLOEXEC descriptors */
            {
                fd_table_t *ft = proc_fdtbl(p);
                if (ft) {
                    for (int i = 0; i < MAX_PROC_FDS; i++) {
                        if (ft->fd_cloexec[i]) proc_close_fd(p, i);
                    }
                }
            }
            wake_vfork_parent(p);
            if (p->ptraced) {
                p->state = PROC_STOPPED;
                p->stopped_sig = 5;
                wake_parent_for_child(p, p->parent_idx, true, false);
                int other = pick_runnable_other(ci);
                if (other >= 0) {
                    switch_to_proc(other);
                    return deliver_pending_signals(other);
                }
            }
            mmu68_switch_urp(p->urp);
            k68_restore_fpu(p->fpu_state);
            return &p->tf;
        }

        case SYS_WAITPID:
        case SYS_WAIT4:
        case SYS_WAITID: {
            int32_t target = (int32_t)d1;
            uint32_t st_uva = d2, opts = d3, ru_uva = (nr == SYS_WAIT4) ? d4 : 0;
            uint32_t info_uva = 0;
            if (nr == SYS_WAITID) {
                uint32_t idtype = d1, id = d2;
                info_uva = d3; opts = d4; ru_uva = d5; st_uva = 0;
                if (!(opts & (L_WEXITED | L_WSTOPPED | L_WCONTINUED))) { res = -EINVAL; break; }
                if (idtype == 0) target = -1;
                else if (idtype == 1) target = (int32_t)id;
                else if (idtype == 2) target = -(int32_t)id;
                else if (idtype == 3 /* P_PIDFD */) {
                    ofile_t *pof = proc_get_of(p, (int)id);
                    if (!pof) { res = -EBADF; break; }
                    if (pof->kind != OF_PIDFD) { res = -EINVAL; break; }
                    target = (int32_t)pof->pidfd_pid;
                } else { res = -EINVAL; break; }
            }
            bool has_child = false;
            int run_child = -1;
            for (int i = 0; i < MAX_PROCS; i++) {
                proc_t *c = &g_procs[i];
                if (c->state == PROC_FREE || c->is_thread || c->parent_idx != ci) continue;
                bool match = (target == -1) ||
                             (target == 0 && c->pgid == p->pgid) ||
                             (target < -1 && c->pgid == (uint32_t)(-target)) ||
                             (target > 0 && (uint32_t)target == c->tgid);
                if (!match) continue;
                has_child = true;
                if (c->state == PROC_ZOMBIE && (nr != SYS_WAITID || (opts & L_WEXITED))) {
                    uint32_t cpid = c->tgid, cst = c->exit_status;
                    if (ru_uva) { uint8_t ru[72]; fill_rusage(ru, c); u_copy_to(p, ru_uva, ru, sizeof(ru)); }
                    if (info_uva) {
                        uint8_t si[128]; k68_memset(si, 0, sizeof(si));
                        fs_wr32be(si + 0, 17);
                        fs_wr32be(si + 8, (cst & 0x7F) ? L_CLD_KILLED : L_CLD_EXITED);
                        fs_wr32be(si + 12, cpid);
                        fs_wr32be(si + 16, c->uid);
                        fs_wr32be(si + 20, (cst & 0x7F) ? (cst & 0x7F) : (cst >> 8));
                        u_copy_to(p, info_uva, si, 128);
                    }
                    if (!(nr == SYS_WAITID && (opts & L_WNOWAIT))) {
                        uint64_t now_r = k68_now_ms();
                        uint64_t cel = (now_r >= c->ru_start_ms) ? (now_r - c->ru_start_ms) : 0ULL;
                        p->child_ru_ms += cel + c->child_ru_ms;
                        k68_memset(c, 0, sizeof(proc_t));
                        c->fd_tbl_idx = -1;
                    }
                    if (st_uva) u_copy_to(p, st_uva, &cst, 4);
                    res = (nr == SYS_WAITID) ? 0 : (int32_t)cpid;
                    goto out_res;
                }
                if (c->state == PROC_STOPPED && (opts & L_WSTOPPED) && c->stopped_sig) {
                    uint32_t cpid = c->tgid, ssig = c->stopped_sig, cst = (ssig << 8) | 0x7FU;
                    if (info_uva) {
                        uint8_t si[128]; k68_memset(si, 0, sizeof(si));
                        fs_wr32be(si + 0, 17); fs_wr32be(si + 8, L_CLD_STOPPED);
                        fs_wr32be(si + 12, cpid); fs_wr32be(si + 16, c->uid);
                        fs_wr32be(si + 20, ssig);
                        u_copy_to(p, info_uva, si, 128);
                    }
                    if (!(nr == SYS_WAITID && (opts & L_WNOWAIT))) c->stopped_sig = 0;
                    if (st_uva) u_copy_to(p, st_uva, &cst, 4);
                    res = (nr == SYS_WAITID) ? 0 : (int32_t)cpid;
                    goto out_res;
                }
                if (c->continued && (opts & L_WCONTINUED)) {
                    uint32_t cpid = c->tgid, cst = 0xFFFFU;
                    if (info_uva) {
                        uint8_t si[128]; k68_memset(si, 0, sizeof(si));
                        fs_wr32be(si + 0, 17); fs_wr32be(si + 8, L_CLD_CONTINUED);
                        fs_wr32be(si + 12, cpid); fs_wr32be(si + 16, c->uid);
                        fs_wr32be(si + 20, 18U);
                        u_copy_to(p, info_uva, si, 128);
                    }
                    if (!(nr == SYS_WAITID && (opts & L_WNOWAIT))) c->continued = 0;
                    if (st_uva) u_copy_to(p, st_uva, &cst, 4);
                    res = (nr == SYS_WAITID) ? 0 : (int32_t)cpid;
                    goto out_res;
                }
                if (c->state == PROC_RUNNABLE && run_child < 0) run_child = i;
            }
            if (!has_child) { res = -ECHILD; break; }
            if (opts & 1U /* WNOHANG */) {
                if (info_uva) { uint8_t z[128]; k68_memset(z, 0, 128); u_copy_to(p, info_uva, z, 128); }
                res = 0; break;
            }
            p->wait_pid = target;
            p->wait_status_uva = st_uva;
            p->wait_rusage_uva = ru_uva;
            p->wait_options = opts;
            p->wait_pipe_idx = -1;
            p->wait_vfork_child = -1;
            p->wait_kind = WAIT_CHILD;
            p->state = PROC_WAITING;
            int next = (run_child >= 0) ? run_child : pick_runnable_other(ci);
            if (next >= 0) {
                switch_to_proc(next);
                return deliver_pending_signals(next);
            }
            /* Wait for child sleeping on timer/signal (no artificial 10s cap) */
            while (!proc_has_unmasked_pending(p) && pick_runnable_other(ci) < 0) {
                net_poll();
                check_timers_and_sleepers();
                bool chg = false;
                for (int i = 0; i < MAX_PROCS; i++) {
                    proc_t *c = &g_procs[i];
                    if (c->state != PROC_FREE && c->parent_idx == ci &&
                        (c->state == PROC_ZOMBIE || c->state == PROC_STOPPED || c->continued || c->state == PROC_RUNNABLE)) {
                        chg = true; break;
                    }
                }
                if (chg) break;
            }
            p->wait_kind = WAIT_NONE; p->state = PROC_RUNNABLE;
            if (proc_has_unmasked_pending(p)) {
                p->restartable_syscall = 1;
                p->restart_d0 = nr;
                res = -EINTR;
            } else {
                p->tf.pc -= 2;
                p->tf.d[0] = nr;
                return &p->tf;
            }
            break;
        }

        case SYS_SOCKETCALL: {
            static const uint8_t nargs_tbl[21] = { 0,3,3,3,2,3,3,3,4,4,4,6,6,2,5,5,3,3,4,5,4 };
            if (d1 < 1 || d1 > 20) { res = -ENOSYS; break; }
            uint32_t sc_args[6] = {0,0,0,0,0,0};
            if (u_copy_from(p, sc_args, d2, (size_t)nargs_tbl[d1] * 4U) != 0) { res = -EFAULT; break; }
            switch (d1) {
                case 1:  nr = SYS_SOCKET; break;
                case 2:  nr = SYS_BIND; break;
                case 3:  nr = SYS_CONNECT; break;
                case 4:  nr = SYS_LISTEN; break;
                case 5:  nr = SYS_ACCEPT4; sc_args[3] = 0; break;
                case 6:  nr = SYS_GETSOCKNAME; break;
                case 7:  nr = SYS_GETPEERNAME; break;
                case 8:  nr = SYS_SOCKETPAIR; break;
                case 9:  nr = SYS_SENDTO; sc_args[4] = 0; sc_args[5] = 0; break;
                case 10: nr = SYS_RECVFROM; sc_args[4] = 0; sc_args[5] = 0; break;
                case 11: nr = SYS_SENDTO; break;
                case 12: nr = SYS_RECVFROM; break;
                case 13: nr = SYS_SHUTDOWN; break;
                case 14: nr = SYS_SETSOCKOPT; break;
                case 15: nr = SYS_GETSOCKOPT; break;
                case 16: nr = SYS_SENDMSG; break;
                case 19: nr = SYS_RECVMMSG; break;
                case 20: nr = SYS_SENDMMSG; break;
                case 17: nr = SYS_RECVMSG; break;
                case 18: nr = SYS_ACCEPT4; break;
            }
            d1 = sc_args[0]; d2 = sc_args[1]; d3 = sc_args[2];
            d4 = sc_args[3]; d5 = sc_args[4]; a0 = sc_args[5];
            goto sock_dispatch;
        }

        case SYS_SOCKET:
        case SYS_SOCKETPAIR:
        case SYS_BIND:
        case SYS_CONNECT:
        case SYS_LISTEN:
        case SYS_ACCEPT4:
        case SYS_GETSOCKOPT:
        case SYS_SETSOCKOPT:
        case SYS_GETSOCKNAME:
        case SYS_GETPEERNAME:
        case SYS_SENDTO:
        case SYS_RECVFROM:
        case SYS_SENDMSG:
        case SYS_RECVMSG:
        case SYS_SHUTDOWN:
        sock_dispatch:
            if (nr == SYS_SOCKET) {
                fd_table_t *ft = proc_fdtbl(p);
                int fd = proc_alloc_fd(p, 0);
                if (!ft || fd < 0) { res = fd < 0 ? fd : -EMFILE; break; }
                int stype = (int)(d2 & 0x0FU);
                if (d1 == L_AF_NETLINK) {
                    int o = ofile_alloc(OF_NETLINK);
                    if (o < 0) { res = -ENFILE; break; }
                    g_ofiles[o].vdata = (char *)k68_zalloc(2048U);
                    if (!g_ofiles[o].vdata) { ofile_put(o); res = -ENOMEM; break; }
                    g_ofiles[o].vcap = 2048U;
                    g_ofiles[o].vlen = 0U;
                    g_ofiles[o].pos = 0U;
                    g_ofiles[o].flags = L_O_RDWR | ((d2 & 0x800U) ? L_O_NONBLOCK : 0);
                    ft->fds[fd] = (int16_t)o;
                    ft->fd_cloexec[fd] = (d2 & 0x80000U) ? 1 : 0;
                    res = fd; break;
                }
                if (d1 == L_AF_UNIX) {
                    if (stype != L_SOCK_STREAM && stype != L_SOCK_DGRAM && stype != L_SOCK_SEQPACKET) { res = -EOPNOTSUPP; break; }
                    int o = ofile_alloc(OF_UNIX_SOCK);
                    if (o < 0) { res = -ENFILE; break; }
                    int uid = usock_alloc(stype);
                    if (uid < 0) { ofile_put(o); res = -ENFILE; break; }
                    g_ofiles[o].sock_id = uid;
                    g_ofiles[o].flags = L_O_RDWR;
                    if (d2 & 0x800U) { g_ofiles[o].flags |= L_O_NONBLOCK; g_unix_socks[uid].nonblock = true; }
                    ft->fds[fd] = (int16_t)o;
                    ft->fd_cloexec[fd] = (d2 & 0x80000U) ? 1 : 0;
                    res = fd; break;
                }
                int o = ofile_alloc(OF_SOCKET);
                if (o < 0) { res = -ENFILE; break; }
                int sid = bsd_socket((int)d1, stype, (int)d3);
                if (sid < 0) { ofile_put(o); res = -bsd_errno(); break; }
                g_ofiles[o].sock_id = sid;
                g_ofiles[o].flags = L_O_RDWR;
                if (d2 & 0x800U) { g_ofiles[o].flags |= L_O_NONBLOCK; bsd_set_nonblock(sid, true); }
                ft->fds[fd] = (int16_t)o;
                ft->fd_cloexec[fd] = (d2 & 0x80000U) ? 1 : 0;
                res = fd;
            } else if (nr == SYS_SOCKETPAIR) {
                if (d1 != L_AF_UNIX) { res = -EAFNOSUPPORT; break; }
                int stype = (int)(d2 & 0x0FU);
                if (stype != L_SOCK_STREAM && stype != L_SOCK_DGRAM && stype != L_SOCK_SEQPACKET) { res = -EOPNOTSUPP; break; }
                fd_table_t *ft = proc_fdtbl(p);
                if (!ft) { res = -EMFILE; break; }
                int f0 = proc_alloc_fd(p, 0); if (f0 < 0) { res = f0; break; }
                ft->fds[f0] = 999;
                int f1 = proc_alloc_fd(p, 0); if (f1 < 0) { ft->fds[f0] = -1; res = f1; break; }
                int o0 = ofile_alloc(OF_UNIX_SOCK), o1 = ofile_alloc(OF_UNIX_SOCK);
                int u0 = usock_alloc(stype), u1 = usock_alloc(stype);
                if (o0 < 0 || o1 < 0 || u0 < 0 || u1 < 0) {
                    ft->fds[f0] = ft->fds[f1] = -1;
                    if (o0 >= 0) ofile_put(o0);
                    if (o1 >= 0) ofile_put(o1);
                    if (u0 >= 0) usock_close(u0);
                    if (u1 >= 0) usock_close(u1);
                    res = -ENFILE; break;
                }
                g_unix_socks[u0].peer = u1; g_unix_socks[u0].connected = true;
                g_unix_socks[u1].peer = u0; g_unix_socks[u1].connected = true;
                g_unix_socks[u0].peer_pid = g_unix_socks[u1].peer_pid = p->tgid;
                g_ofiles[o0].flags = g_ofiles[o1].flags = L_O_RDWR | ((d2 & 0x800U) ? L_O_NONBLOCK : 0);
                if (d2 & 0x800U) { g_unix_socks[u0].nonblock = g_unix_socks[u1].nonblock = true; }
                g_ofiles[o0].sock_id = u0; g_ofiles[o1].sock_id = u1;
                ft->fds[f0] = (int16_t)o0; ft->fds[f1] = (int16_t)o1;
                ft->fd_cloexec[f0] = ft->fd_cloexec[f1] = (d2 & 0x80000U) ? 1 : 0;
                int sv[2] = { f0, f1 };
                res = u_copy_to(p, d4, sv, 8);
                if (res < 0) { proc_close_fd(p, f0); proc_close_fd(p, f1); }
            } else if (nr == SYS_BIND || nr == SYS_CONNECT) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_NETLINK) { res = 0; break; }
                uint8_t sa[128]; uint32_t al = d3 > sizeof(sa) - 1 ? sizeof(sa) - 1 : d3;
                if (al < 3 || u_copy_from(p, sa, d2, al) != 0) { res = -EFAULT; break; }
                sa[al] = '\0';
                if (of->kind == OF_UNIX_SOCK) {
                    unix_sock_t *u = usock_get(of->sock_id);
                    if (!u) { res = -EBADF; break; }
                    char addr_k[108];
                    uint8_t plen = usock_parse_sa(sa, al, addr_k);
                    if (plen == 0) { res = -EINVAL; break; }
                    if (nr == SYS_BIND) {
                        if (usock_find_by_addr(addr_k, plen) >= 0) { res = -EADDRINUSE; break; }
                        k68_memcpy(u->path, addr_k, plen);
                        u->path_len = plen;
                        res = 0;
                    } else {
                        int srv_id = usock_find_by_addr(addr_k, plen);
                        unix_sock_t *srv = usock_get(srv_id);
                        if (!srv) { res = -ECONNREFUSED; break; }
                        if (u->type == L_SOCK_DGRAM) { u->peer = srv_id; u->connected = true; res = 0; break; }
                        if (!srv->listening || srv->accept_cnt >= 8) { res = -ECONNREFUSED; break; }
                        int cid = usock_alloc(srv->type);
                        if (cid < 0) { res = -ENFILE; break; }
                        g_unix_socks[cid].peer = of->sock_id;
                        g_unix_socks[cid].connected = true;
                        g_unix_socks[cid].peer_pid = p->tgid;
                        k68_memcpy(g_unix_socks[cid].path, srv->path, srv->path_len);
                        g_unix_socks[cid].path_len = srv->path_len;
                        u->peer = cid; u->connected = true; u->peer_pid = srv->peer_pid;
                        int tail = (srv->accept_head + srv->accept_cnt) % 8;
                        srv->accept_q[tail] = cid; srv->accept_cnt++;
                        wake_io_waiters();
                        res = 0;
                    }
                    break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                int rc = (nr == SYS_BIND) ? bsd_bind(of->sock_id, sa, al)
                                          : bsd_connect(of->sock_id, sa, al);
                if (nr == SYS_CONNECT && rc == 0) wake_io_waiters();
                res = (rc < 0) ? -bsd_errno() : 0;
            } else if (nr == SYS_LISTEN) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_UNIX_SOCK) {
                    unix_sock_t *u = usock_get(of->sock_id);
                    if (!u || (u->type != L_SOCK_STREAM && u->type != L_SOCK_SEQPACKET)) { res = -EOPNOTSUPP; break; }
                    u->listening = true; u->peer_pid = p->tgid; res = 0; break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                res = (bsd_listen(of->sock_id, (int)d2) < 0) ? -bsd_errno() : 0;
            } else if (nr == SYS_ACCEPT4) {
                fd_table_t *ft = proc_fdtbl(p);
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!ft || !of) { res = -EBADF; break; }
                if (of->kind == OF_UNIX_SOCK) {
                    unix_sock_t *u = usock_get(of->sock_id);
                    if (!u || !u->listening) { res = -EINVAL; break; }
                    if (u->accept_cnt == 0) {
                        if (u->nonblock || (of->flags & L_O_NONBLOCK)) { res = -EAGAIN; break; }
                        trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                        if (ntf) return ntf;
                        res = -EAGAIN; break;
                    }
                    int cid = u->accept_q[u->accept_head];
                    u->accept_head = (u->accept_head + 1) % 8;
                    u->accept_cnt--;
                    int nfd = proc_alloc_fd(p, 0), no = ofile_alloc(OF_UNIX_SOCK);
                    if (nfd < 0 || no < 0) { usock_close(cid); if (no >= 0) ofile_put(no); res = -EMFILE; break; }
                    g_ofiles[no].sock_id = cid;
                    g_ofiles[no].flags = L_O_RDWR;
                    if (d4 & 0x800U) { g_ofiles[no].flags |= L_O_NONBLOCK; g_unix_socks[cid].nonblock = true; }
                    ft->fds[nfd] = (int16_t)no;
                    ft->fd_cloexec[nfd] = (d4 & 0x80000U) ? 1 : 0;
                    if (d2 && d3) {
                        uint8_t sa[4]; fs_wr16be(sa, L_AF_UNIX); sa[2] = sa[3] = 0;
                        uint32_t al = 2;
                        u_copy_to(p, d2, sa, 2); u_copy_to(p, d3, &al, 4);
                    }
                    res = nfd; break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                uint8_t sa[128]; uint32_t al = sizeof(sa);
                if (d3) u_copy_from(p, &al, d3, 4);
                if (al > sizeof(sa)) al = sizeof(sa);
                int csid = bsd_accept_nb(of->sock_id, sa, d2 ? &al : NULL);
                if (csid < 0 && bsd_errno() == EAGAIN) {
                    if (!(of->flags & L_O_NONBLOCK)) {
                        trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                        if (ntf) return ntf;
                        csid = bsd_accept(of->sock_id, sa, d2 ? &al : NULL);
                    }
                }
                if (csid < 0) { res = -bsd_errno(); break; }
                int nfd = proc_alloc_fd(p, 0), no = ofile_alloc(OF_SOCKET);
                if (nfd < 0 || no < 0) { bsd_close_socket(csid); if (no >= 0) ofile_put(no); res = -EMFILE; break; }
                g_ofiles[no].sock_id = csid;
                g_ofiles[no].flags = L_O_RDWR;
                if (d4 & 0x800U) { g_ofiles[no].flags |= L_O_NONBLOCK; bsd_set_nonblock(csid, true); }
                ft->fds[nfd] = (int16_t)no;
                ft->fd_cloexec[nfd] = (d4 & 0x80000U) ? 1 : 0;
                if (d2 && al) u_copy_to(p, d2, sa, al);
                if (d3) u_copy_to(p, d3, &al, 4);
                res = nfd;
            } else if (nr == SYS_SENDTO) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_NETLINK) {
                    res = netlink_handle_req(p, of, d2, d3);
                    break;
                }
                if (of->kind == OF_UNIX_SOCK) {
                    bool wb = false;
                    uint8_t mh[28]; k68_memset(mh, 0, sizeof(mh));
                    uint32_t iov[2] = { d2, d3 };
                    /* Build inline via direct push */
                    unix_sock_t *u = usock_get(of->sock_id);
                    if (!u) { res = -EBADF; break; }
                    unix_sock_t *peer = usock_get(u->peer);
                    if (d5 && a0 >= 3) {
                        uint8_t sa[112]; uint32_t al = a0 > sizeof(sa) - 1 ? sizeof(sa) - 1 : a0;
                        if (u_copy_from(p, sa, d5, al) != 0) { res = -EFAULT; break; }
                        char addr_k[108];
                        uint8_t plen = usock_parse_sa(sa, al, addr_k);
                        peer = usock_get(usock_find_by_addr(addr_k, plen));
                    }
                    if (!peer || peer->shut_rd || u->shut_wr || u->peer_fin) {
                        if (!(d4 & L_MSG_NOSIGNAL)) proc_set_sig_pending(p, 13);
                        res = -EPIPE; break;
                    }
                    uint32_t blen = d3 > 4096U ? 4096U : d3;
                    uint8_t *buf = (uint8_t *)k68_malloc(blen ? blen : 1);
                    if (!buf) { res = -ENOMEM; break; }
                    if (blen && u_copy_from(p, buf, d2, blen) != 0) { k68_free(buf); res = -EFAULT; break; }
                    res = (u->type != L_SOCK_STREAM) ? usock_dgram_push(peer, of->sock_id, buf, blen)
                                                     : usock_rx_push(peer, buf, blen);
                    k68_free(buf);
                    (void)mh; (void)iov; (void)wb;
                    if (res == -EAGAIN && !(u->nonblock || (of->flags & L_O_NONBLOCK) || (d4 & L_MSG_DONTWAIT))) {
                        trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                        if (ntf) return ntf;
                    }
                    break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                uint32_t blen = d3 > 16384U ? 16384U : d3;
                uint8_t *buf = (uint8_t *)k68_malloc(blen ? blen : 1);
                if (!buf) { res = -ENOMEM; break; }
                if (blen && u_copy_from(p, buf, d2, blen) != 0) { k68_free(buf); res = -EFAULT; break; }
                uint8_t sa[128]; uint32_t al = (d5 && a0) ? (a0 > sizeof(sa) ? sizeof(sa) : a0) : 0;
                if (al && u_copy_from(p, sa, d5, al) != 0) { k68_free(buf); res = -EFAULT; break; }
                int r = bsd_sendto(of->sock_id, buf, blen, d4, al ? sa : NULL, al);
                k68_free(buf);
                if (r > 0) wake_io_waiters();
                if (r < 0 && bsd_errno() == EPIPE && !(d4 & L_MSG_NOSIGNAL)) proc_set_sig_pending(p, 13);
                res = (r < 0) ? -bsd_errno() : r;
            } else if (nr == SYS_RECVFROM) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_NETLINK) {
                    int r = netlink_pop_buf(p, of, d2, d3, (d4 & L_MSG_PEEK) != 0);
                    if (r >= 0 && d5 && a0) {
                        uint8_t sa[12]; k68_memset(sa, 0, sizeof(sa));
                        fs_wr16be(sa, L_AF_NETLINK);
                        uint32_t sl = 12;
                        u_copy_to(p, d5, sa, 12); u_copy_to(p, a0, &sl, 4);
                    }
                    res = r; break;
                }
                if (of->kind == OF_UNIX_SOCK) {
                    unix_sock_t *u = usock_get(of->sock_id);
                    if (!u) { res = -EBADF; break; }
                    if (u->rx_cnt == 0) {
                        if (u->peer_fin || u->shut_rd) { res = 0; break; }
                        if (!(u->nonblock || (of->flags & L_O_NONBLOCK) || (d4 & L_MSG_DONTWAIT))) {
                            trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                            if (ntf) return ntf;
                        }
                        res = -EAGAIN; break;
                    }
                    uint32_t blen = d3 > 4096U ? 4096U : d3;
                    uint8_t *buf = (uint8_t *)k68_malloc(blen ? blen : 1);
                    if (!buf) { res = -ENOMEM; break; }
                    int fid = u->peer;
                    int r = (u->type != L_SOCK_STREAM) ? usock_dgram_pop(u, &fid, buf, blen, (d4 & L_MSG_PEEK) != 0)
                                                       : (int)usock_rx_pop(u, buf, blen, (d4 & L_MSG_PEEK) != 0);
                    if (r > 0 && u_copy_to(p, d2, buf, (size_t)r) != 0) { k68_free(buf); res = -EFAULT; break; }
                    k68_free(buf);
                    if (r >= 0 && d5 && a0) {
                        uint8_t sa[110];
                        uint32_t sl = usock_build_sa(usock_get(fid), sa);
                        u_copy_to(p, d5, sa, sl); u_copy_to(p, a0, &sl, 4);
                    }
                    res = r; break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                uint32_t blen = d3 > 16384U ? 16384U : d3;
                uint8_t *buf = (uint8_t *)k68_malloc(blen ? blen : 1);
                if (!buf) { res = -ENOMEM; break; }
                uint8_t sa[128]; uint32_t al = sizeof(sa);
                if (a0) u_copy_from(p, &al, a0, 4);
                if (al > sizeof(sa)) al = sizeof(sa);
                int r = bsd_recvfrom_nb(of->sock_id, buf, blen, d4, d5 ? sa : NULL, a0 ? &al : NULL);
                if (r < 0 && bsd_errno() == EAGAIN && !(of->flags & L_O_NONBLOCK) && !(d4 & L_MSG_DONTWAIT)) {
                    int other = pick_runnable_other(ci);
                    if (other >= 0) {
                        k68_free(buf);
                        trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                        if (ntf) return ntf;
                        res = -EAGAIN; break;
                    }
                    r = bsd_recvfrom(of->sock_id, buf, blen, d4, d5 ? sa : NULL, a0 ? &al : NULL);
                }
                if (r > 0 && u_copy_to(p, d2, buf, (size_t)r) != 0) { k68_free(buf); res = -EFAULT; break; }
                k68_free(buf);
                if (r >= 0 && d5 && al) u_copy_to(p, d5, sa, al);
                if (r >= 0 && a0) u_copy_to(p, a0, &al, 4);
                res = (r < 0) ? -bsd_errno() : r;
            } else if (nr == SYS_SENDMSG) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_NETLINK) {
                    res = do_netlink_sendmsg(p, of, d2);
                    break;
                }
                if (of->kind == OF_UNIX_SOCK) {
                    bool wb = false;
                    res = do_unix_sendmsg(p, of, d2, d3, &wb);
                    if (res == -EAGAIN && wb) {
                        trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                        if (ntf) return ntf;
                    }
                    break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                uint8_t mh[28];
                if (u_copy_from(p, mh, d2, sizeof(mh)) != 0) { res = -EFAULT; break; }
                uint32_t mn_uva = fs_rd32be(mh + 0), mn_len = fs_rd32be(mh + 4);
                uint32_t iov_uva = fs_rd32be(mh + 8), iov_len = fs_rd32be(mh + 12);
                uint8_t sa[128]; uint32_t al = 0;
                if (mn_uva && mn_len) {
                    al = mn_len > sizeof(sa) ? sizeof(sa) : mn_len;
                    if (u_copy_from(p, sa, mn_uva, al) != 0) { res = -EFAULT; break; }
                }
                int32_t tot = 0;
                for (uint32_t i = 0; i < iov_len && i < 32; i++) {
                    uint32_t iov[2];
                    if (u_copy_from(p, iov, iov_uva + i * 8U, 8) != 0) { tot = -EFAULT; break; }
                    if (!iov[1]) continue;
                    int32_t s = 0;
                    if (al > 0) {
                        uint32_t blen = iov[1] > 16384U ? 16384U : iov[1];
                        uint8_t *buf = (uint8_t *)k68_malloc(blen);
                        if (!buf) { s = -ENOMEM; }
                        else if (u_copy_from(p, buf, iov[0], blen) != 0) { k68_free(buf); s = -EFAULT; }
                        else {
                            int r = bsd_sendto(of->sock_id, buf, blen, d3, sa, al);
                            k68_free(buf);
                            s = (r < 0) ? -bsd_errno() : r;
                            if (s > 0) wake_io_waiters();
                        }
                    } else {
                        bool wb = false;
                        s = do_write_ofile(p, of, iov[0], iov[1], false, 0, &wb);
                    }
                    if (s < 0) { if (tot == 0) tot = s; break; }
                    tot += s;
                }
                res = tot;
            } else if (nr == SYS_RECVMSG) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_NETLINK) {
                    res = do_netlink_recvmsg(p, of, d2, d3);
                    break;
                }
                if (of->kind == OF_UNIX_SOCK) {
                    bool wb = false;
                    res = do_unix_recvmsg(p, of, d2, d3, &wb);
                    if (res == -EAGAIN && wb) {
                        trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                        if (ntf) return ntf;
                    }
                    break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                uint8_t mh[28];
                if (u_copy_from(p, mh, d2, sizeof(mh)) != 0) { res = -EFAULT; break; }
                uint32_t mn_uva = fs_rd32be(mh + 0), mn_len = fs_rd32be(mh + 4);
                uint32_t iov_uva = fs_rd32be(mh + 8), iov_len = fs_rd32be(mh + 12);
                uint8_t sa[128]; uint32_t al = (mn_len && mn_len < sizeof(sa)) ? mn_len : sizeof(sa);
                k68_memset(sa, 0, sizeof(sa));
                int32_t tot = 0; bool any_wb = false; bool got_addr = false;
                for (uint32_t i = 0; i < iov_len && i < 32; i++) {
                    uint32_t iov[2];
                    if (u_copy_from(p, iov, iov_uva + i * 8U, 8) != 0) { tot = -EFAULT; break; }
                    if (!iov[1]) continue;
                    int32_t r = 0;
                    if (mn_uva && mn_len) {
                        uint32_t blen = iov[1] > 16384U ? 16384U : iov[1];
                        uint8_t *buf = (uint8_t *)k68_malloc(blen);
                        if (!buf) { r = -ENOMEM; }
                        else {
                            uint32_t tal = al;
                            int rc = bsd_recvfrom_nb(of->sock_id, buf, blen, d3, sa, &tal);
                            if (rc > 0 && u_copy_to(p, iov[0], buf, (size_t)rc) != 0) { k68_free(buf); r = -EFAULT; }
                            else {
                                k68_free(buf);
                                if (rc >= 0) { al = tal; got_addr = true; r = rc; }
                                else { r = -bsd_errno(); if (r == -EAGAIN && !(of->flags & L_O_NONBLOCK)) any_wb = true; }
                            }
                        }
                    } else {
                        bool wb = false;
                        r = do_read_ofile(p, of, iov[0], iov[1], false, 0, &wb);
                        if (wb) any_wb = true;
                    }
                    if (r < 0) { if (tot == 0) tot = r; break; }
                    tot += r; if ((uint32_t)r < iov[1]) break;
                }
                if (tot == -EAGAIN && any_wb) {
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                }
                if (got_addr && mn_uva && mn_len) {
                    uint32_t cp = al < mn_len ? al : mn_len;
                    u_copy_to(p, mn_uva, sa, cp);
                    fs_wr32be(mh + 4, al);
                }
                fs_wr32be(mh + 20, 0); fs_wr32be(mh + 24, 0);
                u_copy_to(p, d2, mh, sizeof(mh));
                res = tot;
            } else if (nr == SYS_SHUTDOWN) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_UNIX_SOCK) {
                    unix_sock_t *u = usock_get(of->sock_id);
                    if (!u) { res = -EBADF; break; }
                    if (d2 == 0 || d2 == 2) u->shut_rd = true;
                    if (d2 == 1 || d2 == 2) {
                        u->shut_wr = true;
                        unix_sock_t *peer = usock_get(u->peer);
                        if (peer) peer->peer_fin = true;
                        wake_io_waiters();
                    }
                    res = 0; break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                int rc = bsd_shutdown(of->sock_id, (int)d2);
                if (rc == 0) wake_io_waiters();
                res = (rc < 0) ? -bsd_errno() : 0;
            } else if (nr == SYS_SETSOCKOPT) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_UNIX_SOCK || of->kind == OF_NETLINK) { res = 0; break; }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                uint8_t ov[16]; uint32_t ol = d5 > sizeof(ov) ? sizeof(ov) : d5;
                if (d4 && ol && u_copy_from(p, ov, d4, ol) != 0) { res = -EFAULT; break; }
                res = (bsd_setsockopt(of->sock_id, (int)d2, (int)d3, d4 ? ov : NULL, ol) < 0) ? -bsd_errno() : 0;
            } else if (nr == SYS_GETSOCKOPT) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_UNIX_SOCK || of->kind == OF_NETLINK) {
                    unix_sock_t *u = (of->kind == OF_UNIX_SOCK) ? usock_get(of->sock_id) : NULL;
                    uint32_t ol = 4;
                    if (d5) u_copy_from(p, &ol, d5, 4);
                    if (d2 == L_SOL_SOCKET && d3 == 3 /* SO_TYPE */ && d4 && ol >= 4) {
                        uint32_t t = (of->kind == OF_NETLINK) ? L_SOCK_DGRAM : (u ? (uint32_t)u->type : 1);
                        u_copy_to(p, d4, &t, 4); ol = 4;
                    } else if (d2 == L_SOL_SOCKET && d3 == 17 /* SO_PEERCRED */ && d4 && ol >= 12) {
                        uint32_t cr[3] = { u ? u->peer_pid : p->tgid, p->uid, p->gid };
                        u_copy_to(p, d4, cr, 12); ol = 12;
                    } else if (d4 && ol >= 4) { uint32_t z = 0; u_copy_to(p, d4, &z, 4); ol = 4; }
                    if (d5) u_copy_to(p, d5, &ol, 4);
                    res = 0; break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                uint8_t ov[16]; uint32_t ol = sizeof(ov);
                if (d5) u_copy_from(p, &ol, d5, 4);
                if (ol > sizeof(ov)) ol = sizeof(ov);
                int rc = bsd_getsockopt(of->sock_id, (int)d2, (int)d3, ov, &ol);
                if (rc == 0 && d4 && ol) u_copy_to(p, d4, ov, ol);
                if (rc == 0 && d5) u_copy_to(p, d5, &ol, 4);
                res = (rc < 0) ? -bsd_errno() : 0;
            } else if (nr == SYS_GETSOCKNAME || nr == SYS_GETPEERNAME) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (of->kind == OF_NETLINK) {
                    uint8_t sa[12]; k68_memset(sa, 0, sizeof(sa));
                    fs_wr16be(sa + 0, L_AF_NETLINK);
                    fs_wr32be(sa + 4, (nr == SYS_GETSOCKNAME) ? p->tgid : 0U);
                    uint32_t sl = 12;
                    if (d3) { uint32_t ul = 12; u_copy_from(p, &ul, d3, 4); if (d2) u_copy_to(p, d2, sa, ul < 12 ? ul : 12); u_copy_to(p, d3, &sl, 4); }
                    else if (d2) u_copy_to(p, d2, sa, 12);
                    res = 0; break;
                }
                if (of->kind == OF_UNIX_SOCK) {
                    unix_sock_t *u = usock_get(of->sock_id);
                    if (nr == SYS_GETPEERNAME) u = u ? usock_get(u->peer) : NULL;
                    uint8_t sa[110];
                    uint32_t sl = usock_build_sa(u, sa);
                    if (d2) u_copy_to(p, d2, sa, sl);
                    if (d3) u_copy_to(p, d3, &sl, 4);
                    res = 0; break;
                }
                if (of->kind != OF_SOCKET) { res = -EBADF; break; }
                uint8_t sa[128]; uint32_t al = sizeof(sa);
                if (d3) u_copy_from(p, &al, d3, 4);
                if (al > sizeof(sa)) al = sizeof(sa);
                int rc = (nr == SYS_GETSOCKNAME) ? bsd_getsockname(of->sock_id, sa, &al)
                                                 : bsd_getpeername(of->sock_id, sa, &al);
                if (rc == 0 && d2 && al) u_copy_to(p, d2, sa, al);
                if (rc == 0 && d3) u_copy_to(p, d3, &al, 4);
                res = (rc < 0) ? -bsd_errno() : 0;
            } else {
                res = -ENOSYS;
            }
            break;

        case SYS_AMIGA_LVO: {
            /* d1=op: 0..6 core Amiga/DT, 7..11 Workbench external window surface,
             *        12=open file/drawer, 13=get Downloads dir, 14=set Downloads dir, 15=DT ARGB decode */
            if (d1 == 0) {
                char nm[96]; nm[0] = '\0';
                if (u_copy_str(p, nm, d2, sizeof(nm)) < 0) { res = -EFAULT; break; }
                res = (int32_t)(uintptr_t)exec_open_library(nm, (ULONG)d3);
            } else if (d1 == 1) {
                if (d2) exec_close_library((struct Library *)(uintptr_t)d2);
                res = 0;
            } else if (d1 == 2) {
                if (!d2 || !d4) { res = -EINVAL; break; }
                uint32_t regs[14];
                if (u_copy_from(p, regs, d4, sizeof(regs)) != 0) { res = -EFAULT; break; }
                for (int i = 0; i < 14; i++) {
                    if ((d5 == 0xFFFFFFFFU || (d5 & (1U << i))) &&
                        regs[i] >= K68_POSIX_VA_BASE && regs[i] < K68_POSIX_VA_END) {
                        uint32_t pa = 0;
                        if (mmu68_translate_user(p->urp, regs[i], false, &pa) != 0) {
                            if (proc_demand_page(p, regs[i], false) == 0) {
                                (void)mmu68_translate_user(p->urp, regs[i], false, &pa);
                            }
                        }
                        if (pa) regs[i] = (uint32_t)(uintptr_t)k68_phys_to_kva(pa);
                    }
                }
                uint32_t rv = k68_call_lvo((void *)(uintptr_t)d2, (int32_t)d3, regs);
                (void)u_copy_to(p, d4, &rv, 4);
                res = (int32_t)rv;
            } else if (d1 == 3) {
                char img[256], hint[32], out_dev[32], out_mp[64];
                img[0] = hint[0] = out_dev[0] = out_mp[0] = '\0';
                if (u_copy_str(p, img, d2, sizeof(img)) < 0) { res = -EFAULT; break; }
                if (d3 && u_copy_str(p, hint, d3, sizeof(hint)) < 0) { res = -EFAULT; break; }
                int rc = vfs_mount_container(img, hint[0] ? hint : NULL, -1, false,
                                             out_dev, sizeof(out_dev), out_mp, sizeof(out_mp));
                if (rc == 0 && d4) {
                    (void)u_copy_to(p, d4, out_dev, 32);
                }
                res = rc;
            } else if (d1 == 4) {
                char dev[64]; dev[0] = '\0';
                if (u_copy_str(p, dev, d2, sizeof(dev)) < 0) { res = -EFAULT; break; }
                res = vfs_unmount(dev);
            } else if (d1 == 5) {
                char path[256]; path[0] = '\0';
                if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
                if (!d3) { res = -EINVAL; break; }
                dt_object_t *dto = NewDTObjectA(path, NULL);
                if (!dto) { res = -ENOENT; break; }
                struct {
                    uint32_t group_id, w, h, frames, pcm_rate, pcm_len, arc_count;
                    char base_name[36];
                } info;
                k68_memset(&info, 0, sizeof(info));
                info.group_id  = dto->dt_GroupID;
                info.w         = dto->pic_w;
                info.h         = dto->pic_h;
                info.frames    = (uint32_t)(dto->anim_count > 0 ? dto->anim_count : 0);
                info.pcm_rate  = dto->pcm_rate;
                info.pcm_len   = dto->pcm_len;
                info.arc_count = (uint32_t)(dto->arc_count > 0 ? dto->arc_count : 0);
                k68_strncpy(info.base_name, dto->dt_Type.dtn_Header.dth_BaseName, sizeof(info.base_name) - 1);
                DisposeDTObject(dto);
                res = (u_copy_to(p, d3, &info, sizeof(info)) == 0) ? 0 : -EFAULT;
            } else if (d1 == 6) {
                volatile uintptr_t abs4 = 4U;
                res = (int32_t)(*(volatile uint32_t *)abs4);
            } else if (d1 == 7) {
                char title[128]; title[0] = '\0';
                if (d2 && u_copy_str(p, title, d2, sizeof(title)) < 0) { res = -EFAULT; break; }
                if (!title[0]) k68_strcpy(title, "AmigaOS Window");
                ULONG req_w = (d3 >> 16) & 0xFFFFU;
                ULONG req_h = d3 & 0xFFFFU;
                int borderless = (d4 & 1U) != 0;
                int has_pos    = (d4 & 2U) != 0;
                int fixed_sz   = (d4 & 0x0008U) != 0;
                int scaled_sz  = (d4 & 0x0010U) != 0;
                int raw_rmb    = (d4 & 0x0020U) != 0;
                if (borderless) {
                    if (req_w < 64U) req_w = 64U;
                    if (req_h < 32U) req_h = 32U;
                    if (req_w > 1024U) req_w = 1024U;
                    if (req_h > 768U) req_h = 768U;
                } else {
                    if (req_w < 160U) req_w = 640U;
                    if (req_h < 120U) req_h = 400U;
                    if (req_w > 1002U) req_w = 1002U;
                    if (req_h > 712U) req_h = 712U;
                }
                int slot = -1;
                for (int i = 0; i < MAX_EXT_WINS; i++) if (!g_ext_wins[i].used) { slot = i; break; }
                if (slot < 0) { res = -EBUSY; break; }
                ULONG wx = (ULONG)(48 + slot * 20);
                ULONG wy = (ULONG)(28 + slot * 16);
                if (has_pos) {
                    long px = (long)(int16_t)((d5 >> 16) & 0xFFFFU);
                    long py = (long)(int16_t)(d5 & 0xFFFFU);
                    if (px < 0) px = 0;
                    if (py < 0) py = 0;
                    if ((ULONG)px + req_w > 1024U) px = (1024 > (long)req_w) ? (1024L - (long)req_w) : 0;
                    if ((ULONG)py + req_h > 768U)  py = (768  > (long)req_h) ? (768L  - (long)req_h) : 0;
                    wx = (ULONG)px;
                    wy = (ULONG)py;
                }
                wb_ext_win_t *ew = &g_ext_wins[slot];
                k68_memset(ew, 0, sizeof(*ew));
                ew->used = true;
                ew->scaled = (scaled_sz != 0);
                ew->owner_pid = p->tgid;
                ew->w = req_w;
                ew->h = req_h;
                ew->buf_cap = req_w * req_h * 4U;
                ew->buf = (ULONG *)exec_alloc_vec(ew->buf_cap, MEMF_PUBLIC);
                if (!ew->buf) { ew->buf_cap = 0; ew->used = false; res = -ENOMEM; break; }
                k68_memset(ew->buf, 0xFF, (size_t)(req_w * req_h * 4U));
                ULONG bw_pad = borderless ? 0U : (fixed_sz ? 8U : 22U);
                ULONG bh_pad = borderless ? 0U : (fixed_sz ? 24U : 36U);
                ULONG wflags = borderless
                    ? (WFLG_BORDERLESS | WFLG_ACTIVATE | WFLG_REPORTMOUSE)
                    : (WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_REPORTMOUSE | (fixed_sz ? 0U : WFLG_SIZEGADGET));
                if (raw_rmb) wflags |= WFLG_RMBTRAP;
                struct TagItem wt[9];
                int wti = 0;
                wt[wti].ti_Tag = WA_Left;   wt[wti].ti_Data = wx; wti++;
                wt[wti].ti_Tag = WA_Top;    wt[wti].ti_Data = wy; wti++;
                wt[wti].ti_Tag = WA_Width;  wt[wti].ti_Data = req_w + bw_pad; wti++;
                wt[wti].ti_Tag = WA_Height; wt[wti].ti_Data = req_h + bh_pad; wti++;
                wt[wti].ti_Tag = WA_Title;  wt[wti].ti_Data = (ULONG)(uintptr_t)title; wti++;
                wt[wti].ti_Tag = WA_Flags;  wt[wti].ti_Data = wflags; wti++;
                wt[wti].ti_Tag = WA_IDCMP;  wt[wti].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_VANILLAKEY | IDCMP_RAWKEY | IDCMP_NEWSIZE | IDCMP_MENUPICK | IDCMP_GADGETUP; wti++;
                if (d4 & 4U) { wt[wti].ti_Tag = WA_WindowMenu; wt[wti].ti_Data = 1; wti++; }
                wt[wti].ti_Tag = TAG_DONE;  wt[wti].ti_Data = 0;
                ew->win = OpenWindowTagList(NULL, wt);
                if (!ew->win) { exec_free_vec(ew->buf); ew->buf = NULL; ew->buf_cap = 0; ew->used = false; res = -ENOMEM; break; }
                ew->win->UserData = ew;
                ew->win->OnRedraw = ext_win_on_redraw;
                ew->win->OnEvent  = ext_win_on_event;
                ew->win->OnClose  = ext_win_on_close;
                intuition_redraw_window(ew->win);
                gfx_present();
                res = slot;
            } else if (d1 == 8) {
                int slot = (int)d2;
                if (slot < 0 || slot >= MAX_EXT_WINS || !g_ext_wins[slot].used || !g_ext_wins[slot].win) { res = -EBADF; break; }
                wb_ext_win_t *ew = &g_ext_wins[slot];
                if (ew->owner_pid != p->tgid) { res = -EPERM; break; }
                ULONG bw = d4, bh = d5;
                if (!d3 || bw == 0 || bh == 0 || bw > 1280U || bh > 1024U) { res = -EINVAL; break; }
                ULONG total_bytes = bw * bh * 4U;
                if (!ew->buf || total_bytes > ew->buf_cap) {
                    ULONG *nb = (ULONG *)exec_alloc_vec(total_bytes, MEMF_PUBLIC);
                    if (!nb && ew->buf) {
                        exec_free_vec(ew->buf);
                        ew->buf = NULL;
                        ew->buf_cap = 0;
                        nb = (ULONG *)exec_alloc_vec(total_bytes, MEMF_PUBLIC);
                    }
                    if (!nb) { res = -ENOMEM; break; }
                    if (ew->buf) exec_free_vec(ew->buf);
                    ew->buf = nb;
                    ew->buf_cap = total_bytes;
                }
                ew->w = bw;
                ew->h = bh;
                if (u_copy_from(p, ew->buf, d3, (size_t)total_bytes) != 0) { res = -EFAULT; break; }
                if (ew->win->WScreen && ew->win->WScreen->FirstWindow != ew->win) {
                    intuition_redraw_all();
                } else {
                    intuition_redraw_window(ew->win);
                }
                gfx_present();
                res = 0;
            } else if (d1 == 9) {
                int slot = (int)d2;
                if (slot < 0 || slot >= MAX_EXT_WINS || !g_ext_wins[slot].used) { res = -EBADF; break; }
                wb_ext_win_t *ew = &g_ext_wins[slot];
                if (!d3) { res = -EINVAL; break; }
                uint64_t t0 = k68_now_ms();
                do {
                    posix_pump_workbench_ui(true);
                    if (!ew->used) { res = -EBADF; break; }
                    if (ew->ev_cnt > 0) break;
                    int other = pick_runnable_other(ci);
                    if (other >= 0) {
                        p->tf.d[0] = 0;
                        switch_to_proc(other);
                        return deliver_pending_signals(other);
                    }
                } while (d4 > 0 && (k68_now_ms() - t0) < (uint64_t)d4);
                if (!ew->used) { res = -EBADF; break; }
                if (ew->ev_cnt > 0) {
                    ext_wb_ev_t ev = ew->evq[ew->ev_h];
                    ew->ev_h = (ew->ev_h + 1) % EXT_WIN_EV_CAP;
                    ew->ev_cnt--;
                    res = (u_copy_to(p, d3, &ev, sizeof(ev)) == 0) ? 1 : -EFAULT;
                } else {
                    res = 0;
                }
            } else if (d1 == 10) {
                int slot = (int)d2;
                if (slot < 0 || slot >= MAX_EXT_WINS || !g_ext_wins[slot].used || !g_ext_wins[slot].win) { res = -EBADF; break; }
                char title[128]; title[0] = '\0';
                if (u_copy_str(p, title, d3, sizeof(title)) < 0) { res = -EFAULT; break; }
                SetWindowTitles(g_ext_wins[slot].win, title, (STRPTR)-1);
                intuition_redraw_window(g_ext_wins[slot].win);
                gfx_present();
                res = 0;
            } else if (d1 == 11) {
                int slot = (int)d2;
                if (slot < 0 || slot >= MAX_EXT_WINS || !g_ext_wins[slot].used) { res = -EBADF; break; }
                if (g_ext_wins[slot].owner_pid != p->tgid) { res = -EPERM; break; }
                wb_ext_win_close_slot(slot);
                intuition_redraw_all();
                gfx_present();
                res = 0;
            } else if (d1 == 12) {
                char path[256]; path[0] = '\0';
                if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
                if (d3) wb_desktop_open_drawer(path);
                else wb_desktop_open_file(path);
                gfx_present();
                res = 0;
            } else if (d1 == 13) {
                if (!d2 || d3 == 0) { res = -EINVAL; break; }
                char dir[192]; dir[0] = '\0';
                if (d4) wb_downloads_get_posix_dir(dir, sizeof(dir));
                else k68_strncpy(dir, wb_downloads_get_dir(), sizeof(dir) - 1);
                uint32_t need = (uint32_t)k68_strlen(dir) + 1U;
                if (need > d3) need = d3;
                res = (u_copy_to(p, d2, dir, need) == 0) ? 0 : -EFAULT;
            } else if (d1 == 14) {
                char path[192]; path[0] = '\0';
                if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
                res = wb_downloads_relocate(path, d3 ? TRUE : FALSE);
            } else if (d1 == 15) {
                char path[256]; path[0] = '\0';
                if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
                if (!d3) { res = -EINVAL; break; }
                dt_object_t *dto = NewDTObjectA(path, NULL);
                if (!dto) { res = -ENOENT; break; }
                struct {
                    uint32_t group_id, w, h, frames, pcm_rate, pcm_len, arc_count;
                    char base_name[36];
                } info;
                k68_memset(&info, 0, sizeof(info));
                info.group_id = dto->dt_GroupID;
                info.w = dto->pic_w;
                info.h = dto->pic_h;
                info.frames = (uint32_t)(dto->anim_count > 0 ? dto->anim_count : 0);
                k68_strncpy(info.base_name, dto->dt_Type.dtn_Header.dth_BaseName, sizeof(info.base_name) - 1);
                int rrc = (u_copy_to(p, d3, &info, sizeof(info)) == 0) ? 0 : -EFAULT;
                if (rrc == 0 && d4 && dto->pic_argb && dto->pic_w && dto->pic_h) {
                    ULONG need = dto->pic_w * dto->pic_h * 4U;
                    if (need <= d5) {
                        if (u_copy_to(p, d4, dto->pic_argb, (size_t)need) != 0) rrc = -EFAULT;
                    } else {
                        rrc = -ENOSPC;
                    }
                }
                DisposeDTObject(dto);
                res = rrc;
            } else if (d1 == 24) {
                if (!d2) { res = -EINVAL; break; }
                struct {
                    uint32_t exec_free_bytes;
                    uint32_t exec_fast_bytes;
                    uint32_t hmem_total_mib;
                    uint32_t hmem_free_mib;
                    uint32_t hmem_bank_count;
                    uint32_t rad_count;
                    char     rad_path[32];
                } mi;
                k68_memset(&mi, 0, sizeof(mi));
                mi.exec_free_bytes = exec_avail_mem(MEMF_ANY);
                mi.exec_fast_bytes = exec_avail_mem(MEMF_FAST);
                k68_hmem_info_t hi;
                k68_hmem_get_info(&hi);
                mi.hmem_total_mib  = (uint32_t)(hi.total_bytes >> 20);
                mi.hmem_free_mib   = (uint32_t)(hi.free_bytes >> 20);
                mi.hmem_bank_count = hi.bank_count;
                mi.rad_count       = (uint32_t)hmem_rad_count();
                if (mi.rad_count > 0) k68_strcpy(mi.rad_path, "/mnt/rad0");
                res = (u_copy_to(p, d2, &mi, sizeof(mi)) == 0) ? 0 : -EFAULT;
            } else if (d1 == 25) {
                char path[256]; path[0] = '\0';
                if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
                dt_object_t *dto = NewDTObjectA(path, NULL);
                if (!dto) { res = -ENOENT; break; }
                struct {
                    uint32_t group_id, w, h, frames, pcm_rate, pcm_len, arc_count;
                    char base_name[36];
                } info;
                k68_memset(&info, 0, sizeof(info));
                info.group_id  = dto->dt_GroupID;
                info.w         = dto->pic_w;
                info.h         = dto->pic_h;
                info.frames    = (uint32_t)(dto->anim_count > 0 ? dto->anim_count : 0);
                info.pcm_rate  = dto->pcm_rate;
                info.pcm_len   = dto->pcm_len;
                info.arc_count = (uint32_t)(dto->arc_count > 0 ? dto->arc_count : 0);
                k68_strncpy(info.base_name, dto->dt_Type.dtn_Header.dth_BaseName, sizeof(info.base_name) - 1);
                int rrc = 0;
                if (d3 && u_copy_to(p, d3, &info, sizeof(info)) != 0) rrc = -EFAULT;
                if (rrc == 0 && d4 && d5 > 0) {
                    if (dto->text_buf && dto->text_len > 0) {
                        ULONG cp = dto->text_len;
                        if (cp >= d5) cp = d5 - 1U;
                        char z = '\0';
                        if (u_copy_to(p, d4, dto->text_buf, (size_t)cp) != 0 ||
                            u_copy_to(p, d4 + cp, &z, 1) != 0) {
                            rrc = -EFAULT;
                        } else {
                            rrc = (int)cp;
                        }
                    } else {
                        char z = '\0';
                        if (u_copy_to(p, d4, &z, 1) != 0) rrc = -EFAULT;
                    }
                }
                DisposeDTObject(dto);
                res = rrc;
            } else if (d1 == 26) {
                extern void wb_app_print_requester(const char *src_path, const ULONG *src_argb,
                                                   ULONG src_w, ULONG src_h,
                                                   const char *job_title, const void *prefs_override,
                                                   BOOL is_testpage, BOOL already_printed);
                int slot = (int)(int32_t)d2;
                if (slot >= 0) {
                    if (slot >= MAX_EXT_WINS || !g_ext_wins[slot].used || !g_ext_wins[slot].buf) {
                        res = -EBADF;
                        break;
                    }
                    wb_ext_win_t *ew = &g_ext_wins[slot];
                    char title[128];
                    title[0] = '\0';
                    if (d3) {
                        if (u_copy_str(p, title, d3, sizeof(title)) < 0) { res = -EFAULT; break; }
                    }
                    if (!title[0]) k68_strcpy(title, "AmigaWeb Page");
                    ULONG y0 = (ULONG)d4;
                    ULONG ch = (ULONG)d5;
                    if (y0 >= ew->h) y0 = 0;
                    if (ch == 0 || y0 + ch > ew->h) ch = ew->h - y0;
                    wb_app_print_requester(NULL, ew->buf + (size_t)y0 * (size_t)ew->w,
                                           ew->w, ch, title, NULL, FALSE, FALSE);
                    gfx_present();
                    res = 0;
                } else {
                    char path[256];
                    path[0] = '\0';
                    if (!d3 || u_copy_str(p, path, d3, sizeof(path)) < 0) { res = -EFAULT; break; }
                    if (!path[0]) { res = -EINVAL; break; }
                    wb_app_print_requester(path, NULL, 0, 0, NULL, NULL, FALSE, FALSE);
                    gfx_present();
                    res = 0;
                }
            } else if (d1 == 27) {
                /* AMIGA_LVO_REXX_SEND(port_name, cmd, res_out, res_cap) */
                char pname[48], cmd[256], rbuf[256];
                if (!d2 || !d3 ||
                    u_copy_str(p, pname, d2, sizeof(pname)) < 0 ||
                    u_copy_str(p, cmd, d3, sizeof(cmd)) < 0) { res = -EFAULT; break; }
                rbuf[0] = '\0';
                int want_res = (d4 && d5 > 0) ? 1 : 0;
                int rrc = arexx_send_to_port_ex(pname, cmd, want_res, rbuf, sizeof(rbuf));
                if (want_res) {
                    size_t rl = k68_strlen(rbuf);
                    if (rl >= (size_t)d5) rl = (size_t)d5 - 1U;
                    char z = '\0';
                    if (rl > 0 && u_copy_to(p, d4, rbuf, rl) != 0) { res = -EFAULT; break; }
                    if (u_copy_to(p, d4 + rl, &z, 1) != 0) { res = -EFAULT; break; }
                }
                res = rrc;
            } else if (d1 == 28) {
                /* AMIGA_LVO_REXX_EXEC(script_or_path, argstr, res_out, flags) */
                char *src = (char *)k68_malloc(4096U);
                char arg[256], rbuf[256];
                if (!src) { res = -ENOMEM; break; }
                src[0] = arg[0] = rbuf[0] = '\0';
                if (!d2 || u_copy_str(p, src, d2, 4096U) < 0) { k68_free(src); res = -EFAULT; break; }
                if (d3 && u_copy_str(p, arg, d3, sizeof(arg)) < 0) { k68_free(src); res = -EFAULT; break; }
                int is_file = (d5 & 0x80000000U) ? 1 : 0;
                uint32_t cap = d5 & 0xFFFFU;
                int rrc = is_file ? arexx_exec_file(src, arg, rbuf, sizeof(rbuf))
                                  : arexx_exec_string(src, arg, rbuf, sizeof(rbuf));
                k68_free(src);
                if (d4 && cap > 0) {
                    size_t rl = k68_strlen(rbuf);
                    if (rl >= (size_t)cap) rl = (size_t)cap - 1U;
                    char z = '\0';
                    if (rl > 0 && u_copy_to(p, d4, rbuf, rl) != 0) { res = -EFAULT; break; }
                    if (u_copy_to(p, d4 + rl, &z, 1) != 0) { res = -EFAULT; break; }
                }
                res = rrc;
            } else if (d1 == 29) {
                /* AMIGA_LVO_REXX_PORT_CTL: d2!=0 open(base, out, cap), d2==0 close(handle) */
                if (d2 == 0) {
                    int h = (int)(int32_t)d3;
                    if (h < 0 || h >= MAX_POSIX_REXX_PORTS || !g_posix_rx_ports[h].in_use) { res = -EBADF; break; }
                    if (g_posix_rx_ports[h].owner_pid != p->tgid) { res = -EPERM; break; }
                    posix_rexx_port_close_slot(h);
                    res = 0;
                } else {
                    char base[28];
                    if (u_copy_str(p, base, d2, sizeof(base)) < 0) { res = -EFAULT; break; }
                    int slot = -1;
                    for (int i = 0; i < MAX_POSIX_REXX_PORTS; i++) {
                        if (!g_posix_rx_ports[i].in_use) { slot = i; break; }
                    }
                    if (slot < 0) { res = -EMFILE; break; }
                    posix_rexx_port_t *rp = &g_posix_rx_ports[slot];
                    k68_memset(rp, 0, sizeof(*rp));
                    char up[28];
                    size_t ui = 0;
                    while (base[ui] && ui + 1U < sizeof(up)) {
                        char c = base[ui];
                        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
                        up[ui++] = c;
                    }
                    up[ui] = '\0';
                    int ok = 0;
                    for (int n = 1; n <= 99; n++) {
                        k68_snprintf(rp->name, sizeof(rp->name), "%s.%d", up, n);
                        if (!exec_find_port(rp->name)) { ok = 1; break; }
                    }
                    if (!ok) { res = -EEXIST; break; }
                    rp->mp = exec_create_port(rp->name, 0);
                    if (!rp->mp) { res = -ENOMEM; break; }
                    rp->in_use = 1;
                    rp->owner_pid = p->tgid;
                    (void)arexx_register_async_port(rp->mp);
                    if (d3 && d4 > 0) {
                        size_t nl = k68_strlen(rp->name);
                        if (nl >= (size_t)d4) nl = (size_t)d4 - 1U;
                        char z = '\0';
                        (void)u_copy_to(p, d3, rp->name, nl);
                        (void)u_copy_to(p, d3 + nl, &z, 1);
                    }
                    res = slot;
                }
            } else if (d1 == 30) {
                /* AMIGA_LVO_REXX_PORT_IO: d5==0 poll(h, cmd_out, cap), d5!=0 reply(h, res_str, 0, tag) */
                int h = (int)(int32_t)d2;
                if (h < 0 || h >= MAX_POSIX_REXX_PORTS || !g_posix_rx_ports[h].in_use) { res = -EBADF; break; }
                posix_rexx_port_t *rp = &g_posix_rx_ports[h];
                if (rp->owner_pid != p->tgid) { res = -EPERM; break; }
                if (d5 == 0) {
                    struct Message *m = rp->mp ? exec_get_msg(rp->mp) : NULL;
                    if (!m) { res = 0; break; }
                    struct RexxMsg *rm = (struct RexxMsg *)m;
                    if (!rxs_IsRexxMsg(rm)) { exec_reply_msg(m); res = 0; break; }
                    int ps = -1;
                    for (int k = 0; k < 4; k++) if (!rp->pending[k]) { ps = k; break; }
                    if (ps < 0) {
                        rm->rm_Result1 = 10; rm->rm_Result2 = 0;
                        exec_reply_msg(&rm->rm_Node);
                        res = 0; break;
                    }
                    rp->next_id = (rp->next_id & 0x7FFFU) + 1U;
                    rp->pending[ps] = rm;
                    rp->pending_ids[ps] = rp->next_id;
                    const char *cmd = rm->rm_Args[0] ? (const char *)rm->rm_Args[0] : "";
                    if (d3 && d4 > 0) {
                        size_t cl = k68_strlen(cmd);
                        if (cl >= (size_t)d4) cl = (size_t)d4 - 1U;
                        char z = '\0';
                        (void)u_copy_to(p, d3, cmd, cl);
                        (void)u_copy_to(p, d3 + cl, &z, 1);
                    }
                    res = (int32_t)rp->next_id;
                } else {
                    uint32_t mid = (d5 >> 16) & 0xFFFFU;
                    int16_t  rrc = (int16_t)(d5 & 0xFFFFU);
                    char rbuf[256]; rbuf[0] = '\0';
                    if (d3 && u_copy_str(p, rbuf, d3, sizeof(rbuf)) < 0) { res = -EFAULT; break; }
                    int found = 0;
                    for (int k = 0; k < 4; k++) {
                        if (rp->pending[k] && rp->pending_ids[k] == mid) {
                            struct RexxMsg *rm = (struct RexxMsg *)rp->pending[k];
                            rm->rm_Result1 = (LONG)rrc;
                            rm->rm_Result2 = 0;
                            if ((rm->rm_Action & RXFF_RESULT) && rbuf[0]) {
                                rm->rm_Result2 = (LONG)(uintptr_t)rxs_CreateArgstring(rbuf, (ULONG)k68_strlen(rbuf));
                            }
                            rm->rm_Node.mn_Node.ln_Type = 7;
                            exec_reply_msg(&rm->rm_Node);
                            rp->pending[k] = NULL;
                            rp->pending_ids[k] = 0;
                            found = 1;
                            break;
                        }
                    }
                    res = found ? 0 : -ENOENT;
                }
            } else if (d1 == 31) {
                /* AMIGA_LVO_CPU_QUERY: copy live PV_CPUCTL registers/counters to user struct */
                if (!d2) { res = -EINVAL; break; }
                struct {
                    uint32_t profile, fpu_mode, mmu_flags, compat_flags, cacr;
                    uint32_t cycles_lo, cycles_hi, insns_lo, insns_hi;
                } ci;
                k68_memset(&ci, 0, sizeof(ci));
                ci.profile      = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_PROFILE);
                ci.fpu_mode     = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_FPU_MODE);
                ci.mmu_flags    = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_MMU_FLAGS);
                ci.compat_flags = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_COMPAT);
                ci.cacr         = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_CACR);
                ci.cycles_lo    = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_CYCLES_LO);
                ci.cycles_hi    = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_CYCLES_HI);
                ci.insns_lo     = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_INSNS_LO);
                ci.insns_hi     = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_INSNS_HI);
                res = (u_copy_to(p, d2, &ci, sizeof(ci)) == 0) ? 0 : -EFAULT;
            } else if (d1 == 32) {
                /* AMIGA_LVO_AUDIO_CTL: subop d2: 0=play S16LE, 1=capture S16LE, 2=midi note, 3=midi stats */
                extern void ahi_play_pcm_s16le(uint32_t rate, const uint8_t *s16le_stereo, uint32_t bytes);
                extern uint32_t ahi_capture_pcm(uint8_t *dst, uint32_t max_bytes, uint32_t rate);
                extern void midi_send_test_note(uint8_t cable, uint8_t ch, uint8_t note, uint8_t vel);
                int subop = (int)d2;
                uint32_t ubuf = (uint32_t)d3;
                uint32_t ulen = (uint32_t)d4;
                uint32_t rate = (uint32_t)d5;
                if (rate < 4000U || rate > 48000U) rate = 22050U;
                if (subop == 0) {
                    if (!ubuf || ulen < 4U) { res = -EINVAL; break; }
                    if (ulen > 65536U) ulen = 65536U;
                    uint8_t *kb = (uint8_t *)k68_malloc(ulen);
                    if (!kb) { res = -ENOMEM; break; }
                    if (u_copy_from(p, kb, ubuf, ulen) != 0) { k68_free(kb); res = -EFAULT; break; }
                    ahi_play_pcm_s16le(rate, kb, ulen);
                    k68_free(kb);
                    res = (int)ulen;
                } else if (subop == 1) {
                    if (!ubuf || ulen < 4U) { res = -EINVAL; break; }
                    if (ulen > 65536U) ulen = 65536U;
                    uint8_t *kb = (uint8_t *)k68_malloc(ulen);
                    if (!kb) { res = -ENOMEM; break; }
                    uint32_t got = ahi_capture_pcm(kb, ulen, rate);
                    int cp = u_copy_to(p, ubuf, kb, got);
                    k68_free(kb);
                    res = (cp == 0) ? (int)got : -EFAULT;
                } else if (subop == 2) {
                    uint8_t note = (uint8_t)(ulen & 0x7FU);
                    uint8_t vel  = (uint8_t)((ulen >> 8) & 0x7FU);
                    uint8_t ch   = (uint8_t)(rate & 0x0FU);
                    if (vel == 0U) vel = 100U;
                    midi_send_test_note(0U, ch, note ? note : 60U, vel);
                    res = 0;
                } else if (subop == 3) {
                    res = 1; /* USB MIDI online */
                } else {
                    res = -EINVAL;
                }
            } else if (d1 == 33) {
                /* AMIGA_LVO_NET_CTL: subop 0=get info, 1=dns resolve */
                int subop = (int)d2;
                if (subop == 0) {
                    if (!d3) { res = -EINVAL; break; }
                    k68_net_info_t ni;
                    net_get_info(&ni);
                    struct {
                        uint32_t ip_be, mask_be, gw_be, dns_be;
                        uint8_t  mac[6];
                        uint8_t  link_up;
                        uint8_t  pad;
                        uint32_t mtu;
                    } out;
                    k68_memset(&out, 0, sizeof(out));
                    out.ip_be   = ni.ip_be;
                    out.mask_be = ni.mask_be;
                    out.gw_be   = ni.gw_be;
                    out.dns_be  = ni.dns_be;
                    k68_memcpy(out.mac, ni.mac, 6);
                    out.link_up = ni.link_up ? 1U : 0U;
                    out.mtu     = 1500U;
                    res = (u_copy_to(p, d3, &out, sizeof(out)) == 0) ? 0 : -EFAULT;
                } else if (subop == 1) {
                    char host[128];
                    if (!d3 || !d4 || u_copy_str(p, host, sizeof(host), d3) != 0) { res = -EFAULT; break; }
                    uint32_t ip_be = 0;
                    int rc = net_dns_resolve(host, &ip_be);
                    if (rc == 0) rc = (u_copy_to(p, d4, &ip_be, 4) == 0) ? 0 : -EFAULT;
                    res = rc;
                } else {
                    res = -EINVAL;
                }
            } else if (d1 == 34) {
                /* AMIGA_LVO_PRINTER_CTL: subop 0=get prefs/status, 1=print test page */
                int subop = (int)d2;
                if (subop == 0) {
                    if (!d3) { res = -EINVAL; break; }
                    k68_prn_prefs_t pp;
                    prn_get_prefs(&pp);
                    struct {
                        uint8_t driver_mode, transport, paper_size, orientation;
                        uint8_t quality, color_mode, copies, online;
                        uint16_t net_port, pad;
                    } st;
                    k68_memset(&st, 0, sizeof(st));
                    st.driver_mode = pp.driver_mode;
                    st.transport   = pp.transport;
                    st.paper_size  = pp.paper_size;
                    st.orientation = pp.orientation;
                    st.quality     = pp.quality;
                    st.color_mode  = pp.color_mode;
                    st.copies      = pp.copies ? pp.copies : 1U;
                    st.online      = 1U;
                    st.net_port    = pp.net_port;
                    res = (u_copy_to(p, d3, &st, sizeof(st)) == 0) ? 0 : -EFAULT;
                } else if (subop == 1) {
                    res = prn_print_test_page("/tmp/PrintSpool/pascal_test.pdf", NULL, NULL, 0, NULL, NULL, 0);
                } else {
                    res = -EINVAL;
                }
            } else if (d1 == 35) {
                /* AMIGA_LVO_SCANNER_CTL: subop 0=get prefs, 1=preview pixel count */
                int subop = (int)d2;
                if (subop == 0) {
                    if (!d3) { res = -EINVAL; break; }
                    scan_prefs_t sp;
                    scan_prefs_get(&sp);
                    struct {
                        uint8_t  driver_id, transport, color_mode, out_format;
                        uint16_t dpi, net_port;
                    } st;
                    k68_memset(&st, 0, sizeof(st));
                    st.driver_id  = sp.driver_id;
                    st.transport  = sp.transport;
                    st.color_mode = sp.color_mode;
                    st.out_format = sp.out_format;
                    st.dpi        = sp.dpi ? sp.dpi : 150U;
                    st.net_port   = sp.net_port;
                    res = (u_copy_to(p, d3, &st, sizeof(st)) == 0) ? 0 : -EFAULT;
                } else if (subop == 1) {
                    res = 320 * 240; /* fast preview pixel count */
                } else {
                    res = -EINVAL;
                }
            } else if (d1 == 36) {
                /* AMIGA_LVO_USB_ENUM: copy up to d3 USB device descriptors into d2 */
                struct usb_desc_min {
                    uint16_t vid, pid;
                    uint8_t  dev_class, port, online, pad;
                    char     name[32];
                };
                static const struct usb_desc_min udevs[5] = {
                    { 0x1B36, 0x000D, 0x09, 0, 1, 0, "xHCI 3.0 Root Hub" },
                    { 0x46F4, 0x0001, 0x08, 1, 1, 0, "QEMU USB Mass Storage (usb0)" },
                    { 0x1209, 0x6801, 0x01, 2, 1, 0, "AmigaOS Virtual USB-MIDI" },
                    { 0x1209, 0x6802, 0x06, 3, 1, 0, "AmigaOS Virtual USB-Scanner" },
                    { 0x0627, 0x0001, 0x03, 4, 1, 0, "USB HID Keyboard/Tablet" },
                };
                uint32_t maxn = (uint32_t)d3;
                if (!d2 || maxn == 0U) { res = 5; break; }
                if (maxn > 5U) maxn = 5U;
                res = (u_copy_to(p, d2, udevs, maxn * sizeof(struct usb_desc_min)) == 0) ? (int)maxn : -EFAULT;
            } else if (d1 == 37) {
                /* AMIGA_LVO_WB_WIN_CHROME: d2=handle, d3=subop, d4=arg1, d5=arg2 */
                int slot = (int)d2;
                int subop = (int)d3;
                if (slot < 0 || slot >= MAX_EXT_WINS || !g_ext_wins[slot].used || !g_ext_wins[slot].win) { res = -EBADF; break; }
                wb_ext_win_t *ew = &g_ext_wins[slot];
                if (ew->owner_pid != p->tgid) { res = -EPERM; break; }
                if (!ew->chrome) {
                    ew->chrome = (ext_win_chrome_t *)exec_alloc_vec(sizeof(ext_win_chrome_t), MEMF_PUBLIC);
                    if (!ew->chrome) { res = -ENOMEM; break; }
                    k68_memset(ew->chrome, 0, sizeof(ext_win_chrome_t));
                }
                ext_win_chrome_t *ch = ew->chrome;
                if (subop == 0) {
                    /* Set window-attached menu from amiga_wb_menu_spec_t */
                    typedef struct {
                        uint32_t attach_to_win;
                        uint32_t menu_count;
                        char     menu_titles[8][24];
                        uint32_t item_count;
                        struct {
                            uint16_t menu_idx;
                            uint16_t flags;
                            uint8_t  shortcut;
                            uint8_t  pad[3];
                            char     label[40];
                        } items[48];
                    } menu_spec_k_t;
                    if (!d4) {
                        res = win_tb_set_window_menu(ew->win, NULL, d5 != 0) ? 0 : -EINVAL;
                        break;
                    }
                    menu_spec_k_t *spec = (menu_spec_k_t *)exec_alloc_vec(sizeof(menu_spec_k_t), MEMF_PUBLIC);
                    if (!spec) { res = -ENOMEM; break; }
                    if (u_copy_from(p, spec, d4, sizeof(*spec)) != 0) {
                        exec_free_vec(spec);
                        res = -EFAULT;
                        break;
                    }
                    uint32_t mc = spec->menu_count > 8U ? 8U : spec->menu_count;
                    uint32_t ic = spec->item_count > 48U ? 48U : spec->item_count;
                    k68_memset(ch->menus, 0, sizeof(ch->menus));
                    k68_memset(ch->items, 0, sizeof(ch->items));
                    for (uint32_t m = 0; m < mc; m++) {
                        k68_strncpy(ch->menu_titles[m], spec->menu_titles[m], 23);
                        ch->menu_titles[m][23] = '\0';
                        ch->menus[m].MenuName = ch->menu_titles[m];
                        ch->menus[m].Flags = MENUENABLED;
                        if (m + 1U < mc) ch->menus[m].NextMenu = &ch->menus[m + 1U];
                    }
                    for (uint32_t i = 0; i < ic; i++) {
                        uint32_t mi = spec->items[i].menu_idx;
                        if (mi >= mc) continue;
                        struct MenuItem *it = &ch->items[i];
                        k68_strncpy(ch->item_labels[i], spec->items[i].label, 39);
                        ch->item_labels[i][39] = '\0';
                        uint16_t fl = spec->items[i].flags;
                        if (fl & 1U) {
                            it->mi_Label = NM_BARLABEL;
                            it->Flags = HIGHCOMP;
                        } else {
                            it->mi_Label = ch->item_labels[i];
                            it->Flags = ITEMTEXT | HIGHCOMP | ((fl & 2U) ? 0U : ITEMENABLED);
                            if (fl & 4U) it->Flags |= CHECKIT;
                            if (fl & 8U) it->Flags |= CHECKED;
                            if (fl & 16U) it->Flags |= MENUTOGGLE;
                            if (spec->items[i].shortcut) {
                                it->Flags |= COMMSEQ;
                                it->Command = spec->items[i].shortcut;
                            }
                        }
                        if (!ch->menus[mi].FirstItem) {
                            ch->menus[mi].FirstItem = it;
                        } else {
                            struct MenuItem *tail = ch->menus[mi].FirstItem;
                            while (tail->NextItem) tail = tail->NextItem;
                            tail->NextItem = it;
                        }
                    }
                    res = win_tb_set_window_menu(ew->win, mc ? &ch->menus[0] : NULL, spec->attach_to_win != 0) ? 0 : -EINVAL;
                    exec_free_vec(spec);
                } else if (subop == 1) {
                    /* Create & attach docked toolbar strip from amiga_wb_tb_strip_spec_t */
                    typedef struct {
                        uint32_t dock_edge;
                        uint16_t tile_w, tile_h, pad, gap;
                        uint32_t bg_argb;
                        uint32_t count;
                        struct {
                            uint16_t tile_id, menu_code, flags, gfx_type;
                            uint32_t gfx_ptr;
                            uint16_t gfx_w, gfx_h;
                            uint32_t accent_argb;
                            char     label[24];
                            char     tooltip[48];
                        } tiles[24];
                    } strip_spec_k_t;
                    if (!d4) { res = -EFAULT; break; }
                    strip_spec_k_t *sspec = (strip_spec_k_t *)exec_alloc_vec(sizeof(strip_spec_k_t), MEMF_PUBLIC);
                    if (!sspec) { res = -ENOMEM; break; }
                    if (u_copy_from(p, sspec, d4, sizeof(*sspec)) != 0) {
                        exec_free_vec(sspec);
                        res = -EFAULT;
                        break;
                    }
                    if (sspec->dock_edge > TB_DOCK_RIGHT) {
                        exec_free_vec(sspec);
                        res = -EINVAL;
                        break;
                    }
                    ext_win_free_tb_edge(ch, sspec->dock_edge);
                    struct TagItem stags[8];
                    int sti = 0;
                    stags[sti].ti_Tag = TBA_DockEdge;   stags[sti].ti_Data = sspec->dock_edge; sti++;
                    stags[sti].ti_Tag = TBA_TileWidth;  stags[sti].ti_Data = sspec->tile_w; sti++;
                    stags[sti].ti_Tag = TBA_TileHeight; stags[sti].ti_Data = sspec->tile_h; sti++;
                    stags[sti].ti_Tag = TBA_Padding;    stags[sti].ti_Data = sspec->pad; sti++;
                    stags[sti].ti_Tag = TBA_Spacing;    stags[sti].ti_Data = sspec->gap; sti++;
                    if (sspec->bg_argb) { stags[sti].ti_Tag = TBA_BgColor; stags[sti].ti_Data = sspec->bg_argb; sti++; }
                    stags[sti].ti_Tag = TAG_DONE; stags[sti].ti_Data = 0;
                    APTR strip = win_tb_create(stags);
                    if (!strip) { exec_free_vec(sspec); res = -ENOMEM; break; }
                    ch->tb_strips[sspec->dock_edge] = strip;
                    uint32_t cnt = sspec->count > 24U ? 24U : sspec->count;
                    for (uint32_t i = 0; i < cnt; i++) {
                        struct ToolbarTile tt;
                        k68_memset(&tt, 0, sizeof(tt));
                        tt.tile_id     = sspec->tiles[i].tile_id;
                        tt.menu_code   = sspec->tiles[i].menu_code;
                        tt.flags       = sspec->tiles[i].flags;
                        tt.gfx_type    = sspec->tiles[i].gfx_type;
                        tt.gfx_w       = sspec->tiles[i].gfx_w;
                        tt.gfx_h       = sspec->tiles[i].gfx_h;
                        tt.accent_argb = sspec->tiles[i].accent_argb;
                        tt.label       = sspec->tiles[i].label;
                        tt.tooltip     = sspec->tiles[i].tooltip;
                        if (tt.gfx_type == TBG_ARGB32 && sspec->tiles[i].gfx_ptr &&
                            tt.gfx_w > 0 && tt.gfx_h > 0 && tt.gfx_w <= 96 && tt.gfx_h <= 96) {
                            uint32_t bytes = (uint32_t)tt.gfx_w * (uint32_t)tt.gfx_h * 4U;
                            ULONG *kpx = (ULONG *)exec_alloc_vec(bytes, MEMF_PUBLIC);
                            if (kpx && u_copy_from(p, kpx, sspec->tiles[i].gfx_ptr, bytes) == 0) {
                                ch->tb_gfx[sspec->dock_edge][i] = kpx;
                                tt.gfx_data = kpx;
                            } else if (kpx) {
                                exec_free_vec(kpx);
                                tt.gfx_type = TBG_NONE;
                            }
                        } else if (tt.gfx_type == TBG_BUILTIN) {
                            tt.gfx_data = (APTR)(uintptr_t)sspec->tiles[i].gfx_ptr;
                        }
                        (void)win_tb_add_tile_struct(strip, &tt);
                    }
                    res = win_tb_attach(ew->win, strip, sspec->dock_edge) ? 0 : -EINVAL;
                    exec_free_vec(sspec);
                } else if (subop == 2) {
                    uint32_t edge = (uint32_t)d5;
                    if (edge > TB_DOCK_RIGHT) { res = -EINVAL; break; }
                    if (ch->tb_strips[edge] && win_rb_is_ribbon(ch->tb_strips[edge]))
                        (void)win_rb_detach(ew->win, edge);
                    else
                        (void)win_tb_detach(ew->win, edge);
                    ext_win_free_tb_edge(ch, edge);
                    res = 0;
                } else if (subop == 3) {
                    uint32_t edge = (uint32_t)d4;
                    res = win_tb_set_visible(ew->win, edge, d5 != 0) ? 0 : -EINVAL;
                } else if (subop == 4) {
                    uint32_t edge = ((uint32_t)d4 >> 16) & 0xFFFFU;
                    uint16_t tid  = (uint16_t)((uint32_t)d4 & 0xFFFFU);
                    if (edge > TB_DOCK_RIGHT || !ch->tb_strips[edge]) { res = -EINVAL; break; }
                    struct TagItem ut[2];
                    ut[0].ti_Tag = TBT_Flags; ut[0].ti_Data = (ULONG)d5;
                    ut[1].ti_Tag = TAG_DONE;  ut[1].ti_Data = 0;
                    res = (int)win_tb_set_tile_attrs(ch->tb_strips[edge], tid, ut);
                } else if (subop == 5) {
                    uint32_t edge = (uint32_t)d4;
                    uint16_t tid  = (uint16_t)d5;
                    res = win_tb_trigger_tile(ew->win, edge, tid) ? 0 : -ENOENT;
                } else if (subop == 6) {
                    int menu_idx = (int)d5;
                    intuition_open_win_menu(ew->win, menu_idx);
                    res = 0;
                } else if (subop == 7) {
                    struct IBox bx;
                    k68_memset(&bx, 0, sizeof(bx));
                    BOOL ok = win_tb_get_strip_rect(ew->win, (ULONG)d5, &bx);
                    int32_t out4[4];
                    out4[0] = bx.Left; out4[1] = bx.Top; out4[2] = bx.Width; out4[3] = bx.Height;
                    if (!d4 || u_copy_to(p, d4, out4, sizeof(out4)) != 0) { res = -EFAULT; break; }
                    res = ok ? 0 : -ENOENT;
                } else if (subop == 8) {
                    /* Create & attach ribbon.library tabbed toolbar/ribbon from amiga_wb_ribbon_spec_t */
                    typedef struct {
                        uint16_t tab_id, flags;
                        uint32_t accent_argb;
                        char     label[24];
                        char     tooltip[48];
                    } rb_tab_k_t;
                    typedef struct {
                        uint16_t tab_id, group_id, flags, pad;
                        char     label[24];
                    } rb_grp_k_t;
                    typedef struct {
                        uint16_t tab_id, group_id, item_id, menu_code;
                        uint16_t layout, flags, gfx_type, pad;
                        uint32_t gfx_ptr;
                        uint16_t gfx_w, gfx_h, min_w, radio_group;
                        uint32_t accent_argb;
                        char     label[24];
                        char     tooltip[48];
                    } rb_item_k_t;
                    typedef struct {
                        uint32_t    dock_edge, mode, display_style, bg_argb, accent_argb, flags;
                        uint32_t    tab_count;
                        rb_tab_k_t  tabs[8];
                        uint32_t    group_count;
                        rb_grp_k_t  groups[16];
                        uint32_t    item_count;
                        rb_item_k_t items[48];
                    } rb_spec_k_t;
                    if (!d4) { res = -EFAULT; break; }
                    rb_spec_k_t *rspec = (rb_spec_k_t *)exec_alloc_vec(sizeof(rb_spec_k_t), MEMF_PUBLIC);
                    if (!rspec) { res = -ENOMEM; break; }
                    if (u_copy_from(p, rspec, d4, sizeof(*rspec)) != 0) {
                        exec_free_vec(rspec);
                        res = -EFAULT;
                        break;
                    }
                    if (rspec->dock_edge > RB_DOCK_BOTTOM) {
                        exec_free_vec(rspec);
                        res = -EINVAL;
                        break;
                    }
                    ext_win_free_tb_edge(ch, rspec->dock_edge);
                    struct TagItem rtags[8];
                    int rti = 0;
                    rtags[rti].ti_Tag = RBA_Mode;         rtags[rti].ti_Data = rspec->mode; rti++;
                    rtags[rti].ti_Tag = RBA_DockEdge;     rtags[rti].ti_Data = rspec->dock_edge; rti++;
                    rtags[rti].ti_Tag = RBA_DisplayStyle; rtags[rti].ti_Data = rspec->display_style; rti++;
                    if (rspec->bg_argb)     { rtags[rti].ti_Tag = RBA_BgColor;     rtags[rti].ti_Data = rspec->bg_argb; rti++; }
                    if (rspec->accent_argb) { rtags[rti].ti_Tag = RBA_AccentColor; rtags[rti].ti_Data = rspec->accent_argb; rti++; }
                    if (rspec->flags)       { rtags[rti].ti_Tag = RBA_Flags;       rtags[rti].ti_Data = rspec->flags; rti++; }
                    rtags[rti].ti_Tag = TAG_DONE; rtags[rti].ti_Data = 0;
                    APTR rb = win_rb_create(rtags);
                    if (!rb) { exec_free_vec(rspec); res = -ENOMEM; break; }
                    ch->tb_strips[rspec->dock_edge] = rb;
                    uint32_t tc = rspec->tab_count > 8U ? 8U : rspec->tab_count;
                    for (uint32_t i = 0; i < tc; i++) {
                        struct TagItem tt[6];
                        int ti = 0;
                        rspec->tabs[i].label[23] = '\0';
                        rspec->tabs[i].tooltip[47] = '\0';
                        tt[ti].ti_Tag = RBT_ID;          tt[ti].ti_Data = rspec->tabs[i].tab_id; ti++;
                        tt[ti].ti_Tag = RBT_Label;       tt[ti].ti_Data = (IPTR)rspec->tabs[i].label; ti++;
                        tt[ti].ti_Tag = RBT_Flags;       tt[ti].ti_Data = rspec->tabs[i].flags; ti++;
                        if (rspec->tabs[i].accent_argb) { tt[ti].ti_Tag = RBT_AccentColor; tt[ti].ti_Data = rspec->tabs[i].accent_argb; ti++; }
                        if (rspec->tabs[i].tooltip[0])  { tt[ti].ti_Tag = RBT_Tooltip;     tt[ti].ti_Data = (IPTR)rspec->tabs[i].tooltip; ti++; }
                        tt[ti].ti_Tag = TAG_DONE; tt[ti].ti_Data = 0;
                        (void)win_rb_add_tab(rb, tt);
                    }
                    uint32_t gc = rspec->group_count > 16U ? 16U : rspec->group_count;
                    for (uint32_t i = 0; i < gc; i++) {
                        struct TagItem gt[4];
                        int gi = 0;
                        rspec->groups[i].label[23] = '\0';
                        gt[gi].ti_Tag = RBG_ID;    gt[gi].ti_Data = rspec->groups[i].group_id; gi++;
                        gt[gi].ti_Tag = RBG_Label; gt[gi].ti_Data = (IPTR)rspec->groups[i].label; gi++;
                        gt[gi].ti_Tag = RBG_Flags; gt[gi].ti_Data = rspec->groups[i].flags; gi++;
                        gt[gi].ti_Tag = TAG_DONE;  gt[gi].ti_Data = 0;
                        (void)win_rb_add_group(rb, rspec->groups[i].tab_id, gt);
                    }
                    uint32_t ic = rspec->item_count > 48U ? 48U : rspec->item_count;
                    uint32_t gfx_slot = 0U;
                    for (uint32_t i = 0; i < ic; i++) {
                        struct RibbonItem ri;
                        k68_memset(&ri, 0, sizeof(ri));
                        rspec->items[i].label[23] = '\0';
                        rspec->items[i].tooltip[47] = '\0';
                        ri.item_id     = rspec->items[i].item_id;
                        ri.menu_code   = rspec->items[i].menu_code;
                        ri.layout      = rspec->items[i].layout;
                        ri.flags       = rspec->items[i].flags;
                        ri.radio_group = rspec->items[i].radio_group;
                        ri.gfx_type    = rspec->items[i].gfx_type;
                        ri.gfx_w       = rspec->items[i].gfx_w;
                        ri.gfx_h       = rspec->items[i].gfx_h;
                        ri.min_w       = rspec->items[i].min_w;
                        ri.accent_argb = rspec->items[i].accent_argb;
                        ri.label       = rspec->items[i].label;
                        ri.tooltip     = rspec->items[i].tooltip;
                        if (ri.gfx_type == RBG_ARGB32 && rspec->items[i].gfx_ptr &&
                            gfx_slot < 24U && ri.gfx_w > 0 && ri.gfx_h > 0 && ri.gfx_w <= 64 && ri.gfx_h <= 64) {
                            uint32_t bytes = (uint32_t)ri.gfx_w * (uint32_t)ri.gfx_h * 4U;
                            ULONG *kpx = (ULONG *)exec_alloc_vec(bytes, MEMF_PUBLIC);
                            if (kpx && u_copy_from(p, kpx, rspec->items[i].gfx_ptr, bytes) == 0) {
                                ch->tb_gfx[rspec->dock_edge][gfx_slot++] = kpx;
                                ri.gfx_data = kpx;
                            } else {
                                if (kpx) exec_free_vec(kpx);
                                ri.gfx_type = RBG_NONE;
                            }
                        } else if (ri.gfx_type == RBG_BUILTIN) {
                            ri.gfx_data = (APTR)(uintptr_t)rspec->items[i].gfx_ptr;
                        }
                        (void)win_rb_add_item_struct(rb, rspec->items[i].tab_id, rspec->items[i].group_id, &ri);
                    }
                    res = win_rb_attach(ew->win, rb, rspec->dock_edge) ? 0 : -EINVAL;
                    exec_free_vec(rspec);
                } else if (subop == 9) {
                    uint32_t edge = (uint32_t)d4;
                    if (edge > RB_DOCK_BOTTOM || !ch->tb_strips[edge] || !win_rb_is_ribbon(ch->tb_strips[edge])) { res = -EINVAL; break; }
                    res = win_rb_set_active_tab(ch->tb_strips[edge], (UWORD)d5) ? 0 : -ENOENT;
                } else if (subop == 10) {
                    uint32_t edge = ((uint32_t)d4 >> 16) & 0xFFFFU;
                    uint16_t iid  = (uint16_t)((uint32_t)d4 & 0xFFFFU);
                    if (edge > RB_DOCK_BOTTOM || !ch->tb_strips[edge] || !win_rb_is_ribbon(ch->tb_strips[edge])) { res = -EINVAL; break; }
                    struct TagItem ut[2];
                    ut[0].ti_Tag = RBI_Flags; ut[0].ti_Data = (ULONG)d5;
                    ut[1].ti_Tag = TAG_DONE;  ut[1].ti_Data = 0;
                    res = (int)win_rb_set_item_attrs(ch->tb_strips[edge], iid, ut);
                } else if (subop == 11) {
                    uint32_t edge = (uint32_t)d4;
                    if (edge > RB_DOCK_BOTTOM || !ch->tb_strips[edge] || !win_rb_is_ribbon(ch->tb_strips[edge])) { res = -EINVAL; break; }
                    res = win_rb_trigger_item(ew->win, edge, (UWORD)d5) ? 0 : -ENOENT;
                } else if (subop == 12) {
                    uint32_t edge = (uint32_t)d4;
                    if (edge > RB_DOCK_BOTTOM || !ch->tb_strips[edge] || !win_rb_is_ribbon(ch->tb_strips[edge])) { res = -EINVAL; break; }
                    res = (int)win_rb_get_active_tab(ch->tb_strips[edge]);
                } else {
                    res = -EINVAL;
                }
                if (res == 0 && ((subop >= 0 && subop <= 3) || subop == 8) && ew->win) {
                    ext_wb_ev_t rev;
                    k68_memset(&rev, 0, sizeof(rev));
                    rev.type = EXT_EV_RESIZE;
                    rev.w = (ew->win->GZZWidth > 0) ? (uint32_t)ew->win->GZZWidth : 0U;
                    rev.h = (ew->win->GZZHeight > 0) ? (uint32_t)ew->win->GZZHeight : 0U;
                    ext_win_push_ev(ew, &rev);
                }
            } else if (d1 == 38) { /* AMIGA_LVO_GPU_BLT_CTL */
                int subop = (int)d2;
                if (subop == 0) {
                    struct GfxGPUInfo gi;
                    k68_memset(&gi, 0, sizeof(gi));
                    BOOL ok = gfx_query_gpu_info(&gi);
                    if (!d3 || u_copy_to(p, d3, &gi, sizeof(gi)) != 0) { res = -EFAULT; break; }
                    res = ok ? 0 : -ENODEV;
                } else if (subop == 1) {
                    struct { uint32_t dst_ptr, dst_stride; int32_t x, y, w, h; uint32_t color; } freq;
                    if (!d3 || u_copy_from(p, &freq, d3, sizeof(freq)) != 0) { res = -EFAULT; break; }
                    if (freq.w <= 0 || freq.h <= 0 || !freq.dst_ptr || !freq.dst_stride) { res = -EINVAL; break; }
                    uint64_t bytes = (uint64_t)(freq.y + freq.h - 1) * (uint64_t)freq.dst_stride * 4ULL +
                                     (uint64_t)(freq.x + freq.w) * 4ULL;
                    if (bytes > (4ULL << 20)) { res = -EINVAL; break; }
                    ULONG *kbuf = (ULONG *)exec_alloc_vec((ULONG)bytes, MEMF_PUBLIC);
                    if (!kbuf) { res = -ENOMEM; break; }
                    if (u_copy_from(p, kbuf, freq.dst_ptr, (size_t)bytes) != 0) { exec_free_vec(kbuf); res = -EFAULT; break; }
                    if (!gfx_pv_fill_rect(kbuf, freq.dst_stride, freq.x, freq.y, freq.w, freq.h, freq.color)) {
                        for (int32_t ry = 0; ry < freq.h; ry++) {
                            ULONG *row = kbuf + (ULONG)(freq.y + ry) * freq.dst_stride + (ULONG)freq.x;
                            for (int32_t rx = 0; rx < freq.w; rx++) row[rx] = freq.color;
                        }
                    }
                    int cerr = u_copy_to(p, freq.dst_ptr, kbuf, (size_t)bytes);
                    exec_free_vec(kbuf);
                    res = (cerr == 0) ? 0 : -EFAULT;
                } else if (subop == 2) {
                    struct { uint32_t src_ptr, src_stride; int32_t sx, sy; uint32_t dst_ptr, dst_stride; int32_t dx, dy, w, h; uint32_t op_param, key_argb; } breq;
                    if (!d3 || u_copy_from(p, &breq, d3, sizeof(breq)) != 0) { res = -EFAULT; break; }
                    if (breq.w <= 0 || breq.h <= 0 || !breq.src_ptr || !breq.dst_ptr) { res = -EINVAL; break; }
                    if (!breq.src_stride) breq.src_stride = (uint32_t)breq.w;
                    if (!breq.dst_stride) breq.dst_stride = (uint32_t)breq.w;
                    uint64_t sb = (uint64_t)(breq.sy + breq.h - 1) * (uint64_t)breq.src_stride * 4ULL +
                                  (uint64_t)(breq.sx + breq.w) * 4ULL;
                    uint64_t db = (uint64_t)(breq.dy + breq.h - 1) * (uint64_t)breq.dst_stride * 4ULL +
                                  (uint64_t)(breq.dx + breq.w) * 4ULL;
                    if (sb > (4ULL << 20) || db > (4ULL << 20)) { res = -EINVAL; break; }
                    ULONG *ks = (ULONG *)exec_alloc_vec((ULONG)sb, MEMF_PUBLIC);
                    ULONG *kd = (ULONG *)exec_alloc_vec((ULONG)db, MEMF_PUBLIC);
                    if (!ks || !kd) { if (ks) exec_free_vec(ks); if (kd) exec_free_vec(kd); res = -ENOMEM; break; }
                    if (u_copy_from(p, ks, breq.src_ptr, (size_t)sb) != 0 ||
                        u_copy_from(p, kd, breq.dst_ptr, (size_t)db) != 0) {
                        exec_free_vec(ks); exec_free_vec(kd); res = -EFAULT; break;
                    }
                    if (!gfx_pv_blit_argb(ks, breq.src_stride, breq.sx, breq.sy,
                                          kd, breq.dst_stride, breq.dx, breq.dy,
                                          breq.w, breq.h, breq.op_param, breq.key_argb)) {
                        for (int32_t ry = 0; ry < breq.h; ry++) {
                            const ULONG *sr = ks + (ULONG)(breq.sy + ry) * breq.src_stride + (ULONG)breq.sx;
                            ULONG *dr = kd + (ULONG)(breq.dy + ry) * breq.dst_stride + (ULONG)breq.dx;
                            for (int32_t rx = 0; rx < breq.w; rx++) dr[rx] = sr[rx];
                        }
                    }
                    int cerr = u_copy_to(p, breq.dst_ptr, kd, (size_t)db);
                    exec_free_vec(ks);
                    exec_free_vec(kd);
                    res = (cerr == 0) ? 0 : -EFAULT;
                } else {
                    res = -EINVAL;
                }
            } else if (d1 == 39) { /* AMIGA_LVO_MEM_INSPECT */
                int subop = (int)d2;
                typedef struct {
                    uint32_t pid, state, code_start, code_size, data_start, data_size, sp, pc;
                    char     name[32];
                } tmi_k_t;
                typedef struct {
                    int32_t  pid;
                    uint32_t addr, buf, len;
                } mrw_k_t;
                if (subop == 0) {
                    uint32_t maxn = (uint32_t)d4;
                    if (!d3 || maxn == 0U) { res = -EINVAL; break; }
                    if (maxn > 48U) maxn = 48U;
                    tmi_k_t *arr = (tmi_k_t *)exec_alloc_vec(maxn * (uint32_t)sizeof(tmi_k_t), MEMF_PUBLIC);
                    if (!arr) { res = -ENOMEM; break; }
                    k68_memset(arr, 0, maxn * sizeof(tmi_k_t));
                    uint32_t cnt = 0;
                    static const struct { uint32_t base, sz; const char *nm; } sys_regs[4] = {
                        { 0x00F80000U, 0x00080000U, "Kickstart31 ROM" },
                        { 0x00E00000U, 0x00180000U, "Kickstart31 ExtROM" },
                        { 0x00100000U, 0x00200000U, "Kernel RAM" },
                        { 0x00000000U, 0x00001000U, "Vectors/ExecBase" }
                    };
                    for (int s = 0; s < 4 && cnt < maxn; s++) {
                        tmi_k_t *t = &arr[cnt++];
                        t->pid = 0; t->state = 1;
                        t->code_start = sys_regs[s].base;
                        t->code_size  = sys_regs[s].sz;
                        t->pc = sys_regs[s].base;
                        k68_strncpy(t->name, sys_regs[s].nm, 31);
                    }
                    for (int i = 0; i < MAX_PROCS && cnt < maxn; i++) {
                        proc_t *q = &g_procs[i];
                        if (q->state == PROC_FREE || q->state == PROC_ZOMBIE) continue;
                        tmi_k_t *t = &arr[cnt++];
                        t->pid   = q->tgid ? q->tgid : q->pid;
                        t->state = (uint32_t)q->state;
                        t->pc    = q->tf.pc;
                        t->sp    = q->tf.usp;
                        t->data_start = q->brk_base;
                        t->data_size  = (q->brk_cur > q->brk_base) ? (q->brk_cur - q->brk_base) : 0U;
                        if (q->vmas) {
                            for (int vi = 0; vi < q->vma_count; vi++) {
                                if ((q->vmas[vi].prot & L_PROT_EXEC) && q->vmas[vi].end > q->vmas[vi].start) {
                                    t->code_start = q->vmas[vi].start;
                                    t->code_size  = q->vmas[vi].end - q->vmas[vi].start;
                                    break;
                                }
                            }
                        }
                        k68_strncpy(t->name, q->comm[0] ? q->comm : "proc", 31);
                    }
                    int cerr = (cnt > 0) ? u_copy_to(p, d3, arr, cnt * sizeof(tmi_k_t)) : 0;
                    exec_free_vec(arr);
                    res = (cerr == 0) ? (int32_t)cnt : -EFAULT;
                } else if (subop == 1 || subop == 2) {
                    mrw_k_t req;
                    if (!d3 || u_copy_from(p, &req, d3, sizeof(req)) != 0) { res = -EFAULT; break; }
                    uint32_t max_len = (subop == 1) ? 65536U : 4096U;
                    if (!req.buf || req.len == 0U) { res = 0; break; }
                    if (req.len > max_len) req.len = max_len;
                    uint8_t *kb = (uint8_t *)k68_malloc(req.len);
                    if (!kb) { res = -ENOMEM; break; }
                    if (subop == 2) {
                        if (u_copy_from(p, kb, req.buf, req.len) != 0) { k68_free(kb); res = -EFAULT; break; }
                    } else {
                        k68_memset(kb, 0, req.len);
                    }
                    proc_t *tr = NULL;
                    if (req.pid > 0) {
                        for (int i = 0; i < MAX_PROCS; i++) {
                            if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE &&
                                (g_procs[i].tgid == (uint32_t)req.pid || g_procs[i].pid == (uint32_t)req.pid)) {
                                tr = &g_procs[i]; break;
                            }
                        }
                        if (!tr) { k68_free(kb); res = -ENOENT; break; }
                    }
                    uint32_t done = 0;
                    for (uint32_t off = 0; off < req.len; off++) {
                        uint32_t va = req.addr + off;
                        if (va >= 0xFF000000U) break;
                        uint32_t pa = 0;
                        if (req.pid == 0) {
                            bool ok_rd = (va < 0x00300000U) ||
                                         (va >= 0x00E00000U && va < 0x00F80000U) ||
                                         (va >= 0x00F80000U && va < 0x01000000U) ||
                                         (va >= 0x01000000U && va < 0x04000000U);
                            bool ok_wr = (va >= 0x00100000U && va < 0x002D0000U) ||
                                         (va >= 0x01000000U && va < 0x04000000U);
                            if ((subop == 1 && !ok_rd) || (subop == 2 && !ok_wr)) break;
                            pa = va;
                        } else {
                            pa = mmu68_translate_pa(tr->urp, va);
                            if (pa == 0U || pa >= 0xFF000000U) break;
                        }
                        if (subop == 1) kb[off] = *(const volatile uint8_t *)(uintptr_t)pa;
                        else *(volatile uint8_t *)(uintptr_t)pa = kb[off];
                        done++;
                    }
                    if (subop == 1 && done > 0U) {
                        if (u_copy_to(p, req.buf, kb, done) != 0) { k68_free(kb); res = -EFAULT; break; }
                    }
                    k68_free(kb);
                    res = (int32_t)done;
                } else {
                    res = -EINVAL;
                }
            } else if (d1 == 40) { /* AMIGA_LVO_GFX_SCENE_CTL */
                extern int32_t gfx_scene_ctl(int32_t subop, uint32_t a1, uint32_t a2, uint32_t a3);
                int32_t subop = (int32_t)d2;
                if (subop == 0) { /* SCR_OPEN */
                    struct { int16_t l, t; uint16_t w, h, d, f; uint32_t did; char title[64]; } rq;
                    if (!d3 || u_copy_from(p, &rq, d3, sizeof(rq)) != 0) { res = -EFAULT; break; }
                    rq.title[63] = '\0';
                    res = gfx_scene_ctl(0, (uint32_t)(uintptr_t)&rq, 0, 0);
                } else if (subop == 1 || subop == 2 || subop == 3 || subop == 11 || subop == 14 || subop == 15 || subop == 21 || subop == 24 || subop == 25) {
                    res = gfx_scene_ctl(subop, d3, d4, d5);
                } else if (subop == 4) { /* SCR_SET_PALETTE */
                    struct { int32_t h; uint16_t sp, cnt; uint32_t ptr; } rq;
                    if (!d3 || u_copy_from(p, &rq, d3, sizeof(rq)) != 0) { res = -EFAULT; break; }
                    if (!rq.ptr || rq.cnt == 0 || rq.cnt > 256U) { res = -EINVAL; break; }
                    uint32_t nbytes = (uint32_t)rq.cnt * 4U;
                    void *kp = exec_alloc_vec(nbytes, MEMF_PUBLIC);
                    if (!kp) { res = -ENOMEM; break; }
                    if (u_copy_from(p, kp, rq.ptr, nbytes) != 0) { exec_free_vec(kp); res = -EFAULT; break; }
                    rq.ptr = (uint32_t)(uintptr_t)kp;
                    res = gfx_scene_ctl(4, (uint32_t)(uintptr_t)&rq, 0, 0);
                    exec_free_vec(kp);
                } else if (subop == 5) { /* SCR_BLIT_RECT */
                    struct { int32_t h; int16_t x, y; uint16_t w, hgt, fmt, pad; uint32_t ptr; } rq;
                    if (!d3 || u_copy_from(p, &rq, d3, sizeof(rq)) != 0) { res = -EFAULT; break; }
                    if (!rq.ptr || rq.w == 0 || rq.hgt == 0) { res = -EINVAL; break; }
                    uint32_t bpp = (rq.fmt == 0U) ? 4U : 1U;
                    uint32_t nbytes = (uint32_t)rq.w * (uint32_t)rq.hgt * bpp;
                    if (nbytes > 4U * 1024U * 1024U) { res = -EINVAL; break; }
                    void *kp = exec_alloc_vec(nbytes, MEMF_PUBLIC);
                    if (!kp) { res = -ENOMEM; break; }
                    if (u_copy_from(p, kp, rq.ptr, nbytes) != 0) { exec_free_vec(kp); res = -EFAULT; break; }
                    rq.ptr = (uint32_t)(uintptr_t)kp;
                    res = gfx_scene_ctl(5, (uint32_t)(uintptr_t)&rq, 0, 0);
                    exec_free_vec(kp);
                } else if (subop == 6) { /* SCR_QUERY_STACK */
                    uint32_t maxn = d4;
                    if (!d3 || maxn == 0U) { res = 0; break; }
                    if (maxn > 16U) maxn = 16U;
                    uint32_t nbytes = maxn * 88U;
                    void *kp = exec_alloc_vec(nbytes, MEMF_PUBLIC);
                    if (!kp) { res = -ENOMEM; break; }
                    k68_memset(kp, 0, nbytes);
                    res = gfx_scene_ctl(6, (uint32_t)(uintptr_t)kp, maxn, 0);
                    if (res > 0 && u_copy_to(p, d3, kp, (uint32_t)res * 88U) != 0) res = -EFAULT;
                    exec_free_vec(kp);
                } else if (subop == 7) { /* AMIGA_GFX_SCR_POLL_EVENT: d3=out_ev*, d4=handle, d5=wait_ms */
                    if (!d3) { res = -EINVAL; break; }
                    ext_wb_ev_t ev;
                    k68_memset(&ev, 0, sizeof(ev));
                    uint64_t t0 = k68_now_ms();
                    int rc = 0;
                    do {
                        posix_pump_workbench_ui(true);
                        rc = gfx_scene_ctl(7, (uint32_t)(uintptr_t)&ev, d4, 0);
                        if (rc != 0) break;
                        int other = pick_runnable_other(ci);
                        if (other >= 0) {
                            p->tf.d[0] = 0;
                            switch_to_proc(other);
                            return deliver_pending_signals(other);
                        }
                    } while (d5 > 0 && (k68_now_ms() - t0) < (uint64_t)d5);
                    if (rc > 0) {
                        res = (u_copy_to(p, d3, &ev, sizeof(ev)) == 0) ? 1 : -EFAULT;
                    } else {
                        res = rc;
                    }
                } else if (subop == 8) { /* AMIGA_GFX_SCR_IS_FRONT: d3=handle */
                    res = gfx_scene_ctl(8, d3, 0, 0);
                } else if (subop == 10) { /* SPR_ALLOC */
                    struct { int16_t rn; uint16_t w, h, d; uint32_t fl; int32_t sh; } rq;
                    if (!d3 || u_copy_from(p, &rq, d3, sizeof(rq)) != 0) { res = -EFAULT; break; }
                    res = gfx_scene_ctl(10, (uint32_t)(uintptr_t)&rq, 0, 0);
                } else if (subop == 12) { /* SPR_SET_PIXELS */
                    extern uint32_t gfx_scene_spr_buf_bytes(int32_t slot, uint16_t fmt);
                    struct { int32_t slot; uint16_t fmt, has_pal; uint32_t ptr, pal_ptr; } rq;
                    if (!d3 || u_copy_from(p, &rq, d3, sizeof(rq)) != 0) { res = -EFAULT; break; }
                    if (!rq.ptr) { res = -EINVAL; break; }
                    uint32_t req_bytes = gfx_scene_spr_buf_bytes(rq.slot, rq.fmt);
                    if (req_bytes == 0U || req_bytes > 128U * 128U * 4U) { res = -EINVAL; break; }
                    void *kp = exec_alloc_vec(req_bytes, MEMF_PUBLIC);
                    if (!kp) { res = -ENOMEM; break; }
                    if (u_copy_from(p, kp, rq.ptr, req_bytes) != 0) { exec_free_vec(kp); res = -EFAULT; break; }
                    uint32_t kpal[16];
                    if (rq.has_pal && rq.pal_ptr) {
                        if (u_copy_from(p, kpal, rq.pal_ptr, sizeof(kpal)) != 0) { exec_free_vec(kp); res = -EFAULT; break; }
                        rq.pal_ptr = (uint32_t)(uintptr_t)kpal;
                    }
                    rq.ptr = (uint32_t)(uintptr_t)kp;
                    res = gfx_scene_ctl(12, (uint32_t)(uintptr_t)&rq, 0, 0);
                    exec_free_vec(kp);
                } else if (subop == 13) { /* SPR_MOVE */
                    struct { int32_t slot; int16_t x, y, zp; uint8_t xr, yr; int32_t sh; } rq;
                    if (!d3 || u_copy_from(p, &rq, d3, sizeof(rq)) != 0) { res = -EFAULT; break; }
                    res = gfx_scene_ctl(13, (uint32_t)(uintptr_t)&rq, 0, 0);
                } else if (subop == 20) { /* BOB_CREATE */
                    struct { int32_t sh; uint16_t w, h, d, me, hit; int16_t zo; uint16_t pad; uint32_t fl; } rq;
                    if (!d3 || u_copy_from(p, &rq, d3, sizeof(rq)) != 0) { res = -EFAULT; break; }
                    res = gfx_scene_ctl(20, (uint32_t)(uintptr_t)&rq, 0, 0);
                } else if (subop == 22) { /* BOB_SET_PIXELS */
                    extern uint32_t gfx_scene_bob_buf_bytes(int32_t handle);
                    if (!d4) { res = -EINVAL; break; }
                    uint32_t req_bytes = gfx_scene_bob_buf_bytes((int32_t)d3);
                    if (req_bytes == 0U || req_bytes > 256U * 256U * 4U) { res = -EINVAL; break; }
                    void *kp = exec_alloc_vec(req_bytes, MEMF_PUBLIC);
                    if (!kp) { res = -ENOMEM; break; }
                    if (u_copy_from(p, kp, d4, req_bytes) != 0) { exec_free_vec(kp); res = -EFAULT; break; }
                    res = gfx_scene_ctl(22, d3, (uint32_t)(uintptr_t)kp, 0);
                    exec_free_vec(kp);
                } else if (subop == 23) { /* BOB_UPDATE */
                    struct { int32_t h; int16_t x, y, zo; uint16_t me, hit, vis; } rq;
                    if (!d3 || u_copy_from(p, &rq, d3, sizeof(rq)) != 0) { res = -EFAULT; break; }
                    res = gfx_scene_ctl(23, (uint32_t)(uintptr_t)&rq, 0, 0);
                } else {
                    res = -EINVAL;
                }
            } else if (d1 == 41) { /* AMIGA_LVO_WB_MENU_CTL */
                extern int wb_desktop_reload_menus(void);
                extern int wb_desktop_reset_menus(BOOL save_envarc);
                extern int wb_desktop_export_menus(const char *path);
                extern int wb_desktop_trigger_menu(int menu_idx, int item_idx, int sub_idx);
                extern int wb_desktop_show_menu(int menu_idx);
                int32_t subop = (int32_t)d2;
                if (subop == 0) res = wb_desktop_reload_menus();
                else if (subop == 1) res = wb_desktop_reset_menus(d3 ? TRUE : FALSE);
                else if (subop == 2) res = wb_desktop_export_menus("ENV:Sys/wbmenus.cfg");
                else if (subop == 3) res = wb_desktop_trigger_menu((int)(int32_t)d3, (int)(int32_t)d4, (int)(int32_t)d5);
                else if (subop == 4) res = wb_desktop_show_menu((int)(int32_t)d3);
                else res = -EINVAL;
            } else if (d1 == 42) { /* AMIGA_LVO_MESA_CTL */
                int32_t subop = (int32_t)d2;
                const uint32_t MBASE = 0xFF011000U;
                const uint32_t XBASE = 0xFF00E000U;
                if (subop == 0) {
                    uint32_t off = (uint32_t)d3 & 0xFCU;
                    res = (int32_t)*(volatile uint32_t *)(MBASE + off);
                } else if (subop == 1) {
                    uint32_t off = (uint32_t)d3 & 0xFCU;
                    if (off == 0x14U || off == 0x18U || off == 0x1CU || off == 0x78U ||
                        (off >= 0x28U && off <= 0x4CU) || off == 0x20U) {
                        *(volatile uint32_t *)(MBASE + off) = (uint32_t)d4;
                        res = (off == 0x20U) ? (int32_t)*(volatile uint32_t *)(MBASE + 0x24U) : 0;
                    } else {
                        res = -EPERM;
                    }
                } else if (subop == 2) {
                    uint32_t req[11];
                    if (!d3 || u_copy_from(p, req, d3, sizeof(req)) != 0) { res = -EFAULT; }
                    else {
                        uint32_t cmd = req[10] & 0x7FFFFFFFU;
                        uint32_t buf_sz = 0U, zbuf_sz = 0U, pkt_sz = 0U;
                        int buf_wr = 0, zbuf_wr = 0, pkt_wr = 0, bad = 0;
                        if (cmd == 1U || cmd == 9U) { /* QUERY_INFO / GET_STATS */
                            pkt_sz = (req[3] > 1024U) ? 1024U : req[3];
                            pkt_wr = 1;
                        } else if (cmd == 2U || cmd == 10U) { /* CLEAR / VK_CLEAR */
                            uint32_t st = req[6] ? req[6] : req[4];
                            buf_sz = st * req[5] * 4U; buf_wr = 1;
                            if (req[1]) { zbuf_sz = buf_sz; zbuf_wr = 1; }
                        } else if (cmd == 3U && req[0]) { /* FILL_RECT */
                            buf_sz = req[8] * req[3] * 4U; buf_wr = 1;
                        } else if (cmd == 5U || cmd == 11U) { /* DRAW_TRIS / VK_DRAW_TRIS */
                            uint32_t st = req[7] ? req[7] : req[4];
                            buf_sz = st * req[5] * 4U; buf_wr = 1;
                            if (req[1]) { zbuf_sz = buf_sz; zbuf_wr = 1; }
                            pkt_sz = req[3] * 72U; pkt_wr = 0;
                        } else if (cmd == 6U) { /* DRAW_LINES */
                            uint32_t st = req[7] ? req[7] : req[4];
                            buf_sz = st * req[5] * 4U; buf_wr = 1;
                            pkt_sz = req[3] * 24U; pkt_wr = 0;
                        } else if (cmd == 7U) { /* PRESENT_FB */
                            uint32_t st = req[8] ? req[8] : req[4];
                            buf_sz = st * req[5] * 4U; buf_wr = 0;
                        } else if (cmd == 12U) { /* MESA_CMD_X11WL_BLIT */
                            uint32_t dw = (req[4] >> 16) & 0xFFFFU, dh = req[4] & 0xFFFFU;
                            uint32_t sw = (req[5] >> 16) & 0xFFFFU, sh = req[5] & 0xFFFFU;
                            buf_sz = dw * dh * 4U; buf_wr = 1;
                            if (!(req[9] & 8U)) { pkt_sz = sw * sh * 4U; pkt_wr = 0; }
                        }
                        #define MESA_ENSURE(uva, sz, wr) do { \
                            if ((uva) && (sz)) { \
                                uint32_t _end = (uva) + (sz); \
                                if (_end < (uva)) { bad = 1; } \
                                else for (uint32_t _pg = PAGE_ALIGN_DOWN(uva); _pg < _end; _pg += PAGE_SZ) { \
                                    uint32_t _pa = 0U; \
                                    if (mmu68_translate_user(p->urp, _pg, (wr) != 0, &_pa) != 0) { \
                                        if (proc_demand_page(p, _pg, (wr) != 0) != 0) { bad = 1; break; } \
                                    } \
                                    if (_pg >= 0xFFFFF000U) break; \
                                } \
                            } \
                        } while (0)
                        MESA_ENSURE(req[0], buf_sz, buf_wr);
                        if (!bad) MESA_ENSURE(req[1], zbuf_sz, zbuf_wr);
                        if (!bad) MESA_ENSURE(req[2], pkt_sz, pkt_wr);
                        #undef MESA_ENSURE
                        if (bad) {
                            res = -EFAULT;
                        } else {
                            *(volatile uint32_t *)(MBASE + 0x28U) = req[0];
                            *(volatile uint32_t *)(MBASE + 0x2CU) = req[1];
                            *(volatile uint32_t *)(MBASE + 0x30U) = req[2];
                            *(volatile uint32_t *)(MBASE + 0x34U) = req[3];
                            *(volatile uint32_t *)(MBASE + 0x38U) = req[4];
                            *(volatile uint32_t *)(MBASE + 0x3CU) = req[5];
                            *(volatile uint32_t *)(MBASE + 0x40U) = req[6];
                            *(volatile uint32_t *)(MBASE + 0x44U) = req[7];
                            *(volatile uint32_t *)(MBASE + 0x48U) = req[8];
                            *(volatile uint32_t *)(MBASE + 0x4CU) = req[9];
                            *(volatile uint32_t *)(MBASE + 0x20U) = cmd | 0x80000000U;
                            res = (int32_t)*(volatile uint32_t *)(MBASE + 0x24U);
                        }
                    }
                } else if (subop == 3 || subop == 4) { /* authorize/revoke mesa3d.x64 (4) or x11wayland.x64 (5) */
                    uint32_t app_idx = (subop == 3) ? 4U : 5U;
                    *(volatile uint32_t *)(XBASE + 0x0CU) = app_idx;
                    *(volatile uint32_t *)(XBASE + 0x10U) = d3 ? 1U : 0U;
                    *(volatile uint32_t *)(XBASE + 0x08U) = 2U; /* AUTH */
                    if (d3 && d4) {
                        *(volatile uint32_t *)(XBASE + 0x0CU) = app_idx;
                        *(volatile uint32_t *)(XBASE + 0x10U) = (uint32_t)d4;
                        *(volatile uint32_t *)(XBASE + 0x08U) = 3U; /* CAPS */
                    }
                    res = (int32_t)*(volatile uint32_t *)(XBASE + 0x1CU);
                } else {
                    res = -EINVAL;
                }
            } else if (d1 == 43) { /* AMIGA_LVO_WB_WIN_RESIZE: d2=handle, d3=inner_w, d4=inner_h */
                int slot = (int)d2;
                if (slot < 0 || slot >= MAX_EXT_WINS || !g_ext_wins[slot].used || !g_ext_wins[slot].win) { res = -EBADF; break; }
                wb_ext_win_t *ew = &g_ext_wins[slot];
                if (ew->owner_pid != p->tgid) { res = -EPERM; break; }
                ULONG nw = d3, nh = d4;
                if (nw < 64U) nw = 64U;
                if (nh < 32U) nh = 32U;
                if (nw > 1002U) nw = 1002U;
                if (nh > 712U) nh = 712U;
                struct Window *w = ew->win;
                LONG ow = (LONG)nw + (LONG)w->BorderLeft + (LONG)w->BorderRight;
                LONG oh = (LONG)nh + (LONG)w->BorderTop + (LONG)w->BorderBottom;
                ChangeWindowBox(w, w->LeftEdge, w->TopEdge, ow, oh);
                intuition_redraw_all();
                gfx_present();
                res = 0;
            } else if (d1 == 50) { /* AMIGA_LVO_DT_DECODE_MEM: d2 = amiga_dt_mem_req_t* */
                if (!d2) { res = -EINVAL; break; }
                struct {
                    char     hint[64];
                    uint32_t in_ptr, in_len, out_group;
                    char     out_base[24], out_vcodec[24], out_acodec[24];
                    char     out_title[64], out_artist[64];
                    uint32_t out_w, out_h, out_orig_w, out_orig_h;
                    uint32_t out_fps, out_duration_ms, out_frames;
                    uint32_t out_pcm_rate, out_pcm_ch, out_pcm16_frames;
                    uint32_t pix_buf, pix_cap, max_frames;
                    uint32_t pcm_buf, pcm_cap;
                    uint32_t out_frames_copied, out_pcm_bytes_copied;
                } req;
                if (u_copy_from(p, &req, d2, sizeof(req)) != 0) { res = -EFAULT; break; }
                req.hint[sizeof(req.hint) - 1] = '\0';
                if (!req.in_ptr || req.in_len == 0 || req.in_len > 4U * 1024U * 1024U) {
                    res = -EINVAL; break;
                }
                UBYTE *kbuf = (UBYTE *)k68_malloc((size_t)req.in_len);
                if (!kbuf) { res = -ENOMEM; break; }
                if (u_copy_from(p, kbuf, req.in_ptr, (size_t)req.in_len) != 0) {
                    k68_free(kbuf); res = -EFAULT; break;
                }
                dt_object_t *dto = dt_open_memory(req.hint[0] ? req.hint : "media.bin", kbuf, req.in_len);
                k68_free(kbuf);
                if (!dto) { res = -ENOENT; break; }
                req.out_group = dto->dt_GroupID;
                k68_strncpy(req.out_base, dto->dt_Type.dtn_Header.dth_BaseName, sizeof(req.out_base) - 1);
                k68_strncpy(req.out_vcodec, dto->video_codec, sizeof(req.out_vcodec) - 1);
                k68_strncpy(req.out_acodec, dto->audio_codec, sizeof(req.out_acodec) - 1);
                k68_strncpy(req.out_title, dto->meta_title, sizeof(req.out_title) - 1);
                k68_strncpy(req.out_artist, dto->meta_artist, sizeof(req.out_artist) - 1);
                req.out_w = dto->pic_w;
                req.out_h = dto->pic_h;
                req.out_orig_w = dto->orig_w ? dto->orig_w : dto->pic_w;
                req.out_orig_h = dto->orig_h ? dto->orig_h : dto->pic_h;
                req.out_fps = dto->anim_fps;
                req.out_duration_ms = dto->duration_ms;
                req.out_frames = (uint32_t)(dto->anim_count > 0 ? dto->anim_count : 0);
                req.out_pcm_rate = dto->pcm_rate;
                req.out_pcm_ch = (uint32_t)(dto->pcm16_ch ? dto->pcm16_ch : (dto->pcm_ch ? dto->pcm_ch : 1U));
                req.out_pcm16_frames = dto->pcm16_frames;
                req.out_frames_copied = 0;
                req.out_pcm_bytes_copied = 0;
                int rrc = 0;
                if (req.pix_buf && req.pix_cap >= 4U) {
                    if (dto->anim_count > 0 && req.max_frames > 0) {
                        uint32_t dst_off = 0;
                        int maxf = dto->anim_count < (int)req.max_frames ? dto->anim_count : (int)req.max_frames;
                        req.out_w = dto->anim_frames[0].w;
                        req.out_h = dto->anim_frames[0].h;
                        for (int fi = 0; fi < maxf; fi++) {
                            if (!dto->anim_frames[fi].argb) break;
                            ULONG fbytes = dto->anim_frames[fi].w * dto->anim_frames[fi].h * 4U;
                            if (fbytes == 0 || dst_off + fbytes > req.pix_cap) break;
                            if (u_copy_to(p, req.pix_buf + dst_off, dto->anim_frames[fi].argb, (size_t)fbytes) != 0) {
                                rrc = -EFAULT; break;
                            }
                            dst_off += fbytes;
                            req.out_frames_copied++;
                        }
                    } else if (dto->pic_argb && dto->pic_w && dto->pic_h) {
                        ULONG pbytes = dto->pic_w * dto->pic_h * 4U;
                        if (pbytes <= req.pix_cap) {
                            if (u_copy_to(p, req.pix_buf, dto->pic_argb, (size_t)pbytes) == 0) {
                                req.out_frames_copied = 1;
                            } else rrc = -EFAULT;
                        }
                    }
                }
                if (rrc == 0 && req.pcm_buf && req.pcm_cap >= 2U && dto->pcm16 && dto->pcm16_frames > 0) {
                    ULONG ch = (dto->pcm16_ch == 2) ? 2U : 1U;
                    ULONG pbytes = dto->pcm16_frames * ch * 2U;
                    if (pbytes > req.pcm_cap) pbytes = req.pcm_cap & ~(ch * 2U - 1U);
                    if (pbytes > 0) {
                        if (u_copy_to(p, req.pcm_buf, dto->pcm16, (size_t)pbytes) == 0) {
                            req.out_pcm_bytes_copied = pbytes;
                        } else rrc = -EFAULT;
                    }
                }
                DisposeDTObject(dto);
                if (u_copy_to(p, d2, &req, sizeof(req)) != 0) rrc = -EFAULT;
                res = rrc;
            } else if (d1 == 51) { /* AMIGA_LVO_AUD_PLAY: d2=pcm16_be_uva, d3=bytes, d4=rate, d5=ch */
                if (!d2 || d3 == 0 || d3 > 1024U * 1024U) { res = -EINVAL; break; }
                UBYTE *abuf = (UBYTE *)k68_malloc((size_t)d3);
                if (!abuf) { res = -ENOMEM; break; }
                if (u_copy_from(p, abuf, d2, (size_t)d3) != 0) { k68_free(abuf); res = -EFAULT; break; }
                ULONG ch = (d5 == 2U) ? 2U : 1U;
                ULONG rate = (d4 >= 8000U && d4 <= 96000U) ? d4 : 22050U;
                dt_object_t aud_tmp;
                k68_memset(&aud_tmp, 0, sizeof(aud_tmp));
                aud_tmp.pcm16 = (int16_t *)abuf;
                aud_tmp.pcm16_ch = (UBYTE)ch;
                aud_tmp.pcm16_frames = d3 / (ch * 2U);
                aud_tmp.pcm_rate = rate;
                aud_tmp.pcm_bits = 16U;
                dt_play_sound(&aud_tmp);
                k68_free(abuf);
                res = 0;
            } else if (d1 == 52) { /* AMIGA_LVO_AUD_STOP */
                dt_stop_sound();
                res = 0;
            } else if (d1 == 53) { /* AMIGA_LVO_CLIP_CTL: d2=subop, d3..d5=args */
                typedef struct {
                    int32_t  unit;
                    uint32_t offset;
                    uint32_t len;
                    uint32_t flags;
                    uint32_t buf_va;
                    uint32_t info_va;
                    char     source_app[32];
                } kclip_rw_t;
                switch (d2) {
                    case 0: { /* WRITE */
                        kclip_rw_t rw;
                        if (!d3 || u_copy_from(p, &rw, d3, sizeof(rw)) != 0) { res = -EFAULT; break; }
                        rw.source_app[sizeof(rw.source_app) - 1] = '\0';
                        if (rw.unit < 0 || rw.unit >= CLIP_MAX_UNITS || !rw.buf_va || rw.len == 0U) { res = 0; break; }
                        if (rw.len > CLIP_HARD_MAX_BYTES) rw.len = CLIP_HARD_MAX_BYTES;
                        uint8_t *kbuf = (uint8_t *)exec_alloc_vec(rw.len, MEMF_PUBLIC);
                        if (!kbuf) { res = -ENOMEM; break; }
                        if (u_copy_from(p, kbuf, rw.buf_va, rw.len) != 0) { exec_free_vec(kbuf); res = -EFAULT; break; }
                        res = (long)sys_clip_write_ex(rw.unit, rw.offset, kbuf, rw.len, rw.flags, rw.source_app);
                        exec_free_vec(kbuf);
                        break;
                    }
                    case 1: { /* READ */
                        kclip_rw_t rw;
                        if (!d3 || u_copy_from(p, &rw, d3, sizeof(rw)) != 0) { res = -EFAULT; break; }
                        if (rw.unit < 0 || rw.unit >= CLIP_MAX_UNITS) { res = -EINVAL; break; }
                        struct SysClipInfo info;
                        k68_memset(&info, 0, sizeof(info));
                        if (!rw.buf_va || rw.len == 0U) {
                            (void)sys_clip_get_info(rw.unit, &info);
                            if (rw.info_va && u_copy_to(p, rw.info_va, &info, sizeof(info)) != 0) { res = -EFAULT; break; }
                            res = 0;
                            break;
                        }
                        ULONG cap = (rw.len > CLIP_HARD_MAX_BYTES) ? CLIP_HARD_MAX_BYTES : rw.len;
                        uint8_t *kbuf = (uint8_t *)exec_alloc_vec(cap, MEMF_PUBLIC);
                        if (!kbuf) { res = -ENOMEM; break; }
                        ULONG got = sys_clip_read_ex(rw.unit, rw.offset, kbuf, cap, rw.flags, &info);
                        if (got > 0U && u_copy_to(p, rw.buf_va, kbuf, got) != 0) { exec_free_vec(kbuf); res = -EFAULT; break; }
                        exec_free_vec(kbuf);
                        if (rw.info_va && u_copy_to(p, rw.info_va, &info, sizeof(info)) != 0) { res = -EFAULT; break; }
                        res = (long)got;
                        break;
                    }
                    case 2: /* CLEAR */
                        sys_clip_clear((int)d3);
                        res = 0;
                        break;
                    case 3: { /* GET_INFO */
                        struct SysClipInfo info;
                        if (sys_clip_get_info((int)d3, &info) != 0) { res = -EINVAL; break; }
                        if (!d4 || u_copy_to(p, d4, &info, sizeof(info)) != 0) { res = -EFAULT; break; }
                        res = 0;
                        break;
                    }
                    case 4: /* HIST_COUNT */
                        res = (long)sys_clip_hist_count();
                        break;
                    case 5: { /* HIST_GET_META */
                        struct SysClipHistEntry ent;
                        if (sys_clip_hist_get_meta((int)d3, &ent) != 0) { res = -ENOENT; break; }
                        if (!d4 || u_copy_to(p, d4, &ent, sizeof(ent)) != 0) { res = -EFAULT; break; }
                        res = 0;
                        break;
                    }
                    case 6: { /* HIST_READ_DATA */
                        if (!d4 || d5 == 0U) { res = 0; break; }
                        ULONG cap = (d5 > CLIP_HARD_MAX_BYTES) ? CLIP_HARD_MAX_BYTES : d5;
                        uint8_t *kbuf = (uint8_t *)exec_alloc_vec(cap, MEMF_PUBLIC);
                        if (!kbuf) { res = -ENOMEM; break; }
                        ULONG got = sys_clip_hist_read_data((uint32_t)d3, kbuf, cap);
                        if (got > 0U && u_copy_to(p, d4, kbuf, got) != 0) { exec_free_vec(kbuf); res = -EFAULT; break; }
                        exec_free_vec(kbuf);
                        res = (long)got;
                        break;
                    }
                    case 7: /* HIST_ACTIVATE */
                        res = (long)sys_clip_hist_activate((uint32_t)d3, (int)d4);
                        break;
                    case 8: /* HIST_SET_PIN */
                        res = (long)sys_clip_hist_set_pin((uint32_t)d3, d4 ? TRUE : FALSE);
                        break;
                    case 9: /* HIST_DELETE */
                        res = (long)sys_clip_hist_delete((int32_t)d3);
                        break;
                    case 10: { /* GET_PREFS */
                        struct SysClipPrefs pr;
                        sys_clip_get_prefs(&pr);
                        if (!d3 || u_copy_to(p, d3, &pr, sizeof(pr)) != 0) { res = -EFAULT; break; }
                        res = 0;
                        break;
                    }
                    case 11: { /* SET_PREFS */
                        struct SysClipPrefs pr;
                        if (!d3 || u_copy_from(p, &pr, d3, sizeof(pr)) != 0) { res = -EFAULT; break; }
                        res = (long)sys_clip_set_prefs(&pr, d4 ? TRUE : FALSE);
                        break;
                    }
                    case 12: { /* INJECT_TEXT */
                        if (!d3 || d4 == 0U) { res = 0; break; }
                        ULONG len = (d4 > 4095U) ? 4095U : d4;
                        char *kbuf = (char *)exec_alloc_vec(len + 1U, MEMF_PUBLIC | MEMF_CLEAR);
                        if (!kbuf) { res = -ENOMEM; break; }
                        if (u_copy_from(p, kbuf, d3, len) != 0) { exec_free_vec(kbuf); res = -EFAULT; break; }
                        kbuf[len] = '\0';
                        wb_clip_inject_text(kbuf);
                        exec_free_vec(kbuf);
                        res = (long)len;
                        break;
                    }
                    case 13: /* SYNC_DISK */
                        res = (long)sys_clip_sync_disk(d3 ? TRUE : FALSE);
                        break;
                    default:
                        res = -EINVAL;
                        break;
                }
            } else if (d1 == 54 || d1 == 55) { /* AMIGA_LVO_WB_FILE_REQ / _EX */
                extern APTR AllocAslRequest(ULONG reqType, const struct TagItem *tags);
                extern void FreeAslRequest(APTR req);
                extern BOOL AslRequest(APTR req, const struct TagItem *tags);
                int32_t  req_mode = 0;
                uint32_t req_flags = 0;
                uint32_t req_out_cap = 0;
                uint32_t req_out_va = 0;
                char     req_title[64];
                char     req_init_dir[160];
                char     req_init_file[96];
                char     req_pattern[64];
                k68_memset(req_title, 0, sizeof(req_title));
                k68_memset(req_init_dir, 0, sizeof(req_init_dir));
                k68_memset(req_init_file, 0, sizeof(req_init_file));
                k68_strcpy(req_pattern, "#?");
                if (!d2) { res = 0; break; }
                if (d1 == 54) {
                    struct {
                        int32_t  is_save;
                        uint32_t out_cap;
                        uint32_t out_va;
                        uint32_t reserved;
                        char     title[64];
                        char     init_dir[160];
                        char     init_file[96];
                    } r54;
                    if (u_copy_from(p, &r54, d2, sizeof(r54)) != 0 || !r54.out_va || r54.out_cap == 0) {
                        res = 0; break;
                    }
                    req_mode = r54.is_save ? 1 : 0;
                    req_out_cap = r54.out_cap;
                    req_out_va = r54.out_va;
                    k68_memcpy(req_title, r54.title, sizeof(req_title));
                    k68_memcpy(req_init_dir, r54.init_dir, sizeof(req_init_dir));
                    k68_memcpy(req_init_file, r54.init_file, sizeof(req_init_file));
                } else {
                    struct {
                        int32_t  mode;
                        uint32_t flags;
                        uint32_t out_cap;
                        uint32_t out_va;
                        char     title[64];
                        char     init_dir[160];
                        char     init_file[96];
                        char     pattern[64];
                    } r55;
                    if (u_copy_from(p, &r55, d2, sizeof(r55)) != 0 || !r55.out_va || r55.out_cap == 0) {
                        res = 0; break;
                    }
                    req_mode = r55.mode;
                    req_flags = r55.flags;
                    req_out_cap = r55.out_cap;
                    req_out_va = r55.out_va;
                    k68_memcpy(req_title, r55.title, sizeof(req_title));
                    k68_memcpy(req_init_dir, r55.init_dir, sizeof(req_init_dir));
                    k68_memcpy(req_init_file, r55.init_file, sizeof(req_init_file));
                    if (r55.pattern[0]) k68_memcpy(req_pattern, r55.pattern, sizeof(req_pattern));
                }
                req_title[sizeof(req_title) - 1] = '\0';
                req_init_dir[sizeof(req_init_dir) - 1] = '\0';
                req_init_file[sizeof(req_init_file) - 1] = '\0';
                req_pattern[sizeof(req_pattern) - 1] = '\0';
                char adir[192];
                adir[0] = '\0';
                if (req_init_dir[0] == '/') {
                    const char *q = req_init_dir + 1;
                    while (*q == '/') q++;
                    const char *sl = k68_strchr(q, '/');
                    char seg[32];
                    size_t slen = sl ? (size_t)(sl - q) : k68_strlen(q);
                    if (slen >= sizeof(seg)) slen = sizeof(seg) - 1;
                    k68_memcpy(seg, q, slen);
                    seg[slen] = '\0';
                    const char *rest = sl ? sl + 1 : "";
                    while (*rest == '/') rest++;
                    int matched = 0;
                    for (int mi = 0; mi < 16; mi++) {
                        char dev[20], mnt[40];
                        const char *fsn = NULL;
                        if (vfs_get_mount_info(mi, dev, mnt, &fsn) != 0) break;
                        const char *mbase = (mnt[0] == '/') ? (mnt + 1) : mnt;
                        if (dev[0] && (k68_stricmp(seg, dev) == 0 || (mbase[0] && k68_stricmp(seg, mbase) == 0))) {
                            if (*rest) k68_snprintf(adir, sizeof(adir), "%s:%s", dev, rest);
                            else k68_snprintf(adir, sizeof(adir), "%s:", dev);
                            matched = 1;
                            break;
                        }
                    }
                    if (!matched) {
                        if (k68_stricmp(seg, "sys") == 0) {
                            if (*rest) k68_snprintf(adir, sizeof(adir), "SYS:%s", rest);
                            else k68_strcpy(adir, "SYS:");
                        } else if (k68_stricmp(seg, "ram") == 0 || k68_stricmp(seg, "tmp") == 0) {
                            if (*rest) k68_snprintf(adir, sizeof(adir), "RAM:%s", rest);
                            else k68_strcpy(adir, "RAM:");
                        } else if (k68_stricmp(seg, "work") == 0) {
                            if (*rest) k68_snprintf(adir, sizeof(adir), "WORK:%s", rest);
                            else k68_strcpy(adir, "WORK:");
                        } else if (*q) {
                            k68_snprintf(adir, sizeof(adir), "SYS:%s", q);
                        } else {
                            k68_strcpy(adir, "SYS:");
                        }
                    }
                } else if (req_init_dir[0]) {
                    k68_strncpy(adir, req_init_dir, sizeof(adir) - 1);
                } else {
                    k68_strcpy(adir, "SYS:");
                }
                const char *def_title = (req_mode == 2) ? "Select Folder" : (req_mode == 1 ? "Save File" : "Open File");
                struct TagItem tags[] = {
                    { ASLFR_TitleText,      (ULONG)(uintptr_t)(req_title[0] ? req_title : def_title) },
                    { ASLFR_InitialDrawer,  (ULONG)(uintptr_t)adir },
                    { ASLFR_InitialFile,    (ULONG)(uintptr_t)req_init_file },
                    { ASLFR_InitialPattern, (ULONG)(uintptr_t)req_pattern },
                    { ASLFR_DoSaveMode,     (req_mode == 1) ? 1U : 0U },
                    { ASLFR_DrawersOnly,    (req_mode == 2) ? 1U : 0U },
                    { TAG_DONE, 0 }
                };
                struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, tags);
                if (!fr) { res = 0; break; }
                BOOL ok = AslRequest(fr, NULL);
                char out[320];
                out[0] = '\0';
                if (ok) {
                    const char *dr = (fr->fr_Drawer && fr->fr_Drawer[0]) ? fr->fr_Drawer : "SYS:";
                    const char *fl = (req_mode == 2) ? "" : (fr->fr_File ? fr->fr_File : "");
                    if (req_mode == 2 || fl[0]) {
                        if (req_flags & 0x0001U) {
                            /* Caller requested raw Amiga path */
                            size_t dl = k68_strlen(dr);
                            if (fl[0]) {
                                if (dl > 0 && dr[dl - 1] != ':' && dr[dl - 1] != '/')
                                    k68_snprintf(out, sizeof(out), "%s/%s", dr, fl);
                                else
                                    k68_snprintf(out, sizeof(out), "%s%s", dr, fl);
                            } else {
                                k68_strncpy(out, dr, sizeof(out) - 1);
                            }
                        } else {
                            /* Convert Amiga path to POSIX path */
                            char pdir[200];
                            pdir[0] = '\0';
                            const char *col = NULL;
                            for (const char *q = dr; *q; q++) { if (*q == ':') { col = q; break; } }
                            if (col && col > dr && (size_t)(col - dr) < 16) {
                                char vol[16];
                                size_t vl = (size_t)(col - dr);
                                for (size_t i = 0; i < vl; i++) {
                                    char c = dr[i];
                                    if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
                                    vol[i] = c;
                                }
                                vol[vl] = '\0';
                                const char *rest = col + 1;
                                while (*rest == '/') rest++;
                                if (*rest) k68_snprintf(pdir, sizeof(pdir), "/%s/%s", vol, rest);
                                else k68_snprintf(pdir, sizeof(pdir), "/%s", vol);
                            } else {
                                k68_strncpy(pdir, dr, sizeof(pdir) - 1);
                            }
                            if (fl[0]) {
                                size_t dl = k68_strlen(pdir);
                                if (dl > 0 && pdir[dl - 1] != '/')
                                    k68_snprintf(out, sizeof(out), "%s/%s", pdir, fl);
                                else
                                    k68_snprintf(out, sizeof(out), "%s%s", pdir, fl);
                            } else {
                                k68_strncpy(out, pdir, sizeof(out) - 1);
                            }
                        }
                    }
                }
                FreeAslRequest(fr);
                intuition_redraw_all();
                gfx_present();
                if (ok && out[0]) {
                    size_t ol = k68_strlen(out) + 1U;
                    if (ol > req_out_cap) ol = req_out_cap;
                    out[ol - 1U] = '\0';
                    res = (u_copy_to(p, req_out_va, out, ol) == 0) ? 1 : 0;
                } else {
                    res = 0;
                }
            } else if (d1 == 56) {
                /* AMIGA_LVO_XEXP_ACCEL: execute X-Exp native x86_64 op using user URP */
                struct {
                    uint32_t op, src_va, dst_va, arg[8], res;
                } xr;
                if (u_copy_from(p, &xr, d2, sizeof(xr)) != 0) { res = -EFAULT; break; }
                if (xexp_r32(KPV_XEXP_MAGIC) != KPV_XEXP_MAGIC_VAL) { res = -ENOSYS; break; }
                xexp_w32(KPV_XEXP_SRC_PA, xr.src_va);
                xexp_w32(KPV_XEXP_DST_PA, xr.dst_va);
                for (int i = 0; i < 8; i++) xexp_w32(KPV_XEXP_ARG0 + (uint32_t)i * 4U, xr.arg[i]);
                /* Bit 31 enforces user-mode URP translation inside paravirt_bridge */
                xexp_w32(KPV_XEXP_CMD, (xr.op & 0x7FFFFFFFU) | 0x80000000U);
                xr.res = xexp_r32(KPV_XEXP_RES);
                (void)u_copy_to(p, d2 + offsetof(__typeof__(xr), res), &xr.res, sizeof(xr.res));
                res = (xr.res == 0xFFFFFFFFU && xr.op != XEXP_OP_WEB_FIND_CHAR && xr.op != XEXP_OP_WEB_FIND_SUBSTR) ? -1 : 0;
            } else if (d1 == 57) {
                /* AMIGA_LVO_XEXP_STATS: return X-Exp bridge telemetry */
                struct {
                    uint32_t magic, version, flags, cnt_intuition, cnt_datatypes, cnt_web, px_total_lo, bytes_total_lo;
                } xs;
                xs.magic          = xexp_r32(KPV_XEXP_MAGIC);
                xs.version        = xexp_r32(KPV_XEXP_VERSION);
                xs.flags          = xexp_r32(KPV_XEXP_FLAGS);
                xs.cnt_intuition  = xexp_r32(KPV_XEXP_CNT_INTUITION);
                xs.cnt_datatypes  = xexp_r32(KPV_XEXP_CNT_DATATYPES);
                xs.cnt_web        = xexp_r32(KPV_XEXP_CNT_WEB);
                xs.px_total_lo    = xexp_r32(KPV_XEXP_PX_TOTAL_LO);
                xs.bytes_total_lo = xexp_r32(KPV_XEXP_BYTES_TOTAL_LO);
                res = (u_copy_to(p, d2, &xs, sizeof(xs)) == 0) ? 0 : -EFAULT;
            } else if (d1 == GD_IPC_MOUNT) {
                gdrive_ipc_mount_t req;
                k68_memset(&req, 0, sizeof(req));
                if (d2 && u_copy_from(p, &req, d2, sizeof(req)) != 0) { res = -EFAULT; break; }
                req.label[sizeof(req.label) - 1] = '\0';
                req.email[sizeof(req.email) - 1] = '\0';
                req.api_base[sizeof(req.api_base) - 1] = '\0';
                res = gdrive_vfs_mount(d2 ? &req : NULL);
            } else if (d1 == GD_IPC_UNMOUNT) {
                res = gdrive_vfs_unmount();
            } else if (d1 == GD_IPC_CLEAR_TREE) {
                gdrive_vfs_clear_tree();
                res = 0;
            } else if (d1 == GD_IPC_PUT_NODE) {
                gdrive_ipc_node_t nd;
                if (!d2 || u_copy_from(p, &nd, d2, sizeof(nd)) != 0) { res = -EFAULT; break; }
                nd.file_id[sizeof(nd.file_id) - 1] = '\0';
                nd.path[sizeof(nd.path) - 1] = '\0';
                nd.mime[sizeof(nd.mime) - 1] = '\0';
                uint8_t *kbuf = NULL;
                uint32_t plen = 0;
                if (nd.loaded && nd.data_va && nd.data_len > 0) {
                    if (nd.data_len > GD_MAX_PAYLOAD_BYTES) { res = -27; break; }
                    kbuf = (uint8_t *)k68_malloc(nd.data_len);
                    if (!kbuf) { res = -ENOMEM; break; }
                    if (u_copy_from(p, kbuf, nd.data_va, nd.data_len) != 0) {
                        k68_free(kbuf);
                        res = -EFAULT;
                        break;
                    }
                    plen = nd.data_len;
                }
                res = gdrive_vfs_put_node(&nd, kbuf, plen);
                if (kbuf) k68_free(kbuf);
            } else if (d1 == GD_IPC_POP_OP) {
                gdrive_ipc_op_t op;
                if (!d2 || u_copy_from(p, &op, d2, sizeof(op)) != 0) { res = -EFAULT; break; }
                uint32_t cap = op.data_cap;
                if (cap > GD_MAX_PAYLOAD_BYTES) cap = GD_MAX_PAYLOAD_BYTES;
                uint8_t *kbuf = NULL;
                uint32_t olen = 0;
                if (op.data_va && cap > 0) {
                    kbuf = (uint8_t *)k68_malloc(cap);
                    if (!kbuf) { res = -ENOMEM; break; }
                }
                int rc = gdrive_vfs_pop_op(&op, kbuf, cap, &olen);
                if (rc > 0 && kbuf && op.data_va && olen > 0) {
                    if (u_copy_to(p, op.data_va, kbuf, olen) != 0) {
                        k68_free(kbuf);
                        res = -EFAULT;
                        break;
                    }
                }
                if (kbuf) k68_free(kbuf);
                if (rc >= 0 && u_copy_to(p, d2, &op, sizeof(op)) != 0) { res = -EFAULT; break; }
                res = rc;
            } else if (d1 == GD_IPC_ACK_OP) {
                gdrive_ipc_ack_t ack;
                if (!d2 || u_copy_from(p, &ack, d2, sizeof(ack)) != 0) { res = -EFAULT; break; }
                ack.path[sizeof(ack.path) - 1] = '\0';
                ack.assigned_id[sizeof(ack.assigned_id) - 1] = '\0';
                res = gdrive_vfs_ack_op(&ack);
            } else if (d1 == GD_IPC_STATUS) {
                if (!d2) { res = -EINVAL; break; }
                gdrive_ipc_status_t st;
                gdrive_vfs_get_status(&st);
                res = (u_copy_to(p, d2, &st, sizeof(st)) == 0) ? 0 : -EFAULT;
            } else if (d1 == GD_IPC_SET_QUOTA) {
                gdrive_ipc_quota_t q;
                if (!d2 || u_copy_from(p, &q, d2, sizeof(q)) != 0) { res = -EFAULT; break; }
                gdrive_vfs_set_quota(&q);
                res = 0;
            } else {
                res = -EINVAL;
            }
            break;
        }

        case SYS_SIGNALFD:
        case SYS_SIGNALFD4: {
            int sfd = (int32_t)d1;
            uint32_t sflags = (nr == SYS_SIGNALFD4) ? d4 : 0;
            uint32_t mask[2] = { 0, 0 };
            uint32_t msz = d3 < 8U ? d3 : 8U;
            if (!d2 || u_copy_from(p, mask, d2, msz) != 0) { res = -EFAULT; break; }
            if (sfd == -1) {
                fd_table_t *ft = proc_fdtbl(p);
                int nfd = proc_alloc_fd(p, 0);
                int o = ofile_alloc(OF_SIGNALFD);
                if (!ft || nfd < 0 || o < 0) { if (o >= 0) ofile_put(o); res = (nfd < 0) ? nfd : -ENFILE; break; }
                g_ofiles[o].sfd_mask[0] = mask[0];
                g_ofiles[o].sfd_mask[1] = mask[1];
                g_ofiles[o].flags = L_O_RDWR | ((sflags & L_O_NONBLOCK) ? L_O_NONBLOCK : 0);
                ft->fds[nfd] = (int16_t)o;
                ft->fd_cloexec[nfd] = (sflags & L_O_CLOEXEC) ? 1 : 0;
                res = nfd;
            } else {
                ofile_t *of = proc_get_of(p, sfd);
                if (!of || of->kind != OF_SIGNALFD) { res = -EINVAL; break; }
                of->sfd_mask[0] = mask[0];
                of->sfd_mask[1] = mask[1];
                res = sfd;
            }
            break;
        }
        case SYS_INOTIFY_INIT:
        case SYS_INOTIFY_INIT1: {
            uint32_t iflags = (nr == SYS_INOTIFY_INIT1) ? d1 : 0;
            if (iflags & ~(L_O_NONBLOCK | L_O_CLOEXEC)) { res = -EINVAL; break; }
            int ii = -1;
            for (int i = 0; i < MAX_INOTIFY_INST; i++) if (!g_inotify[i].used) { ii = i; break; }
            if (ii < 0) { res = -EMFILE; break; }
            inotify_watch_t *ws = (inotify_watch_t *)k68_zalloc(MAX_INOTIFY_WATCHES * sizeof(inotify_watch_t));
            uint8_t *eb = (uint8_t *)k68_zalloc(INOTIFY_BUF_CAP);
            if (!ws || !eb) { if (ws) k68_free(ws); if (eb) k68_free(eb); res = -ENOMEM; break; }
            fd_table_t *ft = proc_fdtbl(p);
            int nfd = proc_alloc_fd(p, 0);
            int o = ofile_alloc(OF_INOTIFY);
            if (!ft || nfd < 0 || o < 0) {
                k68_free(ws); k68_free(eb);
                if (o >= 0) ofile_put(o);
                res = (nfd < 0) ? nfd : -ENFILE; break;
            }
            g_inotify[ii].used = true;
            g_inotify[ii].next_wd = 1;
            g_inotify[ii].watches = ws;
            g_inotify[ii].ev_buf = eb;
            g_inotify[ii].ev_head = g_inotify[ii].ev_tail = g_inotify[ii].ev_cnt = 0;
            g_inotify[ii].ev_cap = INOTIFY_BUF_CAP;
            g_ofiles[o].aux_idx = ii;
            g_ofiles[o].flags = L_O_RDWR | ((iflags & L_O_NONBLOCK) ? L_O_NONBLOCK : 0);
            ft->fds[nfd] = (int16_t)o;
            ft->fd_cloexec[nfd] = (iflags & L_O_CLOEXEC) ? 1 : 0;
            res = nfd; break;
        }
        case SYS_INOTIFY_ADD_WATCH: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_INOTIFY) { res = -EBADF; break; }
            int ii = of->aux_idx;
            if (ii < 0 || ii >= MAX_INOTIFY_INST || !g_inotify[ii].used) { res = -EBADF; break; }
            inotify_inst_t *inst = &g_inotify[ii];
            char wp[256], wpx[512];
            if (!d2 || u_copy_str(p, wp, d2, sizeof(wp)) < 0) { res = -EFAULT; break; }
            if (d3 == 0) { res = -EINVAL; break; }
            resolve_proc_path(p, L_AT_FDCWD, wp, wpx, sizeof(wpx));
            fs_stat_t st; uint64_t rdev = 0;
            int src = stat_virtual_or_vfs_ex(p, wpx, false, &st, &rdev);
            if (src != 0) { res = src; break; }
            int exist = -1, free_w = -1;
            for (int j = 0; j < MAX_INOTIFY_WATCHES; j++) {
                if (inst->watches[j].used) {
                    if (k68_strcmp(inst->watches[j].path, wpx) == 0) { exist = j; break; }
                } else if (free_w < 0) free_w = j;
            }
            if (exist >= 0) {
                if (d3 & L_IN_MASK_CREATE) { res = -EEXIST; break; }
                if (d3 & L_IN_MASK_ADD) inst->watches[exist].mask |= d3;
                else inst->watches[exist].mask = d3;
                res = inst->watches[exist].wd; break;
            }
            if (free_w < 0) { res = -ENOSPC; break; }
            inotify_watch_t *w = &inst->watches[free_w];
            w->used = true;
            w->wd = inst->next_wd++;
            w->mask = d3;
            k68_strncpy(w->path, wpx, sizeof(w->path) - 1);
            res = w->wd; break;
        }
        case SYS_INOTIFY_RM_WATCH: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_INOTIFY) { res = -EBADF; break; }
            int ii = of->aux_idx;
            if (ii < 0 || ii >= MAX_INOTIFY_INST || !g_inotify[ii].used) { res = -EBADF; break; }
            inotify_inst_t *inst = &g_inotify[ii];
            int32_t wd = (int32_t)d2;
            if (wd < 1) { res = -EINVAL; break; }
            bool found = false;
            for (int j = 0; j < MAX_INOTIFY_WATCHES; j++) {
                if (inst->watches[j].used && inst->watches[j].wd == wd) {
                    inst->watches[j].used = false;
                    inotify_queue_event(inst, wd, L_IN_IGNORED, 0U, NULL);
                    found = true; break;
                }
            }
            res = found ? 0 : -EINVAL; break;
        }
        case SYS_SENDMMSG:
        case SYS_RECVMMSG:
        case SYS_RECVMMSG_TIME64: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            if (of->kind != OF_SOCKET && of->kind != OF_UNIX_SOCK && of->kind != OF_NETLINK) { res = -EBADF; break; }
            uint32_t vlen = d3 > 64U ? 64U : d3;
            int32_t done = 0;
            for (uint32_t i = 0; i < vlen; i++) {
                uint32_t mh_uva = d2 + i * 32U;
                int32_t rc = 0;
                if (of->kind == OF_UNIX_SOCK) {
                    bool wb = false;
                    rc = (nr == SYS_SENDMMSG) ? do_unix_sendmsg(p, of, mh_uva, d4, &wb)
                                              : do_unix_recvmsg(p, of, mh_uva, d4, &wb);
                } else if (of->kind == OF_NETLINK) {
                    rc = (nr == SYS_SENDMMSG) ? do_netlink_sendmsg(p, of, mh_uva)
                                              : do_netlink_recvmsg(p, of, mh_uva, d4);
                } else {
                    uint8_t mh[28];
                    if (u_copy_from(p, mh, mh_uva, 28) != 0) { rc = -EFAULT; }
                    else {
                        uint32_t mn_uva = fs_rd32be(mh + 0), mn_len = fs_rd32be(mh + 4);
                        uint32_t iov_uva = fs_rd32be(mh + 8), iov_len = fs_rd32be(mh + 12);
                        uint8_t sa[128]; uint32_t al = 0;
                        bool has_addr = (mn_uva && mn_len);
                        bool got_addr = false;
                        int32_t tot = 0;
                        if (has_addr) {
                            al = mn_len > sizeof(sa) ? sizeof(sa) : mn_len;
                            if (nr == SYS_SENDMMSG) {
                                if (u_copy_from(p, sa, mn_uva, al) != 0) { rc = -EFAULT; }
                            } else {
                                k68_memset(sa, 0, sizeof(sa));
                            }
                        }
                        if (rc == 0) {
                            for (uint32_t j = 0; j < iov_len && j < 16U; j++) {
                                uint32_t iov[2];
                                if (u_copy_from(p, iov, iov_uva + j * 8U, 8) != 0) { tot = -EFAULT; break; }
                                if (!iov[1]) continue;
                                int32_t sr = 0;
                                if (has_addr && nr == SYS_SENDMMSG) {
                                    uint32_t blen = iov[1] > 16384U ? 16384U : iov[1];
                                    uint8_t *buf = (uint8_t *)k68_malloc(blen);
                                    if (!buf) { sr = -ENOMEM; }
                                    else if (u_copy_from(p, buf, iov[0], blen) != 0) { k68_free(buf); sr = -EFAULT; }
                                    else {
                                        int s = bsd_sendto(of->sock_id, buf, blen, d4, sa, al);
                                        k68_free(buf);
                                        sr = (s < 0) ? -bsd_errno() : s;
                                        if (sr > 0) wake_io_waiters();
                                    }
                                } else if (has_addr) {
                                    uint32_t blen = iov[1] > 16384U ? 16384U : iov[1];
                                    uint8_t *buf = (uint8_t *)k68_malloc(blen);
                                    if (!buf) { sr = -ENOMEM; }
                                    else {
                                        uint32_t tal = al;
                                        int r = bsd_recvfrom_nb(of->sock_id, buf, blen, d4, sa, &tal);
                                        if (r > 0 && u_copy_to(p, iov[0], buf, (size_t)r) != 0) {
                                            k68_free(buf); sr = -EFAULT;
                                        } else {
                                            k68_free(buf);
                                            if (r >= 0) { al = tal; got_addr = true; sr = r; }
                                            else { sr = -bsd_errno(); }
                                        }
                                    }
                                } else {
                                    bool wb = false;
                                    sr = (nr == SYS_SENDMMSG) ? do_write_ofile(p, of, iov[0], iov[1], false, 0, &wb)
                                                              : do_read_ofile(p, of, iov[0], iov[1], false, 0, &wb);
                                }
                                if (sr < 0) { if (tot == 0) tot = sr; break; }
                                tot += sr;
                                if (nr != SYS_SENDMMSG && (uint32_t)sr < iov[1]) break;
                            }
                            if (got_addr && has_addr) {
                                uint32_t cp = al < mn_len ? al : mn_len;
                                u_copy_to(p, mn_uva, sa, cp);
                                fs_wr32be(mh + 4, al);
                                fs_wr32be(mh + 20, 0); fs_wr32be(mh + 24, 0);
                                u_copy_to(p, mh_uva, mh, 28);
                            }
                            rc = tot;
                        }
                    }
                }
                if (rc < 0) { if (done == 0) done = rc; break; }
                uint32_t ml = (uint32_t)rc;
                u_copy_to(p, mh_uva + 28U, &ml, 4);
                done++;
            }
            res = done; break;
        }
        case SYS_IPC: {
            uint32_t call = d1 & 0xFFFFU;
            trapframe_t *ntf = NULL;
            switch (call) {
                case 1:  res = sysv_semop(ci, (int)d2, d5, (int)d3, 0, false, &ntf); if (ntf) return ntf; break;
                case 2:  res = sysv_semget(p, (int32_t)d2, (int32_t)d3, (int32_t)d4); break;
                case 3:  { uint32_t arg = 0; if (d5) u_copy_from(p, &arg, d5, 4); res = sysv_semctl(p, (int)d2, (int)d3, (int)d4, arg); break; }
                case 4:  res = sysv_semop(ci, (int)d2, d5, (int)d3, a0, false, &ntf); if (ntf) return ntf; break;
                case 11: res = sysv_msgsnd(ci, (int)d2, d5, (uint32_t)d3, (int32_t)d4, &ntf); if (ntf) return ntf; break;
                case 12: {
                    uint32_t pair[2] = { 0, 0 };
                    if (d5 && u_copy_from(p, pair, d5, 8) == 0)
                        res = sysv_msgrcv(ci, (int)d2, pair[0], (uint32_t)d3, (int32_t)pair[1], (int32_t)d4, &ntf);
                    else
                        res = sysv_msgrcv(ci, (int)d2, d5, (uint32_t)d3, (int32_t)a0, (int32_t)d4, &ntf);
                    if (ntf) return ntf;
                    break;
                }
                case 13: res = sysv_msgget(p, (int32_t)d2, (int32_t)d3); break;
                case 14: res = sysv_msgctl(p, (int)d2, (int)d3, d5); break;
                case 21: {
                    uint32_t raddr = 0;
                    int32_t rc = sysv_shmat(p, (int)d2, d5, (int32_t)d3, &raddr);
                    if (rc == 0 && d4) rc = u_copy_to(p, d4, &raddr, 4);
                    res = rc; break;
                }
                case 22: res = sysv_shmdt(p, d5); break;
                case 23: res = sysv_shmget(p, (int32_t)d2, d3, (int32_t)d4); break;
                case 24: res = sysv_shmctl(p, (int)d2, (int)d3, d5); break;
                default: res = -ENOSYS; break;
            }
            break;
        }
        case SYS_SEMGET: res = sysv_semget(p, (int32_t)d1, (int32_t)d2, (int32_t)d3); break;
        case SYS_SEMCTL: res = sysv_semctl(p, (int)d1, (int)d2, (int)d3, d4); break;
        case SYS_SEMTIMEDOP_TIME64: { trapframe_t *ntf = NULL; res = sysv_semop(ci, (int)d1, d2, (int)d3, d4, true, &ntf); if (ntf) return ntf; break; }
        case SYS_SHMGET: res = sysv_shmget(p, (int32_t)d1, d2, (int32_t)d3); break;
        case SYS_SHMCTL: res = sysv_shmctl(p, (int)d1, (int)d2, d3); break;
        case SYS_SHMAT: {
            uint32_t raddr = 0;
            int32_t rc = sysv_shmat(p, (int)d1, d2, (int32_t)d3, &raddr);
            res = (rc == 0) ? (int32_t)raddr : rc; break;
        }
        case SYS_SHMDT:  res = sysv_shmdt(p, d1); break;
        case SYS_MSGGET: res = sysv_msgget(p, (int32_t)d1, (int32_t)d2); break;
        case SYS_MSGSND: { trapframe_t *ntf = NULL; res = sysv_msgsnd(ci, (int)d1, d2, d3, (int32_t)d4, &ntf); if (ntf) return ntf; break; }
        case SYS_MSGRCV: { trapframe_t *ntf = NULL; res = sysv_msgrcv(ci, (int)d1, d2, d3, (int32_t)d4, (int32_t)d5, &ntf); if (ntf) return ntf; break; }
        case SYS_MSGCTL: res = sysv_msgctl(p, (int)d1, (int)d2, d3); break;

        /* ==================== POSIX Message Queues (<mqueue.h>) ==================== */
        case SYS_MQ_OPEN: {
            char raw[128], name[64];
            if (!d1 || u_copy_str(p, raw, d1, sizeof(raw)) < 0) { res = -EFAULT; break; }
            int nrc = mq_normalize_name(raw, name, sizeof(name));
            if (nrc != 0) { res = nrc; break; }
            uint32_t oflag = d2, mode = d3, attr_uva = d4;
            int mi = mq_find_by_name(name);
            if (mi >= 0) {
                if ((oflag & L_O_CREAT) && (oflag & L_O_EXCL)) { res = -EEXIST; break; }
            } else {
                if (!(oflag & L_O_CREAT)) { res = -ENOENT; break; }
                for (int i = 0; i < MAX_POSIX_MQ; i++) if (!g_posix_mq[i].used) { mi = i; break; }
                if (mi < 0) { res = -ENOSPC; break; }
                uint32_t maxmsg = 10U, msgsize = 8192U;
                if (attr_uva) {
                    uint8_t ab[32];
                    if (u_copy_from(p, ab, attr_uva, 16) != 0) { res = -EFAULT; break; }
                    int32_t mm = rd_be32s(ab + 4), ms = rd_be32s(ab + 8);
                    if (mm <= 0 || ms <= 0 || (uint32_t)mm > POSIX_MQ_MAX_MSGS || (uint32_t)ms > POSIX_MQ_MAX_MSGSIZE) {
                        res = -EINVAL; break;
                    }
                    maxmsg = (uint32_t)mm; msgsize = (uint32_t)ms;
                }
                posix_mq_msg_t *mb = (posix_mq_msg_t *)k68_zalloc(maxmsg * sizeof(posix_mq_msg_t));
                if (!mb) { res = -ENOMEM; break; }
                posix_mq_t *mq = &g_posix_mq[mi];
                k68_memset(mq, 0, sizeof(*mq));
                mq->used = true;
                mq->unlinked = false;
                k68_strncpy(mq->name, name, sizeof(mq->name) - 1);
                mq->mode = (mode & ~p->umask_val) & 07777U;
                mq->maxmsg = maxmsg;
                mq->msgsize = msgsize;
                mq->curmsgs = 0;
                mq->msgs = mb;
                mq->notify_proc_idx = -1;
            }
            fd_table_t *ft = proc_fdtbl(p);
            int fd = proc_alloc_fd(p, 0);
            int o = ofile_alloc(OF_MQUEUE);
            if (!ft || fd < 0 || o < 0) {
                if (o >= 0) ofile_put(o);
                if (g_posix_mq[mi].open_refs == 0 && (oflag & L_O_CREAT)) mq_free_slot(mi);
                res = (fd < 0) ? fd : -ENFILE; break;
            }
            g_posix_mq[mi].open_refs++;
            g_ofiles[o].aux_idx = mi;
            g_ofiles[o].flags = (oflag & (L_O_ACCMODE | L_O_NONBLOCK));
            ft->fds[fd] = (int16_t)o;
            ft->fd_cloexec[fd] = 1; /* Linux mq_open always sets O_CLOEXEC */
            res = fd; break;
        }
        case SYS_MQ_UNLINK: {
            char raw[128], name[64];
            if (!d1 || u_copy_str(p, raw, d1, sizeof(raw)) < 0) { res = -EFAULT; break; }
            int nrc = mq_normalize_name(raw, name, sizeof(name));
            if (nrc != 0) { res = nrc; break; }
            int mi = mq_find_by_name(name);
            if (mi < 0) { res = -ENOENT; break; }
            g_posix_mq[mi].unlinked = true;
            if (g_posix_mq[mi].open_refs == 0) mq_free_slot(mi);
            res = 0; break;
        }
        case SYS_MQ_TIMEDSEND:
        case SYS_MQ_TIMEDSEND_TIME64: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_MQUEUE) { res = -EBADF; break; }
            if ((of->flags & L_O_ACCMODE) == L_O_RDONLY) { res = -EBADF; break; }
            int mi = of->aux_idx;
            if (mi < 0 || mi >= MAX_POSIX_MQ || !g_posix_mq[mi].used) { res = -EBADF; break; }
            posix_mq_t *mq = &g_posix_mq[mi];
            uint32_t msg_uva = d2, msg_len = d3, prio = d4, ts_uva = d5;
            if (msg_len > mq->msgsize) { res = -EMSGSIZE; break; }
            if (prio >= 32768U) { res = -EINVAL; break; }
            if (mq->curmsgs >= mq->maxmsg) {
                if (of->flags & L_O_NONBLOCK) { res = -EAGAIN; break; }
                uint64_t deadline = 0;
                if (ts_uva) {
                    uint64_t s = 0, ns = 0;
                    int prc = parse_timespec_uva(p, ts_uva, nr == SYS_MQ_TIMEDSEND_TIME64, &s, &ns);
                    if (prc != 0) { res = prc; break; }
                    deadline = abs_ms_to_mono_deadline(0U, ts_to_ms_ceil(s, ns), k68_now_ms());
                    if (deadline <= k68_now_ms()) { res = -ETIMEDOUT; break; }
                }
                p->io_deadline_ms = deadline;
                trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                if (ntf) return ntf;
                if (deadline && k68_now_ms() >= deadline) { res = -ETIMEDOUT; break; }
                res = proc_has_unmasked_pending(p) ? -EINTR : -EAGAIN;
                break;
            }
            uint8_t *buf = msg_len ? (uint8_t *)k68_malloc(msg_len) : NULL;
            if (msg_len && !buf) { res = -ENOMEM; break; }
            if (msg_len && u_copy_from(p, buf, msg_uva, msg_len) != 0) { k68_free(buf); res = -EFAULT; break; }
            /* Insert sorted by descending priority, FIFO within equal priority */
            uint32_t ins = mq->curmsgs;
            while (ins > 0 && mq->msgs[ins - 1U].prio < prio) {
                mq->msgs[ins] = mq->msgs[ins - 1U];
                ins--;
            }
            mq->msgs[ins].prio = prio;
            mq->msgs[ins].len = msg_len;
            mq->msgs[ins].data = buf;
            bool was_empty = (mq->curmsgs == 0);
            mq->curmsgs++;
            if (was_empty && mq->notify_proc_idx >= 0 && mq->notify_proc_idx < MAX_PROCS) {
                proc_t *np = &g_procs[mq->notify_proc_idx];
                if (np->state != PROC_FREE && np->state != PROC_ZOMBIE && mq->notify_method == 0 && mq->notify_signo >= 1 && mq->notify_signo <= 64) {
                    proc_sigq_push(np, mq->notify_signo, -3 /* SI_MESGQ */, p->tgid, p->uid, mq->notify_val, 0, 0);
                    proc_set_sig_pending(np, mq->notify_signo);
                }
                mq->notify_proc_idx = -1;
            }
            wake_io_waiters();
            res = 0; break;
        }
        case SYS_MQ_TIMEDRECEIVE:
        case SYS_MQ_TIMEDRECEIVE_TIME64: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_MQUEUE) { res = -EBADF; break; }
            if ((of->flags & L_O_ACCMODE) == L_O_WRONLY) { res = -EBADF; break; }
            int mi = of->aux_idx;
            if (mi < 0 || mi >= MAX_POSIX_MQ || !g_posix_mq[mi].used) { res = -EBADF; break; }
            posix_mq_t *mq = &g_posix_mq[mi];
            uint32_t msg_uva = d2, msg_len = d3, prio_uva = d4, ts_uva = d5;
            if (msg_len < mq->msgsize) { res = -EMSGSIZE; break; }
            if (mq->curmsgs == 0) {
                if (of->flags & L_O_NONBLOCK) { res = -EAGAIN; break; }
                uint64_t deadline = 0;
                if (ts_uva) {
                    uint64_t s = 0, ns = 0;
                    int prc = parse_timespec_uva(p, ts_uva, nr == SYS_MQ_TIMEDRECEIVE_TIME64, &s, &ns);
                    if (prc != 0) { res = prc; break; }
                    deadline = abs_ms_to_mono_deadline(0U, ts_to_ms_ceil(s, ns), k68_now_ms());
                    if (deadline <= k68_now_ms()) { res = -ETIMEDOUT; break; }
                }
                int other = pick_runnable_other(ci);
                if (other >= 0) {
                    p->io_deadline_ms = deadline;
                    trapframe_t *ntf = cooperative_io_block(ci, WAIT_IO, -1);
                    if (ntf) return ntf;
                } else if (deadline) {
                    bool got_sig = single_proc_sleep_until(p, deadline);
                    res = got_sig ? -EINTR : -ETIMEDOUT;
                    break;
                }
                if (deadline && k68_now_ms() >= deadline) { res = -ETIMEDOUT; break; }
                res = proc_has_unmasked_pending(p) ? -EINTR : -EAGAIN;
                break;
            }
            posix_mq_msg_t m = mq->msgs[0];
            for (uint32_t j = 1; j < mq->curmsgs; j++) mq->msgs[j - 1U] = mq->msgs[j];
            mq->curmsgs--;
            mq->msgs[mq->curmsgs].data = NULL;
            if (m.len && u_copy_to(p, msg_uva, m.data, m.len) != 0) {
                if (m.data) k68_free(m.data);
                res = -EFAULT; break;
            }
            if (m.data) k68_free(m.data);
            if (prio_uva) u_copy_to(p, prio_uva, &m.prio, 4);
            wake_io_waiters();
            res = (int32_t)m.len; break;
        }
        case SYS_MQ_NOTIFY: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_MQUEUE) { res = -EBADF; break; }
            int mi = of->aux_idx;
            if (mi < 0 || mi >= MAX_POSIX_MQ || !g_posix_mq[mi].used) { res = -EBADF; break; }
            posix_mq_t *mq = &g_posix_mq[mi];
            if (!d2) {
                if (mq->notify_proc_idx == ci) mq->notify_proc_idx = -1;
                res = 0; break;
            }
            if (mq->notify_proc_idx >= 0) { res = -EBUSY; break; }
            uint8_t ev[16];
            if (u_copy_from(p, ev, d2, 12) != 0) { res = -EFAULT; break; }
            uint32_t sval = fs_rd32be(ev + 0);
            int32_t signo = rd_be32s(ev + 4);
            int32_t method = rd_be32s(ev + 8);
            if (method == 0 && (signo < 1 || signo > 64)) { res = -EINVAL; break; }
            mq->notify_proc_idx = ci;
            mq->notify_method = method;
            mq->notify_signo = signo;
            mq->notify_val = sval;
            res = 0; break;
        }
        case SYS_MQ_GETSETATTR: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_MQUEUE) { res = -EBADF; break; }
            int mi = of->aux_idx;
            if (mi < 0 || mi >= MAX_POSIX_MQ || !g_posix_mq[mi].used) { res = -EBADF; break; }
            posix_mq_t *mq = &g_posix_mq[mi];
            if (d3 /* oldattr */) {
                uint8_t ab[32]; k68_memset(ab, 0, sizeof(ab));
                wr_be32(ab + 0, of->flags & L_O_NONBLOCK);
                wr_be32(ab + 4, mq->maxmsg);
                wr_be32(ab + 8, mq->msgsize);
                wr_be32(ab + 12, mq->curmsgs);
                if (u_copy_to(p, d3, ab, 32) != 0) { res = -EFAULT; break; }
            }
            if (d2 /* newattr */) {
                uint8_t ab[32];
                if (u_copy_from(p, ab, d2, 16) != 0) { res = -EFAULT; break; }
                uint32_t nf = fs_rd32be(ab + 0);
                if (nf & L_O_NONBLOCK) of->flags |= L_O_NONBLOCK;
                else of->flags &= ~L_O_NONBLOCK;
            }
            res = 0; break;
        }

        /* ==================== Extended Attributes (<sys/xattr.h>) ==================== */
        case SYS_SETXATTR: case SYS_LSETXATTR: case SYS_FSETXATTR: {
            char path[256], px[512], name[64];
            if (nr == SYS_FSETXATTR) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (!of->path[0]) { res = -EOPNOTSUPP; break; }
                k68_strncpy(px, of->path, sizeof(px) - 1);
            } else {
                if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
                resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
                fs_stat_t st;
                int src = vfs_stat_posix(px, &st, nr == SYS_SETXATTR);
                if (src != 0) { res = src; break; }
            }
            if (u_copy_str(p, name, d2, sizeof(name)) < 0) { res = -EFAULT; break; }
            uint32_t vlen = d4;
            if (vlen > XATTR_MAX_VAL) { res = -ERANGE; break; }
            uint8_t *vb = vlen ? (uint8_t *)k68_malloc(vlen) : NULL;
            if (vlen && !vb) { res = -ENOMEM; break; }
            if (vlen && u_copy_from(p, vb, d3, vlen) != 0) { k68_free(vb); res = -EFAULT; break; }
            res = xattr_set(px, name, vb, vlen, d5);
            if (vb) k68_free(vb);
            break;
        }
        case SYS_GETXATTR: case SYS_LGETXATTR: case SYS_FGETXATTR: {
            char path[256], px[512], name[64];
            if (nr == SYS_FGETXATTR) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (!of->path[0]) { res = -ENODATA; break; }
                k68_strncpy(px, of->path, sizeof(px) - 1);
            } else {
                if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
                resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
                fs_stat_t st;
                int src = vfs_stat_posix(px, &st, nr == SYS_GETXATTR);
                if (src != 0) { res = src; break; }
            }
            if (u_copy_str(p, name, d2, sizeof(name)) < 0) { res = -EFAULT; break; }
            res = xattr_get(px, name, p, d3, d4);
            break;
        }
        case SYS_LISTXATTR: case SYS_LLISTXATTR: case SYS_FLISTXATTR: {
            char path[256], px[512];
            if (nr == SYS_FLISTXATTR) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (!of->path[0]) { res = 0; break; }
                k68_strncpy(px, of->path, sizeof(px) - 1);
            } else {
                if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
                resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
                fs_stat_t st;
                int src = vfs_stat_posix(px, &st, nr == SYS_LISTXATTR);
                if (src != 0) { res = src; break; }
            }
            res = xattr_list(px, p, d2, d3);
            break;
        }
        case SYS_REMOVEXATTR: case SYS_LREMOVEXATTR: case SYS_FREMOVEXATTR: {
            char path[256], px[512], name[64];
            if (nr == SYS_FREMOVEXATTR) {
                ofile_t *of = proc_get_of(p, (int)d1);
                if (!of) { res = -EBADF; break; }
                if (!of->path[0]) { res = -ENODATA; break; }
                k68_strncpy(px, of->path, sizeof(px) - 1);
            } else {
                if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
                resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
                fs_stat_t st;
                int src = vfs_stat_posix(px, &st, nr == SYS_REMOVEXATTR);
                if (src != 0) { res = src; break; }
            }
            if (u_copy_str(p, name, d2, sizeof(name)) < 0) { res = -EFAULT; break; }
            res = xattr_remove(px, name);
            break;
        }

        /* ==================== Modern Linux/glibc Syscalls ==================== */
        case SYS_OPENAT2: {
            int dfd = (int32_t)d1;
            char path[256], px[512], base[512];
            if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
            if (d4 < 24U || d4 > 4096U) { res = -EINVAL; break; }
            uint8_t hb[24];
            if (!d3 || u_copy_from(p, hb, d3, 24) != 0) { res = -EFAULT; break; }
            uint64_t fl = fs_rd64be(hb + 0);
            uint64_t md = fs_rd64be(hb + 8);
            uint64_t rsv = fs_rd64be(hb + 16);
            if (rsv & ~L_RESOLVE_ALL_MASK) { res = -EINVAL; break; }
            /* Determine base directory for RESOLVE_BENEATH / RESOLVE_IN_ROOT */
            if (dfd == L_AT_FDCWD) k68_strncpy(base, p->cwd, sizeof(base) - 1);
            else {
                ofile_t *dof = proc_get_of(p, dfd);
                if (!dof || dof->kind != OF_DIR) { res = dof ? -ENOTDIR : -EBADF; break; }
                k68_strncpy(base, dof->path, sizeof(base) - 1);
            }
            if ((rsv & L_RESOLVE_BENEATH) && path[0] == '/') { res = -EXDEV; break; }
            if (rsv & L_RESOLVE_IN_ROOT) {
                char norm[512];
                vfs_translate_path(path, "/", norm, sizeof(norm));
                if (k68_strcmp(base, "/") == 0) k68_strncpy(px, norm, sizeof(px) - 1);
                else if (k68_strcmp(norm, "/") == 0) k68_strncpy(px, base, sizeof(px) - 1);
                else k68_snprintf(px, sizeof(px), "%s%s", base, norm);
            } else {
                resolve_proc_path(p, dfd, path, px, sizeof(px));
            }
            if (rsv & L_RESOLVE_BENEATH) {
                size_t bl = k68_strlen(base);
                bool inside = (k68_strcmp(base, "/") == 0) ||
                              (k68_strncmp(px, base, bl) == 0 && (px[bl] == '\0' || px[bl] == '/'));
                if (!inside) { res = -EXDEV; break; }
            }
            if (rsv & L_RESOLVE_NO_SYMLINKS) {
                fs_stat_t lst;
                if (vfs_stat_posix(px, &lst, false) == 0 && (lst.mode & FS_MODE_IFMT) == FS_MODE_IFLNK) {
                    res = -ELOOP; break;
                }
            }
            bool wb = false; int bpidx = -1;
            int r = do_open_path(p, L_AT_FDCWD, px, (uint32_t)fl, (uint32_t)md, &wb, &bpidx);
            if (wb) {
                trapframe_t *ntf = cooperative_io_block(ci, WAIT_PIPE, bpidx);
                if (ntf) return ntf;
                res = -EINTR; break;
            }
            res = r; break;
        }
        case SYS_PIDFD_OPEN: {
            if ((int32_t)d1 <= 0 || (d2 & ~L_O_NONBLOCK)) { res = -EINVAL; break; }
            bool found = false;
            for (int i = 0; i < MAX_PROCS; i++) {
                if (g_procs[i].state != PROC_FREE && g_procs[i].tgid == d1) { found = true; break; }
            }
            if (!found) { res = -ESRCH; break; }
            res = pidfd_alloc_for_pid(p, d1, d2);
            break;
        }
        case SYS_PIDFD_SEND_SIGNAL: {
            if (d4 != 0 || d2 > 64U) { res = -EINVAL; break; }
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            if (of->kind != OF_PIDFD) { res = -EBADF; break; }
            int sig = (int)d2;
            uint32_t tpid = of->pidfd_pid;
            int tidx = -1;
            for (int i = 0; i < MAX_PROCS; i++) {
                if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE && g_procs[i].tgid == tpid) {
                    tidx = i; break;
                }
            }
            if (tidx < 0) { res = -ESRCH; break; }
            if (sig == 0) { res = 0; break; }
            proc_t *t = &g_procs[tidx];
            if (sig == 18 && t->state == PROC_STOPPED) {
                t->state = PROC_RUNNABLE; t->continued = 1;
                wake_parent_for_child(t, t->parent_idx, false, true);
            }
            bool masked = sig_is_masked(t, sig);
            uint32_t handler = fs_rd32be(t->sig_actions[sig] + 0);
            if (!masked && (sig == 9 || (handler == 0 && !sig_is_default_ignore(sig) && !sig_is_stop(sig)))) {
                if (tidx == ci) return proc_do_exit(ci, 0, sig, true);
                proc_kill_other(tidx, sig);
            } else {
                proc_set_sig_pending(t, sig);
                if (t->state == PROC_SLEEPING || t->state == PROC_WAIT_FUTEX ||
                    (t->state == PROC_WAITING && (t->wait_kind == WAIT_IO || t->wait_kind == WAIT_PIPE || t->wait_kind == WAIT_CHILD))) {
                    t->wait_kind = WAIT_NONE;
                    t->state = PROC_RUNNABLE;
                    t->tf.d[0] = (uint32_t)-EINTR;
                }
            }
            res = 0; break;
        }
        case SYS_PIDFD_GETFD: {
            if (d3 != 0) { res = -EINVAL; break; }
            ofile_t *pof = proc_get_of(p, (int)d1);
            if (!pof || pof->kind != OF_PIDFD) { res = -EBADF; break; }
            proc_t *t = NULL;
            for (int i = 0; i < MAX_PROCS; i++) {
                if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE && g_procs[i].tgid == pof->pidfd_pid) {
                    t = &g_procs[i]; break;
                }
            }
            if (!t) { res = -ESRCH; break; }
            fd_table_t *tft = proc_fdtbl(t);
            fd_table_t *ft = proc_fdtbl(p);
            if (!tft || !ft || d2 >= MAX_PROC_FDS || tft->fds[d2] < 0) { res = -EBADF; break; }
            int nfd = proc_alloc_fd(p, 0);
            if (nfd < 0) { res = nfd; break; }
            int ofi = tft->fds[d2];
            ft->fds[nfd] = (int16_t)ofi;
            ft->fd_cloexec[nfd] = 1;
            g_ofiles[ofi].refcnt++;
            res = nfd; break;
        }
        case SYS_CLONE3: {
            if (!d1 || d2 < 64U || d2 > 4096U) { res = -EINVAL; break; }
            uint8_t ca[88]; k68_memset(ca, 0, sizeof(ca));
            if (u_copy_from(p, ca, d1, d2 < sizeof(ca) ? d2 : sizeof(ca)) != 0) { res = -EFAULT; break; }
            uint64_t fl = fs_rd64be(ca + 0);
            uint32_t pidfd_uva = (uint32_t)fs_rd64be(ca + 8);
            uint32_t ctid_uva  = (uint32_t)fs_rd64be(ca + 16);
            uint32_t ptid_uva  = (uint32_t)fs_rd64be(ca + 24);
            uint32_t exit_sig  = (uint32_t)fs_rd64be(ca + 32);
            uint32_t stack     = (uint32_t)fs_rd64be(ca + 40);
            uint32_t stack_sz  = (uint32_t)fs_rd64be(ca + 48);
            uint32_t tls       = (uint32_t)fs_rd64be(ca + 56);
            uint32_t new_usp   = stack ? (stack + stack_sz) : 0U;
            uint32_t cflags    = (uint32_t)fl | (exit_sig & 0xFFU);
            int child = do_fork_or_clone(ci, cflags, new_usp, ptid_uva, tls, ctid_uva);
            if (child < 0) { res = child; break; }
            if ((cflags & L_CLONE_PIDFD) && pidfd_uva) {
                int pfd = pidfd_alloc_for_pid(p, g_procs[child].tgid, 0);
                if (pfd >= 0) u_copy_to(p, pidfd_uva, &pfd, 4);
            }
            if (cflags & L_CLONE_VFORK) {
                p->tf.d[0] = g_procs[child].pid;
                p->wait_vfork_child = child;
                p->wait_kind = WAIT_VFORK;
                p->state = PROC_WAITING;
                switch_to_proc(child);
                return deliver_pending_signals(child);
            }
            res = (int32_t)g_procs[child].pid;
            break;
        }
        case SYS_PROCESS_VM_READV:
        case SYS_PROCESS_VM_WRITEV: {
            if (a0 != 0) { res = -EINVAL; break; }
            proc_t *t = NULL;
            for (int i = 0; i < MAX_PROCS; i++) {
                if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE && g_procs[i].tgid == d1) {
                    t = &g_procs[i]; break;
                }
            }
            if (!t) { res = -ESRCH; break; }
            uint32_t lvec = d2, lcnt = d3, rvec = d4, rcnt = d5;
            if (lcnt > 64U) lcnt = 64U;
            if (rcnt > 64U) rcnt = 64U;
            uint8_t *tmp = (uint8_t *)k68_malloc(4096U);
            if (!tmp) { res = -ENOMEM; break; }
            uint32_t li = 0, loff = 0, ri = 0, roff = 0;
            int32_t tot = 0;
            bool is_rd = (nr == SYS_PROCESS_VM_READV);
            while (li < lcnt && ri < rcnt) {
                uint32_t lv[2], rv[2];
                if (u_copy_from(p, lv, lvec + li * 8U, 8) != 0) { if (!tot) tot = -EFAULT; break; }
                if (u_copy_from(p, rv, rvec + ri * 8U, 8) != 0) { if (!tot) tot = -EFAULT; break; }
                uint32_t lrem = (loff < lv[1]) ? (lv[1] - loff) : 0U;
                uint32_t rrem = (roff < rv[1]) ? (rv[1] - roff) : 0U;
                if (!lrem) { li++; loff = 0; continue; }
                if (!rrem) { ri++; roff = 0; continue; }
                uint32_t ch = lrem < rrem ? lrem : rrem;
                if (ch > 4096U) ch = 4096U;
                int rc;
                if (is_rd) {
                    rc = u_copy_from(t, tmp, rv[0] + roff, ch);
                    if (rc == 0) rc = u_copy_to(p, lv[0] + loff, tmp, ch);
                } else {
                    rc = u_copy_from(p, tmp, lv[0] + loff, ch);
                    if (rc == 0) rc = u_copy_to(t, rv[0] + roff, tmp, ch);
                }
                if (rc != 0) { if (!tot) tot = -EFAULT; break; }
                loff += ch; roff += ch; tot += (int32_t)ch;
            }
            k68_free(tmp);
            res = tot; break;
        }
        case SYS_VMSPLICE: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            bool is_rd = (of->kind == OF_PIPE_R || of->kind == OF_FIFO_R);
            bool is_wr = (of->kind == OF_PIPE_W || of->kind == OF_FIFO_W);
            if (!is_rd && !is_wr) { res = -EBADF; break; }
            int32_t tot = 0;
            for (uint32_t i = 0; i < d3 && i < 64U; i++) {
                uint32_t iov[2];
                if (u_copy_from(p, iov, d2 + i * 8U, 8) != 0) { if (!tot) tot = -EFAULT; break; }
                if (!iov[1]) continue;
                bool wb = false;
                int32_t r = is_rd ? do_read_ofile(p, of, iov[0], iov[1], false, 0, &wb)
                                  : do_write_ofile(p, of, iov[0], iov[1], false, 0, &wb);
                if (r < 0) { if (!tot) tot = r; break; }
                tot += r;
                if ((uint32_t)r < iov[1]) break;
            }
            res = tot; break;
        }
        case SYS_READAHEAD: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            if (of->kind != OF_FILE) { res = -EINVAL; break; }
            res = 0; break;
        }
        /* ==================== Additional glibc 2.39 Syscalls ==================== */
        case SYS_CLOCK_ADJTIME:
        case SYS_CLOCK_ADJTIME64: {
            if (d1 != 0U) { res = -EINVAL; break; }
            if (!d2) { res = -EFAULT; break; }
            uint8_t tx[128]; k68_memset(tx, 0, sizeof(tx));
            if (u_copy_from(p, tx, d2, sizeof(tx)) != 0) { res = -EFAULT; break; }
            uint32_t modes = fs_rd32be(tx + 0);
            if (modes & 0x0100U /* ADJ_SETOFFSET */) {
                int64_t off_sec = (nr == SYS_CLOCK_ADJTIME64) ? rd_be64s(tx + 40) : (int64_t)rd_be32s(tx + 36);
                g_rt_offset_sec += off_sec;
            }
            uint64_t ms = k68_now_ms();
            uint32_t now_s = posix_rt_now_sec();
            uint32_t now_us = (uint32_t)((ms % 1000ULL) * 1000ULL);
            wr_be32(tx + 20, 0U); /* status = 0 (synced) */
            if (nr == SYS_CLOCK_ADJTIME64) {
                wr_be64(tx + 40, (uint64_t)now_s);
                wr_be64(tx + 48, (uint64_t)now_us);
            } else {
                wr_be32(tx + 36, now_s);
                wr_be32(tx + 40, now_us);
            }
            if (u_copy_to(p, d2, tx, sizeof(tx)) != 0) { res = -EFAULT; break; }
            res = 0; /* TIME_OK */
            break;
        }
        case SYS_PKEY_ALLOC: {
            if (d1 != 0 || (d2 & ~3U)) { res = -EINVAL; break; }
            if (!p->pkey_mask) p->pkey_mask = 1U;
            int found = -1;
            for (int k = 1; k < 16; k++) {
                if (!(p->pkey_mask & (1U << k))) { p->pkey_mask |= (uint16_t)(1U << k); found = k; break; }
            }
            res = (found >= 0) ? found : -ENOSPC;
            break;
        }
        case SYS_PKEY_FREE: {
            if (d1 < 1U || d1 >= 16U || !(p->pkey_mask & (1U << d1))) { res = -EINVAL; break; }
            p->pkey_mask &= (uint16_t)~(1U << d1);
            res = 0; break;
        }
        case SYS_PKEY_MPROTECT: {
            if ((int32_t)d4 != -1 && d4 != 0 && (d4 >= 16U || !(p->pkey_mask & (1U << d4)))) {
                res = -EINVAL; break;
            }
            uint32_t s = PAGE_ALIGN_DOWN(d1), e = PAGE_ALIGN_UP(d1 + d2);
            uint8_t prot = (uint8_t)(d3 & 7U);
            bool rd = (prot & L_PROT_READ) != 0 || (prot & L_PROT_EXEC) != 0;
            bool wr = (prot & L_PROT_WRITE) != 0;
            vma_set_prot(p, s, e, prot);
            for (uint32_t va = s; va < e; va += PAGE_SZ) {
                if (mmu68_translate_pa(p->urp, va) != 0) {
                    mmu68_protect_user_page_prot(p->urp, va, rd, wr);
                }
            }
            res = 0; break;
        }
        case SYS_USTAT: {
            uint8_t us[20]; k68_memset(us, 0, sizeof(us));
            wr_be32(us + 0, mmu68_free_frames());
            wr_be32(us + 4, 4096U);
            k68_memcpy(us + 8, "pfs3", 4);
            k68_memcpy(us + 14, "sys", 3);
            res = d2 ? u_copy_to(p, d2, us, sizeof(us)) : -EFAULT;
            break;
        }
        case SYS_UMOUNT2: {
            char path[256], px[512];
            if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
            fs_stat_t st; uint64_t rdev = 0;
            int src = stat_virtual_or_vfs_ex(p, px, false, &st, &rdev);
            if (src != 0) { res = src; break; }
            res = (k68_strcmp(px, "/") == 0) ? -EBUSY : -EINVAL;
            break;
        }
        case SYS_REBOOT: {
            if (d1 != 0xFEE1DEADU) { res = -EINVAL; break; }
            if (d2 != 672274793U && d2 != 85072278U && d2 != 369367448U && d2 != 537993216U) {
                res = -EINVAL; break;
            }
            if (p->euid != 0) { res = -EPERM; break; }
            res = 0; break;
        }
        case SYS_FANOTIFY_INIT: {
            if (d1 & ~0x3FFU) { res = -EINVAL; break; }
            int ii = -1;
            for (int i = 0; i < MAX_INOTIFY_INST; i++) if (!g_inotify[i].used) { ii = i; break; }
            if (ii < 0) { res = -EMFILE; break; }
            inotify_watch_t *ws = (inotify_watch_t *)k68_zalloc(MAX_INOTIFY_WATCHES * sizeof(inotify_watch_t));
            uint8_t *eb = (uint8_t *)k68_zalloc(INOTIFY_BUF_CAP);
            if (!ws || !eb) { if (ws) k68_free(ws); if (eb) k68_free(eb); res = -ENOMEM; break; }
            fd_table_t *ft = proc_fdtbl(p);
            int nfd = proc_alloc_fd(p, 0);
            int o = ofile_alloc(OF_INOTIFY);
            if (!ft || nfd < 0 || o < 0) {
                k68_free(ws); k68_free(eb);
                if (o >= 0) ofile_put(o);
                res = (nfd < 0) ? nfd : -ENFILE; break;
            }
            g_inotify[ii].used = true; g_inotify[ii].next_wd = 1;
            g_inotify[ii].watches = ws; g_inotify[ii].ev_buf = eb; g_inotify[ii].ev_cap = INOTIFY_BUF_CAP;
            g_ofiles[o].aux_idx = ii;
            g_ofiles[o].flags = d2 | ((d1 & 0x02U) ? L_O_NONBLOCK : 0);
            ft->fds[nfd] = (int16_t)o;
            ft->fd_cloexec[nfd] = (d1 & 0x01U) ? 1 : 0;
            res = nfd; break;
        }
        case SYS_FANOTIFY_MARK: {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of || of->kind != OF_INOTIFY) { res = -EBADF; break; }
            if (a0) {
                char path[256], px[512];
                if (u_copy_str(p, path, a0, sizeof(path)) < 0) { res = -EFAULT; break; }
                resolve_proc_path(p, (int32_t)d5, path, px, sizeof(px));
                fs_stat_t st; uint64_t rdev = 0;
                int src = stat_virtual_or_vfs_ex(p, px, false, &st, &rdev);
                if (src != 0) { res = src; break; }
            }
            res = 0; break;
        }


        /* ==================== Legacy POSIX Signal & Select Syscalls ==================== */
        case SYS_RESTART_SYSCALL:
            res = -EINTR; break;
        case SYS_SGETMASK:
            res = (int32_t)p->sig_mask[0]; break;
        case SYS_SSETMASK:
            res = (int32_t)p->sig_mask[0];
            p->sig_mask[0] = d1 & ~((1U << (9 - 1)) | (1U << (19 - 1)));
            break;
        case SYS_SIGPENDING:
            res = d1 ? u_copy_to(p, d1, &p->sig_pending[0], 4) : -EFAULT;
            break;
        case SYS_SIGPROCMASK: {
            if (d3) u_copy_to(p, d3, &p->sig_mask[0], 4);
            if (d2) {
                uint32_t set = 0;
                if (u_copy_from(p, &set, d2, 4) != 0) { res = -EFAULT; break; }
                if (d1 == 0) p->sig_mask[0] |= set;
                else if (d1 == 1) p->sig_mask[0] &= ~set;
                else if (d1 == 2) p->sig_mask[0] = set;
                else { res = -EINVAL; break; }
                p->sig_mask[0] &= ~((1U << (9 - 1)) | (1U << (19 - 1)));
            }
            res = 0; break;
        }
        case SYS_SIGNAL: {
            int sig = (int)d1;
            if (sig < 1 || sig > 64 || sig == 9 || sig == 19) { res = -EINVAL; break; }
            uint32_t old_h = fs_rd32be(p->sig_actions[sig] + 0);
            uint8_t act[20]; k68_memset(act, 0, sizeof(act));
            wr_be32(act + 0, d2);
            wr_be32(act + 4, 0xC0000000U); /* SA_ONESHOT | SA_NOMASK compat */
            k68_memcpy(p->sig_actions[sig], act, 20);
            res = (int32_t)old_h; break;
        }
        case SYS_SIGACTION: {
            int sig = (int)d1;
            if (sig < 1 || sig > 64) { res = -EINVAL; break; }
            if (d2 && (sig == 9 || sig == 19)) { res = -EINVAL; break; }
            if (d3) {
                uint8_t oa[16]; k68_memset(oa, 0, sizeof(oa));
                wr_be32(oa + 0, fs_rd32be(p->sig_actions[sig] + 0));
                wr_be32(oa + 4, fs_rd32be(p->sig_actions[sig] + 12));
                wr_be32(oa + 8, fs_rd32be(p->sig_actions[sig] + 4));
                wr_be32(oa + 12, fs_rd32be(p->sig_actions[sig] + 8));
                u_copy_to(p, d3, oa, 16);
            }
            if (d2) {
                uint8_t ia[16], act[20]; k68_memset(act, 0, sizeof(act));
                if (u_copy_from(p, ia, d2, 16) != 0) { res = -EFAULT; break; }
                wr_be32(act + 0, fs_rd32be(ia + 0));
                wr_be32(act + 4, fs_rd32be(ia + 8));
                wr_be32(act + 8, fs_rd32be(ia + 12));
                wr_be32(act + 12, fs_rd32be(ia + 4));
                k68_memcpy(p->sig_actions[sig], act, 20);
            }
            res = 0; break;
        }
        case SYS_SIGSUSPEND: {
            p->sigsuspend_saved_mask[0] = p->sig_mask[0];
            p->sigsuspend_saved_mask[1] = p->sig_mask[1];
            p->sigsuspend_active = 1;
            p->sig_mask[0] = d3 & ~((1U << (9 - 1)) | (1U << (19 - 1)));
            while (!proc_has_unmasked_pending(p)) {
                int other = pick_runnable_other(ci);
                if (other >= 0) {
                    p->wait_kind = WAIT_SIG;
                    p->sleep_until_ms = 0;
                    p->state = PROC_SLEEPING;
                    p->tf.d[0] = (uint32_t)-EINTR;
                    switch_to_proc(other);
                    return deliver_pending_signals(other);
                }
                net_poll(); check_timers_and_sleepers();
            }
            res = -EINTR; break;
        }
        case SYS_SIGRETURN: {
            uint32_t frame_uva = p->tf.usp - 4U;
            k68_sigframe_t *sf = (k68_sigframe_t *)k68_malloc(sizeof(k68_sigframe_t));
            if (!sf) return proc_do_exit(ci, 0, 11, true);
            if (u_copy_from(p, sf, frame_uva, sizeof(*sf)) != 0 || sf->magic != K68_SIGFRAME_MAGIC) {
                k68_free(sf);
                return proc_do_exit(ci, 0, 11, true);
            }
            p->tf = sf->saved_tf;
            p->sig_mask[0] = sf->saved_mask[0] & ~((1U << (9 - 1)) | (1U << (19 - 1)));
            p->sig_mask[1] = sf->saved_mask[1];
            k68_memcpy(p->fpu_state, sf->saved_fpu, sizeof(p->fpu_state));
            k68_restore_fpu(p->fpu_state);
            k68_free(sf);
            return deliver_pending_signals(ci);
        }
        case SYS_SELECT: {
            uint32_t sa[5];
            if (!d1 || u_copy_from(p, sa, d1, 20) != 0) { res = -EFAULT; break; }
            uint32_t nfds = sa[0] > MAX_PROC_FDS ? MAX_PROC_FDS : sa[0];
            uint32_t nbytes = ((nfds + 31U) / 32U) * 4U;
            if (nbytes > 16U) nbytes = 16U;
            uint32_t rin[4] = {0}, win[4] = {0}, ein[4] = {0};
            if (sa[1] && nbytes && u_copy_from(p, rin, sa[1], nbytes) != 0) { res = -EFAULT; break; }
            if (sa[2] && nbytes && u_copy_from(p, win, sa[2], nbytes) != 0) { res = -EFAULT; break; }
            if (sa[3] && nbytes && u_copy_from(p, ein, sa[3], nbytes) != 0) { res = -EFAULT; break; }
            int r = do_select_once(p, nfds, sa[1], sa[2], sa[3], rin, win, ein, nbytes);
            if (r == 0) {
                uint32_t z[4] = {0};
                if (sa[1] && nbytes) u_copy_to(p, sa[1], z, nbytes);
                if (sa[2] && nbytes) u_copy_to(p, sa[2], z, nbytes);
                if (sa[3] && nbytes) u_copy_to(p, sa[3], z, nbytes);
            }
            res = r; break;
        }

        /* ========= Phase 3: Remaining 83 Linux m68k syscalls (433/433 complete) ========= */
        case 18: /* oldstat */
        case 84: /* oldlstat */ {
            char path[256], px[512];
            if (u_copy_str(p, path, d1, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, L_AT_FDCWD, path, px, sizeof(px));
            fs_stat_t st; uint64_t rdev = 0;
            int src = stat_virtual_or_vfs_ex(p, px, nr == 84, &st, &rdev);
            if (src != 0) { res = src; break; }
            uint8_t b[32]; p3_fill_old_kstat(b, &st, rdev);
            res = u_copy_to(p, d2, b, sizeof(b)); break;
        }
        case 28: /* oldfstat */ {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            fs_stat_t st; uint64_t rdev = 0;
            int src = fstat_ofile(p, of, &st, &rdev);
            if (src != 0) { res = src; break; }
            uint8_t b[32]; p3_fill_old_kstat(b, &st, rdev);
            res = u_copy_to(p, d2, b, sizeof(b)); break;
        }
        case 89: /* readdir (old_linux_dirent: 1 entry) */ {
            int r = do_getdents(p, (int)d1, d2, 280, false);
            res = (r > 0) ? 1 : r;
            break;
        }
        case 21: /* mount */ {
            char src[64], tgt[64];
            if (u_copy_str(p, src, d1, sizeof(src)) < 0 || u_copy_str(p, tgt, d2, sizeof(tgt)) < 0) {
                res = -EFAULT; break;
            }
            if (p->euid != 0) { res = -EPERM; break; }
            res = 0; break;
        }
        case 22: /* umount */ {
            char tgt[64];
            if (u_copy_str(p, tgt, d1, sizeof(tgt)) < 0) { res = -EFAULT; break; }
            if (p->euid != 0) { res = -EPERM; break; }
            res = 0; break;
        }
        case 135: /* sysfs */ {
            if (d1 == 1) {
                char fn[32];
                if (u_copy_str(p, fn, d2, sizeof(fn)) < 0) { res = -EFAULT; break; }
                res = -EINVAL;
                for (int i = 0; i < 6; i++) {
                    if (k68_strcmp(fn, g_p3_fstypes[i]) == 0) { res = i; break; }
                }
            } else if (d1 == 2) {
                if (d2 >= 6 || !d3) { res = -EINVAL; break; }
                res = u_copy_to(p, d3, g_p3_fstypes[d2], (uint32_t)k68_strlen(g_p3_fstypes[d2]) + 1U);
            } else if (d1 == 3) {
                res = 6;
            } else {
                res = -EINVAL;
            }
            break;
        }
        case 217: /* pivot_root */ {
            if (p->euid != 0) { res = -EPERM; break; }
            res = (!d1 || !d2) ? -EINVAL : 0; break;
        }
        case 340: /* name_to_handle_at */ {
            char path[128], px[256];
            if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, (int)d1, path, px, sizeof(px));
            uint32_t hbuf[4];
            if (!d3 || u_copy_from(p, hbuf, d3, 8) != 0) { res = -EFAULT; break; }
            if (hbuf[0] < 4U) { hbuf[0] = 4U; (void)u_copy_to(p, d3, hbuf, 4); res = -EOVERFLOW; break; }
            int slot = -1;
            for (int i = 0; i < 8; i++) if (!g_p3_fhandles[i].used) { slot = i; break; }
            if (slot < 0) slot = 0;
            g_p3_fhandles[slot].used = 1;
            g_p3_fhandles[slot].handle_id = g_p3_next_fh++;
            k68_strncpy(g_p3_fhandles[slot].path, px, sizeof(g_p3_fhandles[slot].path) - 1);
            g_p3_fhandles[slot].path[sizeof(g_p3_fhandles[slot].path) - 1] = '\0';
            hbuf[0] = 4U; hbuf[1] = 1U; hbuf[2] = g_p3_fhandles[slot].handle_id;
            (void)u_copy_to(p, d3, hbuf, 12);
            if (d4) { int32_t mid = 1; (void)u_copy_to(p, d4, &mid, 4); }
            res = 0; break;
        }
        case 341: /* open_by_handle_at */ {
            uint32_t hbuf[3];
            if (!d2 || u_copy_from(p, hbuf, d2, 12) != 0) { res = -EFAULT; break; }
            int found = -1;
            for (int i = 0; i < 8; i++) {
                if (g_p3_fhandles[i].used && g_p3_fhandles[i].handle_id == hbuf[2]) { found = i; break; }
            }
            if (found < 0) { res = -ESTALE; break; }
            res = do_open_path(p, L_AT_FDCWD, g_p3_fhandles[found].path, d3, 0, NULL, NULL); break;
        }
        case 428: /* open_tree */ {
            char path[128], px[256];
            if (u_copy_str(p, path, d2, sizeof(path)) < 0) { res = -EFAULT; break; }
            resolve_proc_path(p, (int)d1, path, px, sizeof(px));
            res = do_open_path(p, L_AT_FDCWD, px, 0, 0, NULL, NULL); break;
        }
        case 429: /* move_mount */
        case 442: /* mount_setattr */
            res = (p->euid == 0) ? 0 : -EPERM; break;
        case 430: /* fsopen */
        case 432: /* fsmount */
        case 433: /* fspick */ {
            int fd = proc_alloc_fd(p, 0);
            int o = ofile_alloc(OF_EVENTFD);
            if (fd < 0 || o < 0) { if (o >= 0) ofile_put(o); res = -EMFILE; break; }
            g_ofiles[o].eventfd_val = 1;
            res = finish_open_fd(proc_fdtbl(p), fd, o, 0); break;
        }
        case 431: /* fsconfig */
            res = 0; break;
        case 451: /* cachestat */ {
            ofile_t *of = proc_get_of(p, (int)d1);
            if (!of) { res = -EBADF; break; }
            fs_stat_t st; uint64_t rdev = 0;
            int src = fstat_ofile(p, of, &st, &rdev);
            if (src != 0) { res = src; break; }
            uint64_t pages = (st.size + 4095ULL) / 4096ULL;
            uint64_t cs[5] = { pages, 0, 0, 0, 0 };
            res = d3 ? u_copy_to(p, d3, cs, sizeof(cs)) : -EFAULT; break;
        }
        case 457: /* statmount */ {
            if (!d2 || d3 < 32) { res = -EINVAL; break; }
            uint8_t sm[160]; k68_memset(sm, 0, sizeof(sm));
            uint32_t sz = (d3 < sizeof(sm)) ? d3 : (uint32_t)sizeof(sm);
            fs_wr32be(sm + 0, sz);
            fs_wr32be(sm + 12, 0x00000001U); /* STATMOUNT_SB_BASIC */
            fs_wr32be(sm + 24, 0x50465333U); /* 'PFS3' */
            fs_wr32be(sm + 44, 1U);          /* mnt_id */
            fs_wr32be(sm + 52, 1U);          /* mnt_parent_id */
            res = u_copy_to(p, d2, sm, sz); break;
        }
        case 458: /* listmount */ {
            if (!d2 || d3 == 0) { res = -EINVAL; break; }
            uint64_t mid = 1ULL;
            int rc = u_copy_to(p, d2, &mid, 8);
            res = (rc == 0) ? 1 : rc; break;
        }
        case 241: /* io_setup */ {
            if (!d2 || d1 == 0) { res = -EINVAL; break; }
            int slot = -1;
            for (int i = 0; i < 4; i++) if (!g_p3_aio[i].used) { slot = i; break; }
            if (slot < 0) { res = -EAGAIN; break; }
            k68_memset(&g_p3_aio[slot], 0, sizeof(p3_aio_ctx_t));
            g_p3_aio[slot].used = 1;
            g_p3_aio[slot].nr_max = (d1 > 8U) ? 8U : d1;
            uint32_t ctx = 0xA1000000U | (uint32_t)(slot + 1);
            res = u_copy_to(p, d2, &ctx, 4); break;
        }
        case 242: /* io_destroy */ {
            int slot = (int)(d1 & 0xFFU) - 1;
            if ((d1 & 0xFFFFFF00U) != 0xA1000000U || slot < 0 || slot >= 4 || !g_p3_aio[slot].used) {
                res = -EINVAL; break;
            }
            g_p3_aio[slot].used = 0; res = 0; break;
        }
        case 244: /* io_submit */ {
            int slot = (int)(d1 & 0xFFU) - 1;
            if ((d1 & 0xFFFFFF00U) != 0xA1000000U || slot < 0 || slot >= 4 || !g_p3_aio[slot].used) {
                res = -EINVAL; break;
            }
            p3_aio_ctx_t *ctx = &g_p3_aio[slot];
            int done = 0;
            for (uint32_t i = 0; i < d2 && i < 8U; i++) {
                uint32_t iocb_uva = 0;
                if (u_copy_from(p, &iocb_uva, d3 + i * 4U, 4) != 0 || !iocb_uva) break;
                uint8_t cb[64];
                if (u_copy_from(p, cb, iocb_uva, 64) != 0) break;
                uint64_t data = ((uint64_t)fs_rd32be(cb + 0) << 32) | fs_rd32be(cb + 4);
                uint16_t op = fs_rd16be(cb + 16);
                int fd = (int)fs_rd32be(cb + 20);
                uint32_t buf = fs_rd32be(cb + 28);
                uint32_t nb = fs_rd32be(cb + 36);
                uint64_t off = ((uint64_t)fs_rd32be(cb + 40) << 32) | fs_rd32be(cb + 44);
                int64_t r = -EINVAL;
                ofile_t *of = proc_get_of(p, fd);
                if (of) {
                    bool wb = false;
                    if (op == 0 /* PREAD */) r = do_read_ofile(p, of, buf, nb, true, off, &wb);
                    else if (op == 1 /* PWRITE */) r = do_write_ofile(p, of, buf, nb, true, off, &wb);
                    else if (op == 2 || op == 3) r = 0;
                } else r = -EBADF;
                p3_io_event_t *e = &ctx->ev[ctx->tail & 7U];
                e->data = data; e->obj = (uint64_t)iocb_uva; e->res = r; e->res2 = 0;
                ctx->tail++;
                done++;
            }
            res = done; break;
        }
        case 243: /* io_getevents */
        case 416: /* io_pgetevents_time64 */ {
            int slot = (int)(d1 & 0xFFU) - 1;
            if ((d1 & 0xFFFFFF00U) != 0xA1000000U || slot < 0 || slot >= 4 || !g_p3_aio[slot].used) {
                res = -EINVAL; break;
            }
            p3_aio_ctx_t *ctx = &g_p3_aio[slot];
            uint32_t got = 0;
            while (got < d3 && ctx->head != ctx->tail) {
                p3_io_event_t *e = &ctx->ev[ctx->head & 7U];
                uint8_t raw[32];
                fs_wr32be(raw + 0,  (uint32_t)(e->data >> 32));
                fs_wr32be(raw + 4,  (uint32_t)e->data);
                fs_wr32be(raw + 8,  (uint32_t)(e->obj >> 32));
                fs_wr32be(raw + 12, (uint32_t)e->obj);
                fs_wr32be(raw + 16, (uint32_t)((uint64_t)e->res >> 32));
                fs_wr32be(raw + 20, (uint32_t)e->res);
                fs_wr32be(raw + 24, 0); fs_wr32be(raw + 28, 0);
                if (d4 && u_copy_to(p, d4 + got * 32U, raw, 32) != 0) break;
                ctx->head++;
                got++;
            }
            res = (int32_t)got; break;
        }
        case 245: /* io_cancel */
            res = -EAGAIN; break;
        case 425: /* io_uring_setup */ {
            int slot = -1;
            for (int i = 0; i < 4; i++) if (!g_p3_uring[i].used) { slot = i; break; }
            if (slot < 0) { res = -EMFILE; break; }
            int fd = proc_alloc_fd(p, 0);
            int o = ofile_alloc(OF_EVENTFD);
            if (fd < 0 || o < 0) { if (o >= 0) ofile_put(o); res = -EMFILE; break; }
            g_ofiles[o].eventfd_val = 0;
            fd = finish_open_fd(proc_fdtbl(p), fd, o, 0);
            g_p3_uring[slot].used = 1;
            g_p3_uring[slot].fd = fd;
            g_p3_uring[slot].sq_entries = d1 ? d1 : 8U;
            g_p3_uring[slot].cq_entries = g_p3_uring[slot].sq_entries * 2U;
            if (d2) {
                uint8_t prm[120]; k68_memset(prm, 0, sizeof(prm));
                fs_wr32be(prm + 0, g_p3_uring[slot].sq_entries);
                fs_wr32be(prm + 4, g_p3_uring[slot].cq_entries);
                (void)u_copy_to(p, d2, prm, sizeof(prm));
            }
            res = fd; break;
        }
        case 426: /* io_uring_enter */
            res = (int32_t)d2; break;
        case 427: /* io_uring_register */
            res = (d2 <= 30U) ? 0 : -EINVAL; break;
        case 279: /* add_key */ {
            char kt[12], kd[24];
            if (u_copy_str(p, kt, d1, sizeof(kt)) < 0 || u_copy_str(p, kd, d2, sizeof(kd)) < 0) {
                res = -EFAULT; break;
            }
            int slot = -1;
            for (int i = 0; i < 8; i++) if (!g_p3_keys[i].used) { slot = i; break; }
            if (slot < 0) slot = 0;
            p3_key_t *k = &g_p3_keys[slot];
            k->used = 1; k->id = g_p3_next_key++;
            k68_strncpy(k->type, kt, 11); k68_strncpy(k->desc, kd, 23);
            uint32_t cl = (d4 > 48U) ? 48U : d4;
            if (d3 && cl) (void)u_copy_from(p, k->data, d3, cl);
            k->len = (uint16_t)cl;
            res = (int32_t)k->id; break;
        }
        case 280: /* request_key */ {
            char kt[12], kd[24];
            if (u_copy_str(p, kt, d1, sizeof(kt)) < 0 || u_copy_str(p, kd, d2, sizeof(kd)) < 0) {
                res = -EFAULT; break;
            }
            res = -ENOKEY;
            for (int i = 0; i < 8; i++) {
                if (g_p3_keys[i].used && k68_strcmp(g_p3_keys[i].type, kt) == 0 &&
                    k68_strcmp(g_p3_keys[i].desc, kd) == 0) { res = (int32_t)g_p3_keys[i].id; break; }
            }
            break;
        }
        case 281: /* keyctl */ {
            int cmd = (int)d1;
            if (cmd == 0 /* KEYCTL_GET_KEYRING_ID */) { res = (int32_t)(d2 ? d2 : 1U); break; }
            if (cmd == 11 /* KEYCTL_READ */) {
                res = -ENOKEY;
                for (int i = 0; i < 8; i++) {
                    if (g_p3_keys[i].used && g_p3_keys[i].id == d2) {
                        uint32_t n = (g_p3_keys[i].len < d4) ? g_p3_keys[i].len : d4;
                        if (d3 && n) (void)u_copy_to(p, d3, g_p3_keys[i].data, n);
                        res = (int32_t)g_p3_keys[i].len; break;
                    }
                }
                break;
            }
            if (cmd == 3 /* KEYCTL_REVOKE */ || cmd == 21 /* KEYCTL_INVALIDATE */ || cmd == 9 /* KEYCTL_UNLINK */) {
                for (int i = 0; i < 8; i++) if (g_p3_keys[i].used && g_p3_keys[i].id == d2) g_p3_keys[i].used = 0;
                res = 0; break;
            }
            if (cmd == 6 /* KEYCTL_DESCRIBE */) {
                res = -ENOKEY;
                for (int i = 0; i < 8; i++) {
                    if (g_p3_keys[i].used && g_p3_keys[i].id == d2) {
                        char db[64];
                        k68_snprintf(db, sizeof(db), "%s;0;0;3f010000;%s", g_p3_keys[i].type, g_p3_keys[i].desc);
                        uint32_t dl = (uint32_t)k68_strlen(db) + 1U;
                        if (d3 && d4 >= dl) (void)u_copy_to(p, d3, db, dl);
                        res = (int32_t)dl; break;
                    }
                }
                break;
            }
            res = 0; break;
        }
        case 103: /* syslog */ {
            if (d1 == 10 /* SIZE_BUFFER */) { res = (int32_t)sizeof(g_p3_klog); break; }
            if (d1 == 9  /* SIZE_UNREAD */) { res = (int32_t)g_p3_klog_len; break; }
            if (d1 == 5  /* CLEAR */)       { g_p3_klog_len = 0; res = 0; break; }
            if (d1 == 2 || d1 == 3 || d1 == 4) {
                uint32_t n = (g_p3_klog_len < d3) ? g_p3_klog_len : d3;
                if (d2 && n && u_copy_to(p, d2, g_p3_klog, n) != 0) { res = -EFAULT; break; }
                if (d1 == 4) g_p3_klog_len = 0;
                res = (int32_t)n; break;
            }
            res = 0; break;
        }
        case 124: /* adjtimex */ {
            if (!d1) { res = -EFAULT; break; }
            uint8_t tx[128]; k68_memset(tx, 0, sizeof(tx));
            fs_wr32be(tx + 36, 10000U); /* tick */
            fs_wr32be(tx + 44, 1U);     /* precision */
            uint64_t ms = k68_now_ms();
            fs_wr32be(tx + 72, (uint32_t)(ms / 1000ULL));
            fs_wr32be(tx + 76, (uint32_t)((ms % 1000ULL) * 1000ULL));
            (void)u_copy_to(p, d1, tx, sizeof(tx));
            res = 0; break;
        }
        case 282: /* ioprio_set */ {
            proc_t *tp = p3_find_proc(d2);
            if (!tp) { res = -ESRCH; break; }
            g_p3_ioprio[(int)(tp - g_procs)] = (uint16_t)(d3 & 0xFFFFU);
            res = 0; break;
        }
        case 283: /* ioprio_get */ {
            proc_t *tp = p3_find_proc(d2);
            if (!tp) { res = -ESRCH; break; }
            uint16_t v = g_p3_ioprio[(int)(tp - g_procs)];
            res = (int32_t)(v ? v : ((2U << 13) | 4U)); /* IOPRIO_CLASS_BE, level 4 */
            break;
        }
        case 332: /* perf_event_open */ {
            int fd = proc_alloc_fd(p, 0);
            int o = ofile_alloc(OF_EVENTFD);
            if (fd < 0 || o < 0) { if (o >= 0) ofile_put(o); res = -EMFILE; break; }
            g_ofiles[o].eventfd_val = k68_now_ms();
            res = finish_open_fd(proc_fdtbl(p), fd, o, 0); break;
        }
        case 347: /* kcmp */ {
            proc_t *p1 = p3_find_proc(d1);
            proc_t *p2 = p3_find_proc(d2);
            if (!p1 || !p2) { res = -ESRCH; break; }
            uintptr_t a = 0, b = 0;
            if (d3 == 0 /* KCMP_FILE */) {
                a = (uintptr_t)proc_get_of(p1, (int)d4);
                b = (uintptr_t)proc_get_of(p2, (int)d5);
            } else if (d3 == 1 /* KCMP_VM */) { a = p1->urp; b = p2->urp; }
            else if (d3 == 2 /* KCMP_FILES */) { a = (uintptr_t)p1->fd_tbl_idx; b = (uintptr_t)p2->fd_tbl_idx; }
            else { a = (uintptr_t)p1; b = (uintptr_t)p2; }
            res = (a == b) ? 0 : ((a < b) ? 1 : 2); break;
        }
        case 380: /* seccomp */ {
            if (d1 == 2 /* SECCOMP_GET_ACTION_AVAIL */) { res = 0; break; }
            if (d1 == 0 || d1 == 1) { g_p3_seccomp[ci] = (uint8_t)(d1 + 1U); res = 0; break; }
            res = -EINVAL; break;
        }
        case 444: /* landlock_create_ruleset */ {
            if (d3 & 1U /* LANDLOCK_CREATE_RULESET_VERSION */) { res = 4; break; }
            int fd = proc_alloc_fd(p, 0);
            int o = ofile_alloc(OF_EVENTFD);
            if (fd < 0 || o < 0) { if (o >= 0) ofile_put(o); res = -EMFILE; break; }
            res = finish_open_fd(proc_fdtbl(p), fd, o, 0); break;
        }
        case 445: /* landlock_add_rule */
        case 446: /* landlock_restrict_self */
            res = 0; break;
        case 449: /* futex_waitv */
            res = -EAGAIN; break;
        case 454: /* futex_wake */ {
            uint32_t fpa = mmu68_translate_pa(p->urp, d1);
            res = (int32_t)futex_wake_addr(p->urp, d1, fpa, d3 ? d3 : 1U, 0xFFFFFFFFU);
            break;
        }
        case 455: /* futex_wait */ {
            uint32_t cur = 0;
            if (u_copy_from(p, &cur, d1, 4) != 0) { res = -EFAULT; break; }
            res = (cur != d2) ? -EAGAIN : 0; break;
        }
        case 456: /* futex_requeue */ {
            uint32_t fpa = mmu68_translate_pa(p->urp, d1);
            res = (int32_t)futex_wake_addr(p->urp, d1, fpa, d3 ? d3 : 1U, 0xFFFFFFFFU);
            break;
        }
        case 459: /* lsm_get_self_attr */
        case 461: /* lsm_list_modules */
            res = 0; break;
        case 460: /* lsm_set_self_attr */
            res = -EOPNOTSUPP; break;
        case 453: /* map_shadow_stack */
            res = do_mmap_common(p, d1, d2 ? d2 : 4096U, 3U, 0x22U /* MAP_PRIVATE|MAP_ANONYMOUS */, -1, 0);
            break;
        case 252: /* remap_file_pages */
        case 268: /* mbind */
        case 270: /* set_mempolicy */
        case 287: /* migrate_pages */
        case 310: /* move_pages */
        case 440: /* process_madvise */
        case 448: /* process_mrelease */
        case 450: /* set_mempolicy_home_node */
        case 303: /* unshare */
        case 344: /* setns */
            res = 0; break;
        case 269: /* get_mempolicy */ {
            if (d1) { int32_t mode = 0; (void)u_copy_to(p, d1, &mode, 4); }
            res = 0; break;
        }
        case 51:  /* acct */
        case 87:  /* swapon */
        case 111: /* vhangup */
        case 115: /* swapoff */
        case 127: /* create_module */
        case 128: /* init_module */
        case 129: /* delete_module */
        case 131: /* quotactl */
        case 313: /* kexec_load */
        case 348: /* finit_module */
        case 354: /* bpf */
        case 373: /* userfaultfd */
        case 443: /* quotactl_fd */
            res = -EPERM; break;
        case 86:  /* uselib */
        case 130: /* get_kernel_syms */
        case 134: /* bdflush */
        case 149: /* _sysctl */
        case 167: /* query_module */
        case 169: /* nfsservctl */
        case 188: /* getpmsg */
        case 189: /* putpmsg */
        case 248: /* lookup_dcookie */
            res = -ENOSYS; break;

        default:
            res = -ENOSYS;
            break;
    }

out_res:
    p->tf.d[0] = (uint32_t)res;
    return deliver_pending_signals(ci);
}

/* Legacy supervisor TRAP #0 wrapper */
uint32_t posix_syscall(uint32_t nr, uint32_t d1, uint32_t d2, uint32_t d3,
                       uint32_t d4, uint32_t d5, uint32_t a0) {
    (void)d2; (void)d3; (void)d4; (void)d5; (void)a0;
    if (nr == SYS_UNAME && d1) {
        char *u = (char *)(uintptr_t)d1;
        k68_memset(u, 0, 390);
        k68_strcpy(u + 0,   "Linux");
        k68_strncpy(u + 65, g_hostname, 64);
        k68_strcpy(u + 130, "6.6.0-amiga060");
        k68_strcpy(u + 195, "#1 AmigaOS68k Clean-Room MC68060 POSIX+Exec");
        k68_strcpy(u + 260, "m68k");
        k68_strncpy(u + 325, g_domainname, 64);
        return 0;
    }
    return (uint32_t)-ENOSYS;
}

/* Format $4 Access Fault handler for User Mode */
trapframe_t *mmu68_handle_fault_trap(trapframe_t *tf) {
    int ci = g_cur_proc;
    if (ci < 0 || ci >= MAX_PROCS || g_procs[ci].state == PROC_FREE) {
        kcon_printf("\n[68060 FAULT] no active proc fa=0x%08x fslw=0x%08x pc=0x%08x\n",
                    tf->fa, tf->fslw, tf->pc);
        g_last_user_rc = 139;
        return NULL;
    }
    proc_t *p = &g_procs[ci];
    p->tf = *tf;

    bool is_write = (tf->fslw & (1U << 23)) != 0 || (tf->fslw & (1U << 11)) != 0;
    if (proc_demand_page(p, tf->fa, is_write) == 0) {
        return &p->tf;
    }
    uint32_t handler = fs_rd32be(p->sig_actions[11] + 0);
    if (handler > 1U && !sig_is_masked(p, 11)) {
        p->sig_fault_addr = tf->fa;
        p->sig_code = vma_find(p, tf->fa) ? 2 /* SEGV_ACCERR */ : 1 /* SEGV_MAPERR */;
        proc_set_sig_pending(p, 11);
        return deliver_pending_signals(ci);
    }
    kcon_printf("\n[SIGSEGV] pid=%u exe=%s pc=0x%08x fa=0x%08x fslw=0x%08x usp=0x%08x\n",
                p->pid, p->exe_path, tf->pc, tf->fa, tf->fslw, tf->usp);
    return proc_do_exit(ci, 0, 11, true);
}

bool posix_in_user_syscall(void) {
    return g_cur_proc >= 0;
}

static int tokenize_exec_args(const char *path, const char *args, char *abuf, size_t abuf_sz,
                              char **argv, int max_args) {
    int argc = 0;
    if (max_args <= 1) return 0;
    argv[argc++] = (char *)path;
    if (args && args[0]) {
        k68_strncpy(abuf, args, abuf_sz);
        abuf[abuf_sz - 1] = '\0';
        char *s = abuf;
        while (*s && argc < max_args - 1) {
            while (*s == ' ' || *s == '\t') s++;
            if (!*s) break;
            char q = 0;
            if (*s == '"' || *s == '\'') q = *s++;
            char *start = s;
            char *dst = s;
            while (*s) {
                if (q) {
                    if (*s == '\\' && s[1] && q == '"') { s++; *dst++ = *s++; continue; }
                    if (*s == q) { s++; break; }
                    *dst++ = *s++;
                } else {
                    if (*s == ' ' || *s == '\t') { s++; break; }
                    *dst++ = *s++;
                }
            }
            *dst = '\0';
            argv[argc++] = start;
        }
    }
    return argc;
}

static int elf32_m68k_spawn_slot(const char *path, int argc, char **argv) {
    int slot = -1;
    for (int i = 0; i < MAX_PROCS; i++) if (g_procs[i].state == PROC_FREE) { slot = i; break; }
    if (slot < 0) return -1;

    int ft_idx = fdtbl_alloc();
    if (ft_idx < 0) return -1;

    char px[512];
    vfs_translate_path(path, g_cwd, px, sizeof(px));

    proc_t *p = &g_procs[slot];
    k68_memset(p, 0, sizeof(*p));
    p->state = PROC_RUNNABLE;
    p->wait_kind = WAIT_NONE;
    p->parent_idx = -1;
    p->pid = g_next_pid++;
    p->tgid = p->pid;
    p->is_thread = false;
    p->ppid = 1;
    p->pgid = p->sid = p->pid;
    p->wait_pipe_idx = -1;
    p->wait_vfork_child = -1;
    p->fd_tbl_idx = ft_idx;
    p->umask_val = 0022U;
    p->altstack_flags = L_SS_DISABLE;
    p->dumpable = 1;
    p->cpu_affinity = 1U;
    p->timerslack_ns = 50000ULL;
    p->cap_eff = p->cap_prm = p->cap_inh = 0xFFFFFFFFU;
    for (int ri = 0; ri < 16; ri++) { p->rlim_cur[ri] = p->rlim_max[ri] = 0xFFFFFFFFFFFFFFFFULL; }
    p->rlim_cur[3] = p->rlim_max[3] = K68_USER_STACK_MAX;
    p->rlim_cur[7] = p->rlim_max[7] = MAX_PROC_FDS;
    p->ru_start_ms = k68_now_ms();
    vfs_translate_path(g_cwd, NULL, p->cwd, sizeof(p->cwd));
    if (k68_strcmp(p->cwd, "/sys") == 0) {
        k68_strcpy(p->cwd, "/");
    } else if (k68_strncmp(p->cwd, "/sys/", 5) == 0) {
        size_t l = k68_strlen(p->cwd + 4);
        k68_memcpy(p->cwd, p->cwd + 4, l + 1);
    }

    fd_table_t *ft = proc_fdtbl(p);
    for (int fd = 0; fd < 3; fd++) {
        int o = ofile_alloc(OF_TTY);
        if (o >= 0) {
            g_ofiles[o].flags = L_O_RDWR;
            g_ofiles[o].aux_idx = fd;
            ft->fds[fd] = (int16_t)o;
        }
    }

    char *def_argv[1] = { px };
    if (argc <= 0 || !argv) { argc = 1; argv = def_argv; }
    char *def_env[6] = {
        "PATH=/usr/bin:/bin:/sbin:/usr/sbin",
        "HOME=/root",
        "TMPDIR=/tmp",
        "TERM=vt100",
        "SHELL=/bin/bash",
        "LC_ALL=C"
    };

    int rc = load_elf_into_proc(p, px, argc, argv, 6, def_env, 0);
    if (rc != 0) {
        proc_release_resources(p);
        k68_memset(p, 0, sizeof(*p));
        p->fd_tbl_idx = -1;
        return -1;
    }
    return slot;
}

bool posix_has_runnable(void) {
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].state == PROC_RUNNABLE) return true;
    }
    return false;
}

int posix_proc_count(void) {
    int c = 0;
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].state != PROC_FREE && g_procs[i].state != PROC_ZOMBIE) c++;
    }
    return c;
}

int posix_list_procs(k68_proc_info_t *out, int max_cnt) {
    if (!out || max_cnt <= 0) return 0;
    int n = 0;
    for (int i = 0; i < MAX_PROCS && n < max_cnt; i++) {
        proc_t *p = &g_procs[i];
        if (p->state == PROC_FREE || p->state == PROC_ZOMBIE) continue;
        out[n].pid = p->tgid ? p->tgid : p->pid;
        out[n].ppid = p->ppid;
        out[n].state = p->state;
        uint32_t kb = 0;
        if (p->vmas) {
            for (int vi = 0; vi < p->vma_count; vi++) {
                if (p->vmas[vi].end > p->vmas[vi].start) {
                    kb += (uint32_t)((p->vmas[vi].end - p->vmas[vi].start) >> 10);
                }
            }
        }
        out[n].mem_kb = kb ? kb : 64U;
        k68_strncpy(out[n].comm, p->comm[0] ? p->comm : "proc", sizeof(out[n].comm) - 1);
        out[n].comm[sizeof(out[n].comm) - 1] = '\0';
        k68_strncpy(out[n].exe_path, p->exe_path, sizeof(out[n].exe_path) - 1);
        out[n].exe_path[sizeof(out[n].exe_path) - 1] = '\0';
        n++;
    }
    return n;
}

int posix_kill_pid(uint32_t pid, int sig) {
    if (pid == 0) return -1;
    int killed = 0;
    for (int i = 0; i < MAX_PROCS; i++) {
        proc_t *p = &g_procs[i];
        if (p->state == PROC_FREE || p->state == PROC_ZOMBIE) continue;
        if (p->tgid == pid || p->pid == pid) {
            if (sig == 9 || sig == 15) {
                wb_ext_win_close_owner(p->tgid);
                teardown_tgid_siblings(i, p->tgid);
                p->exit_status = (uint32_t)(sig & 0x7FU);
                p->state = PROC_FREE;
                killed++;
            }
        }
    }
    return killed > 0 ? 0 : -1;
}

int posix_enter_scheduler(void) {
    if (g_cur_proc >= 0) return 0; /* already inside k68_enter_user_mode() */
    int slot = -1;
    for (int i = 0; i < MAX_PROCS; i++) {
        if (g_procs[i].state == PROC_RUNNABLE) { slot = i; break; }
    }
    if (slot < 0) return 0;
    proc_t *p = &g_procs[slot];
    g_cur_proc = slot;
    g_last_user_rc = 0;
    mmu68_switch_urp(p->urp);
    k68_restore_fpu(p->fpu_state);
    return k68_enter_user_mode(&p->tf);
}

int posix_spawn_async(const char *path, const char *args) {
    if (!path || !path[0]) return -1;
    uint8_t magic[4]; uint32_t n = 0;
    if (vfs_read_all(path, magic, 4, &n) != 0 || n < 2) return -1;
    if (!((magic[0] == 0x7F && magic[1] == 'E' && n >= 4 && magic[2] == 'L' && magic[3] == 'F') ||
          (magic[0] == '#' && magic[1] == '!'))) {
        return -1;
    }
    char abuf[512];
    char *argv[64];
    int argc = tokenize_exec_args(path, args, abuf, sizeof(abuf), argv, 64);
    int slot = elf32_m68k_spawn_slot(path, argc, argv);
    if (slot < 0) return -1;
    return (int)g_procs[slot].pid;
}

/* ==================== Entry Point from AmigaDOS Shell ==================== */
int elf32_m68k_exec(const char *path, int argc, char **argv) {
    int slot = elf32_m68k_spawn_slot(path, argc, argv);
    if (slot < 0) return -1;
    if (g_cur_proc >= 0) {
        /* Never re-enter k68_enter_user_mode() recursively — let the scheduler run it! */
        return 0;
    }
    proc_t *p = &g_procs[slot];
    g_cur_proc = slot;
    g_last_user_rc = 0;
    mmu68_switch_urp(p->urp);
    k68_restore_fpu(p->fpu_state);
    return k68_enter_user_mode(&p->tf);
}

/* ==================== AmigaDOS Hunk Executable & Resident Loader ==================== */
#define HUNK_NAME         0x03E8U
#define HUNK_CODE         0x03E9U
#define HUNK_DATA         0x03EAU
#define HUNK_BSS          0x03EBU
#define HUNK_RELOC32      0x03ECU
#define HUNK_RELOC16      0x03EDU
#define HUNK_RELOC8       0x03EEU
#define HUNK_EXT          0x03EFU
#define HUNK_SYMBOL       0x03F0U
#define HUNK_DEBUG        0x03F1U
#define HUNK_END          0x03F2U
#define HUNK_HEADER       0x03F3U
#define HUNK_OVERLAY      0x03F5U
#define HUNK_BREAK        0x03F6U
#define HUNK_DREL32       0x03F7U
#define HUNK_DREL16       0x03F8U
#define HUNK_RELOC32SHORT 0x03FCU
#define HUNK_RELRELOC32   0x03FDU
#define HUNK_MAX_COUNT    256U
#define HUNK_MAX_BYTES    (32U * 1024U * 1024U)

static const char *hunk_basename(const char *path) {
    if (!path) return "";
    const char *b = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == ':') b = p + 1;
    }
    return b;
}

static void hunk_parent_dir(const char *path, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!path || !path[0]) return;
    const char *last_sep = NULL;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == ':') last_sep = p;
    }
    if (!last_sep) return;
    size_t len = (size_t)(last_sep - path) + ((*last_sep == ':') ? 1U : 0U);
    if (len >= out_sz) len = out_sz - 1U;
    k68_memcpy(out, path, len);
    out[len] = '\0';
}

static uint8_t *hunk_resolve_target(uint32_t target, uint32_t first_h, uint32_t nhunks,
                                    uint8_t **segs_out, const uint32_t *ovl_hunk_table) {
    if (target >= first_h && (target - first_h) < nhunks) {
        return segs_out[target - first_h];
    }
    if (ovl_hunk_table && target < 1024U) {
        BPTR tb = (BPTR)fs_rd32be((const uint8_t *)ovl_hunk_table + target * 4U);
        if (tb) return ((uint8_t *)BADDR(tb)) + 4U;
    }
    return NULL;
}

static int hunk_parse_buf_at(const char *path, const uint8_t *buf, uint32_t sz,
                             uint32_t start_off, uint32_t *ovl_hunk_table,
                             uint8_t **raw_out, uint8_t **segs_out,
                             uint32_t *seg_sz_out, uint32_t *nhunks_out,
                             uint32_t *first_h_out) {
    if (!buf || start_off + 16U > sz || fs_rd32be(buf + start_off) != HUNK_HEADER) {
        return -1;
    }

    uint32_t off = start_off + 4U;
    while (off + 4U <= sz) {
        uint32_t nl = fs_rd32be(buf + off); off += 4;
        if (nl == 0) break;
        if (off + nl * 4U > sz) return -1;
        off += nl * 4U;
    }
    if (off + 12U > sz) return -1;
    off += 4; /* tbl_sz */
    uint32_t first_h = fs_rd32be(buf + off); off += 4;
    uint32_t last_h  = fs_rd32be(buf + off); off += 4;
    if (last_h < first_h) return -1;
    uint32_t nhunks = last_h - first_h + 1U;
    if (nhunks == 0 || nhunks > HUNK_MAX_COUNT) return -1;

    for (uint32_t i = 0; i < nhunks; i++) {
        if (off + 4U > sz) goto fail_segs;
        uint32_t raw_lw = fs_rd32be(buf + off); off += 4;
        if ((raw_lw & 0xC0000000U) == 0xC0000000U) {
            if (off + 4U > sz) goto fail_segs;
            off += 4; /* extended MEMF_* flags word */
        }
        uint32_t lw = raw_lw & 0x3FFFFFFFU;
        uint32_t ssz = lw * 4U;
        uint32_t body = ssz ? ssz : 64U;
        uint32_t total = 8U + body + 16U;
        uint8_t *raw = (uint8_t *)exec_alloc_mem(total, MEMF_PUBLIC | MEMF_CLEAR);
        if (!raw) goto fail_segs;
        fs_wr32be(raw + 0, total);
        raw_out[i] = raw;
        segs_out[i] = raw + 8U;
        seg_sz_out[i] = body;
    }
    for (uint32_t i = 0; i + 1U < nhunks; i++) {
        BPTR next_b = (BPTR)(((uintptr_t)(raw_out[i + 1U] + 4U)) >> 2);
        fs_wr32be(raw_out[i] + 4U, next_b);
    }

    int cur = -1;
    while (off + 4U <= sz) {
        uint32_t htype = fs_rd32be(buf + off) & 0x3FFFFFFFU; off += 4;
        if (htype == HUNK_CODE || htype == HUNK_DATA) {
            cur++;
            if (off + 4U > sz) break;
            uint32_t bytes = fs_rd32be(buf + off) * 4U; off += 4;
            if (off + bytes > sz) break;
            if (cur >= 0 && cur < (int)nhunks && segs_out[cur]) {
                uint32_t cp = bytes <= seg_sz_out[cur] ? bytes : seg_sz_out[cur];
                if (cp) k68_memcpy(segs_out[cur], buf + off, cp);
            }
            off += bytes;
        } else if (htype == HUNK_BSS) {
            cur++;
            if (off + 4U <= sz) off += 4;
        } else if (htype == HUNK_RELOC32 || htype == HUNK_RELRELOC32 ||
                   htype == HUNK_RELOC16 || htype == HUNK_RELOC8) {
            while (off + 4U <= sz) {
                uint32_t cnt = fs_rd32be(buf + off); off += 4;
                if (cnt == 0) break;
                if (off + 4U > sz) break;
                uint32_t target = fs_rd32be(buf + off); off += 4;
                uint8_t *tseg = hunk_resolve_target(target, first_h, nhunks, segs_out, ovl_hunk_table);
                for (uint32_t r = 0; r < cnt && off + 4U <= sz; r++) {
                    uint32_t roff = fs_rd32be(buf + off); off += 4;
                    if (cur < 0 || cur >= (int)nhunks || !tseg) continue;
                    uint32_t tbase = (uint32_t)(uintptr_t)tseg;
                    uint32_t caddr = (uint32_t)(uintptr_t)(segs_out[cur] + roff);
                    if (htype == HUNK_RELOC32 && roff + 4U <= seg_sz_out[cur]) {
                        fs_wr32be(segs_out[cur] + roff, fs_rd32be(segs_out[cur] + roff) + tbase);
                    } else if (htype == HUNK_RELRELOC32 && roff + 4U <= seg_sz_out[cur]) {
                        fs_wr32be(segs_out[cur] + roff, fs_rd32be(segs_out[cur] + roff) + (tbase - caddr));
                    } else if (htype == HUNK_RELOC16 && roff + 2U <= seg_sz_out[cur]) {
                        int32_t v = (int32_t)(int16_t)fs_rd16be(segs_out[cur] + roff) + (int32_t)(tbase - caddr);
                        fs_wr16be(segs_out[cur] + roff, (uint16_t)v);
                    } else if (htype == HUNK_RELOC8 && roff + 1U <= seg_sz_out[cur]) {
                        int32_t v = (int32_t)(int8_t)segs_out[cur][roff] + (int32_t)(tbase - caddr);
                        segs_out[cur][roff] = (uint8_t)v;
                    }
                }
            }
        } else if (htype == HUNK_RELOC32SHORT || htype == HUNK_DREL32 || htype == HUNK_DREL16) {
            while (off + 2U <= sz) {
                uint16_t cnt = fs_rd16be(buf + off); off += 2;
                if (cnt == 0) break;
                if (off + 2U > sz) break;
                uint16_t target = fs_rd16be(buf + off); off += 2;
                uint8_t *tseg = hunk_resolve_target(target, first_h, nhunks, segs_out, ovl_hunk_table);
                for (uint16_t r = 0; r < cnt && off + 2U <= sz; r++) {
                    uint16_t roff = fs_rd16be(buf + off); off += 2;
                    if (cur < 0 || cur >= (int)nhunks || !tseg) continue;
                    uint32_t tbase = (uint32_t)(uintptr_t)tseg;
                    if ((htype == HUNK_RELOC32SHORT || htype == HUNK_DREL32) && (uint32_t)roff + 4U <= seg_sz_out[cur]) {
                        fs_wr32be(segs_out[cur] + roff, fs_rd32be(segs_out[cur] + roff) + tbase);
                    } else if (htype == HUNK_DREL16 && (uint32_t)roff + 2U <= seg_sz_out[cur]) {
                        uint32_t caddr = (uint32_t)(uintptr_t)(segs_out[cur] + roff);
                        int32_t v = (int32_t)(int16_t)fs_rd16be(segs_out[cur] + roff) + (int32_t)(tbase - caddr);
                        fs_wr16be(segs_out[cur] + roff, (uint16_t)v);
                    }
                }
            }
            if (off & 2U) off += 2U;
        } else if (htype == HUNK_SYMBOL) {
            while (off + 4U <= sz) {
                uint32_t nl = fs_rd32be(buf + off); off += 4;
                if (nl == 0) break;
                uint32_t skip = (nl + 1U) * 4U;
                if (off + skip > sz) { off = sz; break; }
                off += skip;
            }
        } else if (htype == HUNK_DEBUG || htype == HUNK_NAME) {
            if (off + 4U > sz) break;
            uint32_t skip = fs_rd32be(buf + off) * 4U; off += 4;
            if (off + skip > sz) break;
            off += skip;
        } else if (htype == HUNK_EXT) {
            while (off + 4U <= sz) {
                uint32_t tl = fs_rd32be(buf + off); off += 4;
                if (tl == 0) break;
                uint32_t et = tl >> 24, nl = tl & 0x00FFFFFFU;
                if (off + nl * 4U > sz) { off = sz; break; }
                off += nl * 4U;
                if (et <= 3U) { if (off + 4U > sz) break; off += 4U; }
                else if (et == 130U || et == 137U) {
                    if (off + 8U > sz) break;
                    off += 4U;
                    uint32_t cnt = fs_rd32be(buf + off); off += 4U;
                    if (off + cnt * 4U > sz) break;
                    off += cnt * 4U;
                } else if (et >= 128U) {
                    if (off + 4U > sz) break;
                    uint32_t cnt = fs_rd32be(buf + off); off += 4U;
                    if (off + cnt * 4U > sz) break;
                    off += cnt * 4U;
                }
            }
        } else if (htype == HUNK_END) {
            if (cur + 1 >= (int)nhunks) break;
        } else if (htype == HUNK_BREAK) {
            break;
        } else {
            break;
        }
    }

    if (!raw_out[0]) goto fail_segs;

    if (ovl_hunk_table) {
        for (uint32_t i = 0; i < nhunks; i++) {
            BPTR sb = (BPTR)(((uintptr_t)(raw_out[i] + 4U)) >> 2);
            fs_wr32be((uint8_t *)ovl_hunk_table + (first_h + i) * 4U, (uint32_t)sb);
        }
    } else if (off + 8U <= sz && (fs_rd32be(buf + off) & 0x3FFFFFFFU) == HUNK_OVERLAY) {
        uint32_t tbl_longs = fs_rd32be(buf + off + 4U);
        uint32_t tbl_words = tbl_longs + 1U;
        if (tbl_longs <= 16384U && off + 8U + tbl_words * 4U <= sz) {
            uint32_t ovl_sz = (tbl_words + 1U) * 4U;
            uint8_t *ovl_alloc = (uint8_t *)exec_alloc_mem(ovl_sz, MEMF_PUBLIC | MEMF_CLEAR);
            uint32_t ht_slots = (nhunks + 32U > 256U) ? (nhunks + 32U) : 256U;
            uint32_t ht_sz = (ht_slots + 1U) * 4U;
            uint8_t *ht_alloc = (uint8_t *)exec_alloc_mem(ht_sz, MEMF_PUBLIC | MEMF_CLEAR);
            if (ovl_alloc && ht_alloc) {
                fs_wr32be(ovl_alloc, ovl_sz);
                k68_memcpy(ovl_alloc + 4U, buf + off + 8U, tbl_words * 4U);
                BPTR ovl_table_bptr = (BPTR)(((uintptr_t)(ovl_alloc + 4U)) >> 2);

                fs_wr32be(ht_alloc, ht_sz);
                for (uint32_t i = 0; i < nhunks; i++) {
                    BPTR sb = (BPTR)(((uintptr_t)(raw_out[i] + 4U)) >> 2);
                    fs_wr32be(ht_alloc + 4U + i * 4U, (uint32_t)sb);
                }
                BPTR hunk_table_bptr = (BPTR)(((uintptr_t)(ht_alloc + 4U)) >> 2);

                if (segs_out[0] && seg_sz_out[0] >= 24U && fs_rd32be(segs_out[0] + 4U) == 0x0000ABCDU) {
                    extern BPTR dos_Open(const char *name, LONG accessMode);
                    BPTR ovl_fh = dos_Open(path, 1005 /* MODE_OLDFILE */);
                    fs_wr32be(segs_out[0] + 8U,  (uint32_t)ovl_fh);
                    fs_wr32be(segs_out[0] + 12U, (uint32_t)ovl_table_bptr);
                    fs_wr32be(segs_out[0] + 16U, (uint32_t)hunk_table_bptr);
                    fs_wr32be(segs_out[0] + 20U, 0U);
                }
            } else {
                if (ovl_alloc) exec_free_mem(ovl_alloc, ovl_sz);
                if (ht_alloc) exec_free_mem(ht_alloc, ht_sz);
            }
        }
    } else if (segs_out[0] && seg_sz_out[0] >= 16U && fs_rd32be(segs_out[0] + 4U) == 0x0000ABCDU) {
        extern BPTR dos_Open(const char *name, LONG accessMode);
        BPTR ovl_fh = dos_Open(path, 1005 /* MODE_OLDFILE */);
        if (ovl_fh) fs_wr32be(segs_out[0] + 8U, (uint32_t)ovl_fh);
    }

    *nhunks_out = nhunks;
    if (first_h_out) *first_h_out = first_h;
    k68_pflusha_asm();
    pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_FLUSH, 3U);
    return 0;

fail_segs:
    for (uint32_t j = 0; j < nhunks; j++) {
        if (raw_out[j]) {
            exec_free_mem(raw_out[j], fs_rd32be(raw_out[j]));
            raw_out[j] = NULL;
            segs_out[j] = NULL;
        }
    }
    return -1;
}

static int hunk_parse_file_at(const char *path, uint32_t start_off, uint32_t *ovl_hunk_table,
                              uint8_t **raw_out, uint8_t **segs_out,
                              uint32_t *seg_sz_out, uint32_t *nhunks_out) {
    fs_stat_t st;
    if (!path || vfs_stat(path, &st) != 0 || (st.mode & FS_MODE_IFDIR) ||
        st.size < 16 || st.size > HUNK_MAX_BYTES) {
        return -1;
    }
    uint32_t alloc_sz = (uint32_t)st.size;
    int used_exec_buf = 0;
    uint8_t *buf = NULL;
    if (alloc_sz > 512U * 1024U) {
        buf = (uint8_t *)exec_alloc_mem(alloc_sz, MEMF_PUBLIC);
        used_exec_buf = 1;
    } else {
        buf = (uint8_t *)k68_malloc(alloc_sz);
    }
    if (!buf) return -1;
    uint32_t sz = 0;
    int rrc = vfs_read_all(path, buf, alloc_sz, &sz);
    int rc = -1;
    if (rrc == 0 && sz >= start_off + 16U) {
        rc = hunk_parse_buf_at(path, buf, sz, start_off, ovl_hunk_table,
                               raw_out, segs_out, seg_sz_out, nhunks_out, NULL);
    }
    if (used_exec_buf) exec_free_mem(buf, alloc_sz);
    else k68_free(buf);
    return rc;
}

static int hunk_parse_file(const char *path, uint8_t **raw_out, uint8_t **segs_out,
                           uint32_t *seg_sz_out, uint32_t *nhunks_out) {
    return hunk_parse_file_at(path, 0U, NULL, raw_out, segs_out, seg_sz_out, nhunks_out);
}

BPTR hunk_load_seglist_at(const char *path, uint32_t start_off, BPTR hunk_table_bptr) {
    uint8_t **raws = (uint8_t **)k68_malloc(HUNK_MAX_COUNT * sizeof(uint8_t *));
    uint8_t **segs = (uint8_t **)k68_malloc(HUNK_MAX_COUNT * sizeof(uint8_t *));
    uint32_t *seg_sz = (uint32_t *)k68_malloc(HUNK_MAX_COUNT * sizeof(uint32_t));
    if (!raws || !segs || !seg_sz) {
        if (raws) k68_free(raws);
        if (segs) k68_free(segs);
        if (seg_sz) k68_free(seg_sz);
        return 0;
    }
    k68_memset(raws, 0, HUNK_MAX_COUNT * sizeof(uint8_t *));
    k68_memset(segs, 0, HUNK_MAX_COUNT * sizeof(uint8_t *));
    k68_memset(seg_sz, 0, HUNK_MAX_COUNT * sizeof(uint32_t));
    uint32_t nhunks = 0;
    uint32_t *ht = hunk_table_bptr ? (uint32_t *)BADDR(hunk_table_bptr) : NULL;
    BPTR res = 0;
    if (hunk_parse_file_at(path, start_off, ht, raws, segs, seg_sz, &nhunks) == 0 && raws[0]) {
        res = (BPTR)(((uintptr_t)(raws[0] + 4U)) >> 2);
    }
    k68_free(raws);
    k68_free(segs);
    k68_free(seg_sz);
    return res;
}

BPTR hunk_load_seglist(const char *path) {
    return hunk_load_seglist_at(path, 0U, 0);
}

void hunk_free_seglist(BPTR seg) {
    int first = 1;
    while (seg) {
        uint8_t *next_p = (uint8_t *)BADDR(seg);
        if (!next_p) break;
        BPTR next = (BPTR)fs_rd32be(next_p);
        uint8_t *raw = next_p - 4U;
        uint32_t total = fs_rd32be(raw);
        if (first && total >= 24U && fs_rd32be(next_p + 8U) == 0x0000ABCDU) {
            extern BOOL dos_Close(BPTR fh);
            BPTR ovl_fh = (BPTR)fs_rd32be(next_p + 12U);
            if (ovl_fh) dos_Close(ovl_fh);
        }
        first = 0;
        if (total >= 8U && total <= HUNK_MAX_BYTES + 65536U) exec_free_mem(raw, total);
        seg = next;
    }
}

BPTR     g_last_hunk_seg = 0;
uint32_t g_last_hunk_stk = 0;
uint32_t g_last_hunk_stk_sz = 0;

int hunk_amiga_exec(const char *path, const char *args) {
    BPTR seg = hunk_load_seglist(path);
    if (!seg) return -1;

    char argbuf[512];
    uint32_t arglen = 0;
    if (args && args[0]) {
        while (args[arglen] && arglen < sizeof(argbuf) - 2U) {
            argbuf[arglen] = args[arglen];
            arglen++;
        }
    }
    argbuf[arglen++] = '\n';
    argbuf[arglen] = '\0';

    char pdir[256];
    hunk_parent_dir(path, pdir, sizeof(pdir));
    BPTR prog_lock = dos_Lock(pdir[0] ? pdir : (g_cwd[0] ? g_cwd : "SYS:"), -2);
    BPTR old_home = dos_SetProgramDir(prog_lock);
    char old_name[128]; old_name[0] = '\0';
    (void)dos_GetProgramName(old_name, sizeof(old_name));
    dos_SetProgramName(path);
    STRPTR old_arg = dos_GetArgStr();
    dos_SetArgStr(argbuf);

    struct Process *proc = exec_root_process();
    uint8_t *stk = (uint8_t *)exec_alloc_mem(65536U, MEMF_PUBLIC);
    APTR old_spl = NULL, old_spu = NULL;
    ULONG old_ssz = 0;
    if (proc && stk) {
        old_spl = proc->pr_Task.tc_SPLower;
        old_spu = proc->pr_Task.tc_SPUpper;
        old_ssz = proc->pr_StackSize;
        proc->pr_Task.tc_SPLower = stk;
        proc->pr_Task.tc_SPUpper = stk + 65536U;
        proc->pr_StackSize = 65536U;
    }

    g_last_hunk_seg = seg;
    g_last_hunk_stk = (uint32_t)(uintptr_t)stk;
    g_last_hunk_stk_sz = stk ? 65536U : 0U;

    struct CommandLineInterface *cli = (proc && proc->pr_CLI)
        ? (struct CommandLineInterface *)BADDR(proc->pr_CLI) : NULL;
    BPTR old_mod = cli ? cli->cli_Module : 0;
    if (cli) cli->cli_Module = seg;

    void *entry = (void *)((uint8_t *)BADDR(seg) + 4U);
    void *stop = stk ? (void *)(stk + 65536U - 16U) : NULL;
    int rc = k68_exec_hunk_entry_ex(entry, argbuf, arglen, stop, (void *)g_sysbase);

    BPTR rem_seg = cli ? cli->cli_Module : seg;
    if (cli) cli->cli_Module = old_mod;

    g_last_hunk_seg = 0;
    g_last_hunk_stk = 0;
    g_last_hunk_stk_sz = 0;

    if (proc && stk) {
        proc->pr_Task.tc_SPLower = old_spl;
        proc->pr_Task.tc_SPUpper = old_spu;
        proc->pr_StackSize = old_ssz;
    }
    if (stk) exec_free_mem(stk, 65536U);

    dos_SetArgStr(old_arg);
    dos_SetProgramName(old_name);
    (void)dos_SetProgramDir(old_home);
    if (rem_seg) {
        if (prog_lock) dos_UnLock(prog_lock);
        hunk_free_seglist(rem_seg);
    }
    {
        extern int exec_has_other_tasks(void);
        if (exec_has_other_tasks()) {
            /* App detached into a background process (cback.o / CreateProc / CreateNewProc): yield so child initializes */
            for (int y = 0; y < 8; y++) exec_yield();
        }
    }
    return rc;
}

int hunk_amiga_exec_wb(const char *path, const char *arg_path_opt) {
    BPTR seg = hunk_load_seglist(path);
    if (!seg) return -1;

    struct Process *proc = exec_root_process();
    if (!proc) { hunk_free_seglist(seg); return -1; }

    char pdir[256];
    hunk_parent_dir(path, pdir, sizeof(pdir));
    BPTR prog_lock = pdir[0] ? dos_Lock(pdir, -2) : 0;
    BPTR arg_lock = 0;
    struct WBArg wb_args[2];
    k68_memset(wb_args, 0, sizeof(wb_args));
    wb_args[0].wa_Lock = prog_lock;
    wb_args[0].wa_Name = (STRPTR)hunk_basename(path);
    LONG nargs = 1;
    if (arg_path_opt && arg_path_opt[0]) {
        char adir[256];
        hunk_parent_dir(arg_path_opt, adir, sizeof(adir));
        arg_lock = adir[0] ? dos_Lock(adir, -2) : 0;
        wb_args[1].wa_Lock = arg_lock;
        wb_args[1].wa_Name = (STRPTR)hunk_basename(arg_path_opt);
        nargs = 2;
    }

    struct MsgPort reply_port;
    k68_memset(&reply_port, 0, sizeof(reply_port));
    reply_port.mp_Node.ln_Type = NT_MSGPORT;
    reply_port.mp_Flags = 2U; /* PA_IGNORE */
    exec_new_list(&reply_port.mp_MsgList, NT_MESSAGE);

    struct WBStartup wbs;
    k68_memset(&wbs, 0, sizeof(wbs));
    wbs.sm_Message.mn_Node.ln_Type = NT_MESSAGE;
    wbs.sm_Message.mn_ReplyPort = &reply_port;
    wbs.sm_Message.mn_Length = (UWORD)sizeof(wbs);
    wbs.sm_Process = &proc->pr_MsgPort;
    wbs.sm_Segment = seg;
    wbs.sm_NumArgs = nargs;
    wbs.sm_ArgList = wb_args;

    char old_cwd[256];
    k68_strncpy(old_cwd, g_cwd, sizeof(old_cwd) - 1);
    old_cwd[sizeof(old_cwd) - 1] = '\0';
    BPTR old_cli = proc->pr_CLI;
    BPTR old_home = dos_SetProgramDir(prog_lock);
    BPTR old_dir = prog_lock ? dos_CurrentDir(prog_lock) : 0;
    char old_name[128]; old_name[0] = '\0';
    (void)dos_GetProgramName(old_name, sizeof(old_name));
    dos_SetProgramName(path);

    proc->pr_CLI = 0;
    exec_put_msg(&proc->pr_MsgPort, &wbs.sm_Message);

    uint8_t *stk = (uint8_t *)exec_alloc_mem(65536U, MEMF_PUBLIC);
    APTR old_spl = proc->pr_Task.tc_SPLower;
    APTR old_spu = proc->pr_Task.tc_SPUpper;
    ULONG old_ssz = proc->pr_StackSize;
    if (stk) {
        proc->pr_Task.tc_SPLower = stk;
        proc->pr_Task.tc_SPUpper = stk + 65536U;
        proc->pr_StackSize = 65536U;
    }

    void *entry = (void *)((uint8_t *)BADDR(seg) + 4U);
    void *stop = stk ? (void *)(stk + 65536U - 16U) : NULL;
    int rc = k68_exec_hunk_entry_ex(entry, "\n", 1, stop, (void *)g_sysbase);

    proc->pr_Task.tc_SPLower = old_spl;
    proc->pr_Task.tc_SPUpper = old_spu;
    proc->pr_StackSize = old_ssz;
    if (stk) exec_free_mem(stk, 65536U);

    /* Drain any unconsumed or replied startup message cleanly */
    while (exec_get_msg(&proc->pr_MsgPort) != NULL) { }
    while (exec_get_msg(&reply_port) != NULL) { }

    proc->pr_CLI = old_cli;
    dos_SetProgramName(old_name);
    if (prog_lock) {
        BPTR tmp_lk = dos_CurrentDir(old_dir);
        if (tmp_lk && tmp_lk != prog_lock) dos_UnLock(tmp_lk);
    }
    if (old_dir) dos_UnLock(old_dir);
    k68_strncpy(g_cwd, old_cwd, sizeof(g_cwd) - 1);
    g_cwd[sizeof(g_cwd) - 1] = '\0';
    (void)dos_SetProgramDir(old_home);
    if (arg_lock) dos_UnLock(arg_lock);
    if (prog_lock) dos_UnLock(prog_lock);
    hunk_free_seglist(seg);
    return rc;
}

extern void *k68_call_lib_init(void *fn, uint32_t d0_arg, void *a0_arg, void *a6_base);

static struct Library *hunk_load_resident(const char *path, UBYTE expected_type) {
    uint8_t **raws = (uint8_t **)k68_malloc(HUNK_MAX_COUNT * sizeof(uint8_t *));
    uint8_t **segs = (uint8_t **)k68_malloc(HUNK_MAX_COUNT * sizeof(uint8_t *));
    uint32_t *seg_sz = (uint32_t *)k68_malloc(HUNK_MAX_COUNT * sizeof(uint32_t));
    if (!raws || !segs || !seg_sz) {
        if (raws) k68_free(raws);
        if (segs) k68_free(segs);
        if (seg_sz) k68_free(seg_sz);
        return NULL;
    }
    k68_memset(raws, 0, HUNK_MAX_COUNT * sizeof(uint8_t *));
    k68_memset(segs, 0, HUNK_MAX_COUNT * sizeof(uint8_t *));
    k68_memset(seg_sz, 0, HUNK_MAX_COUNT * sizeof(uint32_t));
    uint32_t nhunks = 0;
    struct Library *lib = NULL;
    if (hunk_parse_file(path, raws, segs, seg_sz, &nhunks) != 0 || !segs[0] || seg_sz[0] < 26U) {
        goto out;
    }

    struct Resident *rt = NULL;
    for (uint32_t h = 0; h < nhunks && !rt; h++) {
        if (!segs[h] || seg_sz[h] < sizeof(struct Resident)) continue;
        for (uint32_t i = 0; i + sizeof(struct Resident) <= seg_sz[h]; i += 2) {
            uint8_t *cand = segs[h] + i;
            if (fs_rd16be(cand) == RTC_MATCHWORD) {
                struct Resident *r = (struct Resident *)cand;
                if (r->rt_MatchTag == r && r->rt_Type == expected_type) {
                    rt = r;
                    break;
                }
            }
        }
    }
    if (!rt) {
        for (uint32_t i = 0; i < nhunks; i++) if (raws[i]) exec_free_mem(raws[i], fs_rd32be(raws[i]));
        goto out;
    }

    void *seglist_bptr = (void *)(uintptr_t)MKBADDR(raws[0] + 4U);
    k68_pflusha_asm();
    pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_FLUSH, 3U);
    if ((rt->rt_Flags & RTF_AUTOINIT) && rt->rt_Init) {
        uint32_t *ai = (uint32_t *)rt->rt_Init;
        uint32_t pos_sz = ai[0];
        uint32_t ft_ptr = ai[1];
        uint32_t st_init = ai[2];
        uint32_t init_fn = ai[3];
        if (pos_sz < sizeof(struct Library)) pos_sz = sizeof(struct Library);

        enum { HUNK_MAX_RESIDENT_LVOS = 6144 };
        void **fns = (void **)k68_malloc(HUNK_MAX_RESIDENT_LVOS * sizeof(void *));
        if (!fns) {
            for (uint32_t i = 0; i < nhunks; i++) if (raws[i]) exec_free_mem(raws[i], fs_rd32be(raws[i]));
            goto out;
        }
        uint32_t nfn = 0;
        if (ft_ptr) {
            uint16_t *wft = (uint16_t *)(uintptr_t)ft_ptr;
            if (wft[0] == 0xFFFFU) {
                for (uint32_t k = 1; nfn < HUNK_MAX_RESIDENT_LVOS && wft[k] != 0xFFFFU; k++) {
                    fns[nfn++] = (void *)((uint8_t *)(uintptr_t)ft_ptr + (int16_t)wft[k]);
                }
            } else {
                uint32_t *lft = (uint32_t *)(uintptr_t)ft_ptr;
                for (uint32_t k = 0; nfn < HUNK_MAX_RESIDENT_LVOS && lft[k] != 0xFFFFFFFFU; k++) {
                    fns[nfn++] = (void *)(uintptr_t)lft[k];
                }
            }
        }
        uint32_t neg_sz = (nfn * 6U + 3U) & ~3U;
        if (neg_sz < 36U) neg_sz = 36U;
        if (neg_sz > 65532U) {
            k68_free(fns);
            for (uint32_t i = 0; i < nhunks; i++) if (raws[i]) exec_free_mem(raws[i], fs_rd32be(raws[i]));
            goto out;
        }
        uint8_t *raw = (uint8_t *)exec_alloc_mem(neg_sz + pos_sz, MEMF_PUBLIC | MEMF_CLEAR);
        if (!raw) {
            k68_free(fns);
            for (uint32_t i = 0; i < nhunks; i++) if (raws[i]) exec_free_mem(raws[i], fs_rd32be(raws[i]));
            goto out;
        }
        lib = (struct Library *)(raw + neg_sz);
        for (uint32_t k = 0; k < nfn; k++) {
            uint8_t *slot = (uint8_t *)lib - (k + 1U) * 6U;
            slot[0] = 0x4E; slot[1] = 0xF9; /* JMP abs.l */
            fs_wr32be(slot + 2, (uint32_t)(uintptr_t)fns[k]);
        }
        k68_free(fns);
        if (st_init) {
            extern void exec_init_struct(const uint8_t *initTable, uint8_t *memory, ULONG size);
            exec_init_struct((const uint8_t *)(uintptr_t)st_init, (uint8_t *)lib, 0);
        }
        lib->lib_Node.ln_Type = expected_type;
        if (!lib->lib_Node.ln_Name) lib->lib_Node.ln_Name = rt->rt_Name;
        lib->lib_Flags |= LIBF_DISK_HUNK;
        lib->lib_NegSize = (UWORD)neg_sz;
        lib->lib_PosSize = (UWORD)pos_sz;
        if (!lib->lib_Version) lib->lib_Version = rt->rt_Version;
        if (!lib->lib_IdString) lib->lib_IdString = rt->rt_IdString;
        if (init_fn) {
            lib = (struct Library *)k68_call_lib_init((void *)(uintptr_t)init_fn,
                                                      (uint32_t)(uintptr_t)lib,
                                                      seglist_bptr,
                                                      (void *)g_sysbase);
        }
        if (lib) {
            lib->lib_Flags |= LIBF_DISK_HUNK;
            if (expected_type == NT_DEVICE) exec_add_tail(&g_sysbase->DeviceList, &lib->lib_Node);
            else exec_add_library(lib);
        }
    } else if (rt->rt_Init) {
        lib = (struct Library *)k68_call_lib_init(rt->rt_Init, 0,
                                                  seglist_bptr,
                                                  (void *)g_sysbase);
        if (lib) {
            lib->lib_Flags |= LIBF_DISK_HUNK;
            if (expected_type == NT_DEVICE) {
                if (rt->rt_Name && !exec_find_name(&g_sysbase->DeviceList, rt->rt_Name)) {
                    exec_add_tail(&g_sysbase->DeviceList, &lib->lib_Node);
                }
            } else if (rt->rt_Name && !exec_find_name(&g_sysbase->LibList, rt->rt_Name)) {
                exec_add_library(lib);
            }
        }
    }
out:
    k68_free(raws);
    k68_free(segs);
    k68_free(seg_sz);
    return lib;
}

struct Library *hunk_load_library(const char *path) {
    return hunk_load_resident(path, NT_LIBRARY);
}

struct Device *hunk_load_device(const char *path) {
    return (struct Device *)hunk_load_resident(path, NT_DEVICE);
}

int exec_any_binary(const char *path, const char *args) {
    uint8_t magic[4]; uint32_t n = 0;
    if (vfs_read_all(path, magic, 4, &n) != 0 || n < 2) return -1;
    if ((magic[0] == 0x7F && magic[1] == 'E' && n >= 4 && magic[2] == 'L' && magic[3] == 'F') ||
        (magic[0] == '#' && magic[1] == '!')) {
        if (g_cur_proc >= 0) {
            return (posix_spawn_async(path, args) > 0) ? 0 : -1;
        }
        char abuf[512];
        char *argv[64];
        int argc = tokenize_exec_args(path, args, abuf, sizeof(abuf), argv, 64);
        return elf32_m68k_exec(path, argc, argv);
    }
    if (n >= 4 && fs_rd32be(magic) == HUNK_HEADER) {
        return hunk_amiga_exec(path, args);
    }
    return -1;
}
