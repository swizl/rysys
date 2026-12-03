/* fhandler_dev_mixer: code to emulate OSS sound model /dev/mixer

   Written by Takashi Yano <takashi.yano@nifty.ne.jp>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <sys/soundcard.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include <mmddk.h>

ssize_t
fhandler_dev_mixer::write (常量 空 *ptr, size_t len)
{
  set_errno (EINVAL);
  返回 -1;
}

空
fhandler_dev_mixer::read (空 *ptr, size_t& len)
{
  len = -1;
  set_errno (EINVAL);
}

整数
fhandler_dev_mixer::open (整数 flags, mode_t)
{
  整数 ret = -1, err = 0;
  开关 (flags & O_ACCMODE)
    {
    情况 O_RDWR:
    情况 O_WRONLY:
    情况 O_RDONLY:
      如果 (waveInGetNumDevs () == 0 && waveOutGetNumDevs () == 0)
	err = ENXIO;
      中断;
    默认:
      err = EINVAL;
    }

  如果 (err)
    set_errno (err);
  否则
    {
      ret = open_null (flags);
      rec_source = SOUND_MIXER_MIC;
    }

  返回 ret;
}

静态 DWORD
音量OSS转WinMM (整数 vol_oss)
{
  无符号 整数 vol_l, vol_r;
  DWORD vol_winmm;

  vol_l = ((无符号 整数) vol_oss) & 0xff;
  vol_r = ((无符号 整数) vol_oss) >> 8;
  vol_l = min ((vol_l * 65535 + 50) / 100, 65535);
  vol_r = min ((vol_r * 65535 + 50) / 100, 65535);
  vol_winmm = (vol_r << 16) | vol_l;

  返回 vol_winmm;
}

静态 整数
音量WinMM转OSS (DWORD vol_winmm)
{
  整数 vol_l, vol_r;

  vol_l = vol_winmm & 0xffff;
  vol_r = vol_winmm >> 16;
  vol_l = min ((vol_l * 100 + 32768) / 65535, 100);
  vol_r = min ((vol_r * 100 + 32768) / 65535, 100);
  返回 (vol_r << 8) | vol_l;
}

整数
fhandler_dev_mixer::ioctl (无符号 整数 cmd, 空 *buf)
{
  整数 ret = 0;
  DWORD id, flag;
  DWORD vol;
  WAVEOUTCAPS woc;
  开关 (cmd)
    {
    情况 SOUND_MIXER_READ_DEVMASK:
      *(整数 *) buf = SOUND_MASK_VOLUME | SOUND_MASK_MIC | SOUND_MASK_LINE;
      中断;
    情况 SOUND_MIXER_READ_RECMASK:
      *(整数 *) buf = SOUND_MASK_MIC | SOUND_MASK_LINE;
      中断;
    情况 SOUND_MIXER_READ_STEREODEVS:
      *(整数 *) buf = SOUND_MASK_VOLUME | SOUND_MASK_LINE;
      中断;
    情况 SOUND_MIXER_READ_CAPS:
      *(整数 *) buf = SOUND_CAP_EXCL_INPUT;
      中断;
    情况 MIXER_WRITE (SOUND_MIXER_RECSRC):
      /* Dummy implementation */
      如果 (*(整数 *) buf == 0 || ((*(整数 *) buf) & SOUND_MASK_MIC))
	rec_source = SOUND_MIXER_MIC;
      否则 如果 ((*(整数 *) buf) & SOUND_MASK_LINE)
	rec_source = SOUND_MIXER_LINE;
      中断;
    情况 MIXER_READ (SOUND_MIXER_RECSRC):
      /* Dummy implementation */
      *(整数 *) buf = 1 << rec_source;
      中断;
    情况 MIXER_WRITE (SOUND_MIXER_VOLUME):
      waveOutMessage ((HWAVEOUT)WAVE_MAPPER, DRVM_MAPPER_PREFERRED_GET,
		      (DWORD_PTR)&id, (DWORD_PTR)&flag);
      waveOutGetDevCaps ((UINT)id, &woc, 大小 (woc));
      vol = 音量OSS转WinMM (*(整数 *) buf);
      如果 (!(woc.dwSupport & WAVECAPS_LRVOLUME))
	vol = max(vol & 0xffff, (vol >> 16) & 0xffff);
      如果 (waveOutSetVolume ((HWAVEOUT)WAVE_MAPPER, vol) != MMSYSERR_NOERROR)
	{
	  set_errno (EINVAL);
	  ret = -1;
	}
      中断;
    情况 MIXER_READ (SOUND_MIXER_VOLUME):
      waveOutMessage ((HWAVEOUT)WAVE_MAPPER, DRVM_MAPPER_PREFERRED_GET,
		      (DWORD_PTR)&id, (DWORD_PTR)&flag);
      waveOutGetDevCaps ((UINT)id, &woc, 大小 (woc));
      如果 (waveOutGetVolume ((HWAVEOUT)WAVE_MAPPER, &vol) != MMSYSERR_NOERROR)
	{
	  set_errno (EINVAL);
	  ret = -1;
	  中断;
	}
      如果 (!(woc.dwSupport & WAVECAPS_LRVOLUME))
	vol |= (vol & 0xffff) << 16;
      *(整数 *) buf = 音量WinMM转OSS (vol);
      中断;
    默认:
      循环 (整数 i = 0; i < SOUND_MIXER_NRDEVICES; i++)
	{
	  如果 (cmd == (无符号 整数) MIXER_WRITE (i))
	    跳转 out;
	  如果 (cmd == (无符号 整数) MIXER_READ (i))
	    {
	      *(整数 *) buf = 0;
	      跳转 out;
	    }
	}
      set_errno (EINVAL);
      ret = -1;
      中断;
    }
out:
  返回 ret;
}
