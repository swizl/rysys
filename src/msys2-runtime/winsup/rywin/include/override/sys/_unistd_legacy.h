/* override/sys/_unistd_legacy.h -- newlib feature-test/sysconf/confstr constants.
   Part 1: newlib sys/features.h __日月__ branch.
   Part 2: newlib sys/unistd.h defines (Cygwin ABI values).
   musl same-name definitions are undef-ed first. */

#ifndef __RYWIN_OVERRIDE_SYS_UNISTD_LEGACY_H__
#define __RYWIN_OVERRIDE_SYS_UNISTD_LEGACY_H__

#ifdef __日月__

#if __POSIX_VISIBLE >= 202405
#define _POSIX_VERSION				202405L
#define _POSIX2_VERSION				202405L
#elif __POSIX_VISIBLE >= 200809
#define _POSIX_VERSION				200809L
#define _POSIX2_VERSION				200809L
#elif __POSIX_VISIBLE >= 200112
#define _POSIX_VERSION				200112L
#define _POSIX2_VERSION				200112L
#elif __POSIX_VISIBLE >= 199506
#define _POSIX_VERSION				199506L
#define _POSIX2_VERSION				199506L
#elif __POSIX_VISIBLE >= 199309
#define _POSIX_VERSION				199309L
#define _POSIX2_VERSION				199209L
#elif __POSIX_VISIBLE >= 199209
#define _POSIX_VERSION				199009L
#define _POSIX2_VERSION				199209L
#elif __POSIX_VISIBLE
#define _POSIX_VERSION				199009L
#endif
#if __XSI_VISIBLE >= 4
#define _XOPEN_VERSION				__XSI_VISIBLE
#endif

#define _POSIX_ADVISORY_INFO			200809L
#define _POSIX_ASYNCHRONOUS_IO			200809L
#define _POSIX_BARRIERS				200809L
#define _POSIX_CHOWN_RESTRICTED			     1
#define _POSIX_CLOCK_SELECTION			200809L
#define _POSIX_CPUTIME				200809L
#define _POSIX_FSYNC				200809L
#define _POSIX_IPV6				200809L
#define _POSIX_JOB_CONTROL			     1
#define _POSIX_MAPPED_FILES			200809L
/* #define _POSIX_MEMLOCK			    -1 */
#define _POSIX_MEMLOCK_RANGE			200809L
#define _POSIX_MEMORY_PROTECTION		200809L
#define _POSIX_MESSAGE_PASSING			200809L
#define _POSIX_MONOTONIC_CLOCK			200809L
#define _POSIX_NO_TRUNC				     1
/* #define _POSIX_PRIORITIZED_IO		    -1 */
#define _POSIX_PRIORITY_SCHEDULING		200809L
#define _POSIX_RAW_SOCKETS			200809L
#define _POSIX_READER_WRITER_LOCKS		200809L
#define _POSIX_REALTIME_SIGNALS			200809L
#define _POSIX_REGEXP				     1
#define _POSIX_SAVED_IDS			     1
#define _POSIX_SEMAPHORES			200809L
#define _POSIX_SHARED_MEMORY_OBJECTS		200809L
#define _POSIX_SHELL				     1
#define _POSIX_SPAWN				200809L
#define _POSIX_SPIN_LOCKS			200809L
/* #define _POSIX_SPORADIC_SERVER		    -1 */
#define _POSIX_SYNCHRONIZED_IO			200809L
#define _POSIX_THREAD_ATTR_STACKADDR		200809L
#define _POSIX_THREAD_ATTR_STACKSIZE		200809L
#define _POSIX_THREAD_CPUTIME			200809L
/* #define _POSIX_THREAD_PRIO_INHERIT		    -1 */
/* #define _POSIX_THREAD_PRIO_PROTECT		    -1 */
#define _POSIX_THREAD_PRIORITY_SCHEDULING	200809L
#define _POSIX_THREAD_PROCESS_SHARED		200809L
#define _POSIX_THREAD_SAFE_FUNCTIONS		200809L
/* #define _POSIX_THREAD_SPORADIC_SERVER	    -1 */
#define _POSIX_THREADS				200809L
#define _POSIX_TIMEOUTS				200809L
#define _POSIX_TIMERS				200809L
/* #define _POSIX_TRACE				    -1 */
/* #define _POSIX_TRACE_EVENT_FILTER		    -1 */
/* #define _POSIX_TRACE_INHERIT			    -1 */
/* #define _POSIX_TRACE_LOG			    -1 */
/* #define _POSIX_TYPED_MEMORY_OBJECTS		    -1 */
#define _POSIX_VDISABLE				   '\0'

