/* netdb.cc: network database related routines.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdio.h>
#include <stdlib.h>
#include <netdb.h>
#include <shared_info.h>

/* Locate and open a system network database file.  relative_path
 should be one of the following values:
 "protocol"
 "services"
 "networks"
 "hosts"

 It is the callers responsibility to close the file.  */
静态 FILE *
open_system_file (常量 字符 *relative_path)
{
  /* system dir path is never longer. */
  字符 win32_name[MAX_PATH];

  user_shared->warned_msdos = 真;
  sys_wcstombs (win32_name, MAX_PATH, windows_system_directory);
  strcat (win32_name, "drivers\\etc\\");
  strcat (win32_name, relative_path);
  FILE *result = fopen (win32_name, "rt");
  debug_printf ("handle to netdb file %s: %p", win32_name, result);
  返回 result;
}

内联 静态 FILE *
open_protocol_file ()
{
  返回 open_system_file ("protocol");
}

/* Wrapper for open_system_file(), fixing the constant name
"services".  Returns the open file. */
内联 静态 FILE *
open_services_file ()
{
  返回 open_system_file ("services");
}

/* Read an entire line up till the next \n character.  Memory for the
line is dynamically allocated, and the caller must call free() to
deallocate it.  When the end of file is reached, NULL is returned.  */
静态 字符 *
get_entire_line (FILE *fd)
{
  静态 常量 整数 BUFF_SIZE = 1024;
  结构体 line_fragment
  {
    字符 buffer[BUFF_SIZE];
    line_fragment *next;
  };

  line_fragment *fragment_list_head = NULL;
  line_fragment *fragment = NULL;
  整数 fragment_count = 0;
  字符 *result;

  做
    {
      line_fragment *new_fragment = (line_fragment *) malloc (大小 (line_fragment));
      paranoid_printf ("line fragment allocated %p", new_fragment);
      如果 (!fragment_list_head)
	fragment_list_head = new_fragment;
      如果 (fragment)
	fragment->next = new_fragment;
      fragment = new_fragment;
      fragment->next = NULL;
      *fragment->buffer = '\0';
      result = fgets (fragment->buffer, BUFF_SIZE, fd);
      ++fragment_count;
    }
  当 (result && !strchr (fragment->buffer, '\n'));

  如果 (*fragment_list_head->buffer != '\0')
    {
      字符 *concatenated_line = (字符 *) calloc (fragment_count * BUFF_SIZE , 大小 (字符));
      paranoid_printf ("concatenated line allocated %p", concatenated_line);
      *concatenated_line = '\0';
      fragment = fragment_list_head;
      当 (fragment != NULL)
	{
	  line_fragment *previous = fragment;
	  strcat (concatenated_line, fragment->buffer);
	  fragment = fragment->next;
	  free (previous);
	}
      返回 concatenated_line;
    }
  否则
    {
      fragment = fragment_list_head;
      当 (fragment != NULL)
	{
	  line_fragment *previous = fragment;
	  fragment = fragment->next;
	  free (previous);
	}
      返回 NULL;
    }
}

/* Characters representing whitespace.  Used by parse_* routines to
delimit tokens.  */
静态 常量 字符 *SPACE = " \t\n\r\f";

/* Parse a list aliases from a network database file.  Returns a
char** structure terminated by a NULL. */
静态 空
parse_alias_list (字符 ***aliases, 字符 **lasts)
{
  结构体 alias_t
  {
    字符 *alias_name;
    alias_t *next;
  };
  alias_t *alias_list_head = NULL, *alias_list_tail = NULL;
  字符 *alias;
  整数 alias_count = 0;
  alias = strtok_r (NULL, SPACE, lasts);

  当 (alias)
    {
      ++alias_count;
      alias_t *new_alias = (alias_t *) malloc (大小 (alias_t));
      paranoid_printf ("new alias alloc %p", new_alias);
      如果 (!alias_list_head)
	alias_list_head = new_alias;
      如果 (alias_list_tail)
	alias_list_tail->next = new_alias;
      new_alias->next = NULL;
      new_alias->alias_name = alias;
      alias_list_tail = new_alias;
      alias = strtok_r (NULL, SPACE, lasts);
    }

  *aliases = (字符**) calloc (alias_count + 1, 大小 (字符 *));
  paranoid_printf ("aliases alloc %p", *aliases);

  字符 **current_entry = *aliases;
  当 (alias_list_head)
    {
      alias_t *previous = alias_list_head;
      *current_entry = strdup (alias_list_head->alias_name);
      paranoid_printf ("*current entry strdup %p", *current_entry);
      alias_list_head = alias_list_head->next;
      free (previous);
      ++current_entry;
    }

  *current_entry = NULL;
}

/* Read the next line from svc_file, and parse it into the structure
pointed to by sep.  sep can point to stack or static data, but it's
members will be overwritten with pointers to dynamically allocated
heap data accommodating parsed data.  It is the responsibility of the
caller to free up the allocated structures. The function returns true
to indicate that a line was successfully read and parsed.  False is
used to indicate that no more lines can be read and parsed.  This
should also interpreted as end of file. */
静态 布尔类型
parse_services_line (FILE *svc_file, 结构体 servent *sep)
{
  字符 *line;
  当 ((line = get_entire_line (svc_file)))
    {
      字符 *name, *port, *protocol, *lasts;

      line[strcspn (line, "#")] = '\0'; // truncate at comment marker.
      name = strtok_r (line, SPACE, &lasts);
      如果 (!name)
	{
	  free (line);
	  继续;
	}
      port = strtok_r (NULL, SPACE, &lasts);
      protocol = strchr (port, '/');
      *protocol++ = '\0';
      sep->s_name = strdup (name);
      paranoid_printf ("sep->s_name strdup %p", sep->s_name);
      sep->s_port = htons (atoi (port));
      sep->s_proto = strdup (protocol);
      paranoid_printf ("sep->s_proto strdup %p", sep->s_proto);
      /* parse_alias_list relies on side effects.  Read the comments
	 for that function.*/
      parse_alias_list (& sep->s_aliases, &lasts);
      free (line);
      返回 真;
    }
  返回 假;
}

