/*
 *  hook.c
 *
 *  Copyright (c) 2015-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <string.h>

#include "handle.h"
#include "hook.h"
#include "ini.h"
#include "log.h"
#include "trans.h"
#include "util.h"

枚举 _alpm_hook_op_t {
	ALPM_HOOK_OP_INSTALL = (1 << 0),
	ALPM_HOOK_OP_UPGRADE = (1 << 1),
	ALPM_HOOK_OP_REMOVE = (1 << 2),
};

枚举 _alpm_trigger_type_t {
	ALPM_HOOK_TYPE_PACKAGE = 1,
	ALPM_HOOK_TYPE_PATH,
};

结构体 _alpm_trigger_t {
	枚举 _alpm_hook_op_t op;
	枚举 _alpm_trigger_type_t type;
	alpm_list_t *targets;
};

结构体 _alpm_hook_t {
	字符 *name;
	字符 *desc;
	alpm_list_t *triggers;
	alpm_list_t *depends;
	字符 **cmd;
	alpm_list_t *matches;
	alpm_hook_when_t when;
	整数 abort_on_fail, needs_targets;
};

结构体 _alpm_hook_cb_ctx {
	alpm_handle_t *handle;
	结构体 _alpm_hook_t *hook;
};

静态 空 _alpm_trigger_free(结构体 _alpm_trigger_t *trigger)
{
	如果(trigger) {
		FREELIST(trigger->targets);
		free(trigger);
	}
}

静态 空 _alpm_hook_free(结构体 _alpm_hook_t *hook)
{
	如果(hook) {
		free(hook->name);
		free(hook->desc);
		wordsplit_free(hook->cmd);
		alpm_list_free_inner(hook->triggers, (alpm_list_fn_free) _alpm_trigger_free);
		alpm_list_free(hook->triggers);
		alpm_list_free(hook->matches);
		FREELIST(hook->depends);
		free(hook);
	}
}

静态 整数 _alpm_trigger_validate(alpm_handle_t *handle,
		结构体 _alpm_trigger_t *trigger, 常量 字符 *file)
{
	整数 ret = 0;

	如果(trigger->targets == NULL) {
		ret = -1;
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("Missing trigger targets in hook: %s\n"), file);
	}

	如果(trigger->type == 0) {
		ret = -1;
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("Missing trigger type in hook: %s\n"), file);
	}

	如果(trigger->op == 0) {
		ret = -1;
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("Missing trigger operation in hook: %s\n"), file);
	}

	返回 ret;
}

静态 整数 _alpm_hook_validate(alpm_handle_t *handle,
		结构体 _alpm_hook_t *hook, 常量 字符 *file)
{
	alpm_list_t *i;
	整数 ret = 0;

	如果(hook->triggers == NULL) {
		/* special case: allow triggerless hooks as a way of creating dummy
		 * hooks that can be used to mask lower priority hooks */
		返回 0;
	}

	循环(i = hook->triggers; i; i = i->next) {
		如果(_alpm_trigger_validate(handle, i->data, file) != 0) {
			ret = -1;
		}
	}

	如果(hook->cmd == NULL) {
		ret = -1;
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("Missing Exec option in hook: %s\n"), file);
	}

	如果(hook->when == 0) {
		ret = -1;
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("Missing When option in hook: %s\n"), file);
	} 否则 如果(hook->when != ALPM_HOOK_PRE_TRANSACTION && hook->abort_on_fail) {
		_alpm_log(handle, ALPM_LOG_WARNING,
				_("AbortOnFail set for PostTransaction hook: %s\n"), file);
	}

	返回 ret;
}

