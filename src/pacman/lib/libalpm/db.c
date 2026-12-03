/*
 *  db.c
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2002-2006 by Judd Vinet <jvinet@zeroflux.org>
 *  Copyright (c) 2005 by Aurelien Foret <orelien@chez.com>
 *  Copyright (c) 2005 by Christian Hamar <krics@linuxforum.hu>
 *  Copyright (c) 2006 by David Kimpe <dnaku@frugalware.org>
 *  Copyright (c) 2005, 2006 by Miklos Vajna <vmiklos@frugalware.org>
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <regex.h>

/* libalpm */
#include "db.h"
#include "alpm_list.h"
#include "log.h"
#include "util.h"
#include "handle.h"
#include "alpm.h"
#include "package.h"
#include "group.h"

alpm_db_t SYMEXPORT *alpm_register_syncdb(alpm_handle_t *handle,
		常量 字符 *treename, 整数 siglevel)
{
	alpm_list_t *i;

	/* Sanity checks */
	CHECK_HANDLE(handle, 返回 NULL);
	ASSERT(treename != NULL && strlen(treename) != 0,
			RET_ERR(handle, ALPM_ERR_WRONG_ARGS, NULL));
	ASSERT(!strchr(treename, '/'), RET_ERR(handle, ALPM_ERR_WRONG_ARGS, NULL));
	/* Do not register a database if a transaction is on-going */
	ASSERT(handle->trans == NULL, RET_ERR(handle, ALPM_ERR_TRANS_NOT_NULL, NULL));

	/* ensure database name is unique */
	如果(strcmp(treename, "local") == 0) {
		RET_ERR(handle, ALPM_ERR_DB_NOT_NULL, NULL);
	}
	循环(i = handle->dbs_sync; i; i = i->next) {
		alpm_db_t *d = i->data;
		如果(strcmp(treename, d->treename) == 0) {
			RET_ERR(handle, ALPM_ERR_DB_NOT_NULL, NULL);
		}
	}

	返回 _alpm_db_register_sync(handle, treename, siglevel);
}

/* Helper function for alpm_db_unregister{_all} */
空 _alpm_db_unregister(alpm_db_t *db)
{
	如果(db == NULL) {
		返回;
	}

	_alpm_log(db->handle, ALPM_LOG_DEBUG, "unregistering database '%s'\n", db->treename);
	_alpm_db_free(db);
}

整数 SYMEXPORT alpm_unregister_all_syncdbs(alpm_handle_t *handle)
{
	alpm_list_t *i;
	alpm_db_t *db;

	/* Sanity checks */
	CHECK_HANDLE(handle, 返回 -1);
	/* Do not unregister a database if a transaction is on-going */
	ASSERT(handle->trans == NULL, RET_ERR(handle, ALPM_ERR_TRANS_NOT_NULL, -1));

	/* unregister all sync dbs */
	循环(i = handle->dbs_sync; i; i = i->next) {
		db = i->data;
		db->ops->unregister(db);
		i->data = NULL;
	}
	FREELIST(handle->dbs_sync);
	返回 0;
}

整数 SYMEXPORT alpm_db_unregister(alpm_db_t *db)
{
	整数 found = 0;
	alpm_handle_t *handle;

	/* Sanity checks */
	ASSERT(db != NULL, 返回 -1);
	/* Do not unregister a database if a transaction is on-going */
	handle = db->handle;
	handle->pm_errno = ALPM_ERR_OK;
	ASSERT(handle->trans == NULL, RET_ERR(handle, ALPM_ERR_TRANS_NOT_NULL, -1));

	如果(db == handle->db_local) {
		handle->db_local = NULL;
		found = 1;
	} 否则 {
		/* Warning : this function shouldn't be used to unregister all sync
		 * databases by walking through the list returned by
		 * alpm_get_syncdbs, because the db is removed from that list here.
		 */
		空 *data;
		handle->dbs_sync = alpm_list_remove(handle->dbs_sync,
				db, _alpm_db_cmp, &data);
		如果(data) {
			found = 1;
		}
	}

	如果(!found) {
		RET_ERR(handle, ALPM_ERR_DB_NOT_FOUND, -1);
	}

	db->ops->unregister(db);
	返回 0;
}

alpm_list_t SYMEXPORT *alpm_db_get_cache_servers(常量 alpm_db_t *db)
{
	ASSERT(db != NULL, 返回 NULL);
	返回 db->cache_servers;
}

