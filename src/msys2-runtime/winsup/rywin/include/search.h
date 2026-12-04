/*-
 * Written by J.T. Conklin <jtc@netbsd.org>
 * Public domain.
 *
 *	$NetBSD: search.h,v 1.12 1999/02/22 10:34:28 christos Exp $
 * $FreeBSD: src/include/search.h,v 1.10 2002/10/16 14:29:23 robert Exp $
 */

#ifndef _SEARCH_H_
#define _SEARCH_H_

#include <sys/cdefs.h>
#include <sys/types.h>

类型定义	结构体 entry
{
  字符 *key;
  空 *data;
} ENTRY;

类型定义	枚举
{
  FIND, ENTER
} ACTION;

类型定义	枚举
{
  preorder,
  postorder,
  endorder,
  leaf
} VISIT;

#ifdef _SEARCH_PRIVATE
类型定义	结构体 node
{
  字符 *key;
  结构体 node *llink, *rlink;
} node_t;
#endif

类型定义 空 posix_tnode;

结构体 hsearch_data
{
  结构体 internal_head *htable;
  size_t htablesize;
};

结构体 qelem
{
  结构体 qelem *q_forw;
  结构体 qelem *q_back;
};

__BEGIN_DECLS
整数  hcreate (size_t);
空  hdestroy (空);
ENTRY *hsearch (ENTRY, ACTION);
整数 hcreate_r (size_t, 结构体 hsearch_data *);
空 hdestroy_r (结构体 hsearch_data *);
整数 hsearch_r (ENTRY, ACTION, ENTRY **, 结构体 hsearch_data *);
空 *tdelete (常量 空 * __restrict, posix_tnode ** __restrict,
	       整数 (*) (常量 空 *, 常量 空 *));
空 tdestroy (空 *, 空 (*)(空 *));
posix_tnode *tfind (常量 空 *, posix_tnode *常量 *,
	     整数 (*) (常量 空 *, 常量 空 *));
posix_tnode *tsearch (常量 空 *, posix_tnode **, 整数 (*) (常量 空 *, 常量 空 *));
空  twalk (常量 posix_tnode *, 空 (*) (常量 posix_tnode *, VISIT, 整数));
空 *lfind (常量 空 *, 常量 空 *, size_t *, size_t,
	     整数 (*) (常量 空 *, 常量 空 *));
空 *lsearch (常量 空 *, 空 *, size_t *, size_t,
	       整数 (*) (常量 空 *, 常量 空 *));
空 insque (空 *, 空 *);
空 remque (空 *);
__END_DECLS

#endif /* !_SEARCH_H_ */