静态 整数 _alpm_hook_parse_cb(常量 字符 *file, 整数 line,
		常量 字符 *section, 字符 *key, 字符 *value, 空 *data)
{
	结构体 _alpm_hook_cb_ctx *ctx = data;
	alpm_handle_t *handle = ctx->handle;
	结构体 _alpm_hook_t *hook = ctx->hook;

#define error(...) _alpm_log(handle, ALPM_LOG_ERROR, __VA_ARGS__); return 1;
#define warning(...) _alpm_log(handle, ALPM_LOG_WARNING, __VA_ARGS__);

	如果(!section && !key) {
		error(_("error while reading hook %s: %s\n"), file, strerror(errno));
	} 否则 如果(!section) {
		error(_("hook %s line %d: invalid option %s\n"), file, line, key);
	} 否则 如果(!key) {
		/* beginning a new section */
		如果(strcmp(section, "Trigger") == 0) {
			结构体 _alpm_trigger_t *t;
			CALLOC(t, 大小(结构体 _alpm_trigger_t), 1, 返回 1);
			hook->triggers = alpm_list_add(hook->triggers, t);
		} 否则 如果(strcmp(section, "Action") == 0) {
			/* no special processing required */
		} 否则 {
			error(_("hook %s line %d: invalid section %s\n"), file, line, section);
		}
	} 否则 如果(strcmp(section, "Trigger") == 0) {
		结构体 _alpm_trigger_t *t = hook->triggers->prev->data;
		如果(strcmp(key, "Operation") == 0) {
			如果(strcmp(value, "Install") == 0) {
				t->op |= ALPM_HOOK_OP_INSTALL;
			} 否则 如果(strcmp(value, "Upgrade") == 0) {
				t->op |= ALPM_HOOK_OP_UPGRADE;
			} 否则 如果(strcmp(value, "Remove") == 0) {
				t->op |= ALPM_HOOK_OP_REMOVE;
			} 否则 {
				error(_("hook %s line %d: invalid value %s\n"), file, line, value);
			}
		} 否则 如果(strcmp(key, "Type") == 0) {
			如果(t->type != 0) {
				warning(_("hook %s line %d: overwriting previous definition of %s\n"), file, line, "Type");
			}
			如果(strcmp(value, "Package") == 0) {
				t->type = ALPM_HOOK_TYPE_PACKAGE;
			} 否则 如果(strcmp(value, "File") == 0) {
				_alpm_log(handle, ALPM_LOG_DEBUG,
						"File targets are deprecated, use Path instead\n");
				t->type = ALPM_HOOK_TYPE_PATH;
			} 否则 如果(strcmp(value, "Path") == 0) {
				t->type = ALPM_HOOK_TYPE_PATH;
			} 否则 {
				error(_("hook %s line %d: invalid value %s\n"), file, line, value);
			}
		} 否则 如果(strcmp(key, "Target") == 0) {
			字符 *val;
			STRDUP(val, value, 返回 1);
			t->targets = alpm_list_add(t->targets, val);
		} 否则 {
			error(_("hook %s line %d: invalid option %s\n"), file, line, key);
		}
	} 否则 如果(strcmp(section, "Action") == 0) {
		如果(strcmp(key, "When") == 0) {
			如果(hook->when != 0) {
				warning(_("hook %s line %d: overwriting previous definition of %s\n"), file, line, "When");
			}
			如果(strcmp(value, "PreTransaction") == 0) {
				hook->when = ALPM_HOOK_PRE_TRANSACTION;
			} 否则 如果(strcmp(value, "PostTransaction") == 0) {
				hook->when = ALPM_HOOK_POST_TRANSACTION;
			} 否则 {
				error(_("hook %s line %d: invalid value %s\n"), file, line, value);
			}
		} 否则 如果(strcmp(key, "Description") == 0) {
			如果(hook->desc != NULL) {
				warning(_("hook %s line %d: overwriting previous definition of %s\n"), file, line, "Description");
				FREE(hook->desc);
			}
			STRDUP(hook->desc, value, 返回 1);
		} 否则 如果(strcmp(key, "Depends") == 0) {
			字符 *val;
			STRDUP(val, value, 返回 1);
			hook->depends = alpm_list_add(hook->depends, val);
		} 否则 如果(strcmp(key, "AbortOnFail") == 0) {
			hook->abort_on_fail = 1;
		} 否则 如果(strcmp(key, "NeedsTargets") == 0) {
			hook->needs_targets = 1;
		} 否则 如果(strcmp(key, "Exec") == 0) {
			如果(hook->cmd != NULL) {
				warning(_("hook %s line %d: overwriting previous definition of %s\n"), file, line, "Exec");
				wordsplit_free(hook->cmd);
			}
			如果((hook->cmd = wordsplit(value)) == NULL) {
				如果(errno == EINVAL) {
					error(_("hook %s line %d: invalid value %s\n"), file, line, value);
				} 否则 {
					error(_("hook %s line %d: unable to set option (%s)\n"),
							file, line, strerror(errno));
				}
			}
		} 否则 {
			error(_("hook %s line %d: invalid option %s\n"), file, line, key);
		}
	}

#undef error
#undef warning

	返回 0;
}

