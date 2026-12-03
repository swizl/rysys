/*
 *  alpm_list.c
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2002-2006 by Judd Vinet <jvinet@zeroflux.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdlib.h>
#include <string.h>

/* Note: alpm_list.{c,h} are intended to be standalone files. Do not include
 * any other libalpm headers.
 */

/* libalpm */
#include "alpm_list.h"

/* check exported library symbols with: nm -C -D <lib> */
#define SYMEXPORT __attribute__((visibility("default")))

/* Allocation */

空 SYMEXPORT alpm_list_free(alpm_list_t *list)
{
	alpm_list_t *it = list;

	当(it) {
		alpm_list_t *tmp = it->next;
		free(it);
		it = tmp;
	}
}

空 SYMEXPORT alpm_list_free_inner(alpm_list_t *list, alpm_list_fn_free fn)
{
	alpm_list_t *it = list;

	如果(fn) {
		当(it) {
			如果(it->data) {
				fn(it->data);
			}
			it = it->next;
		}
	}
}


/* Mutators */

alpm_list_t SYMEXPORT *alpm_list_add(alpm_list_t *list, 空 *data)
{
	alpm_list_append(&list, data);
	返回 list;
}

alpm_list_t SYMEXPORT *alpm_list_append(alpm_list_t **list, 空 *data)
{
	alpm_list_t *ptr;

	ptr = malloc(大小(alpm_list_t));
	如果(ptr == NULL) {
		返回 NULL;
	}

	ptr->data = data;
	ptr->next = NULL;

	/* Special case: the input list is empty */
	如果(*list == NULL) {
		*list = ptr;
		ptr->prev = ptr;
	} 否则 {
		alpm_list_t *lp = alpm_list_last(*list);
		lp->next = ptr;
		ptr->prev = lp;
		(*list)->prev = ptr;
	}

	返回 ptr;
}

alpm_list_t SYMEXPORT *alpm_list_append_strdup(alpm_list_t **list, 常量 字符 *data)
{
	alpm_list_t *ret;
	字符 *dup;
	如果((dup = strdup(data)) && (ret = alpm_list_append(list, dup))) {
		返回 ret;
	} 否则 {
		free(dup);
		返回 NULL;
	}
}

alpm_list_t SYMEXPORT *alpm_list_add_sorted(alpm_list_t *list, 空 *data, alpm_list_fn_cmp fn)
{
	如果(!fn || !list) {
		返回 alpm_list_add(list, data);
	} 否则 {
		alpm_list_t *add = NULL, *prev = NULL, *next = list;

		add = malloc(大小(alpm_list_t));
		如果(add == NULL) {
			返回 list;
		}
		add->data = data;

		/* Find insertion point. */
		当(next) {
			如果(fn(add->data, next->data) <= 0) 中断;
			prev = next;
			next = next->next;
		}

		/* Insert the add node to the list */
		如果(prev == NULL) { /* special case: we insert add as the first element */
			add->prev = list->prev; /* list != NULL */
			add->next = list;
			list->prev = add;
			返回 add;
		} 否则 如果(next == NULL) { /* another special case: add last element */
			add->prev = prev;
			add->next = NULL;
			prev->next = add;
			list->prev = add;
			返回 list;
		} 否则 {
			add->prev = prev;
			add->next = next;
			next->prev = add;
			prev->next = add;
			返回 list;
		}
	}
}

alpm_list_t SYMEXPORT *alpm_list_join(alpm_list_t *first, alpm_list_t *second)
{
	alpm_list_t *tmp;

	如果(first == NULL) {
		返回 second;
	}
	如果(second == NULL) {
		返回 first;
	}
	/* tmp is the last element of the first list */
	tmp = first->prev;
	/* link the first list to the second */
	tmp->next = second;
	/* link the second list to the first */
	first->prev = second->prev;
	/* set the back reference to the tail */
	second->prev = tmp;

	返回 first;
}

