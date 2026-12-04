/* vstrlist.h: class vstrlist

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifdef __cplusplus

结构体 allocator_interface
{
  虚函数 空 * alloc (size_t) = 0;
  虚函数 空 free (空 *) = 0;
};


/* The allocated_type makes sure to use the free () method of the
   same allocator_interface than the alloc () method was used of.

   Stores the allocator_interface address before the real object,
   to hide it from (construction & destruction of) real object.  */
类 allocated_type
{
  联合体 allocator_store
  {
    allocator_interface * allocator_;
    字符 alignment_[8];

    联合体 pointer
    {
      空            * vptr;
      allocator_store * real;
    };
  };

公开:
  空 * 运算符 新建 (size_t class_size, allocator_interface & allocator)
  {
    allocator_store::pointer astore;
    astore.vptr = allocator.alloc (大小 (allocator_store) + class_size);
    astore.real->allocator_ = &allocator;
    ++ astore.real;
    返回 astore.vptr;
  }

  空 运算符 删除 (空 * p)
  {
    allocator_store::pointer astore;
    astore.vptr = p;
    -- astore.real;
    astore.real->allocator_->free (astore.vptr);
  }
};


/* Double linked list of char arrays, each being a string buffer,
   which's final buffer size and initial string content is defined
   by a NULL terminated variable argument list of STRING+LEN pairs,
   where each STRING (up to LEN) is concatenated for the initial
   string buffer content, and each LEN is added to the final size
   of the allocated string buffer.
   If LEN is -1, strlen(STRING) is used for LEN.

   Needs:
     An implementation of the allocator_interface.

   Provides:
     iterator:
       short name for the string_iterator
     string_iterator:
       provides readonly access via member methods:
	 string (): readonly string buffer
	 stringlength (): length (readonly) of initial string
     buffer_iterator:
       extends string_iterator
       provides writeable access via member methods:
	 buffer (): writeable string buffer
	 bufferlength (): length (readonly) of allocated buffer

   Usage sample:
     char * text = "snipe";
     vstrlist l;
     l.appendv (text, 4, text+3, 2, "", 2, NULL);
     buffer_iterator it (l.begin ());
     strcpy (it->buffer () + it->stringlength (), "ts");
     printf ("Sample result is: '%s'", it->string ());
   Sample result is: 'snippets' */