整数 SYMEXPORT alpm_db_set_cache_servers(alpm_db_t *db, alpm_list_t *cache_servers)
{
	alpm_list_t *i;
	ASSERT(db != NULL, 返回 -1);
	FREELIST(db->cache_servers);
	循环(i = cache_servers; i; i = i->next) {
		字符 *url = i->data;
		如果(alpm_db_add_cache_server(db, url) != 0) {
			返回 -1;
		}
	}
	返回 0;
}

alpm_list_t SYMEXPORT *alpm_db_get_servers(常量 alpm_db_t *db)
{
	ASSERT(db != NULL, 返回 NULL);
	返回 db->servers;
}

整数 SYMEXPORT alpm_db_set_servers(alpm_db_t *db, alpm_list_t *servers)
{
	alpm_list_t *i;
	ASSERT(db != NULL, 返回 -1);
	FREELIST(db->servers);
	循环(i = servers; i; i = i->next) {
		字符 *url = i->data;
		如果(alpm_db_add_server(db, url) != 0) {
			返回 -1;
		}
	}
	返回 0;
}

静态 字符 *sanitize_url(常量 字符 *url)
{
	字符 *newurl;
	size_t len = strlen(url);

	STRDUP(newurl, url, 返回 NULL);
	/* strip the trailing slash if one exists */
	如果(newurl[len - 1] == '/') {
		newurl[len - 1] = '\0';
	}
	返回 newurl;
}

整数 SYMEXPORT alpm_db_add_cache_server(alpm_db_t *db, 常量 字符 *url)
{
	字符 *newurl;

	/* Sanity checks */
	ASSERT(db != NULL, 返回 -1);
	db->handle->pm_errno = ALPM_ERR_OK;
	ASSERT(url != NULL && strlen(url) != 0, RET_ERR(db->handle, ALPM_ERR_WRONG_ARGS, -1));

	newurl = sanitize_url(url);
	ASSERT(newurl != NULL, RET_ERR(db->handle, ALPM_ERR_MEMORY, -1));

	db->cache_servers = alpm_list_add(db->cache_servers, newurl);
	_alpm_log(db->handle, ALPM_LOG_DEBUG, "adding new cache server URL to database '%s': %s\n",
			db->treename, newurl);

	返回 0;
}

整数 SYMEXPORT alpm_db_add_server(alpm_db_t *db, 常量 字符 *url)
{
	字符 *newurl;

	/* Sanity checks */
	ASSERT(db != NULL, 返回 -1);
	db->handle->pm_errno = ALPM_ERR_OK;
	ASSERT(url != NULL && strlen(url) != 0, RET_ERR(db->handle, ALPM_ERR_WRONG_ARGS, -1));

	newurl = sanitize_url(url);
	ASSERT(newurl != NULL, RET_ERR(db->handle, ALPM_ERR_MEMORY, -1));

	db->servers = alpm_list_add(db->servers, newurl);
	_alpm_log(db->handle, ALPM_LOG_DEBUG, "adding new server URL to database '%s': %s\n",
			db->treename, newurl);

	返回 0;
}

整数 SYMEXPORT alpm_db_remove_cache_server(alpm_db_t *db, 常量 字符 *url)
{
	字符 *newurl, *vdata = NULL;
	整数 ret = 1;

	/* Sanity checks */
	ASSERT(db != NULL, 返回 -1);
	db->handle->pm_errno = ALPM_ERR_OK;
	ASSERT(url != NULL && strlen(url) != 0, RET_ERR(db->handle, ALPM_ERR_WRONG_ARGS, -1));

	newurl = sanitize_url(url);
	ASSERT(newurl != NULL, RET_ERR(db->handle, ALPM_ERR_MEMORY, -1));

	db->cache_servers = alpm_list_remove_str(db->cache_servers, newurl, &vdata);

	如果(vdata) {
		_alpm_log(db->handle, ALPM_LOG_DEBUG, "removed cache server URL from database '%s': %s\n",
				db->treename, newurl);
		free(vdata);
		ret = 0;
	}

	free(newurl);
	返回 ret;
}

