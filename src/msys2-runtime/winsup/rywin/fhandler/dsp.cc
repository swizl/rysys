/* fhandler_dev_dsp: code to emulate OSS sound model /dev/dsp

   Written by Andy Younger (andy@snoogie.demon.co.uk)
   Extended by Gerd Spalink (Gerd.Spalink@t-online.de)
     to support recording from the audio input

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <sys/soundcard.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "sigproc.h"
#include "cygwait.h"

/*------------------------------------------------------------------------
  Simple encapsulation of the win32 audio device.

  Implementation Notes
  1. Audio structures are malloced just before the first read or
     write to /dev/dsp. The actual buffer size is determined at that time,
     such that one buffer holds about 125ms of audio data.
     At the time of this writing, 12 buffers are allocated,
     so that up to 1.5 seconds can be buffered within Win32.
     The buffer size can be queried with the ioctl SNDCTL_DSP_GETBLKSIZE,
     but for this implementation only returns meaningful results if
     sampling rate, number of channels and number of bits per sample
     are not changed afterwards.
     The audio structures are freed when the device is reset or closed,
     and they are not passed to exec'ed processes.
     The dev_ member is cleared after a fork. This forces the child
     to reopen the audio device._

  2. Every open call creates a new instance of the handler. After a
     successful open, every subsequent open from the same process
     to the device fails with EBUSY.
     The structures are shared between duped handles, but not with
     children. They only inherit the settings from the parent.
 */

枚举 { DEFAULT_BLOCKS = 12, MAX_BLOCKS = 256 };

类 fhandler_dev_dsp::Audio
{ // This class contains functionality common to Audio_in and Audio_out
 公开:
   Audio (fhandler_dev_dsp *my_fh);
   ~Audio ();

  类 queue;

  布尔类型 isvalid ();
  空 setconvert (整数 format);
  空 convert_none (无符号 字符 *buffer, 整数 size_bytes) { }
  空 convert_U8_S8 (无符号 字符 *buffer, 整数 size_bytes);
  空 convert_S16LE_U16LE (无符号 字符 *buffer, 整数 size_bytes);
  空 convert_S16LE_U16BE (无符号 字符 *buffer, 整数 size_bytes);
  空 convert_S16LE_S16BE (无符号 字符 *buffer, 整数 size_bytes);
  空 fillFormat (WAVEFORMATEX * format,
		   整数 rate, 整数 bits, 整数 channels);
  静态 无符号 块大小 (双精度 ms, 整数 rate, 整数 bits, 整数 channels);
  空 (fhandler_dev_dsp::Audio::*convert_)
    (无符号 字符 *buffer, 整数 size_bytes);

  整数 bufferIndex_;  // offset into pHdr_->lpData
  WAVEHDR *pHdr_;    // data to be filled by write
  WAVEHDR wavehdr_[MAX_BLOCKS];
  字符 *bigwavebuffer_; // audio samples only
  // Member variables below must be locked
  queue *Qisr2app_; // blocks passed from wave callback

  fhandler_dev_dsp *fh;
};

类 fhandler_dev_dsp::Audio::queue
{ // non-blocking fixed size queues for buffer management
 公开:
   queue (整数 depth = 4);
  ~queue ();

  布尔类型 send (WAVEHDR *);  // queue an item, returns true if successful
  布尔类型 recv (WAVEHDR **); // retrieve an item, returns true if successful
  空 reset ();
  整数 query (); // return number of items queued
  内联 空 lock () { EnterCriticalSection (&lock_); }
  内联 空 unlock () { LeaveCriticalSection (&lock_); }
  内联 空 dellock () { debug_printf ("Deleting Critical Section"); DeleteCriticalSection (&lock_); }
  布尔类型 isvalid () { 返回 storage_; }
 私有:
  CRITICAL_SECTION lock_;
  整数 head_;
  整数 tail_;
  整数 depth_;
  WAVEHDR **storage_;
};

静态 空 CALLBACK 波形输出回调 (HWAVEOUT hWave, UINT msg,
				       DWORD_PTR instance, DWORD_PTR param1,
				       DWORD_PTR param2);

类 fhandler_dev_dsp::Audio_out: 公开 Audio
{
 公开:
  Audio_out (fhandler_dev_dsp *my_fh) : Audio (my_fh) {}

  空 fork_fixup (HANDLE parent);
  布尔类型 query (整数 rate, 整数 bits, 整数 channels);
  布尔类型 start ();
  空 stop (布尔类型 immediately = 假);
  整数 write (常量 字符 *pSampleData, 整数 nBytes);
  空 buf_info (audio_buf_info *p, 整数 rate, 整数 bits, 整数 channels);
  静态 空 默认缓冲信息 (audio_buf_info *p, 整数 rate, 整数 bits, 整数 channels);
  空 callback_sampledone (WAVEHDR *pHdr);
  布尔类型 parsewav (常量 字符 *&pData, 整数 &nBytes,
		 整数 rate, 整数 bits, 整数 channels);

 私有:
  空 init (无符号 块大小);
  空 waitforallsent ();
  布尔类型 waitforspace ();
  布尔类型 sendcurrent ();

  HWAVEOUT dev_;     // The wave device
  /* Private copies of audiofreq_, audiobits_, audiochannels_,
     possibly set from wave file */
  整数 freq_;
  整数 bits_;
  整数 channels_;

  友元 fhandler_dev_dsp;
};

静态 空 CALLBACK 波形输入回调 (HWAVEIN hWave, UINT msg,
				      DWORD_PTR instance, DWORD_PTR param1,
				      DWORD_PTR param2);

类 fhandler_dev_dsp::Audio_in: 公开 Audio
{
公开:
  Audio_in (fhandler_dev_dsp *my_fh) : Audio (my_fh) {}

  空 fork_fixup (HANDLE parent);
  布尔类型 query (整数 rate, 整数 bits, 整数 channels);
  布尔类型 start (整数 rate, 整数 bits, 整数 channels);
  空 stop ();
  布尔类型 read (字符 *pSampleData, 整数 &nBytes);
  空 buf_info (audio_buf_info *p, 整数 rate, 整数 bits, 整数 channels);
  静态 空 默认缓冲信息 (audio_buf_info *p, 整数 rate, 整数 bits, 整数 channels);
  空 callback_blockfull (WAVEHDR *pHdr);

私有:
  布尔类型 init (无符号 块大小);
  布尔类型 queueblock (WAVEHDR *pHdr);
  布尔类型 waitfordata (); // blocks until we have a good pHdr_ unless O_NONBLOCK

  HWAVEIN dev_;
};