静态 整数 _alpm_hook_trigger_match_file(alpm_handle_t *handle,
		结构体 _alpm_hook_t *hook, 结构体 _alpm_trigger_t *t)
{
	alpm_list_t *i, *j, *install = NULL, *upgrade = NULL, *remove = NULL;
	size_t isize = 0, rsize = 0;
	整数 ret = 0;

	/* check if file will be installed */
	循环(i = handle->trans->add; i; i = i->next) {
		alpm_pkg_t *pkg = i->data;
		alpm_filelist_t filelist = pkg->files;
		size_t f;
		循环(f = 0; f < filelist.count; f++) {
			如果(alpm_option_match_noextract(handle, filelist.files[f].name) == 0) {
				继续;
			}
			如果(_alpm_fnmatch_patterns(t->targets, filelist.files[f].name) == 0) {
				install = alpm_list_add(install, filelist.files[f].name);
				isize++;
			}
		}
	}

	/* check if file will be removed due to package upgrade */
	循环(i = handle->trans->add; i; i = i->next) {
		alpm_pkg_t *spkg = i->data;
		alpm_pkg_t *pkg = spkg->oldpkg;
		如果(pkg) {
			alpm_filelist_t filelist = pkg->files;
			size_t f;
			循环(f = 0; f < filelist.count; f++) {
				如果(_alpm_fnmatch_patterns(t->targets, filelist.files[f].name) == 0) {
					remove = alpm_list_add(remove, filelist.files[f].name);
					rsize++;
				}
			}
		}
	}

	/* check if file will be removed due to package removal */
	循环(i = handle->trans->remove; i; i = i->next) {
		alpm_pkg_t *pkg = i->data;
		alpm_filelist_t filelist = pkg->files;
		size_t f;
		循环(f = 0; f < filelist.count; f++) {
			如果(_alpm_fnmatch_patterns(t->targets, filelist.files[f].name) == 0) {
				remove = alpm_list_add(remove, filelist.files[f].name);
				rsize++;
			}
		}
	}

	i = install = alpm_list_msort(install, isize, (alpm_list_fn_cmp)strcmp);
	j = remove = alpm_list_msort(remove, rsize, (alpm_list_fn_cmp)strcmp);
	当(i) {
		当(j && strcmp(i->data, j->data) > 0) {
			j = j->next;
		}
		如果(j == NULL) {
			中断;
		}
		如果(strcmp(i->data, j->data) == 0) {
			字符 *path = i->data;
			upgrade = alpm_list_add(upgrade, path);
			当(i && strcmp(i->data, path) == 0) {
				alpm_list_t *next = i->next;
				install = alpm_list_remove_item(install, i);
				free(i);
				i = next;
			}
			当(j && strcmp(j->data, path) == 0) {
				alpm_list_t *next = j->next;
				remove = alpm_list_remove_item(remove, j);
				free(j);
				j = next;
			}
		} 否则 {
			i = i->next;
		}
	}

	ret = (t->op & ALPM_HOOK_OP_INSTALL && install)
			|| (t->op & ALPM_HOOK_OP_UPGRADE && upgrade)
			|| (t->op & ALPM_HOOK_OP_REMOVE && remove);

	如果(hook->needs_targets) {
#define _save_matches(_op, _matches) \
	if(t->op & _op && _matches) { \
		hook->matches = alpm_list_join(hook->matches, _matches); \
	} else { \
		alpm_list_free(_matches); \
	}
		_save_matches(ALPM_HOOK_OP_INSTALL, install);
		_save_matches(ALPM_HOOK_OP_UPGRADE, upgrade);
		_save_matches(ALPM_HOOK_OP_REMOVE, remove);
#undef _save_matches
	} 否则 {
		alpm_list_free(install);
		alpm_list_free(upgrade);
		alpm_list_free(remove);
	}

	返回 ret;
}