整数 SYMEXPORT alpm_db_remove_server(alpm_db_t *db, 常量 字符 *url)
{
	字符 *newurl, *vdata = NULL;
	整数 ret = 1;

	/* Sanity checks */
	ASSERT(db != NULL, 返回 -1);
	db->handle->pm_errno = ALPM_ERR_OK;
	ASSERT(url != NULL && strlen(url) != 0, RET_ERR(db->handle, ALPM_ERR_WRONG_ARGS, -1));

	newurl = sanitize_url(url);
	ASSERT(newurl != NULL, RET_ERR(db->handle, ALPM_ERR_MEMORY, -1));

	db->servers = alpm_list_remove_str(db->servers, newurl, &vdata);

	如果(vdata) {
		_alpm_log(db->handle, ALPM_LOG_DEBUG, "removed server URL from database '%s': %s\n",
				db->treename, newurl);
		free(vdata);
		ret = 0;
	}

	free(newurl);
	返回 ret;
}

alpm_handle_t SYMEXPORT *alpm_db_get_handle(alpm_db_t *db)
{
	ASSERT(db != NULL, 返回 NULL);
	返回 db->handle;
}

常量 字符 SYMEXPORT *alpm_db_get_name(常量 alpm_db_t *db)
{
	ASSERT(db != NULL, 返回 NULL);
	返回 db->treename;
}

整数 SYMEXPORT alpm_db_get_siglevel(alpm_db_t *db)
{
	ASSERT(db != NULL, 返回 -1);
	如果(db->siglevel & ALPM_SIG_USE_DEFAULT) {
		返回 db->handle->siglevel;
	} 否则 {
		返回 db->siglevel;
	}
}

整数 SYMEXPORT alpm_db_get_valid(alpm_db_t *db)
{
	ASSERT(db != NULL, 返回 -1);
	db->handle->pm_errno = ALPM_ERR_OK;
	返回 db->ops->validate(db);
}

alpm_pkg_t SYMEXPORT *alpm_db_get_pkg(alpm_db_t *db, 常量 字符 *name)
{
	alpm_pkg_t *pkg;
	ASSERT(db != NULL, 返回 NULL);
	db->handle->pm_errno = ALPM_ERR_OK;
	ASSERT(name != NULL && strlen(name) != 0,
			RET_ERR(db->handle, ALPM_ERR_WRONG_ARGS, NULL));

	pkg = _alpm_db_get_pkgfromcache(db, name);
	如果(!pkg) {
		RET_ERR(db->handle, ALPM_ERR_PKG_NOT_FOUND, NULL);
	}
	返回 pkg;
}

alpm_list_t SYMEXPORT *alpm_db_get_pkgcache(alpm_db_t *db)
{
	ASSERT(db != NULL, 返回 NULL);
	db->handle->pm_errno = ALPM_ERR_OK;
	返回 _alpm_db_get_pkgcache(db);
}

alpm_group_t SYMEXPORT *alpm_db_get_group(alpm_db_t *db, 常量 字符 *name)
{
	ASSERT(db != NULL, 返回 NULL);
	db->handle->pm_errno = 0;
	ASSERT(name != NULL && strlen(name) != 0,
			RET_ERR(db->handle, ALPM_ERR_WRONG_ARGS, NULL));

	返回 _alpm_db_get_groupfromcache(db, name);
}

alpm_list_t SYMEXPORT *alpm_db_get_groupcache(alpm_db_t *db)
{
	ASSERT(db != NULL, 返回 NULL);
	db->handle->pm_errno = ALPM_ERR_OK;

	返回 _alpm_db_get_groupcache(db);
}

整数 SYMEXPORT alpm_db_search(alpm_db_t *db, 常量 alpm_list_t *needles,
		alpm_list_t **ret)
{
	ASSERT(db != NULL && ret != NULL && *ret == NULL,
			RET_ERR(db->handle, ALPM_ERR_WRONG_ARGS, -1));
	db->handle->pm_errno = ALPM_ERR_OK;

	返回 _alpm_db_search(db, needles, ret);
}

整数 SYMEXPORT alpm_db_set_usage(alpm_db_t *db, 整数 usage)
{
	ASSERT(db != NULL, 返回 -1);
	db->usage = usage;
	返回 0;
}

整数 SYMEXPORT alpm_db_get_usage(alpm_db_t *db, 整数 *usage)
{
	ASSERT(db != NULL, 返回 -1);
	ASSERT(usage != NULL, 返回 -1);
	*usage = db->usage;
	返回 0;
}