/* --------------------------------------------------------------------
   Implementation */

// Simple fixed length FIFO queue implementation for audio buffer management
fhandler_dev_dsp::Audio::queue::queue (整数 depth)
{
  // allow space for one extra object in the queue
  // so we can distinguish full and empty status
  depth_ = depth;
  storage_ = 新建 WAVEHDR *[depth_ + 1];
}

fhandler_dev_dsp::Audio::queue::~queue ()
{
  删除[] storage_;
}

空
fhandler_dev_dsp::Audio::queue::reset ()
 {
   /* When starting, after reset and after fork */
   head_ = tail_ = 0;
   debug_printf ("InitializeCriticalSection");
   memset (&lock_, 0, 大小 (lock_));
   InitializeCriticalSection (&lock_);
 }

布尔类型
fhandler_dev_dsp::Audio::queue::send (WAVEHDR *x)
{
  布尔类型 res = 假;
  lock ();
  如果 (query () == depth_)
    system_printf ("Queue overflow");
  否则
    {
      storage_[tail_] = x;
      如果 (++tail_ > depth_)
	tail_ = 0;
      res = 真;
    }
  unlock ();
  返回 res;
}

布尔类型
fhandler_dev_dsp::Audio::queue::recv (WAVEHDR **x)
{
  布尔类型 res = 假;
  lock ();
  如果 (query () != 0)
    {
      *x = storage_[head_];
      如果 (++head_ > depth_)
	head_ = 0;
      res = 真;
    }
  unlock ();
  返回 res;
}

整数
fhandler_dev_dsp::Audio::queue::query ()
{
  整数 n = tail_ - head_;
  如果 (n < 0)
    n += depth_ + 1;
  返回 n;
}

// Audio class implements functionality need for both read and write
fhandler_dev_dsp::Audio::Audio (fhandler_dev_dsp *my_fh)
{
  bigwavebuffer_ = NULL;
  fh = my_fh;
  Qisr2app_ = 新建 queue (fh->fragstotal_);
  convert_ = &fhandler_dev_dsp::Audio::convert_none;
}

fhandler_dev_dsp::Audio::~Audio ()
{
  debug_printf("");
  删除 Qisr2app_;
  删除[] bigwavebuffer_;
}

内联 布尔类型
fhandler_dev_dsp::Audio::isvalid ()
{
  返回 bigwavebuffer_ && Qisr2app_ && Qisr2app_->isvalid ();
}

空
fhandler_dev_dsp::Audio::setconvert (整数 format)
{
  开关 (format)
    {
    情况 AFMT_S8:
      convert_ = &fhandler_dev_dsp::Audio::convert_U8_S8;
      debug_printf ("U8_S8");
      中断;
    情况 AFMT_U16_LE:
      convert_ = &fhandler_dev_dsp::Audio::convert_S16LE_U16LE;
      debug_printf ("S16LE_U16LE");
      中断;
    情况 AFMT_U16_BE:
      convert_ = &fhandler_dev_dsp::Audio::convert_S16LE_U16BE;
      debug_printf ("S16LE_U16BE");
      中断;
    情况 AFMT_S16_BE:
      convert_ = &fhandler_dev_dsp::Audio::convert_S16LE_S16BE;
      debug_printf ("S16LE_S16BE");
      中断;
    默认:
      convert_ = &fhandler_dev_dsp::Audio::convert_none;
      debug_printf ("none");
    }
}

空
fhandler_dev_dsp::Audio::convert_U8_S8 (无符号 字符 *buffer,
					整数 size_bytes)
{
  当 (size_bytes-- > 0)
    {
      *buffer ^= (无符号 字符)0x80;
      buffer++;
    }
}

空
fhandler_dev_dsp::Audio::convert_S16LE_U16BE (无符号 字符 *buffer,
					      整数 size_bytes)
{
  整数 size_samples = size_bytes / 2;
  无符号 字符 hi, lo;
  当 (size_samples-- > 0)
    {
      hi = buffer[0];
      lo = buffer[1];
      *buffer++ = lo;
      *buffer++ = hi ^ (无符号 字符)0x80;
    }
}

空
fhandler_dev_dsp::Audio::convert_S16LE_U16LE (无符号 字符 *buffer,
					      整数 size_bytes)
{
  整数 size_samples = size_bytes / 2;
  当 (size_samples-- > 0)
    {
      buffer++;
      *buffer ^= (无符号 字符)0x80;
      buffer++;
    }
}

空
fhandler_dev_dsp::Audio::convert_S16LE_S16BE (无符号 字符 *buffer,
					      整数 size_bytes)
{
  整数 size_samples = size_bytes / 2;
  无符号 字符 hi, lo;
  当 (size_samples-- > 0)
    {
      hi = buffer[0];
      lo = buffer[1];
      *buffer++ = lo;
      *buffer++ = hi;
    }
}

空
fhandler_dev_dsp::Audio::fillFormat (WAVEFORMATEX * format,
				     整数 rate, 整数 bits, 整数 channels)
{
  memset (format, 0, 大小 (*format));
  format->wFormatTag = WAVE_FORMAT_PCM;
  format->wBitsPerSample = bits;
  format->nChannels = channels;
  format->nSamplesPerSec = rate;
  format->nAvgBytesPerSec = format->nSamplesPerSec * format->nChannels
    * (bits / 8);
  format->nBlockAlign = format->nChannels * (bits / 8);
}

// calculate a good block size
无符号
fhandler_dev_dsp::Audio::块大小 (双精度 ms, 整数 rate, 整数 bits, 整数 channels)
{
  无符号 块大小;
  块大小 = ms * ((bits / 8) * channels * rate) / 1000;
  // round up to multiple of 64
  块大小 +=  0x3f;
  块大小 &= ~0x3f;
  返回 块大小;
}

//=======================================================================
空
fhandler_dev_dsp::Audio_out::fork_fixup (HANDLE parent)
{
  /* Null dev_.
     It will be necessary to reset the queue, open the device
     and create a lock when writing */
  debug_printf ("parent=%p", parent);
  dev_ = NULL;
}


