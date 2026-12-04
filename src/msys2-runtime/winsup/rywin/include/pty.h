#ifndef __PTY_H__
#define __PTY_H__

#include <_ansi.h>
#include <sys/termios.h>

#ifdef __cplusplus
外部 "C" {
#endif

整数 openpty (整数 *, 整数 *, 字符 *, 常量 结构体 termios *,
		     常量 结构体 winsize *);
整数 forkpty (整数 *, 字符 *, 常量 结构体 termios *,
		     常量 结构体 winsize *);

#ifdef __cplusplus
}
#endif

#endif /* __PTY_H__ */