alpm_db_t *_alpm_db_new(常量 字符 *treename, 整数 is_local)
{
	alpm_db_t *db;

	CALLOC(db, 1, 大小(alpm_db_t), 返回 NULL);
	STRDUP(db->treename, treename, FREE(db); 返回 NULL);
	如果(is_local) {
		db->status |= DB_STATUS_LOCAL;
	} 否则 {
		db->status &= ~DB_STATUS_LOCAL;
	}
	db->usage = ALPM_DB_USAGE_ALL;

	返回 db;
}

空 _alpm_db_free(alpm_db_t *db)
{
	ASSERT(db != NULL, 返回);
	/* cleanup pkgcache */
	_alpm_db_free_pkgcache(db);
	/* cleanup server list */
	FREELIST(db->cache_servers);
	FREELIST(db->servers);
	FREE(db->_path);
	FREE(db->treename);
	FREE(db);

	返回;
}

常量 字符 *_alpm_db_path(alpm_db_t *db)
{
	如果(!db) {
		返回 NULL;
	}
	如果(!db->_path) {
		常量 字符 *dbpath;
		size_t pathsize;

		dbpath = db->handle->dbpath;
		如果(!dbpath) {
			_alpm_log(db->handle, ALPM_LOG_ERROR, _("database path is undefined\n"));
			RET_ERR(db->handle, ALPM_ERR_DB_OPEN, NULL);
		}

		如果(db->status & DB_STATUS_LOCAL) {
			pathsize = strlen(dbpath) + strlen(db->treename) + 2;
			CALLOC(db->_path, 1, pathsize, RET_ERR(db->handle, ALPM_ERR_MEMORY, NULL));
			sprintf(db->_path, "%s%s/", dbpath, db->treename);
		} 否则 {
			常量 字符 *dbext = db->handle->dbext;

			pathsize = strlen(dbpath) + 5 + strlen(db->treename) + strlen(dbext) + 1;
			CALLOC(db->_path, 1, pathsize, RET_ERR(db->handle, ALPM_ERR_MEMORY, NULL));
			/* all sync DBs now reside in the sync/ subdir of the dbpath */
			sprintf(db->_path, "%ssync/%s%s", dbpath, db->treename, dbext);
		}
		_alpm_log(db->handle, ALPM_LOG_DEBUG, "database path for tree %s set to %s\n",
				db->treename, db->_path);
	}
	返回 db->_path;
}

整数 _alpm_db_cmp(常量 空 *d1, 常量 空 *d2)
{
	常量 alpm_db_t *db1 = d1;
	常量 alpm_db_t *db2 = d2;
	返回 strcmp(db1->treename, db2->treename);
}

整数 _alpm_db_search(alpm_db_t *db, 常量 alpm_list_t *needles,
		alpm_list_t **ret)
{
	常量 alpm_list_t *i, *j, *k;

	如果(!(db->usage & ALPM_DB_USAGE_SEARCH)) {
		返回 0;
	}

	/* copy the pkgcache- we will free the list var after each needle */
	alpm_list_t *list = alpm_list_copy(_alpm_db_get_pkgcache(db));

	循环(i = needles; i; i = i->next) {
		字符 *targ;
		regex_t reg;

		如果(i->data == NULL) {
			继续;
		}
		*ret = NULL;
		targ = i->data;
		_alpm_log(db->handle, ALPM_LOG_DEBUG, "searching for target '%s'\n", targ);

		如果(regcomp(&reg, targ, REG_EXTENDED | REG_NOSUB | REG_ICASE | REG_NEWLINE) != 0) {
			db->handle->pm_errno = ALPM_ERR_INVALID_REGEX;
			alpm_list_free(list);
			alpm_list_free(*ret);
			返回 -1;
		}

		循环(j = list; j; j = j->next) {
			alpm_pkg_t *pkg = j->data;
			常量 字符 *matched = NULL;
			常量 字符 *name = pkg->name;
			常量 字符 *desc = alpm_pkg_get_desc(pkg);

			/* check name as regex AND as plain text */
			如果(name && (regexec(&reg, name, 0, 0, 0) == 0 || strstr(name, targ))) {
				matched = name;
			}
			/* check desc */
			否则 如果(desc && regexec(&reg, desc, 0, 0, 0) == 0) {
				matched = desc;
			}
			/* TODO: should we be doing this, and should we print something
			 * differently when we do match it since it isn't currently printed? */
			如果(!matched) {
				/* check provides */
				循环(k = alpm_pkg_get_provides(pkg); k; k = k->next) {
					alpm_depend_t *provide = k->data;
					如果(regexec(&reg, provide->name, 0, 0, 0) == 0) {
						matched = provide->name;
						中断;
					}
				}
			}
			如果(!matched) {
				/* check groups */
				循环(k = alpm_pkg_get_groups(pkg); k; k = k->next) {
					如果(regexec(&reg, k->data, 0, 0, 0) == 0) {
						matched = k->data;
						中断;
					}
				}
			}

			如果(matched != NULL) {
				_alpm_log(db->handle, ALPM_LOG_DEBUG,
						"search target '%s' matched '%s' on package '%s'\n",
						targ, matched, name);
				*ret = alpm_list_add(*ret, pkg);
			}
		}

		/* Free the existing search list, and use the returned list for the
		 * next needle. This allows for AND-based package searching. */
		alpm_list_free(list);
		list = *ret;
		regfree(&reg);
	}

	返回 0;
}