静态 整数 _alpm_hook_trigger_match_pkg(alpm_handle_t *handle,
		结构体 _alpm_hook_t *hook, 结构体 _alpm_trigger_t *t)
{
	alpm_list_t *install = NULL, *upgrade = NULL, *remove = NULL;

	如果(t->op & ALPM_HOOK_OP_INSTALL || t->op & ALPM_HOOK_OP_UPGRADE) {
		alpm_list_t *i;
		循环(i = handle->trans->add; i; i = i->next) {
			alpm_pkg_t *pkg = i->data;
			如果(_alpm_fnmatch_patterns(t->targets, pkg->name) == 0) {
				如果(pkg->oldpkg) {
					如果(t->op & ALPM_HOOK_OP_UPGRADE) {
						如果(hook->needs_targets) {
							upgrade = alpm_list_add(upgrade, pkg->name);
						} 否则 {
							返回 1;
						}
					}
				} 否则 {
					如果(t->op & ALPM_HOOK_OP_INSTALL) {
						如果(hook->needs_targets) {
							install = alpm_list_add(install, pkg->name);
						} 否则 {
							返回 1;
						}
					}
				}
			}
		}
	}

	如果(t->op & ALPM_HOOK_OP_REMOVE) {
		alpm_list_t *i;
		循环(i = handle->trans->remove; i; i = i->next) {
			alpm_pkg_t *pkg = i->data;
			如果(pkg && _alpm_fnmatch_patterns(t->targets, pkg->name) == 0) {
				如果(!alpm_list_find(handle->trans->add, pkg, _alpm_pkg_cmp)) {
					如果(hook->needs_targets) {
						remove = alpm_list_add(remove, pkg->name);
					} 否则 {
						返回 1;
					}
				}
			}
		}
	}

	/* if we reached this point we either need the target lists or we didn't
	 * match anything and the following calls will all be no-ops */
	hook->matches = alpm_list_join(hook->matches, install);
	hook->matches = alpm_list_join(hook->matches, upgrade);
	hook->matches = alpm_list_join(hook->matches, remove);

	返回 install || upgrade || remove;
}

静态 整数 _alpm_hook_trigger_match(alpm_handle_t *handle,
		结构体 _alpm_hook_t *hook, 结构体 _alpm_trigger_t *t)
{
	返回 t->type == ALPM_HOOK_TYPE_PACKAGE
		? _alpm_hook_trigger_match_pkg(handle, hook, t)
		: _alpm_hook_trigger_match_file(handle, hook, t);
}

静态 整数 _alpm_hook_triggered(alpm_handle_t *handle, 结构体 _alpm_hook_t *hook)
{
	alpm_list_t *i;
	整数 ret = 0;
	循环(i = hook->triggers; i; i = i->next) {
		如果(_alpm_hook_trigger_match(handle, hook, i->data)) {
			如果(!hook->needs_targets) {
				返回 1;
			} 否则 {
				ret = 1;
			}
		}
	}
	返回 ret;
}

静态 整数 _alpm_hook_cmp(结构体 _alpm_hook_t *h1, 结构体 _alpm_hook_t *h2)
{
	size_t suflen = strlen(ALPM_HOOK_SUFFIX), l1, l2;
	整数 ret;
	l1 = strlen(h1->name) - suflen;
	l2 = strlen(h2->name) - suflen;
	/* exclude the suffixes from comparison */
	ret = strncmp(h1->name, h2->name, l1 <= l2 ? l1 : l2);
	如果(ret == 0 && l1 != l2) {
		返回 l1 < l2 ? -1 : 1;
	}
	返回 ret;
}

