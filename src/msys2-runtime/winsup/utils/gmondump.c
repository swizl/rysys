/*
    gmondump.c
    Displays summary info about given profile data file(s).

    Written by Mark Geisert <mark@maxrnd.com>.

    This file is part of Cygwin.

    This software is a copyrighted work licensed under the terms of the
    Cygwin license.  Please consult the file "CYGWIN_LICENSE" for details.
*/

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "rywin/version.h"

类型定义 无符号 短整型 ushort;
类型定义 uint16_t u_int16_t; // Non-standard sized type needed by ancient gmon.h
#include "gmon.h"

FILE       *ofile;
常量 字符 *pgm = "gmondump";
整数         verbose = 0;

空 属性 ((不返回))
用法 (FILE *where)
{
  fprintf (where, "\
Usage: %s [OPTIONS] FILENAME...\n\
\n\
Display formatted contents of profile data file(s).\n\
Such files usually have names starting with \"gmon.out\".\n\
OPTIONS are:\n\
\n\
  -h, --help             Display usage information and exit\n\
  -v, --verbose          Display more file details (toggle: default false)\n\
  -V, --version          Display version information and exit\n\
\n", pgm);

  exit (where == stderr ? 1 : 0 );
}

空 属性 ((不返回))
简短用法 (FILE *where)
{
  fprintf (where, "Usage: %s [OPTIONS] FILENAME...\n", pgm);

  exit (where == stderr ? 1 : 0 );
}

空
记录 (常量 字符 *fmt, ...)
{
  va_list args;
  字符    buf[BUFSIZ];

  va_start (args, fmt);
  vsprintf (buf, fmt, args);
  va_end (args);

  fputs (buf, ofile);
  fflush (ofile);
}

空
警告 (整数 geterrno, 常量 字符 *fmt, ...)
{
  va_list args;
  字符    buf[BUFSIZ];

  va_start (args, fmt);
  sprintf (buf, "%s: ", pgm);
  vsprintf (strchr (buf, '\0'), fmt, args);
  va_end (args);
  如果 (geterrno)
    perror (buf);
  否则
    {
      fputs (buf, ofile);
      fputs ("\n", ofile);
      fflush (ofile);
    }
}

空 属性 ((noreturn))
error (整数 geterrno, 常量 字符 *fmt, ...)
{
  va_list args;
  字符    buf[BUFSIZ];

  va_start (args, fmt);
  vsprintf (buf, fmt, args);
  va_end (args);
  警告 (geterrno, "%s", buf);

  exit (1);
}

