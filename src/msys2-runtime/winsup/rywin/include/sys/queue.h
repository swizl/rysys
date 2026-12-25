/* sys/queue.h -- BSD 链表/队列宏

   本文件属于日月运行时移植层（原 Cygwin 版权，Cygwin license，见 CYGWIN_LICENSE）。

   newlib 提供 <sys/queue.h>；musl 后端没有对应的头，这里按 BSD 语义补一份
   实现，覆盖 winsup 用到的 LIST / SLIST / TAILQ 宏。宏语义与 BSD 4.4 一致。 */

#ifndef __RYWIN_SYS_QUEUE_H__
#define __RYWIN_SYS_QUEUE_H__

/* ------------------------------------------------------------------------- */
/* SLIST：单向链表                                                            */
/* ------------------------------------------------------------------------- */

#define SLIST_HEAD(name, type)                                          \
  结构体 name {                                                         \
    struct type *slh_first;                                             \
  }

#define SLIST_HEAD_INITIALIZER(head) { NULL }

#define SLIST_ENTRY(type)                                               \
  结构体 {                                                              \
    struct type *sle_next;                                              \
  }

#define SLIST_INIT(head) do {                                           \
    (head)->slh_first = NULL;                                           \
  } while (0)

#define SLIST_FIRST(head)             ((head)->slh_first)
#define SLIST_EMPTY(head)             (SLIST_FIRST(head) == NULL)
#define SLIST_NEXT(elm, field)        ((elm)->field.sle_next)

#define SLIST_INSERT_HEAD(head, elm, field) do {                        \
    SLIST_NEXT((elm), field) = SLIST_FIRST(head);                       \
    SLIST_FIRST(head) = (elm);                                          \
  } while (0)

#define SLIST_INSERT_AFTER(slistelm, elm, field) do {                   \
    SLIST_NEXT((elm), field) = SLIST_NEXT((slistelm), field);           \
    SLIST_NEXT((slistelm), field) = (elm);                              \
  } while (0)

#define SLIST_REMOVE_HEAD(head, field) do {                             \
    SLIST_FIRST(head) = SLIST_NEXT(SLIST_FIRST(head), field);           \
  } while (0)

#define SLIST_REMOVE_AFTER(elm, field) do {                             \
    SLIST_NEXT((elm), field) =                                          \
      SLIST_NEXT(SLIST_NEXT((elm), field), field);                      \
  } while (0)

#define SLIST_REMOVE(head, elm, type, field) do {                       \
    if (SLIST_FIRST(head) == (elm)) {                                   \
      SLIST_REMOVE_HEAD((head), field);                                 \
    } else {                                                            \
      结构体 type *curelm = SLIST_FIRST(head);                          \
      while (SLIST_NEXT(curelm, field) != (elm)) {                      \
        curelm = SLIST_NEXT(curelm, field);                             \
      }                                                                 \
      SLIST_REMOVE_AFTER(curelm, field);                                \
    }                                                                   \
  } while (0)

#define SLIST_FOREACH(var, head, field)                                 \
  for ((var) = SLIST_FIRST(head); (var);                                \
       (var) = SLIST_NEXT((var), field))

#define SLIST_FOREACH_SAFE(var, head, field, tvar)                      \
  for ((var) = SLIST_FIRST(head);                                       \
       (var) && ((tvar) = SLIST_NEXT((var), field), 1);                 \
       (var) = (tvar))

/* ------------------------------------------------------------------------- */
/* LIST：带反向指针的双向链表                                                 */
/* ------------------------------------------------------------------------- */

#define LIST_HEAD(name, type)                                           \
  结构体 name {                                                         \
    struct type *lh_first;                                              \
  }

#define LIST_HEAD_INITIALIZER(head) { NULL }

#define LIST_ENTRY(type)                                                \
  结构体 {                                                              \
    struct type *le_next;                                               \
    struct type **le_prev;                                              \
  }

#define LIST_INIT(head) do {                                            \
    (head)->lh_first = NULL;                                            \
  } while (0)

#define LIST_FIRST(head)              ((head)->lh_first)
#define LIST_EMPTY(head)              (LIST_FIRST(head) == NULL)
#define LIST_NEXT(elm, field)         ((elm)->field.le_next)

#define LIST_INSERT_HEAD(head, elm, field) do {                         \
    if (((elm)->field.le_next = (head)->lh_first) != NULL) {            \
      (head)->lh_first->field.le_prev = &(elm)->field.le_next;          \
    }                                                                   \
    (head)->lh_first = (elm);                                           \
    (elm)->field.le_prev = &(head)->lh_first;                           \
  } while (0)

