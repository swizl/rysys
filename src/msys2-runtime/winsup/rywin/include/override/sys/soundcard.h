/* sys/soundcard.h -- musl 后端下使用 winsup 的 OSS 定义。

   musl 的 sys/soundcard.h 只是转发到不存在的 linux/soundcard.h；
   winsup 自带完整版本（fhandler/dsp.cc 使用）。 */

#ifndef __RYWIN_OVERRIDE_SYS_SOUNDCARD_H__
#define __RYWIN_OVERRIDE_SYS_SOUNDCARD_H__

#include "../../sys/soundcard.h"

#endif /* __RYWIN_OVERRIDE_SYS_SOUNDCARD_H__ */
