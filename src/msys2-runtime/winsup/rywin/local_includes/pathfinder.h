/* pathfinder.h: find one of multiple file names in path list

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "vstrlist.h"

#ifdef __cplusplus

/* Search a list of directory names for first occurrence of a file,
   which's file name matches one out of a list of file names.  */
类 pathfinder
{
公开:
  类型定义 vstrlist searchdirlist;
  类型定义 vstrlist basenamelist;

私有:
  pathfinder ();
  pathfinder (pathfinder 常量 &);
  pathfinder & 运算符 = (pathfinder 常量 &);

  basenamelist basenames_;
  size_t       basenames_maxlen_;

  /* Add to searchdirs_ with extra buffer for any basename we may search for.
     This is an optimization for the loops in check_path_access method. */
  searchdirlist searchdirs_;

公开:
  ~pathfinder () {}

  /* We need the basenames to search for first, to allow for optimized
     memory allocation of each searchpath + longest basename combination.
     The incoming list of basenames is emptied (ownership take over). */
  pathfinder (allocator_interface & a, basenamelist & basenames)
    : basenames_ (a)
    , basenames_maxlen_ ()
    , searchdirs_(a)
  {
    basenames_.swap(basenames);

    循环 (basenamelist::buffer_iterator basename (basenames_.begin ());
	 basename != basenames_.end ();
	 ++ basename)
      {
	如果 (basenames_maxlen_ < basename->bufferlength ())
	  basenames_maxlen_ = basename->bufferlength ();
      }
  }

  空 add_searchdir (常量 字符 *dir, 整数 dirlen)
  {
      如果 (dirlen < 0)
	dirlen = strlen (dir);

      如果 (!dirlen)
	返回;

      searchdirs_.appendv (dir, dirlen, "/", 1 + basenames_maxlen_, NULL);
  }

  空 add_searchpath (常量 字符 *path)
  {
    当 (path && *path)
      {
	常量 字符 *next = strchr (path, ':');
	add_searchdir (path, next ? next - path : -1);
	path = next ? next + 1 : next;
      }
  }

  空 add_envsearchpath (常量 字符 *envpath)
    {
      add_searchpath (getenv (envpath));
    }


  /* pathfinder::criterion_interface
     Overload this test method when you need separate dir and basename.  */
  结构体 criterion_interface
  {
    虚函数 字符 常量 * name () 常量 { 返回 NULL; }

    虚函数 布尔类型 test (searchdirlist::iterator dir,
		       basenamelist::iterator name) 常量 = 0;
  };


  /* pathfinder::simple_criterion_interface
     Overload this test method when you need a single filename.  */
  类 simple_criterion_interface
    : 公开 criterion_interface
  {
    虚函数 布尔类型 test (searchdirlist::iterator dir,
		       basenamelist::iterator name) 常量
    {
      /* Complete the filename path to search for within dir,
	 We have allocated enough memory above.  */
      searchdirlist::buffer_iterator dirbuf (dir);
      memcpy (dirbuf->buffer () + dirbuf->stringlength (),
	      name->string (), name->stringlength () + 1);
      布尔类型 ret = testfile (dirbuf->string ());
      /* reset original dir */
      dirbuf->buffer ()[dirbuf->stringlength ()] = '\0';
      返回 ret;
    }

  公开:
    虚函数 布尔类型 testfile (常量 字符 * filename) 常量 = 0;
  };


  /* pathfinder::path_conv_criterion_interface
     Overload this test method when you need a path_conv. */
  类 path_conv_criterion_interface
    : 公开 simple_criterion_interface
  {
    path_conv mypc_;
    path_conv & pc_;
    无符号 opt_;

    /* simple_criterion_interface */
    虚函数 布尔类型 testfile (常量 字符 * filename) 常量
    {
      pc_.check (filename, opt_);
      返回 testpc (pc_);
    }

  公开:
    path_conv_criterion_interface (无符号 opt = PC_SYM_FOLLOW)
      : mypc_ ()
      , pc_ (mypc_)
      , opt_ (opt)
    {}

    path_conv_criterion_interface (path_conv & ret, 无符号 opt = PC_SYM_FOLLOW)
      : mypc_ ()
      , pc_ (ret)
      , opt_ (opt)
    {}

    虚函数 布尔类型 testpc (path_conv & pc) 常量 = 0;
  };


  /* pathfinder::exists_and_not_dir
     Test if path_conv argument does exist and is not a directory. */
  结构体 exists_and_not_dir
    : 公开 path_conv_criterion_interface
  {
    虚函数 字符 常量 * name () 常量 { 返回 "exists and not dir"; }

    exists_and_not_dir (path_conv & pc, 无符号 opt = PC_SYM_FOLLOW)
      : path_conv_criterion_interface (pc, opt)
    {}

    /* path_conv_criterion_interface */
    虚函数 布尔类型 testpc (path_conv & pc) 常量
    {
      如果 (pc.exists () && !pc.isdir ())
	返回 真;

      pc.error = ENOENT;
      返回 假;
    }
  };


  /* Find the single dir + basename that matches criterion.

     Calls criterion.test method for each registered dir + basename
     until returning true:
       Returns true with found_dir + found_basename set.
     If criterion.test method never returns true:
       Returns false, not modifying found_dir nor found_basename.  */
  布尔类型 find (criterion_interface 常量 & criterion,
	     searchdirlist::member 常量 ** found_dir = NULL,
	     basenamelist::member 常量 ** found_basename = NULL)
  {
    字符 常量 * critname = criterion.name ();
    循环 (searchdirlist::iterator dir(searchdirs_.begin ());
	 dir != searchdirs_.end ();
	 ++dir)
      循环 (basenamelist::iterator name = basenames_.begin ();
	   name != basenames_.end ();
	   ++name)
	如果 (criterion.test (dir, name))
	  {
	    debug_printf ("(%s), take %s%s", critname,
			  dir->string(), name->string ());
	    如果 (found_dir)
	      *found_dir = dir.运算符 -> ();
	    如果 (found_basename)
	      *found_basename = name.运算符 -> ();
	    返回 真;
	  }
	否则
	  debug_printf ("not (%s), skip %s%s", critname,
			dir->string(), name->string ());
    返回 假;
  }
};

#endif /* __cplusplus */