#define LIST_INSERT_AFTER(listelm, elm, field) do {                     \
    if (((elm)->field.le_next = (listelm)->field.le_next) != NULL) {    \
      (listelm)->field.le_next->field.le_prev = &(elm)->field.le_next;  \
    }                                                                   \
    (listelm)->field.le_next = (elm);                                   \
    (elm)->field.le_prev = &(listelm)->field.le_next;                   \
  } while (0)

#define LIST_REMOVE(elm, field) do {                                    \
    if ((elm)->field.le_next != NULL) {                                 \
      (elm)->field.le_next->field.le_prev = (elm)->field.le_prev;       \
    }                                                                   \
    *(elm)->field.le_prev = (elm)->field.le_next;                       \
  } while (0)

#define LIST_FOREACH(var, head, field)                                  \
  for ((var) = LIST_FIRST(head); (var);                                 \
       (var) = LIST_NEXT((var), field))

#define LIST_FOREACH_SAFE(var, head, field, tvar)                       \
  for ((var) = LIST_FIRST(head);                                        \
       (var) && ((tvar) = LIST_NEXT((var), field), 1);                  \
       (var) = (tvar))

/* ------------------------------------------------------------------------- */
/* TAILQ：带尾指针的双向队列                                                  */
/* ------------------------------------------------------------------------- */

#define TAILQ_HEAD(name, type)                                          \
  结构体 name {                                                         \
    struct type *tqh_first;                                             \
    struct type **tqh_last;                                             \
  }

#define TAILQ_HEAD_INITIALIZER(head) { NULL, &(head).tqh_first }

#define TAILQ_ENTRY(type)                                               \
  结构体 {                                                              \
    struct type *tqe_next;                                              \
    struct type **tqe_prev;                                             \
  }

#define TAILQ_INIT(head) do {                                           \
    (head)->tqh_first = NULL;                                           \
    (head)->tqh_last = &(head)->tqh_first;                              \
  } while (0)

#define TAILQ_FIRST(head)             ((head)->tqh_first)
#define TAILQ_EMPTY(head)             (TAILQ_FIRST(head) == NULL)
#define TAILQ_NEXT(elm, field)        ((elm)->field.tqe_next)

#define TAILQ_INSERT_TAIL(head, elm, field) do {                        \
    (elm)->field.tqe_next = NULL;                                       \
    (elm)->field.tqe_prev = (head)->tqh_last;                           \
    *(head)->tqh_last = (elm);                                          \
    (head)->tqh_last = &(elm)->field.tqe_next;                          \
  } while (0)

#define TAILQ_INSERT_HEAD(head, elm, field) do {                        \
    if (((elm)->field.tqe_next = (head)->tqh_first) != NULL) {          \
      (head)->tqh_first->field.tqe_prev = &(elm)->field.tqe_next;       \
    } else {                                                            \
      (head)->tqh_last = &(elm)->field.tqe_next;                        \
    }                                                                   \
    (head)->tqh_first = (elm);                                          \
    (elm)->field.tqe_prev = &(head)->tqh_first;                         \
  } while (0)

#define TAILQ_INSERT_AFTER(head, listelm, elm, field) do {              \
    if (((elm)->field.tqe_next = (listelm)->field.tqe_next) != NULL) {  \
      (elm)->field.tqe_next->field.tqe_prev = &(elm)->field.tqe_next;   \
    } else {                                                            \
      (head)->tqh_last = &(elm)->field.tqe_next;                        \
    }                                                                   \
    (listelm)->field.tqe_next = (elm);                                  \
    (elm)->field.tqe_prev = &(listelm)->field.tqe_next;                 \
  } while (0)

#define TAILQ_REMOVE(head, elm, field) do {                             \
    if (((elm)->field.tqe_next) != NULL) {                              \
      (elm)->field.tqe_next->field.tqe_prev = (elm)->field.tqe_prev;    \
    } else {                                                            \
      (head)->tqh_last = (elm)->field.tqe_prev;                         \
    }                                                                   \
    *(elm)->field.tqe_prev = (elm)->field.tqe_next;                     \
  } while (0)

#define TAILQ_FOREACH(var, head, field)                                 \
  for ((var) = TAILQ_FIRST(head); (var);                                \
       (var) = TAILQ_NEXT((var), field))

#define TAILQ_FOREACH_SAFE(var, head, field, tvar)                      \
  for ((var) = TAILQ_FIRST(head);                                       \
       (var) && ((tvar) = TAILQ_NEXT((var), field), 1);                 \
       (var) = (tvar))

#endif /* __RYWIN_SYS_QUEUE_H__ */