alpm_list_t SYMEXPORT *alpm_list_mmerge(alpm_list_t *left, alpm_list_t *right,
		alpm_list_fn_cmp fn)
{
	alpm_list_t *newlist, *lp, *tail_ptr, *left_tail_ptr, *right_tail_ptr;

	如果(left == NULL) {
		返回 right;
	}
	如果(right == NULL) {
		返回 left;
	}

	/* Save tail node pointers for future use */
	left_tail_ptr = left->prev;
	right_tail_ptr = right->prev;

	如果(fn(left->data, right->data) <= 0) {
		newlist = left;
		left = left->next;
	}
	否则 {
		newlist = right;
		right = right->next;
	}
	newlist->prev = NULL;
	newlist->next = NULL;
	lp = newlist;

	当((left != NULL) && (right != NULL)) {
		如果(fn(left->data, right->data) <= 0) {
			lp->next = left;
			left->prev = lp;
			left = left->next;
		}
		否则 {
			lp->next = right;
			right->prev = lp;
			right = right->next;
		}
		lp = lp->next;
		lp->next = NULL;
	}
	如果(left != NULL) {
		lp->next = left;
		left->prev = lp;
		tail_ptr = left_tail_ptr;
	}
	否则 如果(right != NULL) {
		lp->next = right;
		right->prev = lp;
		tail_ptr = right_tail_ptr;
	}
	否则 {
		tail_ptr = lp;
	}

	newlist->prev = tail_ptr;

	返回 newlist;
}

alpm_list_t SYMEXPORT *alpm_list_msort(alpm_list_t *list, size_t n,
		alpm_list_fn_cmp fn)
{
	如果(n > 1) {
		size_t half = n / 2;
		size_t i = half - 1;
		alpm_list_t *left = list, *lastleft = list, *right;

		当(i--) {
			lastleft = lastleft->next;
		}
		right = lastleft->next;

		/* tidy new lists */
		lastleft->next = NULL;
		right->prev = left->prev;
		left->prev = lastleft;

		left = alpm_list_msort(left, half, fn);
		right = alpm_list_msort(right, n - half, fn);
		list = alpm_list_mmerge(left, right, fn);
	}
	返回 list;
}

alpm_list_t SYMEXPORT *alpm_list_remove_item(alpm_list_t *haystack,
		alpm_list_t *item)
{
	如果(haystack == NULL || item == NULL) {
		返回 haystack;
	}

	如果(item == haystack) {
		/* Special case: removing the head node which has a back reference to
		 * the tail node */
		haystack = item->next;
		如果(haystack) {
			haystack->prev = item->prev;
		}
		item->prev = NULL;
	} 否则 如果(item == haystack->prev) {
		/* Special case: removing the tail node, so we need to fix the back
		 * reference on the head node. We also know tail != head. */
		如果(item->prev) {
			/* i->next should always be null */
			item->prev->next = item->next;
			haystack->prev = item->prev;
			item->prev = NULL;
		}
	} 否则 {
		/* Normal case, non-head and non-tail node */
		如果(item->next) {
			item->next->prev = item->prev;
		}
		如果(item->prev) {
			item->prev->next = item->next;
		}
	}

	返回 haystack;
}

alpm_list_t SYMEXPORT *alpm_list_remove(alpm_list_t *haystack,
		常量 空 *needle, alpm_list_fn_cmp fn, 空 **data)
{
	alpm_list_t *i = haystack;

	如果(data) {
		*data = NULL;
	}

	如果(needle == NULL) {
		返回 haystack;
	}

	当(i) {
		如果(i->data == NULL) {
			i = i->next;
			继续;
		}
		如果(fn(i->data, needle) == 0) {
			haystack = alpm_list_remove_item(haystack, i);

			如果(data) {
				*data = i->data;
			}
			free(i);
			中断;
		} 否则 {
			i = i->next;
		}
	}

	返回 haystack;
}

alpm_list_t SYMEXPORT *alpm_list_remove_str(alpm_list_t *haystack,
		常量 字符 *needle, 字符 **data)
{
	返回 alpm_list_remove(haystack, (常量 空 *)needle,
			(alpm_list_fn_cmp)strcmp, (空 **)data);
}

