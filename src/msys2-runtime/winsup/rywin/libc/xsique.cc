/* xsique.cc.  XSI insque and remque functions.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stddef.h>
#include <search.h>

外部 "C" 空
insque (空 *velement, 空 *vpred)
{
  如果 (!velement)
    返回;

  结构体 qelem *element = (结构体 qelem *) velement;
  结构体 qelem *pred = (结构体 qelem *) vpred;
  结构体 qelem *succ;

  如果 (pred)
    {
      如果 ((succ = element->q_forw = pred->q_forw))
	succ->q_back = element;
      pred->q_forw = element;
    }
  否则
    element->q_forw = NULL;
  element->q_back = pred;
}

外部 "C" 空
remque (空 *velement)
{
  如果 (!velement)
    返回;

  结构体 qelem *pred = ((结构体 qelem *) velement)->q_back;
  结构体 qelem *succ = ((结构体 qelem *) velement)->q_forw;

  如果 (succ)
    succ->q_back = pred;
  如果 (pred)
    pred->q_forw = succ;
}