/* Returns a new package cache from db.
 * It frees the cache if it already exists.
 */
静态 整数 load_pkgcache(alpm_db_t *db)
{
	_alpm_db_free_pkgcache(db);

	_alpm_log(db->handle, ALPM_LOG_DEBUG, "loading package cache for repository '%s'\n",
			db->treename);
	如果(db->ops->populate(db) == -1) {
		_alpm_log(db->handle, ALPM_LOG_DEBUG,
				"failed to load package cache for repository '%s'\n", db->treename);
		返回 -1;
	}

	db->status |= DB_STATUS_PKGCACHE;
	返回 0;
}

静态 空 free_groupcache(alpm_db_t *db)
{
	alpm_list_t *lg;

	如果(db == NULL || !(db->status & DB_STATUS_GRPCACHE)) {
		返回;
	}

	_alpm_log(db->handle, ALPM_LOG_DEBUG,
			"freeing group cache for repository '%s'\n", db->treename);

	循环(lg = db->grpcache; lg; lg = lg->next) {
		_alpm_group_free(lg->data);
		lg->data = NULL;
	}
	FREELIST(db->grpcache);
	db->status &= ~DB_STATUS_GRPCACHE;
}

空 _alpm_db_free_pkgcache(alpm_db_t *db)
{
	如果(db == NULL || db->pkgcache == NULL) {
		返回;
	}

	_alpm_log(db->handle, ALPM_LOG_DEBUG,
			"freeing package cache for repository '%s'\n", db->treename);

	alpm_list_free_inner(db->pkgcache->list,
			(alpm_list_fn_free)_alpm_pkg_free);
	_alpm_pkghash_free(db->pkgcache);
	db->pkgcache = NULL;
	db->status &= ~DB_STATUS_PKGCACHE;

	free_groupcache(db);
}

alpm_pkghash_t *_alpm_db_get_pkgcache_hash(alpm_db_t *db)
{
	如果(db == NULL) {
		返回 NULL;
	}

	如果(!(db->status & DB_STATUS_VALID)) {
		RET_ERR(db->handle, ALPM_ERR_DB_INVALID, NULL);
	}

	如果(!(db->status & DB_STATUS_PKGCACHE)) {
		如果(load_pkgcache(db)) {
			/* handle->error set in local/sync-db-populate */
			返回 NULL;
		}
	}

	返回 db->pkgcache;
}

alpm_list_t *_alpm_db_get_pkgcache(alpm_db_t *db)
{
	alpm_pkghash_t *hash = _alpm_db_get_pkgcache_hash(db);

	如果(hash == NULL) {
		返回 NULL;
	}

	返回 hash->list;
}

/* "duplicate" pkg then add it to pkgcache */
整数 _alpm_db_add_pkgincache(alpm_db_t *db, alpm_pkg_t *pkg)
{
	alpm_pkg_t *newpkg = NULL;

	如果(db == NULL || pkg == NULL || !(db->status & DB_STATUS_PKGCACHE)) {
		返回 -1;
	}

	如果(_alpm_pkg_dup(pkg, &newpkg)) {
		/* we return memory on "non-fatal" error in _alpm_pkg_dup */
		_alpm_pkg_free(newpkg);
		返回 -1;
	}

	_alpm_log(db->handle, ALPM_LOG_DEBUG, "adding entry '%s' in '%s' cache\n",
						newpkg->name, db->treename);
	如果(newpkg->origin == ALPM_PKG_FROM_FILE) {
		free(newpkg->origin_data.file);
	}
	newpkg->origin = (db->status & DB_STATUS_LOCAL)
		? ALPM_PKG_FROM_LOCALDB
		: ALPM_PKG_FROM_SYNCDB;
	newpkg->origin_data.db = db;
	如果(_alpm_pkghash_add_sorted(&db->pkgcache, newpkg) == NULL) {
		_alpm_pkg_free(newpkg);
		RET_ERR(db->handle, ALPM_ERR_MEMORY, -1);
	}

	free_groupcache(db);

	返回 0;
}