布尔类型
fhandler_dev_dsp::Audio_out::query (整数 rate, 整数 bits, 整数 channels)
{
  WAVEFORMATEX format;
  MMRESULT rc;

  fillFormat (&format, rate, bits, channels);
  rc = waveOutOpen (NULL, WAVE_MAPPER, &format, 0L, 0L, WAVE_FORMAT_QUERY);
  debug_printf ("%u = waveOutOpen(freq=%d bits=%d channels=%d)", rc, rate, bits, channels);
  返回 (rc == MMSYSERR_NOERROR);
}

布尔类型
fhandler_dev_dsp::Audio_out::start ()
{
  WAVEFORMATEX format;
  MMRESULT rc;

  如果 (dev_)
    返回 真;

  /* In case of fork bigwavebuffer may already exist */
  如果 (!bigwavebuffer_)
    bigwavebuffer_ = 新建 字符[fh->fragstotal_ * fh->fragsize_];

  如果 (!isvalid ())
    返回 假;

  fillFormat (&format, freq_, bits_, channels_);
  rc = waveOutOpen (&dev_, WAVE_MAPPER, &format, (DWORD_PTR) 波形输出回调,
		     (DWORD_PTR) 这个, CALLBACK_FUNCTION);
  如果 (rc == MMSYSERR_NOERROR)
    init (fh->fragsize_);

  debug_printf ("%u = waveOutOpen(freq=%d bits=%d channels=%d)", rc, freq_, bits_, channels_);

  返回 (rc == MMSYSERR_NOERROR);
}

空
fhandler_dev_dsp::Audio_out::stop (布尔类型 immediately)
{
  MMRESULT rc;
  WAVEHDR *pHdr;

  debug_printf ("dev_=%p", dev_);
  如果 (dev_)
    {
      如果 (!immediately)
	{
	  sendcurrent ();	// force out last block whatever size..
	  waitforallsent ();	// block till finished..
	}

      rc = waveOutReset (dev_);
      debug_printf ("%u = waveOutReset()", rc);
      当 (Qisr2app_->recv (&pHdr))
	{
	  rc = waveOutUnprepareHeader (dev_, pHdr, 大小 (WAVEHDR));
	  debug_printf ("%u = waveOutUnprepareHeader(%p)", rc, pHdr);
	}

      no_thread_exit_protect for_now (真);
      rc = waveOutClose (dev_);
      debug_printf ("%u = waveOutClose()", rc);

      Qisr2app_->dellock ();
    }
}

空
fhandler_dev_dsp::Audio_out::init (无符号 块大小)
{
  整数 i;

  // internally queue all of our buffer for later use by write
  Qisr2app_->reset ();
  循环 (i = 0; i < fh->fragstotal_; i++)
    {
      wavehdr_[i].lpData = &bigwavebuffer_[i * 块大小];
      wavehdr_[i].dwUser = (整数) 块大小;
      wavehdr_[i].dwFlags = 0;
      如果 (!Qisr2app_->send (&wavehdr_[i]))
	{
	  system_printf ("Internal Error i=%d", i);
	  中断; // should not happen
	}
    }
  pHdr_ = NULL;
}

整数
fhandler_dev_dsp::Audio_out::write (常量 字符 *pSampleData, 整数 nBytes)
{
  整数 bytes_to_write = nBytes;
  当 (bytes_to_write != 0)
    { // Block if all blocks used until at least one is free
      如果 (!waitforspace ())
	{
	  如果 (bytes_to_write != nBytes)
	    中断;
	  返回 -1;
	}

      整数 sizeleft = (整数)pHdr_->dwUser - bufferIndex_;
      如果 (bytes_to_write < sizeleft)
	{ // all data fits into the current block, with some space left
	  memcpy (&pHdr_->lpData[bufferIndex_], pSampleData, bytes_to_write);
	  bufferIndex_ += bytes_to_write;
	  bytes_to_write = 0;
	  中断;
	}
      否则
	{ // data will fill up the current block
	  memcpy (&pHdr_->lpData[bufferIndex_], pSampleData, sizeleft);
	  bufferIndex_ += sizeleft;
	  sendcurrent ();
	  pSampleData += sizeleft;
	  bytes_to_write -= sizeleft;
	}
    }
  返回 nBytes - bytes_to_write;
}

空
fhandler_dev_dsp::Audio_out::buf_info (audio_buf_info *p,
				       整数 rate, 整数 bits, 整数 channels)
{
  如果 (dev_)
    {
      /* If the device is running we use the internal values,
	 possibly set from the wave file. */
      p->fragstotal = fh->fragstotal_;
      p->fragsize = fh->fragsize_;
      p->fragments = Qisr2app_->query ();
      如果 (pHdr_ != NULL)
	p->bytes = (整数)pHdr_->dwUser - bufferIndex_
	  + p->fragsize * p->fragments;
      否则
	p->bytes = p->fragsize * p->fragments;
    }
  否则
    {
      默认缓冲信息(p, rate, bits, channels);
    }
}

空 fhandler_dev_dsp::Audio_out::默认缓冲信息 (audio_buf_info *p,
                                                整数 rate, 整数 bits, 整数 channels)
{
  p->fragstotal = DEFAULT_BLOCKS;
  p->fragsize = 块大小 (125, rate, bits, channels);
  p->fragments = p->fragstotal;
  p->bytes = p->fragsize * p->fragments;
}

/* This is called on an interupt so use locking.. Note Qisr2app_
   is used so we should wrap all references to it in locks. */
内联 空
fhandler_dev_dsp::Audio_out::callback_sampledone (WAVEHDR *pHdr)
{
  Qisr2app_->send (pHdr);
  ReleaseSemaphore (fh->get_select_sem (),
		    get_obj_handle_count (fh->get_select_sem ()), NULL);
}

布尔类型
fhandler_dev_dsp::Audio_out::waitforspace ()
{
  WAVEHDR *pHdr;
  MMRESULT rc = WAVERR_STILLPLAYING;

  如果 (pHdr_ != NULL)
    返回 真;
  当 (!Qisr2app_->recv (&pHdr))
    {
      如果 (fh->is_nonblocking ())
	{
	  set_errno (EAGAIN);
	  返回 假;
	}
      开关 (cygwait (fh->get_select_sem (), 10))
	{
	情况 WAIT_SIGNALED:
	  如果 (!_my_tls.call_signal_handler ())
	    {
	      set_errno (EINTR);
	      返回 假;
	    }
	  中断;
	情况 WAIT_CANCELED:
	  pthread::static_cancel_self ();
	  /*NOTREACHED*/
	默认:
	  中断;
	}
    }
  如果 (pHdr->dwFlags)
    {
      /* Errors are ignored here. They will probbaly cause a failure
	 in the subsequent PrepareHeader */
      rc = waveOutUnprepareHeader (dev_, pHdr, 大小 (WAVEHDR));
      debug_printf ("%u = waveOutUnprepareHeader(%p)", rc, pHdr);
    }
  pHdr_ = pHdr;
  bufferIndex_ = 0;
  返回 真;
}