alpm_list_t SYMEXPORT *alpm_list_remove_dupes(常量 alpm_list_t *list)
{
	常量 alpm_list_t *lp = list;
	alpm_list_t *newlist = NULL;
	当(lp) {
		如果(!alpm_list_find_ptr(newlist, lp->data)) {
			如果(alpm_list_append(&newlist, lp->data) == NULL) {
				alpm_list_free(newlist);
				返回 NULL;
			}
		}
		lp = lp->next;
	}
	返回 newlist;
}

alpm_list_t SYMEXPORT *alpm_list_strdup(常量 alpm_list_t *list)
{
	常量 alpm_list_t *lp = list;
	alpm_list_t *newlist = NULL;
	当(lp) {
		如果(alpm_list_append_strdup(&newlist, lp->data) == NULL) {
			FREELIST(newlist);
			返回 NULL;
		}
		lp = lp->next;
	}
	返回 newlist;
}

alpm_list_t SYMEXPORT *alpm_list_copy(常量 alpm_list_t *list)
{
	常量 alpm_list_t *lp = list;
	alpm_list_t *newlist = NULL;
	当(lp) {
		如果(alpm_list_append(&newlist, lp->data) == NULL) {
			alpm_list_free(newlist);
			返回 NULL;
		}
		lp = lp->next;
	}
	返回 newlist;
}

alpm_list_t SYMEXPORT *alpm_list_copy_data(常量 alpm_list_t *list,
		size_t size)
{
	常量 alpm_list_t *lp = list;
	alpm_list_t *newlist = NULL;
	当(lp) {
		空 *newdata = malloc(size);
		如果(newdata) {
			memcpy(newdata, lp->data, size);
			如果(alpm_list_append(&newlist, newdata) == NULL) {
				free(newdata);
				FREELIST(newlist);
				返回 NULL;
			}
			lp = lp->next;
		} 否则 {
			FREELIST(newlist);
			返回 NULL;
		}
	}
	返回 newlist;
}

alpm_list_t SYMEXPORT *alpm_list_reverse(alpm_list_t *list)
{
	常量 alpm_list_t *lp;
	alpm_list_t *newlist = NULL, *backup;

	如果(list == NULL) {
		返回 NULL;
	}

	lp = alpm_list_last(list);
	/* break our reverse circular list */
	backup = list->prev;
	list->prev = NULL;

	当(lp) {
		如果(alpm_list_append(&newlist, lp->data) == NULL) {
			alpm_list_free(newlist);
			list->prev = backup;
			返回 NULL;
		}
		lp = lp->prev;
	}
	list->prev = backup; /* restore tail pointer */
	返回 newlist;
}

/* Accessors */

alpm_list_t SYMEXPORT *alpm_list_nth(常量 alpm_list_t *list, size_t n)
{
	常量 alpm_list_t *i = list;
	当(n--) {
		i = i->next;
	}
	返回 (alpm_list_t *)i;
}

内联 alpm_list_t SYMEXPORT *alpm_list_next(常量 alpm_list_t *node)
{
	如果(node) {
		返回 node->next;
	} 否则 {
		返回 NULL;
	}
}

内联 alpm_list_t SYMEXPORT *alpm_list_previous(常量 alpm_list_t *list)
{
	如果(list && list->prev->next) {
		返回 list->prev;
	} 否则 {
		返回 NULL;
	}
}

alpm_list_t SYMEXPORT *alpm_list_last(常量 alpm_list_t *list)
{
	如果(list) {
		返回 list->prev;
	} 否则 {
		返回 NULL;
	}
}

/* Misc */

size_t SYMEXPORT alpm_list_count(常量 alpm_list_t *list)
{
	size_t i = 0;
	常量 alpm_list_t *lp = list;
	当(lp) {
		++i;
		lp = lp->next;
	}
	返回 i;
}

空 SYMEXPORT *alpm_list_find(常量 alpm_list_t *haystack, 常量 空 *needle,
		alpm_list_fn_cmp fn)
{
	常量 alpm_list_t *lp = haystack;
	当(lp) {
		如果(lp->data && fn(lp->data, needle) == 0) {
			返回 lp->data;
		}
		lp = lp->next;
	}
	返回 NULL;
}

/* trivial helper function for alpm_list_find_ptr */
静态 整数 ptr_cmp(常量 空 *p, 常量 空 *q)
{
	返回 (p != q);
}