整数 _alpm_db_remove_pkgfromcache(alpm_db_t *db, alpm_pkg_t *pkg)
{
	alpm_pkg_t *data = NULL;

	如果(db == NULL || pkg == NULL || !(db->status & DB_STATUS_PKGCACHE)) {
		返回 -1;
	}

	_alpm_log(db->handle, ALPM_LOG_DEBUG, "removing entry '%s' from '%s' cache\n",
						pkg->name, db->treename);

	db->pkgcache = _alpm_pkghash_remove(db->pkgcache, pkg, &data);
	如果(data == NULL) {
		/* package not found */
		_alpm_log(db->handle, ALPM_LOG_DEBUG, "cannot remove entry '%s' from '%s' cache: not found\n",
							pkg->name, db->treename);
		返回 -1;
	}

	_alpm_pkg_free(data);

	free_groupcache(db);

	返回 0;
}

alpm_pkg_t *_alpm_db_get_pkgfromcache(alpm_db_t *db, 常量 字符 *target)
{
	如果(db == NULL) {
		返回 NULL;
	}

	alpm_pkghash_t *pkgcache = _alpm_db_get_pkgcache_hash(db);
	如果(!pkgcache) {
		返回 NULL;
	}

	返回 _alpm_pkghash_find(pkgcache, target);
}

/* Returns a new group cache from db.
 */
静态 整数 load_grpcache(alpm_db_t *db)
{
	alpm_list_t *lp;

	如果(db == NULL) {
		返回 -1;
	}

	_alpm_log(db->handle, ALPM_LOG_DEBUG, "loading group cache for repository '%s'\n",
			db->treename);

	循环(lp = _alpm_db_get_pkgcache(db); lp; lp = lp->next) {
		常量 alpm_list_t *i;
		alpm_pkg_t *pkg = lp->data;

		循环(i = alpm_pkg_get_groups(pkg); i; i = i->next) {
			常量 字符 *grpname = i->data;
			alpm_list_t *j;
			alpm_group_t *grp = NULL;
			整数 found = 0;

			/* first look through the group cache for a group with this name */
			循环(j = db->grpcache; j; j = j->next) {
				grp = j->data;

				如果(strcmp(grp->name, grpname) == 0
						&& !alpm_list_find_ptr(grp->packages, pkg)) {
					grp->packages = alpm_list_add(grp->packages, pkg);
					found = 1;
					中断;
				}
			}
			如果(found) {
				继续;
			}
			/* we didn't find the group, so create a new one with this name */
			grp = _alpm_group_new(grpname);
			如果(!grp) {
				free_groupcache(db);
				返回 -1;
			}
			grp->packages = alpm_list_add(grp->packages, pkg);
			db->grpcache = alpm_list_add(db->grpcache, grp);
		}
	}

	db->status |= DB_STATUS_GRPCACHE;
	返回 0;
}

alpm_list_t *_alpm_db_get_groupcache(alpm_db_t *db)
{
	如果(db == NULL) {
		返回 NULL;
	}

	如果(!(db->status & DB_STATUS_VALID)) {
		RET_ERR(db->handle, ALPM_ERR_DB_INVALID, NULL);
	}

	如果(!(db->status & DB_STATUS_GRPCACHE)) {
		load_grpcache(db);
	}

	返回 db->grpcache;
}

alpm_group_t *_alpm_db_get_groupfromcache(alpm_db_t *db, 常量 字符 *target)
{
	alpm_list_t *i;

	如果(db == NULL || target == NULL || strlen(target) == 0) {
		返回 NULL;
	}

	循环(i = _alpm_db_get_groupcache(db); i; i = i->next) {
		alpm_group_t *info = i->data;

		如果(strcmp(info->name, target) == 0) {
			返回 info;
		}
	}

	返回 NULL;
}