空
fhandler_dev_dsp::Audio_out::waitforallsent ()
{
  当 (Qisr2app_->query () != fh->fragstotal_)
    {
      debug_printf ("%d blocks in Qisr2app", Qisr2app_->query ());
      cygwait (1);
      sendcurrent ();
    }
}

// send the block described by pHdr_ and bufferIndex_ to wave device
布尔类型
fhandler_dev_dsp::Audio_out::sendcurrent ()
{
  WAVEHDR *pHdr = pHdr_;
  MMRESULT rc;
  debug_printf ("pHdr=%p bytes=%d", pHdr, bufferIndex_);

  如果 (pHdr_ == NULL)
    返回 假;
  pHdr_ = NULL;

  // Sample buffer conversion
  (这个->*convert_) ((无符号 字符 *)pHdr->lpData, bufferIndex_);

  // Send internal buffer out to the soundcard
  pHdr->dwBufferLength = bufferIndex_;
  rc = waveOutPrepareHeader (dev_, pHdr, 大小 (WAVEHDR));
  debug_printf ("%u = waveOutPrepareHeader(%p)", rc, pHdr);
  如果 (rc == MMSYSERR_NOERROR)
    {
      rc = waveOutWrite (dev_, pHdr, 大小 (WAVEHDR));
      debug_printf ("%u = waveOutWrite(%p)", rc, pHdr);
    }
  如果 (rc == MMSYSERR_NOERROR)
    返回 真;

  /* FIXME: Should we return an error instead ?*/
  pHdr->dwFlags = 0; /* avoid calling UnprepareHeader again */
  Qisr2app_->send (pHdr);
  返回 假;
}

//------------------------------------------------------------------------
// Call back routine
静态 空 CALLBACK
波形输出回调 (HWAVEOUT hWave, UINT msg, DWORD_PTR instance,
		  DWORD_PTR param1, DWORD_PTR param2)
{
  如果 (msg == WOM_DONE)
    {
      fhandler_dev_dsp::Audio_out *ptr =
	(fhandler_dev_dsp::Audio_out *) instance;
      ptr->callback_sampledone ((WAVEHDR *) param1);
    }
}

//------------------------------------------------------------------------
// wav file detection..
#pragma pack(1)
结构体 wavchunk
{
  字符 id[4];
  无符号 整数 len;
};
结构体 wavformat
{
  无符号 短整型 wFormatTag;
  无符号 短整型 wChannels;
  无符号 整数 dwSamplesPerSec;
  无符号 整数 dwAvgBytesPerSec;
  无符号 短整型 wBlockAlign;
  无符号 短整型 wBitsPerSample;
};
#pragma pack()

布尔类型
fhandler_dev_dsp::Audio_out::parsewav (常量 字符 * &pData, 整数 &nBytes,
				       整数 dev_freq, 整数 dev_bits, 整数 dev_channels)
{
  整数 len;
  常量 字符 *end = pData + nBytes;
  常量 字符 *pDat;
  整数 skip = 0;

  /* Start with default values from the device handler */
  freq_ = dev_freq;
  bits_ = dev_bits;
  channels_ = dev_channels;
  setconvert (bits_ == 8 ? AFMT_U8 : AFMT_S16_LE);

  // Check alignment first: A lot of the code below depends on it
  如果 (((uintptr_t)pData & 0x3) != 0)
    返回 假;
  如果 (!(pData[0] == 'R' && pData[1] == 'I'
	&& pData[2] == 'F' && pData[3] == 'F'))
    返回 假;
  如果 (!(pData[8] == 'W' && pData[9] == 'A'
	&& pData[10] == 'V' && pData[11] == 'E'))
    返回 假;

  len = *(整数 *) &pData[4];
  len -= 12;
  pDat = pData + 12;
  skip = 12;
  当 ((len > 0) && (pDat + 大小 (wavchunk) < end))
    { /* We recognize two kinds of wavchunk:
	 "fmt " for the PCM parameters (only PCM supported here)
	 "data" for the start of PCM data */
      wavchunk * pChunk = (wavchunk *) pDat;
      整数 blklen = pChunk-> len;
      如果 (pChunk->id[0] == 'f' && pChunk->id[1] == 'm'
	  && pChunk->id[2] == 't' && pChunk->id[3] == ' ')
	{
	  wavformat *format = (wavformat *) (pChunk + 1);
	  如果 ((字符 *) (format + 1) >= end)
	    返回 假;
	  // We have found the parameter chunk
	  如果 (format->wFormatTag == 0x0001)
	    { // Micr*s*ft PCM; check if parameters work with our device
	      如果 (query (format->dwSamplesPerSec, format->wBitsPerSample,
			 format->wChannels))
		{ // return the parameters we found
		  freq_ = format->dwSamplesPerSec;
		  bits_ = format->wBitsPerSample;
		  channels_ = format->wChannels;
		}
	    }
	}
      否则
	{
	  如果 (pChunk->id[0] == 'd' && pChunk->id[1] == 'a'
	      && pChunk->id[2] == 't' && pChunk->id[3] == 'a')
	    { // throw away all the header & not output it to the soundcard.
	      skip += 大小 (wavchunk);
	      debug_printf ("Discard %d bytes wave header", skip);
	      pData += skip;
	      nBytes -= skip;
	      setconvert (bits_ == 8 ? AFMT_U8 : AFMT_S16_LE);
	      返回 真;
	    }
	}
      pDat += blklen + 大小 (wavchunk);
      skip += blklen + 大小 (wavchunk);
      len -= blklen + 大小 (wavchunk);
    }
  返回 假;
}

/* ========================================================================
   Buffering concept for Audio_in:
   On the first read, we queue all blocks of our bigwavebuffer
   for reception and start the wave-in device.
   We manage queues of pointers to WAVEHDR
   When a block has been filled, the callback puts the corresponding
   WAVEHDR pointer into a queue.
   The function read() blocks (polled, sigh) until at least one good buffer
   has arrived, then the data is copied into the buffer provided to read().
   After a buffer has been fully used by read(), it is queued again
   to the wave-in device immediately.
   The function read() iterates until all data requested has been
   received, there is no way to interrupt it */