静态 alpm_list_t *find_hook(alpm_list_t *haystack, 常量 空 *needle)
{
	当(haystack) {
		结构体 _alpm_hook_t *h = haystack->data;
		如果(h && strcmp(h->name, needle) == 0) {
			返回 haystack;
		}
		haystack = haystack->next;
	}
	返回 NULL;
}

静态 ssize_t _alpm_hook_feed_targets(字符 *buf, ssize_t needed, alpm_list_t **pos)
{
	size_t remaining = needed, written = 0;;
	size_t len;

	当(*pos && (len = strlen((*pos)->data)) + 1 <= remaining) {
		memcpy(buf, (*pos)->data, len);
		buf[len++] = '\n';
		*pos = (*pos)->next;
		buf += len;
		remaining -= len;
		written += len;
	}

	如果(*pos && remaining) {
		memcpy(buf, (*pos)->data, remaining);
		(*pos)->data = (字符*) (*pos)->data + remaining;
		written += remaining;
	}

	返回 written;
}

静态 alpm_list_t *_alpm_strlist_dedup(alpm_list_t *list)
{
	alpm_list_t *i = list;
	当(i) {
		alpm_list_t *next = i->next;
		当(next && strcmp(i->data, next->data) == 0) {
			list = alpm_list_remove_item(list, next);
			free(next);
			next = i->next;
		}
		i = next;
	}
	返回 list;
}

静态 整数 _alpm_hook_run_hook(alpm_handle_t *handle, 结构体 _alpm_hook_t *hook)
{
	alpm_list_t *i, *pkgs = _alpm_db_get_pkgcache(handle->db_local);

	循环(i = hook->depends; i; i = i->next) {
		如果(!alpm_find_satisfier(pkgs, i->data)) {
			_alpm_log(handle, ALPM_LOG_ERROR, _("unable to run hook %s: %s\n"),
					hook->name, _("could not satisfy dependencies"));
			返回 -1;
		}
	}

	如果(hook->needs_targets) {
		alpm_list_t *ctx;
		hook->matches = alpm_list_msort(hook->matches,
				alpm_list_count(hook->matches), (alpm_list_fn_cmp)strcmp);
		/* hooks with multiple triggers could have duplicate matches */
		ctx = hook->matches = _alpm_strlist_dedup(hook->matches);
		返回 _alpm_run_chroot(handle, hook->cmd[0], hook->cmd,
				(_alpm_cb_io) _alpm_hook_feed_targets, &ctx);
	} 否则 {
		返回 _alpm_run_chroot(handle, hook->cmd[0], hook->cmd, NULL, NULL);
	}
}

