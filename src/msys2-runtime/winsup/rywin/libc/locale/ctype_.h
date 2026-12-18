#include <ctype.h>

/* musl 的 <ctype.h> 不提供 newlib 的 ctype 位定义，本头自备。 */
#ifndef _U
#define	_U	01
#define	_L	02
#define	_N	04
#define	_S	010
#define _P	020
#define _C	040
#define _X	0100
#define	_B	0200
#endif

#if (defined(__GNUC__) && !defined(__CHAR_UNSIGNED__) && !defined(COMPACT_CTYPE)) || defined (__日月__)
#define ALLOW_NEGATIVE_CTYPE_INDEX
#endif

#ifdef ALLOW_NEGATIVE_CTYPE_INDEX

#ifndef __日月__
  extern const char _ctype_b[];
#else
  extern char _ctype_b[];
#endif
# define DEFAULT_CTYPE_PTR	((char *) _ctype_b + 127)

#else	/* !ALLOW_NEGATIVE_CTYPE_INDEX */

  /* _ctype_ is declared in <ctype.h>. */
# define DEFAULT_CTYPE_PTR	((char *) _ctype_)

#endif	/* !ALLOW_NEGATIVE_CTYPE_INDEX */