空
fhandler_dev_dsp::Audio_in::fork_fixup (HANDLE parent)
{
  /* Null dev_.
     It will be necessary to reset the queue, open the device
     and create a lock when reading */
  debug_printf ("parent=%p", parent);
  dev_ = NULL;
}

布尔类型
fhandler_dev_dsp::Audio_in::query (整数 rate, 整数 bits, 整数 channels)
{
  WAVEFORMATEX format;
  MMRESULT rc;

  fillFormat (&format, rate, bits, channels);
  rc = waveInOpen (NULL, WAVE_MAPPER, &format, 0L, 0L, WAVE_FORMAT_QUERY);
  debug_printf ("%u = waveInOpen(freq=%d bits=%d channels=%d)", rc, rate, bits, channels);
  返回 (rc == MMSYSERR_NOERROR);
}

布尔类型
fhandler_dev_dsp::Audio_in::start (整数 rate, 整数 bits, 整数 channels)
{
  WAVEFORMATEX format;
  MMRESULT rc;

  如果 (dev_)
    返回 真;

  /* In case of fork bigwavebuffer may already exist */
  如果 (!bigwavebuffer_)
    bigwavebuffer_ = 新建 字符[fh->fragstotal_ * fh->fragsize_];

  如果 (!isvalid ())
    返回 假;

  fillFormat (&format, rate, bits, channels);
  rc = waveInOpen (&dev_, WAVE_MAPPER, &format, (DWORD_PTR) 波形输入回调,
		   (DWORD_PTR) 这个, CALLBACK_FUNCTION);
  debug_printf ("%u = waveInOpen(rate=%d bits=%d channels=%d)", rc, rate, bits, channels);

  如果 (rc == MMSYSERR_NOERROR)
    {
      如果 (!init (fh->fragsize_))
	返回 假;
    }
  返回 (rc == MMSYSERR_NOERROR);
}

空
fhandler_dev_dsp::Audio_in::stop ()
{
  MMRESULT rc;
  WAVEHDR *pHdr;

  debug_printf ("dev_=%p", dev_);
  如果 (dev_)
    {
      /* Note that waveInReset calls our callback for all incomplete buffers.
	 Since all the win32 wave functions appear to use a common lock,
	 we must not call into the wave API from the callback.
	 Otherwise we end up in a deadlock. */
      rc = waveInReset (dev_);
      debug_printf ("%u = waveInReset()", rc);

      当 (Qisr2app_->recv (&pHdr))
	{
	  rc = waveInUnprepareHeader (dev_, pHdr, 大小 (WAVEHDR));
	  debug_printf ("%u = waveInUnprepareHeader(%p)", rc, pHdr);
	}

      no_thread_exit_protect for_now (真);
      rc = waveInClose (dev_);
      debug_printf ("%u = waveInClose()", rc);

      Qisr2app_->dellock ();
    }
}

布尔类型
fhandler_dev_dsp::Audio_in::queueblock (WAVEHDR *pHdr)
{
  MMRESULT rc;
  rc = waveInPrepareHeader (dev_, pHdr, 大小 (WAVEHDR));
  debug_printf ("%u = waveInPrepareHeader(%p)", rc, pHdr);
  如果 (rc == MMSYSERR_NOERROR)
    {
      rc = waveInAddBuffer (dev_, pHdr, 大小 (WAVEHDR));
      debug_printf ("%u = waveInAddBuffer(%p)", rc, pHdr);
    }
  如果 (rc == MMSYSERR_NOERROR)
    返回 真;

  /* FIXME: Should the calling function return an error instead ?*/
  pHdr->dwFlags = 0;  /* avoid calling UnprepareHeader again */
  pHdr->dwBytesRecorded = 0;  /* no data will have been read */
  Qisr2app_->send (pHdr);
  返回 假;
}

布尔类型
fhandler_dev_dsp::Audio_in::init (无符号 块大小)
{
  MMRESULT rc;
  整数 i;

  // try to queue all of our buffer for reception
  Qisr2app_->reset ();
  循环 (i = 0; i < fh->fragstotal_; i++)
    {
      wavehdr_[i].lpData = &bigwavebuffer_[i * 块大小];
      wavehdr_[i].dwBufferLength = 块大小;
      wavehdr_[i].dwFlags = 0;
      如果 (!queueblock (&wavehdr_[i]))
	中断;
    }
  pHdr_ = NULL;
  rc = waveInStart (dev_);
  debug_printf ("%u = waveInStart(), queued=%d", rc, i);
  返回 (rc == MMSYSERR_NOERROR);
}

布尔类型
fhandler_dev_dsp::Audio_in::read (字符 *pSampleData, 整数 &nBytes)
{
  整数 bytes_to_read = nBytes;
  nBytes = 0;
  debug_printf ("pSampleData=%p nBytes=%d", pSampleData, bytes_to_read);
  当 (bytes_to_read != 0)
    { // Block till next sound has been read
      如果 (!waitfordata ())
	{
	  如果 (nBytes)
	    返回 真;
	  nBytes = -1;
	  返回 假;
	}

      // Handle gathering our blocks into smaller or larger buffer
      整数 sizeleft = pHdr_->dwBytesRecorded - bufferIndex_;
      如果 (bytes_to_read < sizeleft)
	{ // The current buffer holds more data than requested
	  memcpy (pSampleData, &pHdr_->lpData[bufferIndex_], bytes_to_read);
	  (这个->*convert_) ((无符号 字符 *)pSampleData, bytes_to_read);
	  nBytes += bytes_to_read;
	  bufferIndex_ += bytes_to_read;
	  debug_printf ("got %d", bytes_to_read);
	  中断; // done; use remaining data in next call to read
	}
      否则
	{ // not enough or exact amount in the current buffer
	  如果 (sizeleft)
	    { // use up what we have
	      memcpy (pSampleData, &pHdr_->lpData[bufferIndex_], sizeleft);
	      (这个->*convert_) ((无符号 字符 *)pSampleData, sizeleft);
	      nBytes += sizeleft;
	      bytes_to_read -= sizeleft;
	      pSampleData += sizeleft;
	      debug_printf ("got %d", sizeleft);
	    }
	  queueblock (pHdr_); // re-queue this block to ISR
	  pHdr_ = NULL;       // need to wait for a new block
	  // if more samples are needed, we need a new block now
	}
    }
  debug_printf ("end nBytes=%d", nBytes);
  返回 真;
}

