/*
 *  signing.c
 *
 *  Copyright (c) 2008-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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
#include <stdio.h>
#include <string.h>

#ifdef HAVE_LIBGPGME
#include <locale.h> /* setlocale() */
#include <gpgme.h>
#endif

/* libalpm */
#include "signing.h"
#include "package.h"
#include "base64.h"
#include "util.h"
#include "log.h"
#include "alpm.h"
#include "handle.h"

整数 SYMEXPORT alpm_decode_signature(常量 字符 *base64_data,
		无符号 字符 **data, size_t *data_len)
{
	size_t len = strlen(base64_data);
	无符号 字符 *usline = (无符号 字符 *)base64_data;
	/* reasonable allocation of expected length is 3/4 of encoded length */
	size_t destlen = len * 3 / 4;
	MALLOC(*data, destlen, 跳转 error);
	如果(base64_decode(*data, &destlen, usline, len)) {
		free(*data);
		跳转 error;
	}
	*data_len = destlen;
	返回 0;

error:
	*data = NULL;
	*data_len = 0;
	返回 -1;
}

#ifdef HAVE_LIBGPGME
#define CHECK_ERR(void) do { \
		if(gpg_err_code(gpg_err) != GPG_ERR_NO_ERROR) { goto gpg_error; } \
	} while(0)

/**
 * Return a statically allocated validity string based on the GPGME validity
 * code. This is mainly for debug purposes and is not translated.
 * @param validity a validity code returned by GPGME
 * @return a string such as "marginal"
 */
静态 常量 字符 *string_validity(gpgme_validity_t validity)
{
	开关(validity) {
		情况 GPGME_VALIDITY_UNKNOWN:
			返回 "unknown";
		情况 GPGME_VALIDITY_UNDEFINED:
			返回 "undefined";
		情况 GPGME_VALIDITY_NEVER:
			返回 "never";
		情况 GPGME_VALIDITY_MARGINAL:
			返回 "marginal";
		情况 GPGME_VALIDITY_FULL:
			返回 "full";
		情况 GPGME_VALIDITY_ULTIMATE:
			返回 "ultimate";
	}
	返回 "???";
}

静态 空 sigsum_test_bit(gpgme_sigsum_t sigsum, alpm_list_t **summary,
		gpgme_sigsum_t bit, 常量 字符 *value)
{
	如果(sigsum & bit) {
		*summary = alpm_list_add(*summary, (空 *)value);
	}
}

/**
 * Calculate a set of strings to represent the given GPGME signature summary
 * value. This is a bitmask so you may get any number of strings back.
 * @param sigsum a GPGME signature summary bitmask
 * @return the list of signature summary strings
 */
静态 alpm_list_t *list_sigsum(gpgme_sigsum_t sigsum)
{
	alpm_list_t *summary = NULL;
	/* The docs say this can be a bitmask...not sure I believe it, but we'll code
	 * for it anyway and show all possible flags in the returned string. */

	/* The signature is fully valid. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_VALID, "valid");
	/* The signature is good. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_GREEN, "green");
	/* The signature is bad. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_RED, "red");
	/* One key has been revoked. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_KEY_REVOKED, "key revoked");
	/* One key has expired. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_KEY_EXPIRED, "key expired");
	/* The signature has expired. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_SIG_EXPIRED, "sig expired");
	/* Can't verify: key missing. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_KEY_MISSING, "key missing");
	/* CRL not available. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_CRL_MISSING, "crl missing");
	/* Available CRL is too old. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_CRL_TOO_OLD, "crl too old");
	/* A policy was not met. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_BAD_POLICY, "bad policy");
	/* A system error occurred. */
	sigsum_test_bit(sigsum, &summary, GPGME_SIGSUM_SYS_ERROR, "sys error");
	/* Fallback case */
	如果(!sigsum) {
		summary = alpm_list_add(summary, (空 *)"(empty)");
	}
	返回 summary;
}

/**
 * Initialize the GPGME library.
 * This can be safely called multiple times; however it is not thread-safe.
 * @param handle the context handle
 * @return 0 on success, -1 on error
 */
静态 整数 init_gpgme(alpm_handle_t *handle)
{
	静态 整数 init = 0;
	常量 字符 *version, *sigdir;
	gpgme_error_t gpg_err;
	gpgme_engine_info_t enginfo;

	如果(init) {
		/* we already successfully initialized the library */
		返回 0;
	}

	sigdir = handle->gpgdir;

	如果(_alpm_access(handle, sigdir, "pubring.gpg", R_OK)
			|| _alpm_access(handle, sigdir, "trustdb.gpg", R_OK)) {
		handle->pm_errno = ALPM_ERR_NOT_A_FILE;
		_alpm_log(handle, ALPM_LOG_DEBUG, "Signature verification will fail!\n");
		_alpm_log(handle, ALPM_LOG_WARNING,
				_("Public keyring not found; have you run '%s'?\n"),
				"密钥管理 --init");
	}

	/* calling gpgme_check_version() returns the current version and runs
	 * some internal library setup code */
	version = gpgme_check_version(NULL);
	_alpm_log(handle, ALPM_LOG_DEBUG, "GPGME version: %s\n", version);
	gpgme_set_locale(NULL, LC_CTYPE, setlocale(LC_CTYPE, NULL));
#ifdef LC_MESSAGES
	gpgme_set_locale(NULL, LC_MESSAGES, setlocale(LC_MESSAGES, NULL));
#endif
	/* NOTE:
	 * The GPGME library installs a SIGPIPE signal handler automatically if
	 * the default signal handler is in use. The only time we set a handler
	 * for SIGPIPE is in dload.c, and we reset it when we are done. Given that
	 * we do this, we can let GPGME do its automagic. However, if we install
	 * a library-wide SIGPIPE handler, we will have to be careful.
	 */

	/* check for OpenPGP support (should be a no-brainer, but be safe) */
	gpg_err = gpgme_engine_check_version(GPGME_PROTOCOL_OpenPGP);
	CHECK_ERR();

	/* set and check engine information */
	gpg_err = gpgme_set_engine_info(GPGME_PROTOCOL_OpenPGP, NULL, sigdir);
	CHECK_ERR();
	gpg_err = gpgme_get_engine_info(&enginfo);
	CHECK_ERR();
	_alpm_log(handle, ALPM_LOG_DEBUG, "GPGME engine info: file=%s, home=%s\n",
			enginfo->file_name, enginfo->home_dir);

	init = 1;
	返回 0;

gpg_error:
	_alpm_log(handle, ALPM_LOG_ERROR, _("GPGME error: %s\n"), gpgme_strerror(gpg_err));
	RET_ERR(handle, ALPM_ERR_GPGME, -1);
}

