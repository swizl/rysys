#include <stdio.h>
#include <string.h>

char *ctermid(char *s)
{
	return s ? strcpy(s, "/设备/tty") : "/设备/tty";
}