布尔类型
fhandler_dev_dsp::Audio_in::waitfordata ()
{
  WAVEHDR *pHdr;
  MMRESULT rc;

  如果 (pHdr_ != NULL)
    返回 真;
  当 (!Qisr2app_->recv (&pHdr))
    {
      如果 (fh->is_nonblocking ())
	{
	  set_errno (EAGAIN);
	  返回 假;
	}
      开关 (cygwait (fh->get_select_sem (), 10))
	{
	情况 WAIT_SIGNALED:
	  如果 (!_my_tls.call_signal_handler ())
	    {
	      set_errno (EINTR);
	      返回 假;
	    }
	  中断;
	情况 WAIT_CANCELED:
	  pthread::static_cancel_self ();
	  /*NOTREACHED*/
	默认:
	  中断;
	}
    }
  如果 (pHdr->dwFlags) /* Zero if queued following error in queueblock */
    {
      /* Errors are ignored here. They will probbaly cause a failure
	 in the subsequent PrepareHeader */
      rc = waveInUnprepareHeader (dev_, pHdr, 大小 (WAVEHDR));
      debug_printf ("%u = waveInUnprepareHeader(%p)", rc, pHdr);
    }
  pHdr_ = pHdr;
  bufferIndex_ = 0;
  返回 真;
}

空 fhandler_dev_dsp::Audio_in::默认缓冲信息 (audio_buf_info *p,
                                                整数 rate, 整数 bits, 整数 channels)
{
  p->fragstotal = DEFAULT_BLOCKS;
  p->fragsize = 块大小 (125, rate, bits, channels);
  p->fragments = 0;
  p->bytes = 0;
}

空
fhandler_dev_dsp::Audio_in::buf_info (audio_buf_info *p,
				      整数 rate, 整数 bits, 整数 channels)
{
  如果 (dev_)
    {
      p->fragstotal = fh->fragstotal_;
      p->fragsize = fh->fragsize_;
      p->fragments = Qisr2app_->query ();
      如果 (pHdr_ != NULL)
	p->bytes = pHdr_->dwBytesRecorded - bufferIndex_
	  + p->fragsize * p->fragments;
      否则
	p->bytes = p->fragsize * p->fragments;
    }
  否则
    {
      默认缓冲信息(p, rate, bits, channels);
    }
}

内联 空
fhandler_dev_dsp::Audio_in::callback_blockfull (WAVEHDR *pHdr)
{
  Qisr2app_->send (pHdr);
  ReleaseSemaphore (fh->get_select_sem (),
		    get_obj_handle_count (fh->get_select_sem ()), NULL);
}

静态 空 CALLBACK
波形输入回调 (HWAVEIN hWave, UINT msg, DWORD_PTR instance, DWORD_PTR param1,
		 DWORD_PTR param2)
{
  如果 (msg == WIM_DATA)
    {
      fhandler_dev_dsp::Audio_in *ptr =
	(fhandler_dev_dsp::Audio_in *) instance;
      ptr->callback_blockfull ((WAVEHDR *) param1);
    }
}


/* ------------------------------------------------------------------------
   /dev/dsp handler
   ------------------------------------------------------------------------ */
fhandler_dev_dsp::fhandler_dev_dsp ():
  fhandler_base ()
{
  audio_in_ = NULL;
  audio_out_ = NULL;
  dev ().parse (FH_OSS_DSP);
}

ssize_t
fhandler_dev_dsp::write (常量 空 *ptr, size_t len)
{
  返回 base ()->_write (ptr, len, 这个);
}

空
fhandler_dev_dsp::read (空 *ptr, size_t& len)
{
  base ()->_read (ptr, len, 这个);
}

整数
fhandler_dev_dsp::ioctl (无符号 整数 cmd, 空 *buf)
{
  返回 base ()->_ioctl (cmd, buf, 这个);
}

整数
fhandler_dev_dsp::fcntl (整数 cmd, intptr_t arg)
{
  返回 base ()->_fcntl (cmd, arg);
}

空
fhandler_dev_dsp::fixup_after_fork (HANDLE parent)
{
  base ()->_fixup_after_fork (parent);
}

空
fhandler_dev_dsp::fixup_after_exec ()
{
  base ()->_fixup_after_exec ();
}


整数
fhandler_dev_dsp::open (整数 flags, mode_t mode)
{
  整数 ret = -1, err = 0;
  UINT num_in = 0, num_out = 0;
  // Work out initial sample format & frequency, /dev/dsp defaults
  audioformat_ = AFMT_U8;
  audiofreq_ = 8000;
  audiobits_ = 8;
  audiochannels_ = 1;
  fragstotal_ = DEFAULT_BLOCKS;
  fragment_has_been_set = 假;
  开关 (flags & O_ACCMODE)
    {
    情况 O_RDWR:
      如果 ((num_in = waveInGetNumDevs ()) == 0)
	err = ENXIO;
      fallthrough;
    情况 O_WRONLY:
      如果 ((num_out = waveOutGetNumDevs ()) == 0)
	err = ENXIO;
      中断;
    情况 O_RDONLY:
      如果 ((num_in = waveInGetNumDevs ()) == 0)
	err = ENXIO;
      中断;
    默认:
      err = EINVAL;
    }

  如果 (err)
    set_errno (err);
  否则
    ret = open_null (flags);

  select_sem = CreateSemaphore (sec_none_cloexec (mode), 0, INT32_MAX, NULL);

  debug_printf ("ACCMODE=%y audio_in=%d audio_out=%d, err=%d, ret=%d",
		flags & O_ACCMODE, num_in, num_out, err, ret);
  如果 (ret >= 0)
    being_closed = 假;
  返回 ret;
}

#define IS_WRITE() ((fh->get_flags() & O_ACCMODE) != O_RDONLY)
#define IS_READ() ((fh->get_flags() & O_ACCMODE) != O_WRONLY)