类 vstrlist
{
公开:
  类 member
    : 公开 allocated_type
  {
    友元 类 vstrlist;
    友元 类 string_iterator;

    member * prev_;
    member * next_;
    size_t   bufferlength_;
    size_t   stringlength_;
    字符     buffer_[1]; /* we always have space for the trailing zero */

    /* no copy, just swap */
    member (member 常量 &);
    member & 运算符 = (member 常量 &);

    /* anchor */
    空 * 运算符 新建 (size_t class_size, allocator_interface & allocator)
    {
      返回 allocated_type::运算符 新建 (class_size, allocator);
    }

    /* anchor */
    member ()
      : allocated_type ()
      , prev_ (这个)
      , next_ (这个)
      , bufferlength_ (0)
      , stringlength_ (0)
      , buffer_ ()
    {}

    /* entry: determine memory size from args */
    空 * 运算符 新建 (size_t class_size, allocator_interface & allocator,
			 字符 常量 * part0, va_list parts)
    {
      字符 常量 * part = part0;
      va_list partsdup;
      va_copy (partsdup, parts);
      当 (part)
	{
	  整数 partlen = va_arg (partsdup, 整数);
	  如果 (partlen < 0)
	    partlen = strlen (part);
	  class_size += partlen;
	  part = va_arg (partsdup, 字符 常量 *);
	}
      va_end (partsdup);

      返回 allocated_type::运算符 新建 (class_size, allocator);
    }

    /* entry: instantly insert into list */
    member (member * before, 字符 常量 * part0, va_list parts)
      : allocated_type ()
      , prev_ (NULL)
      , next_ (NULL)
      , bufferlength_ (0)
      , stringlength_ ()
      , buffer_ ()
    {
      prev_ = before->prev_;
      next_ = before;

      prev_->next_ = 这个;
      next_->prev_ = 这个;

      字符 * dest = buffer_;
      字符 常量 * part = part0;
      va_list partsdup;
      va_copy (partsdup, parts);
      当 (part)
	{
	  整数 partlen = va_arg (partsdup, 整数);
	  如果 (partlen < 0)
	    {
	      字符 * old = dest;
	      dest = stpcpy (old, part);
	      partlen = dest - old;
	    }
	  否则
	    dest = stpncpy (dest, part, partlen);
	  bufferlength_ += partlen;
	  part = va_arg (partsdup, 常量 字符 *);
	}
      va_end (partsdup);
      *dest = (字符)0;
      stringlength_ = dest - buffer_;
      如果 (bufferlength_ > stringlength_)
	memset (++dest, 0, bufferlength_ - stringlength_);
    }

    /* remove entry from list */
    ~member ()
    {
      member * next = next_;
      member * prev = prev_;
      如果 (next)
	next->prev_ = prev;
      如果 (prev)
	prev->next_ = next;
      prev_ = NULL;
      next_ = NULL;
    }

  公开:
    member 常量 * next () 常量 { 返回 next_; }
    member       * next ()       { 返回 next_; }
    member 常量 * prev () 常量 { 返回 next_; }
    member       * prev ()       { 返回 next_; }

    /* readonly access */
    字符 常量 * string () 常量 { 返回 buffer_; }
    size_t stringlength () 常量 { 返回 stringlength_; }

    /* writeable access */
    字符       * buffer ()       { 返回 buffer_; }
    size_t bufferlength ()       { 返回 bufferlength_; }
  };

  /* readonly access */
  类 string_iterator
  {
    友元 类 vstrlist;
    友元 类 buffer_iterator;

    member * current_;

    string_iterator ();

    string_iterator (member * current)
      : current_ (current)
    {}

  公开:
    string_iterator (string_iterator 常量 & rhs)
      : current_ (rhs.current_)
    {}

    string_iterator & 运算符 = (string_iterator 常量 & rhs)
    {
      current_ = rhs.current_;
      返回 *这个;
    }

    string_iterator & 运算符 ++ ()
    {
      current_ = current_->next ();
      返回 *这个;
    }

    string_iterator 运算符 ++ (整数)
    {
      string_iterator ret (*这个);
      current_ = current_->next ();
      返回 ret;
    }

    string_iterator & 运算符 -- ()
    {
      current_ = current_->prev ();
      返回 *这个;
    }

    string_iterator 运算符 -- (整数)
    {
      string_iterator ret (*这个);
      current_ = current_->prev ();
      返回 ret;
    }

    布尔类型 运算符 == (string_iterator 常量 & rhs) 常量
    {
      返回 current_ == rhs.current_;
    }

    布尔类型 运算符 != (string_iterator 常量 & rhs) 常量
    {
      返回 current_ != rhs.current_;
    }

    /* readonly member access */
    member 常量 & 运算符 *  () 常量 { 返回 *current_; }
    member 常量 * 运算符 -> () 常量 { 返回  current_; }

    空 remove ()
    {
      member * old = current_;
      ++ *这个;
      删除 old;
    }
  };

  /* writeable access */
  类 buffer_iterator
    : 公开 string_iterator
  {
  公开:
    显式 /* can be used with vstrlist.begin () */
    buffer_iterator (string_iterator 常量 & begin)
      : string_iterator (begin)
    {}

    buffer_iterator (buffer_iterator 常量 & rhs)
      : string_iterator (rhs)
    {}

    buffer_iterator & 运算符 = (buffer_iterator 常量 & rhs)
    {
      string_iterator::运算符 = (rhs);
      返回 *这个;
    }

    /* writeable member access */
    member & 运算符 *  () 常量 { 返回 *current_; }
    member * 运算符 -> () 常量 { 返回  current_; }
  };

私有:
  allocator_interface & allocator_;
  member              * anchor_;

  /* not without an allocator */
  vstrlist ();

  /* no copy, just swap () */
  vstrlist (vstrlist 常量 &);
  vstrlist & 运算符 = (vstrlist 常量 &);

公开:
  /* iterator is the string_iterator */
  类型定义 类 string_iterator iterator;

  iterator  begin () { 返回 iterator (anchor_->next ()); }
  iterator  end   () { 返回 iterator (anchor_         ); }
  iterator rbegin () { 返回 iterator (anchor_->prev ()); }
  iterator rend   () { 返回 iterator (anchor_         ); }

  vstrlist (allocator_interface & a)
    : allocator_ (a)
    , anchor_ (NULL) /* exception safety */
  {
    anchor_ = 新建 (allocator_) member ();
  }

  ~vstrlist ()
  {
    如果 (anchor_ != NULL)
      {
	循环 (iterator it = begin (); it != end (); it.remove ());
	删除 anchor_;
      }
  }

  空 swap (vstrlist & that)
  {
    allocator_interface & a = allocator_;
    member              * m = anchor_;
    allocator_ = that.allocator_;
    anchor_    = that.anchor_;
    that.allocator_ = a;
    that.anchor_    = m;
  }

  string_iterator appendv (字符 常量 * part0, va_list parts)
  {
    member * ret = 新建 (allocator_, part0, parts)
		       member (anchor_, part0, parts);
    返回 string_iterator (ret);
  }

  string_iterator appendv (字符 常量 * part0, ...)
  {
    va_list parts;
    va_start (parts, part0);
    string_iterator ret = appendv (part0, parts);
    va_end (parts);
    返回 ret;
  }
};

#endif /* __cplusplus */