#if __POSIX_VISIBLE >= 2
#define _POSIX2_C_VERSION			_POSIX2_VERSION
#define _POSIX2_C_BIND				_POSIX2_VERSION
#define _POSIX2_C_DEV				_POSIX2_VERSION
#define _POSIX2_CHAR_TERM			_POSIX2_VERSION
/* #define _POSIX2_FORT_DEV			    -1 */
/* #define _POSIX2_FORT_RUN			    -1 */
/* #define _POSIX2_LOCALEDEF			    -1 */
/* #define _POSIX2_PBS				    -1 */
/* #define _POSIX2_PBS_ACCOUNTING		    -1 */
/* #define _POSIX2_PBS_CHECKPOINT		    -1 */
/* #define _POSIX2_PBS_LOCATE			    -1 */
/* #define _POSIX2_PBS_MESSAGE			    -1 */
/* #define _POSIX2_PBS_TRACK			    -1 */
#define _POSIX2_SW_DEV				_POSIX2_VERSION
#define _POSIX2_UPE				_POSIX2_VERSION
#endif /* __POSIX_VISIBLE >= 2 */

#define _POSIX_V6_ILP32_OFF32			    -1
#ifdef __LP64__
#define _POSIX_V6_ILP32_OFFBIG			    -1
#define _POSIX_V6_LP64_OFF64			     1
#define _POSIX_V6_LPBIG_OFFBIG			     1
#else
#define _POSIX_V6_ILP32_OFFBIG			     1
#define _POSIX_V6_LP64_OFF64			    -1
#define _POSIX_V6_LPBIG_OFFBIG			    -1
#endif
#define _POSIX_V7_ILP32_OFF32			_POSIX_V6_ILP32_OFF32
#define _POSIX_V7_ILP32_OFFBIG			_POSIX_V6_ILP32_OFFBIG
#define _POSIX_V7_LP64_OFF64			_POSIX_V6_LP64_OFF64
#define _POSIX_V7_LPBIG_OFFBIG			_POSIX_V6_LPBIG_OFFBIG
#define _XBS5_ILP32_OFF32			_POSIX_V6_ILP32_OFF32
#define _XBS5_ILP32_OFFBIG			_POSIX_V6_ILP32_OFFBIG
#define _XBS5_LP64_OFF64			_POSIX_V6_LP64_OFF64
#define _XBS5_LPBIG_OFFBIG			_POSIX_V6_LPBIG_OFFBIG

#if __XSI_VISIBLE
#define _XOPEN_CRYPT				     1
#define _XOPEN_ENH_I18N				     1
/* #define _XOPEN_LEGACY			    -1 */
/* #define _XOPEN_REALTIME			    -1 */
/* #define _XOPEN_REALTIME_THREADS		    -1 */
#define _XOPEN_SHM				     1
/* #define _XOPEN_STREAMS			    -1 */
/* #define _XOPEN_UNIX				    -1 */
#endif /* __XSI_VISIBLE */

/*
 * newlib's wide char conversion functions were updated on
 *	2019-01-12
 * to UNICODE version:
 *	11.0.0 released 2018-06-05
 */
#define __STDC_ISO_10646__ 201806L

#endif /* __日月__ */

