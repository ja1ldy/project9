
#include <sys/utsname.h>
#ifdef P9_WMAKER_CONFIG_H
#include <string.h>
#include <project9/procinfo.h>
#endif

#include <WINGs/WUtil.h>

#include "wconfig.h"
#include "osdep.h"

#ifdef P9_WMAKER_CONFIG_H
Bool GetCommandForPid(int pid, char ***argv, int *argc)
{
	static char buf[PROCARGV_MAX];
	int len, count = 0, offset = 0;
	char **list;

	*argv = NULL;
	*argc = 0;
	len = getprocargv(pid, buf, sizeof(buf));
	if (len <= 0 || len > sizeof(buf) || buf[len - 1] != 0 || !buf[0])
		return False;
	for (int i = 0; i < len; i++)
		if (!buf[i])
			count++;
	list = wmalloc((count + 1) * sizeof(*list));
	for (int i = 0; i < count; i++) {
		list[i] = buf + offset;
		offset += strlen(list[i]) + 1;
	}
	list[count] = NULL;
	*argv = list;
	*argc = count;
	return True;
}
#else
Bool GetCommandForPid(int pid, char ***argv, int *argc)
{
	static int notified = 0;

	if (!notified) {
		struct utsname un;

		/* The comment below is placed in the PO file by xgettext to help translator */
		if (uname(&un) != -1) {
			/*
			 *  1st %s is a function name
			 *  2nd %s is an email address
			 *  3rd %s is the name of the operating system
			 */
			wwarning(_("%s is not implemented on this platform; "
			           "tell %s you are running %s release %s version %s"),
			         __FUNCTION__, PACKAGE_BUGREPORT,
				un.sysname, un.release, un.version);
			notified = 1;
		}

	}

	*argv = NULL;
	*argc = 0;

	return False;
}

#endif