/**
 * Determine if we have a key is known in our local keyring.
 * @param handle the context handle
 * @param fpr the fingerprint key ID to look up
 * @return 1 if key is known, 0 if key is unknown, -1 on error
 */
整数 _alpm_key_in_keychain(alpm_handle_t *handle, 常量 字符 *fpr)
{
	gpgme_error_t gpg_err;
	gpgme_ctx_t ctx = {0};
	gpgme_key_t key;
	整数 ret = -1;

	如果(alpm_list_find_str(handle->known_keys, fpr)) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "key %s found in cache\n", fpr);
		返回 1;
	}

	如果(init_gpgme(handle)) {
		/* pm_errno was set in gpgme_init() */
		跳转 error;
	}

	gpg_err = gpgme_new(&ctx);
	CHECK_ERR();

	_alpm_log(handle, ALPM_LOG_DEBUG, "looking up key %s locally\n", fpr);

	gpg_err = gpgme_get_key(ctx, fpr, &key, 0);
	如果(gpg_err_code(gpg_err) == GPG_ERR_EOF) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "key lookup failed, unknown key\n");
		ret = 0;
	} 否则 如果(gpg_err_code(gpg_err) == GPG_ERR_NO_ERROR) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "key lookup success, key exists\n");
		handle->known_keys = alpm_list_add(handle->known_keys, strdup(fpr));
		ret = 1;
	} 否则 {
		_alpm_log(handle, ALPM_LOG_DEBUG, "gpg error: %s\n", gpgme_strerror(gpg_err));
	}
	gpgme_key_unref(key);

gpg_error:
	gpgme_release(ctx);

error:
	返回 ret;
}

/**
 * Import a key from a Web Key Directory (WKD) into the local keyring using.
 * This requires GPGME to call the gpg binary.
 * @param handle the context handle
 * @param email the email address of the key to import
 * @param fpr the fingerprint key ID to look up (or NULL)
 * @return 0 on success, -1 on error
 */
静态 整数 key_import_wkd(alpm_handle_t *handle, 常量 字符 *email, 常量 字符 *fpr)
{
	gpgme_error_t gpg_err;
	gpgme_ctx_t ctx = {0};
	gpgme_keylist_mode_t mode;
	gpgme_key_t key;
	整数 ret = -1;

	gpg_err = gpgme_new(&ctx);
	CHECK_ERR();

	mode = gpgme_get_keylist_mode(ctx);
	mode |= GPGME_KEYLIST_MODE_LOCATE;
	gpg_err = gpgme_set_keylist_mode(ctx, mode);
	CHECK_ERR();

	_alpm_log(handle, ALPM_LOG_DEBUG, _("looking up key %s using WKD\n"), email);
	gpg_err = gpgme_get_key(ctx, email, &key, 0);
	如果(gpg_err_code(gpg_err) == GPG_ERR_NO_ERROR) {
		/* check if correct key was imported via WKD */
		如果(fpr && _alpm_key_in_keychain(handle, fpr)) {
			ret = 0;
		} 否则 {
			_alpm_log(handle, ALPM_LOG_DEBUG, "key lookup failed: WKD imported wrong fingerprint\n");
		}
	}
	gpgme_key_unref(key);

gpg_error:
	如果(ret != 0) {
		_alpm_log(handle, ALPM_LOG_DEBUG, _("gpg error: %s\n"), gpgme_strerror(gpg_err));
	}
	gpgme_release(ctx);
	返回 ret;
}

/**
 * Search for a GPG key on a keyserver.
 * This requires GPGME to call the gpg binary and have a keyserver previously
 * defined in a gpg.conf configuration file.
 * @param handle the context handle
 * @param fpr the fingerprint key ID to look up
 * @param pgpkey storage location for the given key if found
 * @return 1 on success, 0 on key not found, -1 on error
 */