ssize_t
fhandler_dev_dsp::_write (常量 空 *ptr, size_t len, fhandler_dev_dsp *fh)
{
  debug_printf ("ptr=%p len=%ld", ptr, len);
  整数 len_s = len;
  常量 字符 *ptr_s = 静态转换 <常量 字符 *> (ptr);

  如果 (being_closed)
    {
      set_errno (EBADF);
      返回 -1;
    }

  如果 (audio_out_)
    /* nothing to do */;
  否则 如果 (IS_WRITE ())
    {
      如果 (fragment_has_been_set)
	fragsize_ = max (Audio::块大小 (80.0 / fragstotal_, audiofreq_,
					   audiobits_, audiochannels_),
			 fragsize_);
      否则
	fragsize_ = Audio::块大小 (125, audiofreq_, audiobits_,
				      audiochannels_);
      debug_printf ("Allocating");
      如果 (!(audio_out_ = 新建 Audio_out (这个)))
	返回 -1;

      /* check for wave file & get parameters & skip header if possible. */

      如果 (audio_out_->parsewav (ptr_s, len_s,
				audiofreq_, audiobits_, audiochannels_))
	debug_printf ("=> ptr_s=%p len_s=%d", ptr_s, len_s);
    }
  否则
    {
      set_errno (EBADF); // device was opened for read?
      返回 -1;
    }

  /* Open audio device properly with callbacks.
     Private parameters were set in call to parsewav.
     This is a no-op when there are successive writes in the same process */
  如果 (!audio_out_->start ())
    {
      set_errno (EIO);
      返回 -1;
    }

  整数 written = audio_out_->write (ptr_s, len_s);
  如果 (written < 0)
    {
      如果 (len - len_s > 0)
	返回 len - len_s;
      返回 -1;
    }
  返回 len - len_s + written;
}

空
fhandler_dev_dsp::_read (空 *ptr, size_t& len, fhandler_dev_dsp *fh)
{
  debug_printf ("ptr=%p len=%ld", ptr, len);

  如果 (audio_in_)
    /* nothing to do */;
  否则 如果 (IS_READ ())
    {
      如果 (!fragment_has_been_set)
	fragsize_ = Audio::块大小 (125, audiofreq_, audiobits_,
				      audiochannels_);
      debug_printf ("Allocating");
      如果 (!(audio_in_ = 新建 Audio_in (这个)))
	{
	  len = (size_t)-1;
	  返回;
	}
      audio_in_->setconvert (audioformat_);
    }
  否则
    {
      len = (size_t)-1;
      set_errno (EBADF); // device was opened for write?
      返回;
    }

  /* Open audio device properly with callbacks.
     This is a noop when there are successive reads in the same process */
  如果 (!audio_in_->start (audiofreq_, audiobits_, audiochannels_))
    {
      len = (size_t)-1;
      set_errno (EIO);
      返回;
    }

  整数 res = len;
  audio_in_->read ((字符 *)ptr, res);
  len = (size_t)res;
}

空
fhandler_dev_dsp::close_audio_in ()
{
  如果 (audio_in_)
    {
      audio_in_->stop ();
      删除 audio_in_;
      audio_in_ = NULL;
    }
}

空
fhandler_dev_dsp::close_audio_out (布尔类型 immediately)
{
  如果 (audio_out_)
    {
      audio_out_->stop (immediately);
      删除 audio_out_;
      audio_out_ = NULL;
    }
}

整数
fhandler_dev_dsp::close (整数 flag)
{
  debug_printf ("audio_in=%p audio_out=%p", audio_in_, audio_out_);
  being_closed = 真;
  close_audio_in ();
  close_audio_out ();
  ReleaseSemaphore (select_sem, get_obj_handle_count (select_sem), NULL);
  CloseHandle (select_sem);
  select_sem = NULL;
  返回 fhandler_base::close ();
}