空 SYMEXPORT *alpm_list_find_ptr(常量 alpm_list_t *haystack,
		常量 空 *needle)
{
	返回 alpm_list_find(haystack, needle, ptr_cmp);
}

字符 SYMEXPORT *alpm_list_find_str(常量 alpm_list_t *haystack,
		常量 字符 *needle)
{
	返回 (字符 *)alpm_list_find(haystack, (常量 空 *)needle,
			(alpm_list_fn_cmp)strcmp);
}

整数 SYMEXPORT alpm_list_cmp_unsorted(常量 alpm_list_t *left,
		常量 alpm_list_t *right, alpm_list_fn_cmp fn)
{
	常量 alpm_list_t *l = left;
	常量 alpm_list_t *r = right;
	整数 *matched;

	/* short circuiting length comparison */
	当(l && r) {
		l = l->next;
		r = r->next;
	}
	如果(l || r) {
		返回 0;
	}

	/* faster comparison for if the lists happen to be in the same order */
	当(left && fn(left->data, right->data) == 0) {
		left = left->next;
		right = right->next;
	}
	如果(!left) {
		返回 1;
	}

	matched = calloc(alpm_list_count(right), 大小(整数));
	如果(matched == NULL) {
		返回 -1;
	}

	循环(l = left; l; l = l->next) {
		整数 found = 0;
		整数 n = 0;

		循环(r = right; r; r = r->next, n++) {
			/* make sure we don't match the same value twice */
			如果(matched[n]) {
				继续;
			}
			如果(fn(l->data, r->data) == 0) {
				found = 1;
				matched[n] = 1;
				中断;
			}

		}

		如果(!found) {
			free(matched);
			返回 0;
		}
	}

	free(matched);
	返回 1;
}

空 SYMEXPORT alpm_list_diff_sorted(常量 alpm_list_t *left,
		常量 alpm_list_t *right, alpm_list_fn_cmp fn,
		alpm_list_t **onlyleft, alpm_list_t **onlyright)
{
	常量 alpm_list_t *l = left;
	常量 alpm_list_t *r = right;

	如果(!onlyleft && !onlyright) {
		返回;
	}

	当(l != NULL && r != NULL) {
		整数 cmp = fn(l->data, r->data);
		如果(cmp < 0) {
			如果(onlyleft) {
				*onlyleft = alpm_list_add(*onlyleft, l->data);
			}
			l = l->next;
		}
		否则 如果(cmp > 0) {
			如果(onlyright) {
				*onlyright = alpm_list_add(*onlyright, r->data);
			}
			r = r->next;
		} 否则 {
			l = l->next;
			r = r->next;
		}
	}
	当(l != NULL) {
		如果(onlyleft) {
			*onlyleft = alpm_list_add(*onlyleft, l->data);
		}
		l = l->next;
	}
	当(r != NULL) {
		如果(onlyright) {
			*onlyright = alpm_list_add(*onlyright, r->data);
		}
		r = r->next;
	}
}


alpm_list_t SYMEXPORT *alpm_list_diff(常量 alpm_list_t *lhs,
		常量 alpm_list_t *rhs, alpm_list_fn_cmp fn)
{
	alpm_list_t *left, *right;
	alpm_list_t *ret = NULL;

	left = alpm_list_copy(lhs);
	left = alpm_list_msort(left, alpm_list_count(left), fn);
	right = alpm_list_copy(rhs);
	right = alpm_list_msort(right, alpm_list_count(right), fn);

	alpm_list_diff_sorted(left, right, fn, &ret, NULL);

	alpm_list_free(left);
	alpm_list_free(right);
	返回 ret;
}

空 SYMEXPORT *alpm_list_to_array(常量 alpm_list_t *list, size_t n,
		size_t size)
{
	size_t i;
	常量 alpm_list_t *item;
	字符 *array;

	如果(n == 0) {
		返回 NULL;
	}

	array = malloc(n * size);
	如果(array == NULL) {
		返回 NULL;
	}
	循环(i = 0, item = list; i < n && item; i++, item = item->next) {
		memcpy(array + i * size, item->data, size);
	}
	返回 array;
}