静态 整数 key_search_keyserver(alpm_handle_t *handle, 常量 字符 *fpr,
		alpm_pgpkey_t *pgpkey)
{
	gpgme_error_t gpg_err;
	gpgme_ctx_t ctx = {0};
	gpgme_keylist_mode_t mode;
	gpgme_key_t key;
	整数 ret = -1;
	size_t fpr_len;
	字符 *full_fpr;

	/* gpg2 goes full retard here. For key searches ONLY, we need to prefix the
	 * key fingerprint with 0x, or the lookup will fail. */
	fpr_len = strlen(fpr);
	MALLOC(full_fpr, fpr_len + 3, RET_ERR(handle, ALPM_ERR_MEMORY, -1));
	sprintf(full_fpr, "0x%s", fpr);

	gpg_err = gpgme_new(&ctx);
	CHECK_ERR();

	mode = gpgme_get_keylist_mode(ctx);
	/* using LOCAL and EXTERN together doesn't work for GPG 1.X. Ugh. */
	mode &= ~GPGME_KEYLIST_MODE_LOCAL;
	mode |= GPGME_KEYLIST_MODE_EXTERN;
	gpg_err = gpgme_set_keylist_mode(ctx, mode);
	CHECK_ERR();

	_alpm_log(handle, ALPM_LOG_DEBUG, "looking up key %s remotely\n", fpr);

	gpg_err = gpgme_get_key(ctx, full_fpr, &key, 0);
	如果(gpg_err_code(gpg_err) == GPG_ERR_EOF) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "key lookup failed, unknown key\n");
		/* Try an alternate lookup using the 8 character fingerprint value, since
		 * busted-ass keyservers can't support lookups using subkeys with the full
		 * value as of now. This is why 2012 is not the year of PGP encryption. */
		如果(fpr_len > 8) {
			常量 字符 *short_fpr = memcpy(&full_fpr[fpr_len - 8], "0x", 2);
			_alpm_log(handle, ALPM_LOG_DEBUG,
					"looking up key %s remotely\n", short_fpr);
			gpg_err = gpgme_get_key(ctx, short_fpr, &key, 0);
			如果(gpg_err_code(gpg_err) == GPG_ERR_EOF) {
				_alpm_log(handle, ALPM_LOG_DEBUG, "key lookup failed, unknown key\n");
				ret = 0;
			}
		} 否则 {
			ret = 0;
		}
	}

	CHECK_ERR();

	/* should only get here if key actually exists */
	pgpkey->data = key;
	如果(key->subkeys->fpr) {
		pgpkey->fingerprint = key->subkeys->fpr;
	} 否则 {
		pgpkey->fingerprint = key->subkeys->keyid;
	}

	/* we are probably going to fail importing, but continue anyway... */
	如果(key->uids != NULL) {
		pgpkey->uid = key->uids->uid;
		pgpkey->name = key->uids->name;
		pgpkey->email = key->uids->email;
	}

	pgpkey->created = key->subkeys->timestamp;
	pgpkey->expires = key->subkeys->expires;
	pgpkey->length = key->subkeys->length;
	pgpkey->revoked = key->subkeys->revoked;
	/* Initialize with '?', this is overwritten unless public key
	 * algorithm is unknown. */
	pgpkey->pubkey_algo = '?';

	开关(key->subkeys->pubkey_algo) {
		情况 GPGME_PK_RSA:
		情况 GPGME_PK_RSA_E:
		情况 GPGME_PK_RSA_S:
			pgpkey->pubkey_algo = 'R';
			中断;

		情况 GPGME_PK_DSA:
			pgpkey->pubkey_algo = 'D';
			中断;

		情况 GPGME_PK_ELG_E:
		情况 GPGME_PK_ELG:
		情况 GPGME_PK_ECDSA:
		情况 GPGME_PK_ECDH:
/* value added in gpgme 1.23.0 */
#if GPGME_VERSION_NUMBER >= 0x011700
		情况 GPGME_PK_KYBER:
			中断;
#endif
/* value added in gpgme 1.5.0 */
#if GPGME_VERSION_NUMBER >= 0x010500
		情况 GPGME_PK_ECC:
#endif
/* value added in gpgme 1.7.0 */
#if GPGME_VERSION_NUMBER >= 0x010700
		情况 GPGME_PK_EDDSA:
#endif
			pgpkey->pubkey_algo = 'E';
			中断;
	}

	ret = 1;

	/* We do not want to add a default switch case above to receive
	 * compiler error on new public key algorithm in gpgme. So check
	 * here if we have a valid pubkey_algo. */
	如果 (pgpkey->pubkey_algo == '?') {
		_alpm_log(handle, ALPM_LOG_DEBUG,
			"unknown public key algorithm: %d\n", key->subkeys->pubkey_algo);
	}

gpg_error:
	如果(ret != 1) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "gpg error: %s\n", gpgme_strerror(gpg_err));
	}
	free(full_fpr);
	gpgme_release(ctx);
	返回 ret;
}

/**
 * Import a key into the local keyring.
 * @param handle the context handle
 * @param key the key to import, likely retrieved from #key_search_keyserver
 * @return 0 on success, -1 on error
 */
静态 整数 key_import_keyserver(alpm_handle_t *handle, alpm_pgpkey_t *key)
{
	gpgme_error_t gpg_err;
	gpgme_ctx_t ctx = {0};
	gpgme_key_t keys[2];
	gpgme_import_result_t result;
	整数 ret = -1;

	如果(_alpm_access(handle, handle->gpgdir, "pubring.gpg", W_OK)) {
		/* no chance of import succeeding if pubring isn't writable */
		_alpm_log(handle, ALPM_LOG_ERROR, _("keyring is not writable\n"));
		返回 -1;
	}

	gpg_err = gpgme_new(&ctx);
	CHECK_ERR();

	_alpm_log(handle, ALPM_LOG_DEBUG, "importing key\n");

	keys[0] = key->data;
	keys[1] = NULL;
	gpg_err = gpgme_op_import_keys(ctx, keys);
	CHECK_ERR();
	result = gpgme_op_import_result(ctx);
	/* we know we tried to import exactly one key, so check for this */
	如果(result->considered != 1 || !result->imports) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "could not import key, 0 results\n");
		ret = -1;
	} 否则 如果(result->imports->result != GPG_ERR_NO_ERROR) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "gpg error: %s\n", gpgme_strerror(gpg_err));
		ret = -1;
	} 否则 {
		ret = 0;
	}

gpg_error:
	gpgme_release(ctx);
	返回 ret;
}

