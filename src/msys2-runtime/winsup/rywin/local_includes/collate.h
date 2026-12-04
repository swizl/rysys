/* collate.h: Internal BSD libc header, used in glob and regcomp, for instance.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */


#ifdef __cplusplus
外部 "C" {
#endif

外部 常量 整数 __collate_load_error;

外部 整数 __wcollate_range_cmp (wint_t, wint_t);
外部 整数 __wscollate_range_cmp (wint_t *, wint_t *, size_t, size_t);

整数 is_unicode_equiv (wint_t, wint_t);

整数 is_unicode_coll_elem (常量 wint_t *);

size_t next_unicode_char (wint_t *);

#ifdef __cplusplus
};
#endif
