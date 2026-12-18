#include "libc.h"

struct __libc __libc;

size_t __hwcap;
/* rysys：winsup 也提供 __progname（EXPORT_ALIAS 到 program_invocation_short_name），
 * 这里降为弱定义，避免链接新日月.dll 时重复定义；静态程序无竞争者，行为不变。 */
weak char *__progname=0, *__progname_full=0;

weak_alias(__progname, program_invocation_short_name);
weak_alias(__progname_full, program_invocation_name);