/** Extract the email address from a user ID
 * @param uid the user ID to parse in the form "Example Name <email@address.invalid>"
 * @param email to hold email address
 * @return 0 on success, -1 on error
 */
静态 整数 email_from_uid(常量 字符 *uid, 字符 **email)
{
       字符 *start, *end;

       如果 (uid == NULL) {
               *email = NULL;
               返回 -1;
       }

       start = strrchr(uid, '<');
       如果(start) {
               end = strrchr(start, '>');
       }

       如果(start && end) {
               STRNDUP(*email, start+1, end-start-1, 返回 -1);
               返回 0;
       } 否则 {
               *email = NULL;
               返回 -1;
       }
}

/**
 * Import a key defined by a fingerprint into the local keyring.
 * @param handle the context handle
 * @param uid a user ID of the key to import
 * @param fpr the fingerprint key ID to import
 * @return 0 on success, -1 on error
 */
整数 _alpm_key_import(alpm_handle_t *handle, 常量 字符 *uid, 常量 字符 *fpr)
{
	整数 ret = -1;
	alpm_pgpkey_t fetch_key = {0};
	字符 *email;

	如果(_alpm_access(handle, handle->gpgdir, "pubring.gpg", W_OK)) {
		/* no chance of import succeeding if pubring isn't writable */
		_alpm_log(handle, ALPM_LOG_ERROR, _("keyring is not writable\n"));
		返回 -1;
	}


	alpm_question_import_key_t question = {
				.type = ALPM_QUESTION_IMPORT_KEY,
				.import = 0,
				.uid = uid,
				.fingerprint = fpr
			};
	QUESTION(handle, &question);

	如果(question.import) {
		/* Try to import the key from a WKD first */
		如果(email_from_uid(uid, &email) == 0) {
			ret = key_import_wkd(handle, email, fpr);
			free(email);
		}

		/* If importing from the WKD fails, fall back to keyserver lookup */
		如果(ret != 0) {
			如果(key_search_keyserver(handle, fpr, &fetch_key) == 1) {
				_alpm_log(handle, ALPM_LOG_DEBUG,
						_("key \"%s\" on keyserver\n"), fetch_key.uid);
				如果(key_import_keyserver(handle, &fetch_key) == 0) {
					ret = 0;
				} 否则 {
					_alpm_log(handle, ALPM_LOG_ERROR,
							_("key \"%s\" could not be imported\n"), fpr);
				}
			} 否则 {
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("key \"%s\" could not be looked up remotely\n"), fpr);
			}
		}
	}
	gpgme_key_unref(fetch_key.data);
	返回 ret;
}

/**
 * Check the PGP signature for the given file path.
 * If base64_sig is provided, it will be used as the signature data after
 * decoding. If base64_sig is NULL, expect a signature file next to path
 * (e.g. "%s.sig").
 *
 * The return value will be 0 if nothing abnormal happened during the signature
 * check, and -1 if an error occurred while checking signatures or if a
 * signature could not be found; pm_errno will be set. Note that "abnormal"
 * does not include a failed signature; the value in siglist should be checked
 * to determine if the signature(s) are good.
 * @param handle the context handle
 * @param path the full path to a file
 * @param base64_sig optional PGP signature data in base64 encoding
 * @param siglist a pointer to storage for signature results
 * @return 0 in normal cases, -1 if the something failed in the check process
 */