#undef _SC_ARG_MAX
#define _SC_ARG_MAX                       0
#undef _SC_CHILD_MAX
#define _SC_CHILD_MAX                     1
#undef _SC_CLK_TCK
#define _SC_CLK_TCK                       2
#undef _SC_NGROUPS_MAX
#define _SC_NGROUPS_MAX                   3
#undef _SC_OPEN_MAX
#define _SC_OPEN_MAX                      4
#undef _SC_JOB_CONTROL
#define _SC_JOB_CONTROL                   5
#undef _SC_SAVED_IDS
#define _SC_SAVED_IDS                     6
#undef _SC_VERSION
#define _SC_VERSION                       7
#undef _SC_PAGESIZE
#define _SC_PAGESIZE                      8
#undef _SC_PAGE_SIZE
#define _SC_PAGE_SIZE                     _SC_PAGESIZE
#undef _SC_NPROCESSORS_CONF
#define _SC_NPROCESSORS_CONF              9
#undef _SC_NPROCESSORS_ONLN
#define _SC_NPROCESSORS_ONLN             10
#undef _SC_PHYS_PAGES
#define _SC_PHYS_PAGES                   11
#undef _SC_AVPHYS_PAGES
#define _SC_AVPHYS_PAGES                 12
#undef _SC_MQ_OPEN_MAX
#define _SC_MQ_OPEN_MAX                  13
#undef _SC_MQ_PRIO_MAX
#define _SC_MQ_PRIO_MAX                  14
#undef _SC_RTSIG_MAX
#define _SC_RTSIG_MAX                    15
#undef _SC_SEM_NSEMS_MAX
#define _SC_SEM_NSEMS_MAX                16
#undef _SC_SEM_VALUE_MAX
#define _SC_SEM_VALUE_MAX                17
#undef _SC_SIGQUEUE_MAX
#define _SC_SIGQUEUE_MAX                 18
#undef _SC_TIMER_MAX
#define _SC_TIMER_MAX                    19
#undef _SC_TZNAME_MAX
#define _SC_TZNAME_MAX                   20
#undef _SC_ASYNCHRONOUS_IO
#define _SC_ASYNCHRONOUS_IO              21
#undef _SC_FSYNC
#define _SC_FSYNC                        22
#undef _SC_MAPPED_FILES
#define _SC_MAPPED_FILES                 23
#undef _SC_MEMLOCK
#define _SC_MEMLOCK                      24
#undef _SC_MEMLOCK_RANGE
#define _SC_MEMLOCK_RANGE                25
#undef _SC_MEMORY_PROTECTION
#define _SC_MEMORY_PROTECTION            26
#undef _SC_MESSAGE_PASSING
#define _SC_MESSAGE_PASSING              27
#undef _SC_PRIORITIZED_IO
#define _SC_PRIORITIZED_IO               28
#undef _SC_REALTIME_SIGNALS
#define _SC_REALTIME_SIGNALS             29
#undef _SC_SEMAPHORES
#define _SC_SEMAPHORES                   30
#undef _SC_SHARED_MEMORY_OBJECTS
#define _SC_SHARED_MEMORY_OBJECTS        31
#undef _SC_SYNCHRONIZED_IO
#define _SC_SYNCHRONIZED_IO              32
#undef _SC_TIMERS
#define _SC_TIMERS                       33
#undef _SC_AIO_LISTIO_MAX
#define _SC_AIO_LISTIO_MAX               34
#undef _SC_AIO_MAX
#define _SC_AIO_MAX                      35
#undef _SC_AIO_PRIO_DELTA_MAX
#define _SC_AIO_PRIO_DELTA_MAX           36
#undef _SC_DELAYTIMER_MAX
#define _SC_DELAYTIMER_MAX               37
#undef _SC_THREAD_KEYS_MAX
#define _SC_THREAD_KEYS_MAX              38
#undef _SC_THREAD_STACK_MIN
#define _SC_THREAD_STACK_MIN             39
#undef _SC_THREAD_THREADS_MAX
#define _SC_THREAD_THREADS_MAX           40
#undef _SC_TTY_NAME_MAX
#define _SC_TTY_NAME_MAX                 41
#undef _SC_THREADS
#define _SC_THREADS                      42
#undef _SC_THREAD_ATTR_STACKADDR
#define _SC_THREAD_ATTR_STACKADDR        43
#undef _SC_THREAD_ATTR_STACKSIZE
#define _SC_THREAD_ATTR_STACKSIZE        44
#undef _SC_THREAD_PRIORITY_SCHEDULING
#define _SC_THREAD_PRIORITY_SCHEDULING   45
#undef _SC_THREAD_PRIO_INHERIT
#define _SC_THREAD_PRIO_INHERIT          46
#undef _SC_THREAD_PRIO_PROTECT
#define _SC_THREAD_PRIO_PROTECT          47
#undef _SC_THREAD_PRIO_CEILING
#define _SC_THREAD_PRIO_CEILING          _SC_THREAD_PRIO_PROTECT
#undef _SC_THREAD_PROCESS_SHARED
#define _SC_THREAD_PROCESS_SHARED        48
#undef _SC_THREAD_SAFE_FUNCTIONS
#define _SC_THREAD_SAFE_FUNCTIONS        49
#undef _SC_GETGR_R_SIZE_MAX
#define _SC_GETGR_R_SIZE_MAX             50
#undef _SC_GETPW_R_SIZE_MAX
#define _SC_GETPW_R_SIZE_MAX             51
#undef _SC_LOGIN_NAME_MAX
#define _SC_LOGIN_NAME_MAX               52
#undef _SC_THREAD_DESTRUCTOR_ITERATIONS
#define _SC_THREAD_DESTRUCTOR_ITERATIONS 53
#undef _SC_ADVISORY_INFO
#define _SC_ADVISORY_INFO                54
#undef _SC_ATEXIT_MAX
#define _SC_ATEXIT_MAX                   55
#undef _SC_BARRIERS
#define _SC_BARRIERS                     56
#undef _SC_BC_BASE_MAX
#define _SC_BC_BASE_MAX                  57
#undef _SC_BC_DIM_MAX
#define _SC_BC_DIM_MAX                   58
#undef _SC_BC_SCALE_MAX
#define _SC_BC_SCALE_MAX                 59
#undef _SC_BC_STRING_MAX
#define _SC_BC_STRING_MAX                60
#undef _SC_CLOCK_SELECTION
#define _SC_CLOCK_SELECTION              61
#undef _SC_COLL_WEIGHTS_MAX
#define _SC_COLL_WEIGHTS_MAX             62
#undef _SC_CPUTIME
#define _SC_CPUTIME                      63
#undef _SC_EXPR_NEST_MAX
#define _SC_EXPR_NEST_MAX                64
#undef _SC_HOST_NAME_MAX
#define _SC_HOST_NAME_MAX                65
#undef _SC_IOV_MAX
#define _SC_IOV_MAX                      66
#undef _SC_IPV6
#define _SC_IPV6                         67
#undef _SC_LINE_MAX
#define _SC_LINE_MAX                     68
#undef _SC_MONOTONIC_CLOCK
#define _SC_MONOTONIC_CLOCK              69
#undef _SC_RAW_SOCKETS
#define _SC_RAW_SOCKETS                  70
#undef _SC_READER_WRITER_LOCKS
#define _SC_READER_WRITER_LOCKS          71
#undef _SC_REGEXP
#define _SC_REGEXP                       72
#undef _SC_RE_DUP_MAX
#define _SC_RE_DUP_MAX                   73
#undef _SC_SHELL
#define _SC_SHELL                        74
#undef _SC_SPAWN
#define _SC_SPAWN                        75
#undef _SC_SPIN_LOCKS
#define _SC_SPIN_LOCKS                   76
#undef _SC_SPORADIC_SERVER
#define _SC_SPORADIC_SERVER              77
#undef _SC_SS_REPL_MAX
#define _SC_SS_REPL_MAX                  78
#undef _SC_SYMLOOP_MAX
#define _SC_SYMLOOP_MAX                  79
#undef _SC_THREAD_CPUTIME
#define _SC_THREAD_CPUTIME               80
#undef _SC_THREAD_SPORADIC_SERVER
#define _SC_THREAD_SPORADIC_SERVER       81
#undef _SC_TIMEOUTS
#define _SC_TIMEOUTS                     82
#undef _SC_TRACE
#define _SC_TRACE                        83
#undef _SC_TRACE_EVENT_FILTER
#define _SC_TRACE_EVENT_FILTER           84
#undef _SC_TRACE_EVENT_NAME_MAX
#define _SC_TRACE_EVENT_NAME_MAX         85
#undef _SC_TRACE_INHERIT
#define _SC_TRACE_INHERIT                86
#undef _SC_TRACE_LOG
#define _SC_TRACE_LOG                    87
#undef _SC_TRACE_NAME_MAX
#define _SC_TRACE_NAME_MAX               88
#undef _SC_TRACE_SYS_MAX
#define _SC_TRACE_SYS_MAX                89
#undef _SC_TRACE_USER_EVENT_MAX
#define _SC_TRACE_USER_EVENT_MAX         90
#undef _SC_TYPED_MEMORY_OBJECTS
#define _SC_TYPED_MEMORY_OBJECTS         91
#undef _SC_V7_ILP32_OFF32
#define _SC_V7_ILP32_OFF32               92
#undef _SC_V6_ILP32_OFF32
#define _SC_V6_ILP32_OFF32               _SC_V7_ILP32_OFF32
#undef _SC_XBS5_ILP32_OFF32
#define _SC_XBS5_ILP32_OFF32             _SC_V7_ILP32_OFF32
#undef _SC_V7_ILP32_OFFBIG
#define _SC_V7_ILP32_OFFBIG              93
#undef _SC_V6_ILP32_OFFBIG
#define _SC_V6_ILP32_OFFBIG              _SC_V7_ILP32_OFFBIG
#undef _SC_XBS5_ILP32_OFFBIG
#define _SC_XBS5_ILP32_OFFBIG            _SC_V7_ILP32_OFFBIG
#undef _SC_V7_LP64_OFF64
#define _SC_V7_LP64_OFF64                94
#undef _SC_V6_LP64_OFF64
#define _SC_V6_LP64_OFF64                _SC_V7_LP64_OFF64
#undef _SC_XBS5_LP64_OFF64
#define _SC_XBS5_LP64_OFF64              _SC_V7_LP64_OFF64
#undef _SC_V7_LPBIG_OFFBIG
#define _SC_V7_LPBIG_OFFBIG              95
#undef _SC_V6_LPBIG_OFFBIG
#define _SC_V6_LPBIG_OFFBIG              _SC_V7_LPBIG_OFFBIG
#undef _SC_XBS5_LPBIG_OFFBIG
#define _SC_XBS5_LPBIG_OFFBIG            _SC_V7_LPBIG_OFFBIG
#undef _SC_XOPEN_CRYPT
#define _SC_XOPEN_CRYPT                  96
#undef _SC_XOPEN_ENH_I18N
#define _SC_XOPEN_ENH_I18N               97
#undef _SC_XOPEN_LEGACY
#define _SC_XOPEN_LEGACY                 98
#undef _SC_XOPEN_REALTIME
#define _SC_XOPEN_REALTIME               99
#undef _SC_STREAM_MAX
#define _SC_STREAM_MAX                  100
#undef _SC_PRIORITY_SCHEDULING
#define _SC_PRIORITY_SCHEDULING         101
#undef _SC_XOPEN_REALTIME_THREADS
#define _SC_XOPEN_REALTIME_THREADS      102
#undef _SC_XOPEN_SHM
#define _SC_XOPEN_SHM                   103
#undef _SC_XOPEN_STREAMS
#define _SC_XOPEN_STREAMS               104
#undef _SC_XOPEN_UNIX
#define _SC_XOPEN_UNIX                  105
#undef _SC_XOPEN_VERSION
#define _SC_XOPEN_VERSION               106
#undef _SC_2_CHAR_TERM
#define _SC_2_CHAR_TERM                 107
#undef _SC_2_C_BIND
#define _SC_2_C_BIND                    108
#undef _SC_2_C_DEV
#define _SC_2_C_DEV                     109
#undef _SC_2_FORT_DEV
#define _SC_2_FORT_DEV                  110
#undef _SC_2_FORT_RUN
#define _SC_2_FORT_RUN                  111
#undef _SC_2_LOCALEDEF
#define _SC_2_LOCALEDEF                 112
#undef _SC_2_PBS
#define _SC_2_PBS                       113
#undef _SC_2_PBS_ACCOUNTING
#define _SC_2_PBS_ACCOUNTING            114
#undef _SC_2_PBS_CHECKPOINT
#define _SC_2_PBS_CHECKPOINT            115
#undef _SC_2_PBS_LOCATE
#define _SC_2_PBS_LOCATE                116
#undef _SC_2_PBS_MESSAGE
#define _SC_2_PBS_MESSAGE               117
#undef _SC_2_PBS_TRACK
#define _SC_2_PBS_TRACK                 118
#undef _SC_2_SW_DEV
#define _SC_2_SW_DEV                    119
#undef _SC_2_UPE
#define _SC_2_UPE                       120
#undef _SC_2_VERSION
#define _SC_2_VERSION                   121
#undef _SC_THREAD_ROBUST_PRIO_INHERIT
#define _SC_THREAD_ROBUST_PRIO_INHERIT  122
#undef _SC_THREAD_ROBUST_PRIO_PROTECT
#define _SC_THREAD_ROBUST_PRIO_PROTECT  123
#undef _SC_XOPEN_UUCP
#define _SC_XOPEN_UUCP                  124
#undef _SC_LEVEL1_ICACHE_SIZE
#define _SC_LEVEL1_ICACHE_SIZE          125
#undef _SC_LEVEL1_ICACHE_ASSOC
#define _SC_LEVEL1_ICACHE_ASSOC         126
#undef _SC_LEVEL1_ICACHE_LINESIZE
#define _SC_LEVEL1_ICACHE_LINESIZE      127
#undef _SC_LEVEL1_DCACHE_SIZE
#define _SC_LEVEL1_DCACHE_SIZE          128
#undef _SC_LEVEL1_DCACHE_ASSOC
#define _SC_LEVEL1_DCACHE_ASSOC         129
#undef _SC_LEVEL1_DCACHE_LINESIZE
#define _SC_LEVEL1_DCACHE_LINESIZE      130
#undef _SC_LEVEL2_CACHE_SIZE
#define _SC_LEVEL2_CACHE_SIZE           131
#undef _SC_LEVEL2_CACHE_ASSOC
#define _SC_LEVEL2_CACHE_ASSOC          132
#undef _SC_LEVEL2_CACHE_LINESIZE
#define _SC_LEVEL2_CACHE_LINESIZE       133
#undef _SC_LEVEL3_CACHE_SIZE
#define _SC_LEVEL3_CACHE_SIZE           134
#undef _SC_LEVEL3_CACHE_ASSOC
#define _SC_LEVEL3_CACHE_ASSOC          135
#undef _SC_LEVEL3_CACHE_LINESIZE
#define _SC_LEVEL3_CACHE_LINESIZE       136
#undef _SC_LEVEL4_CACHE_SIZE
#define _SC_LEVEL4_CACHE_SIZE           137
#undef _SC_LEVEL4_CACHE_ASSOC
#define _SC_LEVEL4_CACHE_ASSOC          138
#undef _SC_LEVEL4_CACHE_LINESIZE
#define _SC_LEVEL4_CACHE_LINESIZE       139
#undef _SC_POSIX_26_VERSION
#define _SC_POSIX_26_VERSION            140
#undef _PC_LINK_MAX
#define _PC_LINK_MAX                      0
#undef _PC_MAX_CANON
#define _PC_MAX_CANON                     1
#undef _PC_MAX_INPUT
#define _PC_MAX_INPUT                     2
#undef _PC_NAME_MAX
#define _PC_NAME_MAX                      3
#undef _PC_PATH_MAX
#define _PC_PATH_MAX                      4
#undef _PC_PIPE_BUF
#define _PC_PIPE_BUF                      5
#undef _PC_CHOWN_RESTRICTED
#define _PC_CHOWN_RESTRICTED              6
#undef _PC_NO_TRUNC
#define _PC_NO_TRUNC                      7
#undef _PC_VDISABLE
#define _PC_VDISABLE                      8
#undef _PC_ASYNC_IO
#define _PC_ASYNC_IO                      9
#undef _PC_PRIO_IO
#define _PC_PRIO_IO                      10
#undef _PC_SYNC_IO
#define _PC_SYNC_IO                      11
#undef _PC_FILESIZEBITS
#define _PC_FILESIZEBITS                 12
#undef _PC_2_SYMLINKS
#define _PC_2_SYMLINKS                   13
#undef _PC_SYMLINK_MAX
#define _PC_SYMLINK_MAX                  14
#undef _PC_ALLOC_SIZE_MIN
#define _PC_ALLOC_SIZE_MIN               15
#undef _PC_REC_INCR_XFER_SIZE
#define _PC_REC_INCR_XFER_SIZE           16
#undef _PC_REC_MAX_XFER_SIZE
#define _PC_REC_MAX_XFER_SIZE            17
#undef _PC_REC_MIN_XFER_SIZE
#define _PC_REC_MIN_XFER_SIZE            18
#undef _PC_REC_XFER_ALIGN
#define _PC_REC_XFER_ALIGN               19
#undef _PC_TIMESTAMP_RESOLUTION
#define _PC_TIMESTAMP_RESOLUTION         20
#undef _PC_POSIX_PERMISSIONS
#define _PC_POSIX_PERMISSIONS            90
#undef _PC_POSIX_SECURITY
#define _PC_POSIX_SECURITY               91
#undef _PC_CASE_INSENSITIVE
#define _PC_CASE_INSENSITIVE             92
#undef _CS_PATH
#define _CS_PATH                               0
#undef _CS_POSIX_V7_ILP32_OFF32_CFLAGS
#define _CS_POSIX_V7_ILP32_OFF32_CFLAGS        1
#undef _CS_POSIX_V6_ILP32_OFF32_CFLAGS
#define _CS_POSIX_V6_ILP32_OFF32_CFLAGS       _CS_POSIX_V7_ILP32_OFF32_CFLAGS
#undef _CS_XBS5_ILP32_OFF32_CFLAGS
#define _CS_XBS5_ILP32_OFF32_CFLAGS           _CS_POSIX_V7_ILP32_OFF32_CFLAGS
#undef _CS_POSIX_V7_ILP32_OFF32_LDFLAGS
#define _CS_POSIX_V7_ILP32_OFF32_LDFLAGS       2
#undef _CS_POSIX_V6_ILP32_OFF32_LDFLAGS
#define _CS_POSIX_V6_ILP32_OFF32_LDFLAGS      _CS_POSIX_V7_ILP32_OFF32_LDFLAGS
#undef _CS_XBS5_ILP32_OFF32_LDFLAGS
#define _CS_XBS5_ILP32_OFF32_LDFLAGS          _CS_POSIX_V7_ILP32_OFF32_LDFLAGS
#undef _CS_POSIX_V7_ILP32_OFF32_LIBS
#define _CS_POSIX_V7_ILP32_OFF32_LIBS          3
#undef _CS_POSIX_V6_ILP32_OFF32_LIBS
#define _CS_POSIX_V6_ILP32_OFF32_LIBS         _CS_POSIX_V7_ILP32_OFF32_LIBS
#undef _CS_XBS5_ILP32_OFF32_LIBS
#define _CS_XBS5_ILP32_OFF32_LIBS             _CS_POSIX_V7_ILP32_OFF32_LIBS
#undef _CS_XBS5_ILP32_OFF32_LINTFLAGS
#define _CS_XBS5_ILP32_OFF32_LINTFLAGS         4
#undef _CS_POSIX_V7_ILP32_OFFBIG_CFLAGS
#define _CS_POSIX_V7_ILP32_OFFBIG_CFLAGS       5
#undef _CS_POSIX_V6_ILP32_OFFBIG_CFLAGS
#define _CS_POSIX_V6_ILP32_OFFBIG_CFLAGS      _CS_POSIX_V7_ILP32_OFFBIG_CFLAGS
#undef _CS_XBS5_ILP32_OFFBIG_CFLAGS
#define _CS_XBS5_ILP32_OFFBIG_CFLAGS          _CS_POSIX_V7_ILP32_OFFBIG_CFLAGS
#undef _CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS
#define _CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS      6
#undef _CS_POSIX_V6_ILP32_OFFBIG_LDFLAGS
#define _CS_POSIX_V6_ILP32_OFFBIG_LDFLAGS     _CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS
#undef _CS_XBS5_ILP32_OFFBIG_LDFLAGS
#define _CS_XBS5_ILP32_OFFBIG_LDFLAGS         _CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS
#undef _CS_POSIX_V7_ILP32_OFFBIG_LIBS
#define _CS_POSIX_V7_ILP32_OFFBIG_LIBS         7
#undef _CS_POSIX_V6_ILP32_OFFBIG_LIBS
#define _CS_POSIX_V6_ILP32_OFFBIG_LIBS        _CS_POSIX_V7_ILP32_OFFBIG_LIBS
#undef _CS_XBS5_ILP32_OFFBIG_LIBS
#define _CS_XBS5_ILP32_OFFBIG_LIBS            _CS_POSIX_V7_ILP32_OFFBIG_LIBS
#undef _CS_XBS5_ILP32_OFFBIG_LINTFLAGS
#define _CS_XBS5_ILP32_OFFBIG_LINTFLAGS        8
#undef _CS_POSIX_V7_LP64_OFF64_CFLAGS
#define _CS_POSIX_V7_LP64_OFF64_CFLAGS         9
#undef _CS_POSIX_V6_LP64_OFF64_CFLAGS
#define _CS_POSIX_V6_LP64_OFF64_CFLAGS        _CS_POSIX_V7_LP64_OFF64_CFLAGS
#undef _CS_XBS5_LP64_OFF64_CFLAGS
#define _CS_XBS5_LP64_OFF64_CFLAGS            _CS_POSIX_V7_LP64_OFF64_CFLAGS
#undef _CS_POSIX_V7_LP64_OFF64_LDFLAGS
#define _CS_POSIX_V7_LP64_OFF64_LDFLAGS       10
#undef _CS_POSIX_V6_LP64_OFF64_LDFLAGS
#define _CS_POSIX_V6_LP64_OFF64_LDFLAGS       _CS_POSIX_V7_LP64_OFF64_LDFLAGS
#undef _CS_XBS5_LP64_OFF64_LDFLAGS
#define _CS_XBS5_LP64_OFF64_LDFLAGS           _CS_POSIX_V7_LP64_OFF64_LDFLAGS
#undef _CS_POSIX_V7_LP64_OFF64_LIBS
#define _CS_POSIX_V7_LP64_OFF64_LIBS          11
#undef _CS_POSIX_V6_LP64_OFF64_LIBS
#define _CS_POSIX_V6_LP64_OFF64_LIBS          _CS_POSIX_V7_LP64_OFF64_LIBS
#undef _CS_XBS5_LP64_OFF64_LIBS
#define _CS_XBS5_LP64_OFF64_LIBS              _CS_POSIX_V7_LP64_OFF64_LIBS
#undef _CS_XBS5_LP64_OFF64_LINTFLAGS
#define _CS_XBS5_LP64_OFF64_LINTFLAGS         12
#undef _CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS
#define _CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS      13
#undef _CS_POSIX_V6_LPBIG_OFFBIG_CFLAGS
#define _CS_POSIX_V6_LPBIG_OFFBIG_CFLAGS      _CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS
#undef _CS_XBS5_LPBIG_OFFBIG_CFLAGS
#define _CS_XBS5_LPBIG_OFFBIG_CFLAGS          _CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS
#undef _CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS
#define _CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS     14
#undef _CS_POSIX_V6_LPBIG_OFFBIG_LDFLAGS
#define _CS_POSIX_V6_LPBIG_OFFBIG_LDFLAGS     _CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS
#undef _CS_XBS5_LPBIG_OFFBIG_LDFLAGS
#define _CS_XBS5_LPBIG_OFFBIG_LDFLAGS         _CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS
#undef _CS_POSIX_V7_LPBIG_OFFBIG_LIBS
#define _CS_POSIX_V7_LPBIG_OFFBIG_LIBS        15
#undef _CS_POSIX_V6_LPBIG_OFFBIG_LIBS
#define _CS_POSIX_V6_LPBIG_OFFBIG_LIBS        _CS_POSIX_V7_LPBIG_OFFBIG_LIBS
#undef _CS_XBS5_LPBIG_OFFBIG_LIBS
#define _CS_XBS5_LPBIG_OFFBIG_LIBS            _CS_POSIX_V7_LPBIG_OFFBIG_LIBS
#undef _CS_XBS5_LPBIG_OFFBIG_LINTFLAGS
#define _CS_XBS5_LPBIG_OFFBIG_LINTFLAGS       16
#undef _CS_POSIX_V7_WIDTH_RESTRICTED_ENVS
#define _CS_POSIX_V7_WIDTH_RESTRICTED_ENVS    17
#undef _CS_POSIX_V6_WIDTH_RESTRICTED_ENVS
#define _CS_POSIX_V6_WIDTH_RESTRICTED_ENVS    _CS_POSIX_V7_WIDTH_RESTRICTED_ENVS
#undef _CS_XBS5_WIDTH_RESTRICTED_ENVS
#define _CS_XBS5_WIDTH_RESTRICTED_ENVS        _CS_POSIX_V7_WIDTH_RESTRICTED_ENVS
#undef _CS_POSIX_V7_THREADS_CFLAGS
#define _CS_POSIX_V7_THREADS_CFLAGS           18
#undef _CS_POSIX_V7_THREADS_LDFLAGS
#define _CS_POSIX_V7_THREADS_LDFLAGS          19
#undef _CS_V7_ENV
#define _CS_V7_ENV                            20
#undef _CS_V6_ENV
#define _CS_V6_ENV                            _CS_V7_ENV
#undef _CS_LFS_CFLAGS
#define _CS_LFS_CFLAGS                        21
#undef _CS_LFS_LDFLAGS
#define _CS_LFS_LDFLAGS                       22
#undef _CS_LFS_LIBS
#define _CS_LFS_LIBS                          23
#undef _CS_LFS_LINTFLAGS
#define _CS_LFS_LINTFLAGS                     24

#endif