整数 _alpm_hook_run(alpm_handle_t *handle, alpm_hook_when_t when)
{
	alpm_event_hook_t event = { .when = when };
	alpm_event_hook_run_t hook_event;
	alpm_list_t *i, *hooks = NULL, *hooks_triggered = NULL;
	size_t suflen = strlen(ALPM_HOOK_SUFFIX), triggered = 0;
	整数 ret = 0;

	循环(i = alpm_list_last(handle->hookdirs); i; i = alpm_list_previous(i)) {
		字符 path[PATH_MAX];
		size_t dirlen;
		结构体 dirent *entry;
		DIR *d;

		如果((dirlen = strlen(i->data)) >= PATH_MAX) {
			_alpm_log(handle, ALPM_LOG_ERROR, _("could not open directory: %s: %s\n"),
					(字符 *)i->data, strerror(ENAMETOOLONG));
			ret = -1;
			继续;
		}
		memcpy(path, i->data, dirlen + 1);

		如果(!(d = opendir(path))) {
			如果(errno == ENOENT) {
				继续;
			} 否则 {
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("could not open directory: %s: %s\n"), path, strerror(errno));
				ret = -1;
				继续;
			}
		}

		当((errno = 0, entry = readdir(d))) {
			结构体 _alpm_hook_cb_ctx ctx = { handle, NULL };
			结构体 stat buf;
			size_t name_len;

			如果(strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
				继续;
			}

			如果((name_len = strlen(entry->d_name)) >= PATH_MAX - dirlen) {
				_alpm_log(handle, ALPM_LOG_ERROR, _("could not open file: %s%s: %s\n"),
						path, entry->d_name, strerror(ENAMETOOLONG));
				ret = -1;
				继续;
			}
			memcpy(path + dirlen, entry->d_name, name_len + 1);

			如果(name_len < suflen
					|| strcmp(entry->d_name + name_len - suflen, ALPM_HOOK_SUFFIX) != 0) {
				_alpm_log(handle, ALPM_LOG_DEBUG, "skipping non-hook file %s\n", path);
				继续;
			}

			如果(find_hook(hooks, entry->d_name)) {
				_alpm_log(handle, ALPM_LOG_DEBUG, "skipping overridden hook %s\n", path);
				继续;
			}

			如果(stat(path, &buf) != 0) {
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("could not stat file %s: %s\n"), path, strerror(errno));
				ret = -1;
				继续;
			}

			如果(S_ISDIR(buf.st_mode)) {
				_alpm_log(handle, ALPM_LOG_DEBUG, "skipping directory %s\n", path);
				继续;
			}

			CALLOC(ctx.hook, 大小(结构体 _alpm_hook_t), 1,
					ret = -1; closedir(d); 跳转 cleanup);

			_alpm_log(handle, ALPM_LOG_DEBUG, "parsing hook file %s\n", path);
			如果(parse_ini(path, _alpm_hook_parse_cb, &ctx) != 0
					|| _alpm_hook_validate(handle, ctx.hook, path)) {
				_alpm_log(handle, ALPM_LOG_DEBUG, "parsing hook file %s failed\n", path);
				_alpm_hook_free(ctx.hook);
				ret = -1;
				继续;
			}

			STRDUP(ctx.hook->name, entry->d_name, ret = -1; closedir(d); 跳转 cleanup);
			hooks = alpm_list_add(hooks, ctx.hook);
		}
		如果(errno != 0) {
			_alpm_log(handle, ALPM_LOG_ERROR, _("could not read directory: %s: %s\n"),
					(字符 *) i->data, strerror(errno));
			ret = -1;
		}

		closedir(d);
	}

	如果(ret != 0 && when == ALPM_HOOK_PRE_TRANSACTION) {
		跳转 cleanup;
	}

	hooks = alpm_list_msort(hooks, alpm_list_count(hooks),
			(alpm_list_fn_cmp)_alpm_hook_cmp);

	循环(i = hooks; i; i = i->next) {
		结构体 _alpm_hook_t *hook = i->data;
		如果(hook && hook->when == when && _alpm_hook_triggered(handle, hook)) {
			hooks_triggered = alpm_list_add(hooks_triggered, hook);
			triggered++;
		}
	}

	如果(hooks_triggered != NULL) {
		event.type = ALPM_EVENT_HOOK_START;
		EVENT(handle, (空 *)&event);

		hook_event.position = 1;
		hook_event.total = triggered;

		循环(i = hooks_triggered; i; i = i->next, hook_event.position++) {
			结构体 _alpm_hook_t *hook = i->data;
			alpm_logaction(handle, ALPM_CALLER_PREFIX, "running '%s'...\n", hook->name);

			hook_event.type = ALPM_EVENT_HOOK_RUN_START;
			hook_event.name = hook->name;
			hook_event.desc = hook->desc;
			EVENT(handle, &hook_event);

			如果(_alpm_hook_run_hook(handle, hook) != 0 && hook->abort_on_fail) {
				ret = -1;
			}

			hook_event.type = ALPM_EVENT_HOOK_RUN_DONE;
			EVENT(handle, &hook_event);

			如果(ret != 0 && when == ALPM_HOOK_PRE_TRANSACTION) {
				中断;
			}
		}

		alpm_list_free(hooks_triggered);

		event.type = ALPM_EVENT_HOOK_DONE;
		EVENT(handle, (空 *)&event);
	}

cleanup:
	alpm_list_free_inner(hooks, (alpm_list_fn_free) _alpm_hook_free);
	alpm_list_free(hooks);

	返回 ret;
}