整数 _alpm_gpgme_checksig(alpm_handle_t *handle, 常量 字符 *path,
		常量 字符 *base64_sig, alpm_siglist_t *siglist)
{
	整数 ret = -1, sigcount;
	gpgme_error_t gpg_err = 0;
	gpgme_ctx_t ctx = {0};
	gpgme_data_t filedata = {0}, sigdata = {0};
	gpgme_verify_result_t verify_result;
	gpgme_signature_t gpgsig;
	字符 *sigpath = NULL;
	无符号 字符 *decoded_sigdata = NULL;
	FILE *file = NULL, *sigfile = NULL;

	如果(!path || _alpm_access(handle, NULL, path, R_OK) != 0) {
		RET_ERR(handle, ALPM_ERR_NOT_A_FILE, -1);
	}

	如果(!siglist) {
		RET_ERR(handle, ALPM_ERR_WRONG_ARGS, -1);
	}
	siglist->count = 0;

	如果(!base64_sig) {
		sigpath = _alpm_sigpath(handle, path);
		如果(_alpm_access(handle, NULL, sigpath, R_OK) != 0
				|| (sigfile = fopen(sigpath, "rb")) == NULL) {
			_alpm_log(handle, ALPM_LOG_DEBUG, "sig path %s could not be opened\n",
					sigpath);
			GOTO_ERR(handle, ALPM_ERR_SIG_MISSING, error);
		}
	}

	/* does the file we are verifying exist? */
	file = fopen(path, "rb");
	如果(file == NULL) {
		GOTO_ERR(handle, ALPM_ERR_NOT_A_FILE, error);
	}

	如果(init_gpgme(handle)) {
		/* pm_errno was set in gpgme_init() */
		跳转 error;
	}

	_alpm_log(handle, ALPM_LOG_DEBUG, "checking signature for %s\n", path);

	gpg_err = gpgme_new(&ctx);
	CHECK_ERR();

	/* create our necessary data objects to verify the signature */
	gpg_err = gpgme_data_new_from_stream(&filedata, file);
	CHECK_ERR();

	/* next create data object for the signature */
	如果(base64_sig) {
		/* memory-based, we loaded it from a sync DB */
		size_t data_len;
		整数 decode_ret = alpm_decode_signature(base64_sig,
				&decoded_sigdata, &data_len);
		如果(decode_ret) {
			GOTO_ERR(handle, ALPM_ERR_SIG_INVALID, error);
		}
		gpg_err = gpgme_data_new_from_mem(&sigdata,
				(字符 *)decoded_sigdata, data_len, 0);
	} 否则 {
		/* file-based, it is on disk */
		gpg_err = gpgme_data_new_from_stream(&sigdata, sigfile);
	}
	CHECK_ERR();

	/* here's where the magic happens */
	gpg_err = gpgme_op_verify(ctx, sigdata, filedata, NULL);
	CHECK_ERR();
	verify_result = gpgme_op_verify_result(ctx);
	CHECK_ERR();
	如果(!verify_result || !verify_result->signatures) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "no signatures returned\n");
		GOTO_ERR(handle, ALPM_ERR_SIG_MISSING, gpg_error);
	}
	循环(gpgsig = verify_result->signatures, sigcount = 0;
			gpgsig; gpgsig = gpgsig->next, sigcount++);
	_alpm_log(handle, ALPM_LOG_DEBUG, "%d signatures returned\n", sigcount);

	CALLOC(siglist->results, sigcount, 大小(alpm_sigresult_t),
			GOTO_ERR(handle, ALPM_ERR_MEMORY, gpg_error));
	siglist->count = sigcount;

	循环(gpgsig = verify_result->signatures, sigcount = 0; gpgsig;
			gpgsig = gpgsig->next, sigcount++) {
		alpm_list_t *summary_list, *summary;
		alpm_sigstatus_t status;
		alpm_sigvalidity_t validity;
		gpgme_key_t key;
		alpm_sigresult_t *result;

		_alpm_log(handle, ALPM_LOG_DEBUG, "fingerprint: %s\n", gpgsig->fpr);
		summary_list = list_sigsum(gpgsig->summary);
		循环(summary = summary_list; summary; summary = summary->next) {
			_alpm_log(handle, ALPM_LOG_DEBUG, "summary: %s\n", (常量 字符 *)summary->data);
		}
		alpm_list_free(summary_list);
		_alpm_log(handle, ALPM_LOG_DEBUG, "status: %s\n", gpgme_strerror(gpgsig->status));
		_alpm_log(handle, ALPM_LOG_DEBUG, "timestamp: %lu\n", gpgsig->timestamp);

		如果((time_t)gpgsig->timestamp > time(NULL)) {
			_alpm_log(handle, ALPM_LOG_DEBUG,
					"signature timestamp is greater than system time.\n");
		}

		_alpm_log(handle, ALPM_LOG_DEBUG, "exp_timestamp: %lu\n", gpgsig->exp_timestamp);
		_alpm_log(handle, ALPM_LOG_DEBUG, "validity: %s; reason: %s\n",
				string_validity(gpgsig->validity),
				gpgme_strerror(gpgsig->validity_reason));

		result = siglist->results + sigcount;
		gpg_err = gpgme_get_key(ctx, gpgsig->fpr, &key, 0);
		如果(gpg_err_code(gpg_err) == GPG_ERR_EOF) {
			_alpm_log(handle, ALPM_LOG_DEBUG, "key lookup failed, unknown key\n");
			gpg_err = GPG_ERR_NO_ERROR;
			/* we dupe the fpr in this case since we have no key to point at */
			STRDUP(result->key.fingerprint, gpgsig->fpr,
					GOTO_ERR(handle, ALPM_ERR_MEMORY, gpg_error));
		} 否则 {
			CHECK_ERR();
			如果(key->uids) {
				result->key.data = key;
				result->key.fingerprint = key->subkeys->fpr;
				result->key.uid = key->uids->uid;
				result->key.name = key->uids->name;
				result->key.email = key->uids->email;
				result->key.created = key->subkeys->timestamp;
				result->key.expires = key->subkeys->expires;
				_alpm_log(handle, ALPM_LOG_DEBUG,
						"key: %s, %s, owner_trust %s, disabled %d\n",
						key->subkeys->fpr, key->uids->uid,
						string_validity(key->owner_trust), key->disabled);
			}
		}

		开关(gpg_err_code(gpgsig->status)) {
			/* good cases */
			情况 GPG_ERR_NO_ERROR:
				status = ALPM_SIGSTATUS_VALID;
				中断;
			情况 GPG_ERR_KEY_EXPIRED:
				status = ALPM_SIGSTATUS_KEY_EXPIRED;
				中断;
			/* bad cases */
			情况 GPG_ERR_SIG_EXPIRED:
				status = ALPM_SIGSTATUS_SIG_EXPIRED;
				中断;
			情况 GPG_ERR_NO_PUBKEY:
				status = ALPM_SIGSTATUS_KEY_UNKNOWN;
				中断;
			情况 GPG_ERR_BAD_SIGNATURE:
			默认:
				status = ALPM_SIGSTATUS_INVALID;
				中断;
		}
		/* special case: key disabled is not returned in above status code */
		如果(result->key.data && key->disabled) {
			status = ALPM_SIGSTATUS_KEY_DISABLED;
		}

		开关(gpgsig->validity) {
			情况 GPGME_VALIDITY_ULTIMATE:
			情况 GPGME_VALIDITY_FULL:
				validity = ALPM_SIGVALIDITY_FULL;
				中断;
			情况 GPGME_VALIDITY_MARGINAL:
				validity = ALPM_SIGVALIDITY_MARGINAL;
				中断;
			情况 GPGME_VALIDITY_NEVER:
				validity = ALPM_SIGVALIDITY_NEVER;
				中断;
			情况 GPGME_VALIDITY_UNKNOWN:
			情况 GPGME_VALIDITY_UNDEFINED:
			默认:
				validity = ALPM_SIGVALIDITY_UNKNOWN;
				中断;
		}

		result->status = status;
		result->validity = validity;
	}

	ret = 0;