整数
fhandler_dev_dsp::_ioctl (无符号 整数 cmd, 空 *buf, fhandler_dev_dsp *fh)
{
  debug_printf ("audio_in=%p audio_out=%p", audio_in_, audio_out_);
  整数 *intbuf = (整数 *) buf;
  开关 (cmd)
    {
#define CASE(a) case a : debug_printf ("/dev/dsp: ioctl %s", #a);

      CASE (SNDCTL_DSP_RESET)
	close_audio_in ();
	close_audio_out (真);
	返回 0;
	中断;

      CASE (SNDCTL_DSP_GETBLKSIZE)
	如果 (fragment_has_been_set)
	  *intbuf = max (Audio::块大小 (80.0 / fragstotal_, audiofreq_,
					   audiobits_, audiochannels_),
			 fragsize_);
	否则
	  *intbuf = Audio::块大小 (125, audiofreq_, audiobits_,
					audiochannels_);
	返回 0;

      CASE (SNDCTL_DSP_SETFMT)
      {
	整数 nBits;
	开关 (*intbuf)
	  {
	  情况 AFMT_QUERY:
	    *intbuf = audioformat_;
	    返回 0;
	    中断;
	  情况 AFMT_U16_BE:
	  情况 AFMT_U16_LE:
	  情况 AFMT_S16_BE:
	  情况 AFMT_S16_LE:
	    nBits = 16;
	    中断;
	  情况 AFMT_U8:
	  情况 AFMT_S8:
	    nBits = 8;
	    中断;
	  默认:
	    nBits = 0;
	  }
	如果 (nBits && IS_WRITE ())
	  {
	    close_audio_out ();
	    如果 (audio_out_->query (audiofreq_, nBits, audiochannels_))
	      {
		audiobits_ = nBits;
		audioformat_ = *intbuf;
	      }
	    否则
	      {
		*intbuf = audiobits_;
		返回 -1;
	      }
	  }
	如果 (nBits && IS_READ ())
	  {
	    close_audio_in ();
	    如果 (audio_in_->query (audiofreq_, nBits, audiochannels_))
	      {
		audiobits_ = nBits;
		audioformat_ = *intbuf;
	      }
	    否则
	      {
		*intbuf = audiobits_;
		返回 -1;
	      }
	  }
	返回 0;
      }

      CASE (SNDCTL_DSP_SPEED)
	如果 (IS_WRITE ())
	  {
	    close_audio_out ();
	    如果 (audio_out_->query (*intbuf, audiobits_, audiochannels_))
	      audiofreq_ = *intbuf;
	    否则
	      {
		*intbuf = audiofreq_;
		返回 -1;
	      }
	  }
	如果 (IS_READ ())
	  {
	    close_audio_in ();
	    如果 (audio_in_->query (*intbuf, audiobits_, audiochannels_))
	      audiofreq_ = *intbuf;
	    否则
	      {
		*intbuf = audiofreq_;
		返回 -1;
	      }
	  }
	返回 0;

      CASE (SNDCTL_DSP_STEREO)
      {
	整数 nChannels = *intbuf + 1;
	整数 res = _ioctl (SNDCTL_DSP_CHANNELS, &nChannels, fh);
	*intbuf = nChannels - 1;
	返回 res;
      }

      CASE (SNDCTL_DSP_CHANNELS)
      {
	整数 nChannels = *intbuf;

	如果 (IS_WRITE ())
	  {
	    close_audio_out ();
	    如果 (audio_out_->query (audiofreq_, audiobits_, nChannels))
	      audiochannels_ = nChannels;
	    否则
	      {
		*intbuf = audiochannels_;
		返回 -1;
	      }
	  }
	如果 (IS_READ ())
	  {
	    close_audio_in ();
	    如果 (audio_in_->query (audiofreq_, audiobits_, nChannels))
	      audiochannels_ = nChannels;
	    否则
	      {
		*intbuf = audiochannels_;
		返回 -1;
	      }
	  }
	返回 0;
      }

      CASE (SNDCTL_DSP_GETOSPACE)
      {
	如果 (!IS_WRITE ())
	  {
	    set_errno(EBADF);
	    返回 -1;
	  }
	audio_buf_info *p = (audio_buf_info *) buf;
	如果 (audio_out_)
	  audio_out_->buf_info (p, audiofreq_, audiobits_, audiochannels_);
	否则 如果 (fragment_has_been_set)
	  {
	    p->fragsize = max (Audio::块大小 (80.0 / fragstotal_,
						 audiofreq_, audiobits_,
						 audiochannels_),
			       fragsize_);
	    p->bytes = p->fragsize * fragstotal_;
	    p->fragstotal = fragstotal_;
	    p->fragments = fragstotal_;
	  }
	否则
	  Audio_out::默认缓冲信息(p, audiofreq_, audiobits_, audiochannels_);
        debug_printf ("buf=%p frags=%d fragsize=%d bytes=%d",
                      buf, p->fragments, p->fragsize, p->bytes);
	返回 0;
      }

      CASE (SNDCTL_DSP_GETISPACE)
      {
	如果 (!IS_READ ())
	  {
	    set_errno(EBADF);
	    返回 -1;
	  }
	audio_buf_info *p = (audio_buf_info *) buf;
	如果 (audio_in_)
	  audio_in_->buf_info (p, audiofreq_, audiobits_, audiochannels_);
	否则 如果 (fragment_has_been_set)
	  {
	    p->bytes = 0;
	    p->fragsize = max (Audio::块大小 (80.0 / fragstotal_,
						 audiofreq_, audiobits_,
						 audiochannels_),
			       fragsize_);
	    p->fragstotal = fragstotal_;
	    p->fragments = 0;
	  }
	否则
	  Audio_in::默认缓冲信息(p, audiofreq_, audiobits_, audiochannels_);
        debug_printf ("buf=%p frags=%d fragsize=%d bytes=%d",
                      buf, p->fragments, p->fragsize, p->bytes);
	返回 0;
      }

      CASE (SNDCTL_DSP_SETFRAGMENT)
      {
	如果 (audio_out_ || audio_in_)
	  返回 0; /* Too late to set fragment. Ignore. */
	整数 *p = (整数 *) buf;
	fragstotal_ = min (*p >> 16, MAX_BLOCKS);
	fragsize_ = 1 << (*p & 0xffff);
	如果 (fragstotal_ < 2)
	  fragstotal_ = 2;
	fragment_has_been_set = 真;
	返回 0;
      }

      CASE (SNDCTL_DSP_GETFMTS)
	*intbuf = AFMT_S16_LE | AFMT_U8; // only native formats returned here
	返回 0;

      CASE (SNDCTL_DSP_GETCAPS)
	*intbuf = DSP_CAP_BATCH | DSP_CAP_DUPLEX;
	返回 0;

      CASE (SNDCTL_DSP_POST)
	如果 (audio_out_)
	  audio_out_->sendcurrent (); // force out last block whatever size..
	返回 0;

      CASE (SNDCTL_DSP_SYNC)
	如果 (audio_out_)
	  {
	    audio_out_->sendcurrent (); // force out last block whatever size..
	    audio_out_->waitforallsent (); // block till finished..
	  }
	返回 0;

    默认:
      返回 fhandler_base::ioctl (cmd, buf);
      中断;

#undef CASE
    }
}

整数
fhandler_dev_dsp::_fcntl (整数 cmd, intptr_t arg)
{
  返回 fhandler_base::fcntl(cmd, arg);
}

空
fhandler_dev_dsp::_fixup_after_fork (HANDLE parent)
{ // called from new child process
  debug_printf ("audio_in=%p audio_out=%p",
		audio_in_, audio_out_);

  fhandler_base::fixup_after_fork (parent);
  如果 (audio_in_)
    audio_in_->fork_fixup (parent);
  如果 (audio_out_)
    audio_out_->fork_fixup (parent);
}

空
fhandler_dev_dsp::_fixup_after_exec ()
{
  debug_printf ("audio_in=%p audio_out=%p, close_on_exec %d",
		audio_in_, audio_out_, close_on_exec ());
  如果 (!close_on_exec ())
    {
      audio_in_ = NULL;
      audio_out_ = NULL;
    }
}

布尔类型
fhandler_dev_dsp::_write_ready ()
{
  audio_buf_info info;
  如果 (audio_out_)
    {
      audio_out_->buf_info (&info, audiofreq_, audiobits_, audiochannels_);
      返回 info.bytes > 0;
    }
  否则
    返回 真;
}

布尔类型
fhandler_dev_dsp::_read_ready ()
{
  audio_buf_info info;
  如果 (audio_in_)
    {
      audio_in_->buf_info (&info, audiofreq_, audiobits_, audiochannels_);
      返回 info.bytes > 0;
    }
  否则
    返回 真;
}

布尔类型
fhandler_dev_dsp::write_ready ()
{
  返回 base ()->_write_ready ();
}

布尔类型
fhandler_dev_dsp::read_ready ()
{
  返回 base ()->_read_ready ();
}

布尔类型
fhandler_dev_dsp::open_setup (整数 flags)
{
  set_flags ((flags & ~O_TEXT) | O_BINARY);
  返回 fhandler_base::open_setup (flags);
}