空
转储文件 (字符 *filename)
{
  整数        addrincr;
  ushort    *bucket = NULL;
  整数        fd;
  结构体 gmonhdr hdr;
  整数        hitbuckets;
  整数        hitcount;
  整数        numbuckets;
  整数        numrawarcs;
  结构体 rawarc *rawarc = NULL;
  整数        res;
  结构体 stat stat;

  fd = open (filename, O_RDONLY | O_BINARY);
  如果 (fd < 0)
    {
      记录 ("file%s %s couldn't be opened; continuing\n",
            strchr (filename, '*') ? "s" : "", filename);
      返回;
    }

  /* Read and sanity-check what should be a gmon header. */
  res = fstat (fd, &stat);
  如果 (res < 0)
    跳转 notgmon;
  如果 (S_IFREG != (stat.st_mode & S_IFMT))
    跳转 notgmon;
  res = read (fd, &hdr, 大小 (hdr));
  如果 (res != 大小 (hdr))
    跳转 notgmon;
  如果 (hdr.lpc >= hdr.hpc)
    跳转 notgmon;
  numbuckets = (hdr.ncnt - 大小 (hdr)) / 大小 (短整型);
  addrincr = (hdr.hpc - hdr.lpc) / numbuckets;
  numrawarcs = 0;
  如果 (stat.st_size != hdr.ncnt)
    {
      numrawarcs = stat.st_size - hdr.ncnt;
      如果 (numrawarcs != (整数) 大小 (结构体 rawarc) *
                        (numrawarcs / (整数) 大小 (结构体 rawarc)))
        跳转 notgmon;
      numrawarcs /= (整数) 大小 (结构体 rawarc);
    }

  /* Looks good, so read and display the profiling info. */
  bucket = (ushort *) calloc (numbuckets, 大小 (ushort));
  res = read (fd, bucket, hdr.ncnt - 大小 (hdr));
  如果 (res != hdr.ncnt - (整数) 大小 (hdr))
    跳转 notgmon;
  hitcount = hitbuckets = 0;
  循环 (res = 0; res < numbuckets; ++bucket, ++res)
    如果 (*bucket)
      {
        ++hitbuckets;
        hitcount += *bucket;
      }
  bucket -= numbuckets;

  记录 ("file %s, gmon version 0x%x, sample rate %d\n",
        filename, hdr.version, hdr.profrate);
  记录 ("  address range %p..%p, address increment %d/bucket\n",
        hdr.lpc, hdr.hpc, addrincr);
  记录 ("  numbuckets %d, hitbuckets %d, hitcount %d, numrawarcs %d\n",
        numbuckets, hitbuckets, hitcount, numrawarcs);

  /* If verbose is set, display contents of buckets and rawarcs arrays. */
  如果 (verbose)
    {
      如果 (hitbuckets)
        记录 ("  bucket data follows...\n");
      否则
        记录 ("  no bucket data present\n");
      字符 *addr = (字符 *) hdr.lpc;
      循环 (res = 0; res < numbuckets; ++bucket, ++res, addr += addrincr)
        如果 (*bucket)
          记录 ("    address %p, hitcount %d\n", addr, *bucket);
      bucket -= numbuckets;

      如果 (numrawarcs)
        {
          rawarc = (结构体 rawarc *) calloc (numrawarcs,
                                             大小 (结构体 rawarc));
          res = read (fd, rawarc, numrawarcs * (整数) 大小 (结构体 rawarc));
          如果 (res != numrawarcs * (整数) 大小 (结构体 rawarc))
            error (0, "unable to read rawarc data");
          记录 ("  rawarc data follows...\n");
          循环 (res = 0; res < numrawarcs; ++rawarc, ++res)
            记录 ("    from %p, self %p, count %d\n",
                  rawarc->raw_frompc, rawarc->raw_selfpc, rawarc->raw_count);
          rawarc -= numrawarcs;
        }
      否则
        记录 ("  no rawarc data present\n");
    }

  如果 (0)
    {
notgmon:
      记录 ("file %s isn't a profile data file; continuing\n", filename);
    }
  如果 (rawarc)
    free (rawarc);
  如果 (bucket)
    free (bucket);
  close (fd);
}

结构体 option longopts[] = {
  {"help",    no_argument, NULL, 'h'},
  {"verbose", no_argument, NULL, 'v'},
  {"version", no_argument, NULL, 'V'},
  {NULL,      0,           NULL, 0  }
};

常量 字符 *常量 opts = "+hvV";

空 属性 ((不返回))
打印版本 ()
{
  字符 *year_of_build = strrchr (__DATE__, ' ') + 1;
  printf ("gmondump (cygwin) %d.%d.%d\n"
          "Profiler data file viewer\n"
          "Copyright (C) %s%s Cygwin Authors\n"
          "This is free software; see the source for copying conditions.  "
          "There is NO\nwarranty; not even for MERCHANTABILITY or FITNESS "
          "FOR A PARTICULAR PURPOSE.\n",
          CYGWIN_VERSION_DLL_MAJOR / 1000,
          CYGWIN_VERSION_DLL_MAJOR % 1000,
          CYGWIN_VERSION_DLL_MINOR,
          strncmp (year_of_build, "2021", 4) ? "2021 - " : "",
          year_of_build);
  exit (0);
}

整数
main(整数 argc, 字符 **argv)
{
  ofile = stdout;
  整数 opt;

  当 ((opt = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (opt)
      {
      情况 'h':
        /* Print help and exit. */
        用法 (ofile);

      情况 'v':
        verbose ^= 1;
        中断;

      情况 'V':
        /* Print version and exit. */
        打印版本 ();

      默认:
        ;
      }

  如果 (optind >= argc)
    /* Print one-line help and exit. */
    简短用法 (ofile);

  循环 (整数 i = optind; i < argc; i++)
    {
      转储文件 (argv[i]);
      如果 ((i + 1) < argc)
        记录 ("\n");
    }

  返回 0;
}