gpg_error:
	gpgme_data_release(sigdata);
	gpgme_data_release(filedata);
	gpgme_release(ctx);

error:
	如果(sigfile) {
		fclose(sigfile);
	}
	如果(file) {
		fclose(file);
	}
	FREE(sigpath);
	FREE(decoded_sigdata);
	如果(gpg_err_code(gpg_err) != GPG_ERR_NO_ERROR) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("GPGME error: %s\n"), gpgme_strerror(gpg_err));
		RET_ERR(handle, ALPM_ERR_GPGME, -1);
	}
	返回 ret;
}

#else /* HAVE_LIBGPGME */
整数 _alpm_key_in_keychain(alpm_handle_t *handle, 常量 字符 UNUSED *fpr)
{
	handle->pm_errno = ALPM_ERR_MISSING_CAPABILITY_SIGNATURES;
	返回 -1;
}

整数 _alpm_key_import(alpm_handle_t *handle, 常量 字符 UNUSED *uid,
		常量 字符 UNUSED *fpr)
{
	handle->pm_errno = ALPM_ERR_MISSING_CAPABILITY_SIGNATURES;
	返回 -1;
}

整数 _alpm_gpgme_checksig(alpm_handle_t *handle, 常量 字符 UNUSED *path,
		常量 字符 UNUSED *base64_sig, alpm_siglist_t *siglist)
{
	siglist->count = 0;
	handle->pm_errno = ALPM_ERR_MISSING_CAPABILITY_SIGNATURES;
	返回 -1;
}
#endif /* HAVE_LIBGPGME */

/**
 * Form a signature path given a file path.
 * Caller must free the result.
 * @param handle the context handle
 * @param path the full path to a file
 * @return the path with '.sig' appended, NULL on errors
 */
字符 *_alpm_sigpath(alpm_handle_t *handle, 常量 字符 *path)
{
	字符 *sigpath;
	size_t len;

	如果(!path) {
		返回 NULL;
	}
	len = strlen(path) + 5;
	CALLOC(sigpath, len, 大小(字符), RET_ERR(handle, ALPM_ERR_MEMORY, NULL));
	sprintf(sigpath, "%s.sig", path);
	返回 sigpath;
}

/**
 * Helper for checking the PGP signature for the given file path.
 * This wraps #_alpm_gpgme_checksig in a slightly friendlier manner to simplify
 * handling of optional signatures and marginal/unknown trust levels and
 * handling the correct error code return values.
 * @param handle the context handle
 * @param path the full path to a file
 * @param base64_sig optional PGP signature data in base64 encoding
 * @param optional whether signatures are optional (e.g., missing OK)
 * @param marginal whether signatures with marginal trust are acceptable
 * @param unknown whether signatures with unknown trust are acceptable
 * @param sigdata a pointer to storage for signature results
 * @return 0 on success, -1 on error (consult pm_errno or sigdata)
 */
整数 _alpm_check_pgp_helper(alpm_handle_t *handle, 常量 字符 *path,
		常量 字符 *base64_sig, 整数 optional, 整数 marginal, 整数 unknown,
		alpm_siglist_t **sigdata)
{
	alpm_siglist_t *siglist;
	整数 ret;

	CALLOC(siglist, 1, 大小(alpm_siglist_t),
			RET_ERR(handle, ALPM_ERR_MEMORY, -1));

	ret = _alpm_gpgme_checksig(handle, path, base64_sig, siglist);
	如果(ret && handle->pm_errno == ALPM_ERR_SIG_MISSING) {
		如果(optional) {
			_alpm_log(handle, ALPM_LOG_DEBUG, "missing optional signature\n");
			handle->pm_errno = ALPM_ERR_OK;
			ret = 0;
		} 否则 {
			_alpm_log(handle, ALPM_LOG_DEBUG, "missing required signature\n");
			/* ret will already be -1 */
		}
	} 否则 如果(ret) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "signature check failed\n");
		/* ret will already be -1 */
	} 否则 {
		size_t num;
		循环(num = 0; !ret && num < siglist->count; num++) {
			开关(siglist->results[num].status) {
				情况 ALPM_SIGSTATUS_VALID:
				情况 ALPM_SIGSTATUS_KEY_EXPIRED:
					_alpm_log(handle, ALPM_LOG_DEBUG, "signature is valid\n");
					开关(siglist->results[num].validity) {
						情况 ALPM_SIGVALIDITY_FULL:
							_alpm_log(handle, ALPM_LOG_DEBUG, "signature is fully trusted\n");
							中断;
						情况 ALPM_SIGVALIDITY_MARGINAL:
							_alpm_log(handle, ALPM_LOG_DEBUG, "signature is marginal trust\n");
							如果(!marginal) {
								ret = -1;
							}
							中断;
						情况 ALPM_SIGVALIDITY_UNKNOWN:
							_alpm_log(handle, ALPM_LOG_DEBUG, "signature is unknown trust\n");
							如果(!unknown) {
								ret = -1;
							}
							中断;
						情况 ALPM_SIGVALIDITY_NEVER:
							_alpm_log(handle, ALPM_LOG_DEBUG, "signature should never be trusted\n");
							ret = -1;
							中断;
					}
					中断;
				情况 ALPM_SIGSTATUS_SIG_EXPIRED:
				情况 ALPM_SIGSTATUS_KEY_UNKNOWN:
				情况 ALPM_SIGSTATUS_KEY_DISABLED:
				情况 ALPM_SIGSTATUS_INVALID:
					_alpm_log(handle, ALPM_LOG_DEBUG, "signature is not valid\n");
					ret = -1;
					中断;
			}
		}
	}

	如果(sigdata) {
		*sigdata = siglist;
	} 否则 {
		alpm_siglist_cleanup(siglist);
		free(siglist);
	}

	返回 ret;
}