静态 FILE *svc_file = NULL;
静态 长整型 整数 svc_read_pos = 0;
静态 结构体 servent current_servent;

/* Steps through a struct servent, and frees all of the internal
structures.*/
静态 空
free_servent (结构体 servent *sep)
{
  free (sep->s_name);
  free (sep->s_proto);
  字符 ** current = sep->s_aliases;
  当 (current && *current)
    {
      free (*current);
      ++current;
    }
  free (sep->s_aliases);
  sep->s_name = NULL;
  sep->s_port = 0;
  sep->s_proto = NULL;
  sep->s_aliases = NULL;
}

外部 "C" 空
cygwin_setservent (整数 stay_open)
{
  如果 (svc_file)
    fclose (svc_file);
  如果 (stay_open)
    svc_file = open_services_file ();
  free_servent (&current_servent);
  svc_read_pos = 0;
  syscall_printf ("setservent (%d)", stay_open);
}

外部 "C" 结构体 servent *
cygwin_getservent (空)
{
  FILE *fd;
  如果 (svc_file)
    fd = svc_file;
  否则
    {
      fd = open_services_file ();
      如果 (!fd)
	{
	  syscall_printf ("%p = getservent()", NULL);
	  返回 NULL;
	}
      fseek (fd, svc_read_pos, SEEK_SET);
    }
  free_servent (&current_servent);
  布尔类型 found = parse_services_line (fd, &current_servent);
  如果 (!svc_file)
    {
      svc_read_pos = ftell (fd);
      fclose (fd);
    }
  结构体 servent *result;
  如果 (found)
    result = &current_servent;
  否则
    result = NULL;
  syscall_printf ("%p = getservent()", result);
  返回 result;
}

外部 "C" 空
cygwin_endservent (空)
{
  如果 (svc_file)
    {
      fclose (svc_file);
      svc_file = NULL;
    }
  free_servent (&current_servent);
  svc_read_pos = 0;
  syscall_printf ("endservent ()");
}

/* Read the next line from proto_file, and parse it into the structure
pointed to by pep.  pep can point to stack or static data, but it's
members will be overwritten with pointers to dynamically allocated
heap data accommodating parsed data.  It is the responsibility of the
caller to free up the allocated structures. The function returns true
to indicate that a line was successfully read and parsed.  False is
used to indicate that no more lines can be read and parsed.  This
should also interpreted as end of file. */
静态 布尔类型
parse_protocol_line (FILE *proto_file, 结构体 protoent *pep)
{
  字符 *line;
  当 ((line = get_entire_line (proto_file)))
    {
      字符 *name, *protocol, *lasts;

      line[strcspn (line, "#")] = '\0'; // truncate at comment marker.
      name = strtok_r (line, SPACE, &lasts);
      如果 (!name)
	{
	  free (line);
	  继续;
	}
      protocol = strtok_r (NULL, SPACE, &lasts);
      pep->p_name = strdup (name);
      paranoid_printf ("pep->p_name strdup %p", pep->p_name);
      pep->p_proto = atoi (protocol);
      /* parse_alias_list relies on side effects.  Read the comments
	 for that function.*/
      parse_alias_list (& pep->p_aliases, &lasts);
      free (line);
      返回 真;
    }
  返回 假;
}

静态 FILE *proto_file = NULL;
静态 长整型 整数 proto_read_pos = 0;
静态 结构体 protoent current_protoent;

/* Steps through a struct protoent, and frees all the internal
structures.  */
静态 空
free_protoent (结构体 protoent *pep)
{
  free (pep->p_name);
  字符 ** current = pep->p_aliases;
  当 (current && *current)
    {
      free (*current);
      ++current;
    }
  free (pep->p_aliases);
  pep->p_name = NULL;
  pep->p_proto = 0;
  pep->p_aliases = NULL;
}

外部 "C" 空
cygwin_setprotoent (整数 stay_open)
{
  如果 (proto_file)
    fclose (proto_file);

  如果 (stay_open)
    proto_file = open_protocol_file ();

  free_protoent (&current_protoent);
  proto_read_pos = 0;
  syscall_printf ("setprotoent (%d)", stay_open);
}

外部 "C" 结构体 protoent *
cygwin_getprotoent (空)
{
  FILE *fd;

  如果 (proto_file)
    fd = proto_file;
  否则
    {
      fd = open_protocol_file ();
      如果 (!fd)
	{
	  syscall_printf ("%p = getprotoent()", NULL);
	  返回 NULL;
	}
      fseek (fd, proto_read_pos, SEEK_SET);
    }
  free_protoent (&current_protoent);

  布尔类型 found = parse_protocol_line (fd, &current_protoent);
  如果 (!proto_file)
    {
      proto_read_pos = ftell (fd);
      fclose (fd);
    }

  结构体 protoent *result;
  如果 (found)
    result =  &current_protoent;
  否则
    result =  NULL;

  syscall_printf ("%p = getprotoent()", result);
  返回 result;
}

外部 "C" 空
cygwin_endprotoent (空)
{
  如果 (proto_file)
    {
      fclose (proto_file);
      proto_file = NULL;
    }

  free_protoent (&current_protoent);
  proto_read_pos = 0;
  syscall_printf ("endprotoent ()");
}