/**
 * Examine a signature result list and take any appropriate or necessary
 * actions. This may include asking the user to import a key or simply printing
 * helpful failure messages so the user can take action out of band.
 * @param handle the context handle
 * @param identifier a friendly name for the signed resource; usually a
 * database or package name
 * @param siglist a pointer to storage for signature results
 * @param optional whether signatures are optional (e.g., missing OK)
 * @param marginal whether signatures with marginal trust are acceptable
 * @param unknown whether signatures with unknown trust are acceptable
 * @return 0 if all signatures are OK, -1 on errors, 1 if we should retry the
 * validation process
 */
整数 _alpm_process_siglist(alpm_handle_t *handle, 常量 字符 *identifier,
		alpm_siglist_t *siglist, 整数 optional, 整数 marginal, 整数 unknown)
{
	size_t i;
	整数 retry = 0;

	如果(!optional && siglist->count == 0) {
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("%s: missing required signature\n"), identifier);
	}

	循环(i = 0; i < siglist->count; i++) {
		alpm_sigresult_t *result = siglist->results + i;
		常量 字符 *name = result->key.uid ? result->key.uid : result->key.fingerprint;
		开关(result->status) {
			情况 ALPM_SIGSTATUS_VALID:
			情况 ALPM_SIGSTATUS_KEY_EXPIRED:
				开关(result->validity) {
					情况 ALPM_SIGVALIDITY_FULL:
						中断;
					情况 ALPM_SIGVALIDITY_MARGINAL:
						如果(!marginal) {
							_alpm_log(handle, ALPM_LOG_ERROR,
									_("%s: signature from \"%s\" is marginal trust\n"),
									identifier, name);
							/* QUESTION(handle, ALPM_QUESTION_EDIT_KEY_TRUST, &result->key, NULL, NULL, &answer); */
						}
						中断;
					情况 ALPM_SIGVALIDITY_UNKNOWN:
						如果(!unknown) {
							_alpm_log(handle, ALPM_LOG_ERROR,
									_("%s: signature from \"%s\" is unknown trust\n"),
									identifier, name);
							/* QUESTION(handle, ALPM_QUESTION_EDIT_KEY_TRUST, &result->key, NULL, NULL, &answer); */
						}
						中断;
					情况 ALPM_SIGVALIDITY_NEVER:
						_alpm_log(handle, ALPM_LOG_ERROR,
								_("%s: signature from \"%s\" should never be trusted\n"),
								identifier, name);
						中断;
				}
				中断;
			情况 ALPM_SIGSTATUS_KEY_UNKNOWN:
				/* ensure this key is still actually unknown; we may have imported it
				 * on an earlier call to this function. */
				如果(_alpm_key_in_keychain(handle, result->key.fingerprint) == 1) {
					中断;
				}
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("%s: key \"%s\" is unknown\n"), identifier, name);

				如果(_alpm_key_import(handle, result->key.uid, result->key.fingerprint) == 0) {
					retry = 1;
				}

				中断;
			情况 ALPM_SIGSTATUS_KEY_DISABLED:
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("%s: key \"%s\" is disabled\n"), identifier, name);
				中断;
			情况 ALPM_SIGSTATUS_SIG_EXPIRED:
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("%s: signature from \"%s\" is expired\n"), identifier, name);
				中断;
			情况 ALPM_SIGSTATUS_INVALID:
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("%s: signature from \"%s\" is invalid\n"),
						identifier, name);
				中断;
		}
	}

	返回 retry;
}

整数 SYMEXPORT alpm_pkg_check_pgp_signature(alpm_pkg_t *pkg,
		alpm_siglist_t *siglist)
{
	ASSERT(pkg != NULL, 返回 -1);
	ASSERT(siglist != NULL, RET_ERR(pkg->handle, ALPM_ERR_WRONG_ARGS, -1));
	pkg->handle->pm_errno = ALPM_ERR_OK;

	返回 _alpm_gpgme_checksig(pkg->handle, pkg->filename,
			pkg->base64_sig, siglist);
}

整数 SYMEXPORT alpm_db_check_pgp_signature(alpm_db_t *db,
		alpm_siglist_t *siglist)
{
	ASSERT(db != NULL, 返回 -1);
	ASSERT(siglist != NULL, RET_ERR(db->handle, ALPM_ERR_WRONG_ARGS, -1));
	db->handle->pm_errno = ALPM_ERR_OK;

	返回 _alpm_gpgme_checksig(db->handle, _alpm_db_path(db), NULL, siglist);
}

整数 SYMEXPORT alpm_siglist_cleanup(alpm_siglist_t *siglist)
{
	ASSERT(siglist != NULL, 返回 -1);
	size_t num;
	循环(num = 0; num < siglist->count; num++) {
		alpm_sigresult_t *result = siglist->results + num;
		如果(result->key.data) {
#ifdef HAVE_LIBGPGME
			gpgme_key_unref(result->key.data);
#endif
		} 否则 {
			free(result->key.fingerprint);
		}
	}
	如果(siglist->count) {
		free(siglist->results);
	}
	siglist->results = NULL;
	siglist->count = 0;
	返回 0;
}

/* Check to avoid out of boundary reads */
静态 size_t length_check(size_t length, size_t position, size_t a,
		alpm_handle_t *handle, 常量 字符 *identifier)
{
	如果( a == 0 || position > length || length - position <= a) {
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("%s: signature format error\n"), identifier);
		返回 -1;
	} 否则 {
		返回 0;
	}
}

静态 整数 parse_subpacket(alpm_handle_t *handle, 常量 字符 *identifier,
		常量 无符号 字符 *sig, 常量 size_t len, 常量 size_t pos,
		常量 size_t plen, alpm_list_t **keys)
{
		size_t slen;
		size_t spos = pos;

		当(spos < pos + plen) {
			如果(sig[spos] < 192) {
				slen = sig[spos];
				spos = spos + 1;
			} 否则 如果(sig[spos] < 255) {
				如果(length_check(len, spos, 2, handle, identifier) != 0){
					返回 -1;
				}
				slen = ((sig[spos] - 192) << 8) + sig[spos + 1] + 192;
				spos = spos + 2;
			} 否则 {
				如果(length_check(len, spos, 5, handle, identifier) != 0) {
					返回 -1;
				}
				slen = (sig[spos + 1] << 24) | (sig[spos + 2] << 16) | (sig[spos + 3] << 8) | sig[spos + 4];
				spos = spos + 5;
			}
			如果(sig[spos] == 16) {
				/* issuer key ID */
				字符 key[17];
				size_t i;
				如果(length_check(len, spos, 8, handle, identifier) != 0) {
					返回 -1;
				}
				循环 (i = 0; i < 8; i++) {
					sprintf(&key[i * 2], "%02X", sig[spos + i + 1]);
				}
				*keys = alpm_list_add(*keys, strdup(key));
				中断;
			}
			如果(length_check(len, spos, slen, handle, identifier) != 0) {
				返回 -1;
			}
			spos = spos + slen;
		}
		返回 0;
}

整数 SYMEXPORT alpm_extract_keyid(alpm_handle_t *handle, 常量 字符 *identifier,
		常量 无符号 字符 *sig, 常量 size_t len, alpm_list_t **keys)
{
	size_t pos, blen, hlen, ulen;
	pos = 0;

	当(pos < len) {
		如果(!(sig[pos] & 0x80)) {
			_alpm_log(handle, ALPM_LOG_ERROR,
					_("%s: signature format error\n"), identifier);
			返回 -1;
		}

		如果(sig[pos] & 0x40) {
			/* new packet format */
			如果(length_check(len, pos, 1, handle, identifier) != 0) {
				返回 -1;
			}
			pos = pos + 1;

			如果(sig[pos] < 192) {
				如果(length_check(len, pos, 1, handle, identifier) != 0) {
					返回 -1;
				}
				blen = sig[pos];
				pos = pos + 1;
			} 否则 如果 (sig[pos] < 224) {
				如果(length_check(len, pos, 2, handle, identifier) != 0) {
					返回 -1;
				}
				blen = ((sig[pos] - 192) << 8) + sig[pos + 1] + 192;
				pos = pos + 2;
			} 否则 如果 (sig[pos] == 255) {
				如果(length_check(len, pos, 5, handle, identifier)) {
					返回 -1;
				}
				blen = (sig[pos + 1] << 24) | (sig[pos + 2] << 16) | (sig[pos + 3] << 8) | sig[pos + 4];
				pos = pos + 5;
			} 否则 {
				/* partial body length not supported */
				_alpm_log(handle, ALPM_LOG_ERROR,
					_("%s: unsupported signature format\n"), identifier);
				返回 -1;
			}
		} 否则 {
			/* old package format */
			开关(sig[pos] & 0x03) {
				情况 0:
					如果(length_check(len, pos, 2, handle, identifier) != 0) {
						返回 -1;
					}
					blen = sig[pos + 1];
					pos = pos + 2;
					中断;

				情况 1:
					如果(length_check(len, pos, 3, handle, identifier) != 0) {
						返回 -1;
					}
					blen = (sig[pos + 1] << 8) | sig[pos + 2];
					pos = pos + 3;
					中断;

				情况 2:
					如果(length_check(len, pos, 5, handle, identifier) != 0) {
						返回 -1;
					}
					blen = (sig[pos + 1] << 24) | (sig[pos + 2] << 16) | (sig[pos + 3] << 8) | sig[pos + 4];
					pos = pos + 5;
					中断;

				情况 3:
					/* partial body length not supported */
					_alpm_log(handle, ALPM_LOG_ERROR,
						_("%s: unsupported signature format\n"), identifier);
					返回 -1;
			}
		}

		如果(sig[pos] != 4) {
			/* only support version 4 signature packet format */
			_alpm_log(handle, ALPM_LOG_ERROR,
					_("%s: unsupported signature format\n"), identifier);
			返回 -1;
		}
		如果(sig[pos + 1] != 0x00) {
			/* not a signature of a binary document */
			_alpm_log(handle, ALPM_LOG_ERROR,
					_("%s: signature format error\n"), identifier);
			返回 -1;
		}
		pos = pos + 4;

		/* pos got changed above, so an explicit check is necessary
		 * check for 2 as that catches another some lines down */
		如果(length_check(len, pos, 2, handle, identifier)) {
			返回 -1;
		}
		hlen = (sig[pos] << 8) | sig[pos + 1];
		如果(length_check(len, pos, hlen + 2, handle, identifier) != 0) {
			返回 -1;
		}
		pos = pos + 2;

		如果(parse_subpacket(handle, identifier, sig, len, pos, hlen, keys) == -1) {
			返回 -1;
		}
		pos = pos + hlen;

		ulen = (sig[pos] << 8) | sig[pos + 1];
		如果(length_check(len, pos, ulen + 2, handle, identifier) != 0) {
			返回 -1;
		}
		pos = pos + 2;

		如果(parse_subpacket(handle, identifier, sig, len, pos, ulen, keys) == -1) {
			返回 -1;
		}
		pos = pos + (blen - hlen - 8);
	}

	返回 0;
}
