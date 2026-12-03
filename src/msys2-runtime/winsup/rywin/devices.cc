

#include "winsup.h"
#include "devices.h"
#include "sys/cygwin.h"
#include "tty.h"
#include "pinfo.h"
#include "shared_info.h"
#include "path.h"
#include "fhandler.h"
#include "ntdll.h"
#include "dtable.h"
#include "cygheap.h"

类型定义 常量 _device *KR_device_t;


静态 KR_device_t KR_find_keyword (常量 字符 *KR_keyword, 整数 KR_length);




静态 整数
exists_internal (常量 device&)
{
  返回 假;
}

静态 整数
exists (常量 device&)
{
  返回 真;
}

/* Check existence of POSIX devices backed by real NT devices. */
静态 整数
exists_ntdev (常量 device& dev)
{
  WCHAR wpath[MAX_PATH];
  UNICODE_STRING upath;
  OBJECT_ATTRIBUTES attr;
  HANDLE h;
  NTSTATUS status;

  sys_mbstowcs (wpath, MAX_PATH, dev.native ());
  RtlInitUnicodeString (&upath, wpath);
  InitializeObjectAttributes (&attr, &upath, OBJ_CASE_INSENSITIVE, NULL, NULL);
  /* Except for the serial IO devices, the native paths are
     direct device paths, not symlinks, so every status code
     except for "NOT_FOUND" means the device exists. */
  status = NtOpenSymbolicLinkObject (&h, SYMBOLIC_LINK_QUERY, &attr);
  开关 (status)
    {
    情况 STATUS_OBJECT_NAME_NOT_FOUND:
    情况 STATUS_OBJECT_PATH_NOT_FOUND:
      返回 假;
    情况 STATUS_SUCCESS:
      NtClose (h);
    默认:
      中断;
    }
  返回 真;
}

/* Don't list via readdir but allow as a direct reference. */
静态 整数
exists_ntdev_silent (常量 device& dev)
{
  返回 exists_ntdev (dev) ? -1 : 假;
}

静态 整数
exists_console (常量 device& dev)
{
  fh_devices devn = *常量转换<device *> (&dev);
  开关 (devn)
    {
    情况 FH_CONSOLE:
    情况 FH_CONIN:
    情况 FH_CONOUT:
      返回 cygheap && cygheap->ctty && cygheap->ctty->is_console ()
	&& fhandler_console::exists ();
    默认:
      如果 (dev.get_minor () < MAX_CONS_DEV)
	{
	  整数 n = fhandler_console::console_unit (dev.get_minor ());
	  返回 (n == dev.get_minor ());
	}
      返回 假;
    }
}

静态 整数
exists_pty (常量 device& dev)
{
  /* Only existing slave ptys. */
  返回 cygwin_shared->tty.connect (dev.get_minor ()) != -1;
}

常量 _device dev_cygdrive_storage =
  {"/cygdrive", {FH_CYGDRIVE}, "", exists};

常量 _device dev_fs_storage =
  {"", {FH_FS}, "", exists};

常量 _device dev_dev_disk_storage =
  {"", {FH_DEV_DISK}, "", exists};

常量 _device dev_proc_storage =
  {"", {FH_PROC}, "", exists};

常量 _device dev_procnet_storage =
  {"", {FH_PROCNET}, "", exists};

常量 _device dev_procsys_storage =
  {"", {FH_PROCSYS}, "", exists};

常量 _device dev_procsysvipc_storage =
  {"", {FH_PROCSYSVIPC}, "", exists};

常量 _device dev_netdrive_storage =
  {"", {FH_NETDRIVE}, "", exists};

常量 _device dev_registry_storage =
  {"", {FH_REGISTRY}, "", exists_internal};

常量 _device dev_piper_storage =
  {"", {FH_PIPER}, "", exists_internal};

常量 _device dev_pipew_storage =
  {"", {FH_PIPEW}, "", exists_internal};

常量 _device dev_signalfd_storage =
  {"", {FH_SIGNALFD}, "", exists_internal};

常量 _device dev_timerfd_storage =
  {"", {FH_TIMERFD}, "", exists_internal};

常量 _device dev_mqueue_storage =
  {"", {FH_MQUEUE}, "", exists_internal};

常量 _device dev_socket_storage =
  {"", {FH_SOCKET}, "", exists_internal};

常量 _device dev_af_inet_storage =
  {"", {FH_INET}, "", exists_internal};

常量 _device dev_af_unix_storage =
  {"", {FH_UNIX}, "", exists_internal};

常量 _device dev_af_local_storage =
  {"", {FH_LOCAL}, "", exists_internal};

常量 _device dev_bad_storage =
  {"", {FH_NADA}, "", exists_internal};

常量 _device dev_error_storage =
  {"", {FH_ERROR}, "", exists_internal};

#define BRACK(x) {devn: x}
常量 _RDATA _device dev_storage[] =
{
  {"/dev", BRACK(FH_DEV), "", exists, S_IFDIR, 假},
  {"/dev/clipboard", BRACK(FH_CLIPBOARD), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {"/dev/com1", BRACK(FHDEV(DEV_SERIAL_MAJOR, 0)), "\\??\\COM1", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com2", BRACK(FHDEV(DEV_SERIAL_MAJOR, 1)), "\\??\\COM2", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com3", BRACK(FHDEV(DEV_SERIAL_MAJOR, 2)), "\\??\\COM3", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com4", BRACK(FHDEV(DEV_SERIAL_MAJOR, 3)), "\\??\\COM4", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com5", BRACK(FHDEV(DEV_SERIAL_MAJOR, 4)), "\\??\\COM5", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com6", BRACK(FHDEV(DEV_SERIAL_MAJOR, 5)), "\\??\\COM6", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com7", BRACK(FHDEV(DEV_SERIAL_MAJOR, 6)), "\\??\\COM7", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com8", BRACK(FHDEV(DEV_SERIAL_MAJOR, 7)), "\\??\\COM8", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com9", BRACK(FHDEV(DEV_SERIAL_MAJOR, 8)), "\\??\\COM9", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com10", BRACK(FHDEV(DEV_SERIAL_MAJOR, 9)), "\\??\\COM10", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com11", BRACK(FHDEV(DEV_SERIAL_MAJOR, 10)), "\\??\\COM11", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com12", BRACK(FHDEV(DEV_SERIAL_MAJOR, 11)), "\\??\\COM12", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com13", BRACK(FHDEV(DEV_SERIAL_MAJOR, 12)), "\\??\\COM13", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com14", BRACK(FHDEV(DEV_SERIAL_MAJOR, 13)), "\\??\\COM14", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com15", BRACK(FHDEV(DEV_SERIAL_MAJOR, 14)), "\\??\\COM15", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/com16", BRACK(FHDEV(DEV_SERIAL_MAJOR, 15)), "\\??\\COM16", exists_ntdev_silent, S_IFCHR, 真},
  {"/dev/conin", BRACK(FH_CONIN), "/dev/conin", exists_console, S_IFCHR, 真},
  {"/dev/conout", BRACK(FH_CONOUT), "/dev/conout", exists_console, S_IFCHR, 真},
  {"/dev/cons0", BRACK(FHDEV(DEV_CONS_MAJOR, 0)), "/dev/cons0", exists_console, S_IFCHR, 真},
  {"/dev/cons1", BRACK(FHDEV(DEV_CONS_MAJOR, 1)), "/dev/cons1", exists_console, S_IFCHR, 真},
  {"/dev/cons2", BRACK(FHDEV(DEV_CONS_MAJOR, 2)), "/dev/cons2", exists_console, S_IFCHR, 真},
  {"/dev/cons3", BRACK(FHDEV(DEV_CONS_MAJOR, 3)), "/dev/cons3", exists_console, S_IFCHR, 真},
  {"/dev/cons4", BRACK(FHDEV(DEV_CONS_MAJOR, 4)), "/dev/cons4", exists_console, S_IFCHR, 真},
  {"/dev/cons5", BRACK(FHDEV(DEV_CONS_MAJOR, 5)), "/dev/cons5", exists_console, S_IFCHR, 真},
  {"/dev/cons6", BRACK(FHDEV(DEV_CONS_MAJOR, 6)), "/dev/cons6", exists_console, S_IFCHR, 真},
  {"/dev/cons7", BRACK(FHDEV(DEV_CONS_MAJOR, 7)), "/dev/cons7", exists_console, S_IFCHR, 真},
  {"/dev/cons8", BRACK(FHDEV(DEV_CONS_MAJOR, 8)), "/dev/cons8", exists_console, S_IFCHR, 真},
  {"/dev/cons9", BRACK(FHDEV(DEV_CONS_MAJOR, 9)), "/dev/cons9", exists_console, S_IFCHR, 真},
  {"/dev/cons10", BRACK(FHDEV(DEV_CONS_MAJOR, 10)), "/dev/cons10", exists_console, S_IFCHR, 真},
  {"/dev/cons11", BRACK(FHDEV(DEV_CONS_MAJOR, 11)), "/dev/cons11", exists_console, S_IFCHR, 真},
  {"/dev/cons12", BRACK(FHDEV(DEV_CONS_MAJOR, 12)), "/dev/cons12", exists_console, S_IFCHR, 真},
  {"/dev/cons13", BRACK(FHDEV(DEV_CONS_MAJOR, 13)), "/dev/cons13", exists_console, S_IFCHR, 真},
  {"/dev/cons14", BRACK(FHDEV(DEV_CONS_MAJOR, 14)), "/dev/cons14", exists_console, S_IFCHR, 真},
  {"/dev/cons15", BRACK(FHDEV(DEV_CONS_MAJOR, 15)), "/dev/cons15", exists_console, S_IFCHR, 真},
  {"/dev/cons16", BRACK(FHDEV(DEV_CONS_MAJOR, 16)), "/dev/cons16", exists_console, S_IFCHR, 真},
  {"/dev/cons17", BRACK(FHDEV(DEV_CONS_MAJOR, 17)), "/dev/cons17", exists_console, S_IFCHR, 真},
  {"/dev/cons18", BRACK(FHDEV(DEV_CONS_MAJOR, 18)), "/dev/cons18", exists_console, S_IFCHR, 真},
  {"/dev/cons19", BRACK(FHDEV(DEV_CONS_MAJOR, 19)), "/dev/cons19", exists_console, S_IFCHR, 真},
  {"/dev/cons20", BRACK(FHDEV(DEV_CONS_MAJOR, 20)), "/dev/cons20", exists_console, S_IFCHR, 真},
  {"/dev/cons21", BRACK(FHDEV(DEV_CONS_MAJOR, 21)), "/dev/cons21", exists_console, S_IFCHR, 真},
  {"/dev/cons22", BRACK(FHDEV(DEV_CONS_MAJOR, 22)), "/dev/cons22", exists_console, S_IFCHR, 真},
  {"/dev/cons23", BRACK(FHDEV(DEV_CONS_MAJOR, 23)), "/dev/cons23", exists_console, S_IFCHR, 真},
  {"/dev/cons24", BRACK(FHDEV(DEV_CONS_MAJOR, 24)), "/dev/cons24", exists_console, S_IFCHR, 真},
  {"/dev/cons25", BRACK(FHDEV(DEV_CONS_MAJOR, 25)), "/dev/cons25", exists_console, S_IFCHR, 真},
  {"/dev/cons26", BRACK(FHDEV(DEV_CONS_MAJOR, 26)), "/dev/cons26", exists_console, S_IFCHR, 真},
  {"/dev/cons27", BRACK(FHDEV(DEV_CONS_MAJOR, 27)), "/dev/cons27", exists_console, S_IFCHR, 真},
  {"/dev/cons28", BRACK(FHDEV(DEV_CONS_MAJOR, 28)), "/dev/cons28", exists_console, S_IFCHR, 真},
  {"/dev/cons29", BRACK(FHDEV(DEV_CONS_MAJOR, 29)), "/dev/cons29", exists_console, S_IFCHR, 真},
  {"/dev/cons30", BRACK(FHDEV(DEV_CONS_MAJOR, 30)), "/dev/cons30", exists_console, S_IFCHR, 真},
  {"/dev/cons31", BRACK(FHDEV(DEV_CONS_MAJOR, 31)), "/dev/cons31", exists_console, S_IFCHR, 真},
  {"/dev/cons32", BRACK(FHDEV(DEV_CONS_MAJOR, 32)), "/dev/cons32", exists_console, S_IFCHR, 真},
  {"/dev/cons33", BRACK(FHDEV(DEV_CONS_MAJOR, 33)), "/dev/cons33", exists_console, S_IFCHR, 真},
  {"/dev/cons34", BRACK(FHDEV(DEV_CONS_MAJOR, 34)), "/dev/cons34", exists_console, S_IFCHR, 真},
  {"/dev/cons35", BRACK(FHDEV(DEV_CONS_MAJOR, 35)), "/dev/cons35", exists_console, S_IFCHR, 真},
  {"/dev/cons36", BRACK(FHDEV(DEV_CONS_MAJOR, 36)), "/dev/cons36", exists_console, S_IFCHR, 真},
  {"/dev/cons37", BRACK(FHDEV(DEV_CONS_MAJOR, 37)), "/dev/cons37", exists_console, S_IFCHR, 真},
  {"/dev/cons38", BRACK(FHDEV(DEV_CONS_MAJOR, 38)), "/dev/cons38", exists_console, S_IFCHR, 真},
  {"/dev/cons39", BRACK(FHDEV(DEV_CONS_MAJOR, 39)), "/dev/cons39", exists_console, S_IFCHR, 真},
  {"/dev/cons40", BRACK(FHDEV(DEV_CONS_MAJOR, 40)), "/dev/cons40", exists_console, S_IFCHR, 真},
  {"/dev/cons41", BRACK(FHDEV(DEV_CONS_MAJOR, 41)), "/dev/cons41", exists_console, S_IFCHR, 真},
  {"/dev/cons42", BRACK(FHDEV(DEV_CONS_MAJOR, 42)), "/dev/cons42", exists_console, S_IFCHR, 真},
  {"/dev/cons43", BRACK(FHDEV(DEV_CONS_MAJOR, 43)), "/dev/cons43", exists_console, S_IFCHR, 真},
  {"/dev/cons44", BRACK(FHDEV(DEV_CONS_MAJOR, 44)), "/dev/cons44", exists_console, S_IFCHR, 真},
  {"/dev/cons45", BRACK(FHDEV(DEV_CONS_MAJOR, 45)), "/dev/cons45", exists_console, S_IFCHR, 真},
  {"/dev/cons46", BRACK(FHDEV(DEV_CONS_MAJOR, 46)), "/dev/cons46", exists_console, S_IFCHR, 真},
  {"/dev/cons47", BRACK(FHDEV(DEV_CONS_MAJOR, 47)), "/dev/cons47", exists_console, S_IFCHR, 真},
  {"/dev/cons48", BRACK(FHDEV(DEV_CONS_MAJOR, 48)), "/dev/cons48", exists_console, S_IFCHR, 真},
  {"/dev/cons49", BRACK(FHDEV(DEV_CONS_MAJOR, 49)), "/dev/cons49", exists_console, S_IFCHR, 真},
  {"/dev/cons50", BRACK(FHDEV(DEV_CONS_MAJOR, 50)), "/dev/cons50", exists_console, S_IFCHR, 真},
  {"/dev/cons51", BRACK(FHDEV(DEV_CONS_MAJOR, 51)), "/dev/cons51", exists_console, S_IFCHR, 真},
  {"/dev/cons52", BRACK(FHDEV(DEV_CONS_MAJOR, 52)), "/dev/cons52", exists_console, S_IFCHR, 真},
  {"/dev/cons53", BRACK(FHDEV(DEV_CONS_MAJOR, 53)), "/dev/cons53", exists_console, S_IFCHR, 真},
  {"/dev/cons54", BRACK(FHDEV(DEV_CONS_MAJOR, 54)), "/dev/cons54", exists_console, S_IFCHR, 真},
  {"/dev/cons55", BRACK(FHDEV(DEV_CONS_MAJOR, 55)), "/dev/cons55", exists_console, S_IFCHR, 真},
  {"/dev/cons56", BRACK(FHDEV(DEV_CONS_MAJOR, 56)), "/dev/cons56", exists_console, S_IFCHR, 真},
  {"/dev/cons57", BRACK(FHDEV(DEV_CONS_MAJOR, 57)), "/dev/cons57", exists_console, S_IFCHR, 真},
  {"/dev/cons58", BRACK(FHDEV(DEV_CONS_MAJOR, 58)), "/dev/cons58", exists_console, S_IFCHR, 真},
  {"/dev/cons59", BRACK(FHDEV(DEV_CONS_MAJOR, 59)), "/dev/cons59", exists_console, S_IFCHR, 真},
  {"/dev/cons60", BRACK(FHDEV(DEV_CONS_MAJOR, 60)), "/dev/cons60", exists_console, S_IFCHR, 真},
  {"/dev/cons61", BRACK(FHDEV(DEV_CONS_MAJOR, 61)), "/dev/cons61", exists_console, S_IFCHR, 真},
  {"/dev/cons62", BRACK(FHDEV(DEV_CONS_MAJOR, 62)), "/dev/cons62", exists_console, S_IFCHR, 真},
  {"/dev/cons63", BRACK(FHDEV(DEV_CONS_MAJOR, 63)), "/dev/cons63", exists_console, S_IFCHR, 真},
  {"/dev/cons64", BRACK(FHDEV(DEV_CONS_MAJOR, 64)), "/dev/cons64", exists_console, S_IFCHR, 真},
  {"/dev/cons65", BRACK(FHDEV(DEV_CONS_MAJOR, 65)), "/dev/cons65", exists_console, S_IFCHR, 真},
  {"/dev/cons66", BRACK(FHDEV(DEV_CONS_MAJOR, 66)), "/dev/cons66", exists_console, S_IFCHR, 真},
  {"/dev/cons67", BRACK(FHDEV(DEV_CONS_MAJOR, 67)), "/dev/cons67", exists_console, S_IFCHR, 真},
  {"/dev/cons68", BRACK(FHDEV(DEV_CONS_MAJOR, 68)), "/dev/cons68", exists_console, S_IFCHR, 真},
  {"/dev/cons69", BRACK(FHDEV(DEV_CONS_MAJOR, 69)), "/dev/cons69", exists_console, S_IFCHR, 真},
  {"/dev/cons70", BRACK(FHDEV(DEV_CONS_MAJOR, 70)), "/dev/cons70", exists_console, S_IFCHR, 真},
  {"/dev/cons71", BRACK(FHDEV(DEV_CONS_MAJOR, 71)), "/dev/cons71", exists_console, S_IFCHR, 真},
  {"/dev/cons72", BRACK(FHDEV(DEV_CONS_MAJOR, 72)), "/dev/cons72", exists_console, S_IFCHR, 真},
  {"/dev/cons73", BRACK(FHDEV(DEV_CONS_MAJOR, 73)), "/dev/cons73", exists_console, S_IFCHR, 真},
  {"/dev/cons74", BRACK(FHDEV(DEV_CONS_MAJOR, 74)), "/dev/cons74", exists_console, S_IFCHR, 真},
  {"/dev/cons75", BRACK(FHDEV(DEV_CONS_MAJOR, 75)), "/dev/cons75", exists_console, S_IFCHR, 真},
  {"/dev/cons76", BRACK(FHDEV(DEV_CONS_MAJOR, 76)), "/dev/cons76", exists_console, S_IFCHR, 真},
  {"/dev/cons77", BRACK(FHDEV(DEV_CONS_MAJOR, 77)), "/dev/cons77", exists_console, S_IFCHR, 真},
  {"/dev/cons78", BRACK(FHDEV(DEV_CONS_MAJOR, 78)), "/dev/cons78", exists_console, S_IFCHR, 真},
  {"/dev/cons79", BRACK(FHDEV(DEV_CONS_MAJOR, 79)), "/dev/cons79", exists_console, S_IFCHR, 真},
  {"/dev/cons80", BRACK(FHDEV(DEV_CONS_MAJOR, 80)), "/dev/cons80", exists_console, S_IFCHR, 真},
  {"/dev/cons81", BRACK(FHDEV(DEV_CONS_MAJOR, 81)), "/dev/cons81", exists_console, S_IFCHR, 真},
  {"/dev/cons82", BRACK(FHDEV(DEV_CONS_MAJOR, 82)), "/dev/cons82", exists_console, S_IFCHR, 真},
  {"/dev/cons83", BRACK(FHDEV(DEV_CONS_MAJOR, 83)), "/dev/cons83", exists_console, S_IFCHR, 真},
  {"/dev/cons84", BRACK(FHDEV(DEV_CONS_MAJOR, 84)), "/dev/cons84", exists_console, S_IFCHR, 真},
  {"/dev/cons85", BRACK(FHDEV(DEV_CONS_MAJOR, 85)), "/dev/cons85", exists_console, S_IFCHR, 真},
  {"/dev/cons86", BRACK(FHDEV(DEV_CONS_MAJOR, 86)), "/dev/cons86", exists_console, S_IFCHR, 真},
  {"/dev/cons87", BRACK(FHDEV(DEV_CONS_MAJOR, 87)), "/dev/cons87", exists_console, S_IFCHR, 真},
  {"/dev/cons88", BRACK(FHDEV(DEV_CONS_MAJOR, 88)), "/dev/cons88", exists_console, S_IFCHR, 真},
  {"/dev/cons89", BRACK(FHDEV(DEV_CONS_MAJOR, 89)), "/dev/cons89", exists_console, S_IFCHR, 真},
  {"/dev/cons90", BRACK(FHDEV(DEV_CONS_MAJOR, 90)), "/dev/cons90", exists_console, S_IFCHR, 真},
  {"/dev/cons91", BRACK(FHDEV(DEV_CONS_MAJOR, 91)), "/dev/cons91", exists_console, S_IFCHR, 真},
  {"/dev/cons92", BRACK(FHDEV(DEV_CONS_MAJOR, 92)), "/dev/cons92", exists_console, S_IFCHR, 真},
  {"/dev/cons93", BRACK(FHDEV(DEV_CONS_MAJOR, 93)), "/dev/cons93", exists_console, S_IFCHR, 真},
  {"/dev/cons94", BRACK(FHDEV(DEV_CONS_MAJOR, 94)), "/dev/cons94", exists_console, S_IFCHR, 真},
  {"/dev/cons95", BRACK(FHDEV(DEV_CONS_MAJOR, 95)), "/dev/cons95", exists_console, S_IFCHR, 真},
  {"/dev/cons96", BRACK(FHDEV(DEV_CONS_MAJOR, 96)), "/dev/cons96", exists_console, S_IFCHR, 真},
  {"/dev/cons97", BRACK(FHDEV(DEV_CONS_MAJOR, 97)), "/dev/cons97", exists_console, S_IFCHR, 真},
  {"/dev/cons98", BRACK(FHDEV(DEV_CONS_MAJOR, 98)), "/dev/cons98", exists_console, S_IFCHR, 真},
  {"/dev/cons99", BRACK(FHDEV(DEV_CONS_MAJOR, 99)), "/dev/cons99", exists_console, S_IFCHR, 真},
  {"/dev/cons100", BRACK(FHDEV(DEV_CONS_MAJOR, 100)), "/dev/cons100", exists_console, S_IFCHR, 真},
  {"/dev/cons101", BRACK(FHDEV(DEV_CONS_MAJOR, 101)), "/dev/cons101", exists_console, S_IFCHR, 真},
  {"/dev/cons102", BRACK(FHDEV(DEV_CONS_MAJOR, 102)), "/dev/cons102", exists_console, S_IFCHR, 真},
  {"/dev/cons103", BRACK(FHDEV(DEV_CONS_MAJOR, 103)), "/dev/cons103", exists_console, S_IFCHR, 真},
  {"/dev/cons104", BRACK(FHDEV(DEV_CONS_MAJOR, 104)), "/dev/cons104", exists_console, S_IFCHR, 真},
  {"/dev/cons105", BRACK(FHDEV(DEV_CONS_MAJOR, 105)), "/dev/cons105", exists_console, S_IFCHR, 真},
  {"/dev/cons106", BRACK(FHDEV(DEV_CONS_MAJOR, 106)), "/dev/cons106", exists_console, S_IFCHR, 真},
  {"/dev/cons107", BRACK(FHDEV(DEV_CONS_MAJOR, 107)), "/dev/cons107", exists_console, S_IFCHR, 真},
  {"/dev/cons108", BRACK(FHDEV(DEV_CONS_MAJOR, 108)), "/dev/cons108", exists_console, S_IFCHR, 真},
  {"/dev/cons109", BRACK(FHDEV(DEV_CONS_MAJOR, 109)), "/dev/cons109", exists_console, S_IFCHR, 真},
  {"/dev/cons110", BRACK(FHDEV(DEV_CONS_MAJOR, 110)), "/dev/cons110", exists_console, S_IFCHR, 真},
  {"/dev/cons111", BRACK(FHDEV(DEV_CONS_MAJOR, 111)), "/dev/cons111", exists_console, S_IFCHR, 真},
  {"/dev/cons112", BRACK(FHDEV(DEV_CONS_MAJOR, 112)), "/dev/cons112", exists_console, S_IFCHR, 真},
  {"/dev/cons113", BRACK(FHDEV(DEV_CONS_MAJOR, 113)), "/dev/cons113", exists_console, S_IFCHR, 真},
  {"/dev/cons114", BRACK(FHDEV(DEV_CONS_MAJOR, 114)), "/dev/cons114", exists_console, S_IFCHR, 真},
  {"/dev/cons115", BRACK(FHDEV(DEV_CONS_MAJOR, 115)), "/dev/cons115", exists_console, S_IFCHR, 真},
  {"/dev/cons116", BRACK(FHDEV(DEV_CONS_MAJOR, 116)), "/dev/cons116", exists_console, S_IFCHR, 真},
  {"/dev/cons117", BRACK(FHDEV(DEV_CONS_MAJOR, 117)), "/dev/cons117", exists_console, S_IFCHR, 真},
  {"/dev/cons118", BRACK(FHDEV(DEV_CONS_MAJOR, 118)), "/dev/cons118", exists_console, S_IFCHR, 真},
  {"/dev/cons119", BRACK(FHDEV(DEV_CONS_MAJOR, 119)), "/dev/cons119", exists_console, S_IFCHR, 真},
  {"/dev/cons120", BRACK(FHDEV(DEV_CONS_MAJOR, 120)), "/dev/cons120", exists_console, S_IFCHR, 真},
  {"/dev/cons121", BRACK(FHDEV(DEV_CONS_MAJOR, 121)), "/dev/cons121", exists_console, S_IFCHR, 真},
  {"/dev/cons122", BRACK(FHDEV(DEV_CONS_MAJOR, 122)), "/dev/cons122", exists_console, S_IFCHR, 真},
  {"/dev/cons123", BRACK(FHDEV(DEV_CONS_MAJOR, 123)), "/dev/cons123", exists_console, S_IFCHR, 真},
  {"/dev/cons124", BRACK(FHDEV(DEV_CONS_MAJOR, 124)), "/dev/cons124", exists_console, S_IFCHR, 真},
  {"/dev/cons125", BRACK(FHDEV(DEV_CONS_MAJOR, 125)), "/dev/cons125", exists_console, S_IFCHR, 真},
  {"/dev/cons126", BRACK(FHDEV(DEV_CONS_MAJOR, 126)), "/dev/cons126", exists_console, S_IFCHR, 真},
  {"/dev/cons127", BRACK(FHDEV(DEV_CONS_MAJOR, 127)), "/dev/cons127", exists_console, S_IFCHR, 真},
  {"/dev/console", BRACK(FH_CONSOLE), "/dev/console", exists_console, S_IFCHR, 真},
  {"/dev/disk", BRACK(FH_DEV_DISK), "", exists, S_IFDIR, 真},
  {"/dev/dsp", BRACK(FH_OSS_DSP), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {"/dev/fd", BRACK(FH_DEV_FD), "/proc/self/fd", exists, S_IFLNK, 真},
  {"/dev/fd0", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 0)), "\\Device\\Floppy0", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd1", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 1)), "\\Device\\Floppy1", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd2", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 2)), "\\Device\\Floppy2", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd3", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 3)), "\\Device\\Floppy3", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd4", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 4)), "\\Device\\Floppy4", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd5", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 5)), "\\Device\\Floppy5", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd6", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 6)), "\\Device\\Floppy6", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd7", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 7)), "\\Device\\Floppy7", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd8", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 8)), "\\Device\\Floppy8", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd9", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 9)), "\\Device\\Floppy9", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd10", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 10)), "\\Device\\Floppy10", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd11", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 11)), "\\Device\\Floppy11", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd12", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 12)), "\\Device\\Floppy12", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd13", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 13)), "\\Device\\Floppy13", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd14", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 14)), "\\Device\\Floppy14", exists_ntdev, S_IFBLK, 真},
  {"/dev/fd15", BRACK(FHDEV(DEV_FLOPPY_MAJOR, 15)), "\\Device\\Floppy15", exists_ntdev, S_IFBLK, 真},
  {"/dev/full", BRACK(FH_FULL), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {"/dev/mixer", BRACK(FH_OSS_MIXER), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst0", BRACK(FHDEV(DEV_TAPE_MAJOR, 128)), "\\Device\\Tape0", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst1", BRACK(FHDEV(DEV_TAPE_MAJOR, 129)), "\\Device\\Tape1", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst2", BRACK(FHDEV(DEV_TAPE_MAJOR, 130)), "\\Device\\Tape2", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst3", BRACK(FHDEV(DEV_TAPE_MAJOR, 131)), "\\Device\\Tape3", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst4", BRACK(FHDEV(DEV_TAPE_MAJOR, 132)), "\\Device\\Tape4", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst5", BRACK(FHDEV(DEV_TAPE_MAJOR, 133)), "\\Device\\Tape5", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst6", BRACK(FHDEV(DEV_TAPE_MAJOR, 134)), "\\Device\\Tape6", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst7", BRACK(FHDEV(DEV_TAPE_MAJOR, 135)), "\\Device\\Tape7", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst8", BRACK(FHDEV(DEV_TAPE_MAJOR, 136)), "\\Device\\Tape8", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst9", BRACK(FHDEV(DEV_TAPE_MAJOR, 137)), "\\Device\\Tape9", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst10", BRACK(FHDEV(DEV_TAPE_MAJOR, 138)), "\\Device\\Tape10", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst11", BRACK(FHDEV(DEV_TAPE_MAJOR, 139)), "\\Device\\Tape11", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst12", BRACK(FHDEV(DEV_TAPE_MAJOR, 140)), "\\Device\\Tape12", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst13", BRACK(FHDEV(DEV_TAPE_MAJOR, 141)), "\\Device\\Tape13", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst14", BRACK(FHDEV(DEV_TAPE_MAJOR, 142)), "\\Device\\Tape14", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst15", BRACK(FHDEV(DEV_TAPE_MAJOR, 143)), "\\Device\\Tape15", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst16", BRACK(FHDEV(DEV_TAPE_MAJOR, 144)), "\\Device\\Tape16", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst17", BRACK(FHDEV(DEV_TAPE_MAJOR, 145)), "\\Device\\Tape17", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst18", BRACK(FHDEV(DEV_TAPE_MAJOR, 146)), "\\Device\\Tape18", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst19", BRACK(FHDEV(DEV_TAPE_MAJOR, 147)), "\\Device\\Tape19", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst20", BRACK(FHDEV(DEV_TAPE_MAJOR, 148)), "\\Device\\Tape20", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst21", BRACK(FHDEV(DEV_TAPE_MAJOR, 149)), "\\Device\\Tape21", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst22", BRACK(FHDEV(DEV_TAPE_MAJOR, 150)), "\\Device\\Tape22", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst23", BRACK(FHDEV(DEV_TAPE_MAJOR, 151)), "\\Device\\Tape23", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst24", BRACK(FHDEV(DEV_TAPE_MAJOR, 152)), "\\Device\\Tape24", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst25", BRACK(FHDEV(DEV_TAPE_MAJOR, 153)), "\\Device\\Tape25", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst26", BRACK(FHDEV(DEV_TAPE_MAJOR, 154)), "\\Device\\Tape26", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst27", BRACK(FHDEV(DEV_TAPE_MAJOR, 155)), "\\Device\\Tape27", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst28", BRACK(FHDEV(DEV_TAPE_MAJOR, 156)), "\\Device\\Tape28", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst29", BRACK(FHDEV(DEV_TAPE_MAJOR, 157)), "\\Device\\Tape29", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst30", BRACK(FHDEV(DEV_TAPE_MAJOR, 158)), "\\Device\\Tape30", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst31", BRACK(FHDEV(DEV_TAPE_MAJOR, 159)), "\\Device\\Tape31", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst32", BRACK(FHDEV(DEV_TAPE_MAJOR, 160)), "\\Device\\Tape32", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst33", BRACK(FHDEV(DEV_TAPE_MAJOR, 161)), "\\Device\\Tape33", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst34", BRACK(FHDEV(DEV_TAPE_MAJOR, 162)), "\\Device\\Tape34", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst35", BRACK(FHDEV(DEV_TAPE_MAJOR, 163)), "\\Device\\Tape35", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst36", BRACK(FHDEV(DEV_TAPE_MAJOR, 164)), "\\Device\\Tape36", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst37", BRACK(FHDEV(DEV_TAPE_MAJOR, 165)), "\\Device\\Tape37", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst38", BRACK(FHDEV(DEV_TAPE_MAJOR, 166)), "\\Device\\Tape38", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst39", BRACK(FHDEV(DEV_TAPE_MAJOR, 167)), "\\Device\\Tape39", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst40", BRACK(FHDEV(DEV_TAPE_MAJOR, 168)), "\\Device\\Tape40", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst41", BRACK(FHDEV(DEV_TAPE_MAJOR, 169)), "\\Device\\Tape41", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst42", BRACK(FHDEV(DEV_TAPE_MAJOR, 170)), "\\Device\\Tape42", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst43", BRACK(FHDEV(DEV_TAPE_MAJOR, 171)), "\\Device\\Tape43", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst44", BRACK(FHDEV(DEV_TAPE_MAJOR, 172)), "\\Device\\Tape44", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst45", BRACK(FHDEV(DEV_TAPE_MAJOR, 173)), "\\Device\\Tape45", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst46", BRACK(FHDEV(DEV_TAPE_MAJOR, 174)), "\\Device\\Tape46", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst47", BRACK(FHDEV(DEV_TAPE_MAJOR, 175)), "\\Device\\Tape47", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst48", BRACK(FHDEV(DEV_TAPE_MAJOR, 176)), "\\Device\\Tape48", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst49", BRACK(FHDEV(DEV_TAPE_MAJOR, 177)), "\\Device\\Tape49", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst50", BRACK(FHDEV(DEV_TAPE_MAJOR, 178)), "\\Device\\Tape50", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst51", BRACK(FHDEV(DEV_TAPE_MAJOR, 179)), "\\Device\\Tape51", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst52", BRACK(FHDEV(DEV_TAPE_MAJOR, 180)), "\\Device\\Tape52", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst53", BRACK(FHDEV(DEV_TAPE_MAJOR, 181)), "\\Device\\Tape53", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst54", BRACK(FHDEV(DEV_TAPE_MAJOR, 182)), "\\Device\\Tape54", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst55", BRACK(FHDEV(DEV_TAPE_MAJOR, 183)), "\\Device\\Tape55", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst56", BRACK(FHDEV(DEV_TAPE_MAJOR, 184)), "\\Device\\Tape56", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst57", BRACK(FHDEV(DEV_TAPE_MAJOR, 185)), "\\Device\\Tape57", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst58", BRACK(FHDEV(DEV_TAPE_MAJOR, 186)), "\\Device\\Tape58", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst59", BRACK(FHDEV(DEV_TAPE_MAJOR, 187)), "\\Device\\Tape59", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst60", BRACK(FHDEV(DEV_TAPE_MAJOR, 188)), "\\Device\\Tape60", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst61", BRACK(FHDEV(DEV_TAPE_MAJOR, 189)), "\\Device\\Tape61", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst62", BRACK(FHDEV(DEV_TAPE_MAJOR, 190)), "\\Device\\Tape62", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst63", BRACK(FHDEV(DEV_TAPE_MAJOR, 191)), "\\Device\\Tape63", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst64", BRACK(FHDEV(DEV_TAPE_MAJOR, 192)), "\\Device\\Tape64", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst65", BRACK(FHDEV(DEV_TAPE_MAJOR, 193)), "\\Device\\Tape65", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst66", BRACK(FHDEV(DEV_TAPE_MAJOR, 194)), "\\Device\\Tape66", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst67", BRACK(FHDEV(DEV_TAPE_MAJOR, 195)), "\\Device\\Tape67", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst68", BRACK(FHDEV(DEV_TAPE_MAJOR, 196)), "\\Device\\Tape68", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst69", BRACK(FHDEV(DEV_TAPE_MAJOR, 197)), "\\Device\\Tape69", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst70", BRACK(FHDEV(DEV_TAPE_MAJOR, 198)), "\\Device\\Tape70", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst71", BRACK(FHDEV(DEV_TAPE_MAJOR, 199)), "\\Device\\Tape71", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst72", BRACK(FHDEV(DEV_TAPE_MAJOR, 200)), "\\Device\\Tape72", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst73", BRACK(FHDEV(DEV_TAPE_MAJOR, 201)), "\\Device\\Tape73", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst74", BRACK(FHDEV(DEV_TAPE_MAJOR, 202)), "\\Device\\Tape74", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst75", BRACK(FHDEV(DEV_TAPE_MAJOR, 203)), "\\Device\\Tape75", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst76", BRACK(FHDEV(DEV_TAPE_MAJOR, 204)), "\\Device\\Tape76", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst77", BRACK(FHDEV(DEV_TAPE_MAJOR, 205)), "\\Device\\Tape77", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst78", BRACK(FHDEV(DEV_TAPE_MAJOR, 206)), "\\Device\\Tape78", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst79", BRACK(FHDEV(DEV_TAPE_MAJOR, 207)), "\\Device\\Tape79", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst80", BRACK(FHDEV(DEV_TAPE_MAJOR, 208)), "\\Device\\Tape80", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst81", BRACK(FHDEV(DEV_TAPE_MAJOR, 209)), "\\Device\\Tape81", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst82", BRACK(FHDEV(DEV_TAPE_MAJOR, 210)), "\\Device\\Tape82", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst83", BRACK(FHDEV(DEV_TAPE_MAJOR, 211)), "\\Device\\Tape83", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst84", BRACK(FHDEV(DEV_TAPE_MAJOR, 212)), "\\Device\\Tape84", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst85", BRACK(FHDEV(DEV_TAPE_MAJOR, 213)), "\\Device\\Tape85", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst86", BRACK(FHDEV(DEV_TAPE_MAJOR, 214)), "\\Device\\Tape86", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst87", BRACK(FHDEV(DEV_TAPE_MAJOR, 215)), "\\Device\\Tape87", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst88", BRACK(FHDEV(DEV_TAPE_MAJOR, 216)), "\\Device\\Tape88", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst89", BRACK(FHDEV(DEV_TAPE_MAJOR, 217)), "\\Device\\Tape89", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst90", BRACK(FHDEV(DEV_TAPE_MAJOR, 218)), "\\Device\\Tape90", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst91", BRACK(FHDEV(DEV_TAPE_MAJOR, 219)), "\\Device\\Tape91", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst92", BRACK(FHDEV(DEV_TAPE_MAJOR, 220)), "\\Device\\Tape92", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst93", BRACK(FHDEV(DEV_TAPE_MAJOR, 221)), "\\Device\\Tape93", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst94", BRACK(FHDEV(DEV_TAPE_MAJOR, 222)), "\\Device\\Tape94", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst95", BRACK(FHDEV(DEV_TAPE_MAJOR, 223)), "\\Device\\Tape95", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst96", BRACK(FHDEV(DEV_TAPE_MAJOR, 224)), "\\Device\\Tape96", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst97", BRACK(FHDEV(DEV_TAPE_MAJOR, 225)), "\\Device\\Tape97", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst98", BRACK(FHDEV(DEV_TAPE_MAJOR, 226)), "\\Device\\Tape98", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst99", BRACK(FHDEV(DEV_TAPE_MAJOR, 227)), "\\Device\\Tape99", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst100", BRACK(FHDEV(DEV_TAPE_MAJOR, 228)), "\\Device\\Tape100", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst101", BRACK(FHDEV(DEV_TAPE_MAJOR, 229)), "\\Device\\Tape101", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst102", BRACK(FHDEV(DEV_TAPE_MAJOR, 230)), "\\Device\\Tape102", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst103", BRACK(FHDEV(DEV_TAPE_MAJOR, 231)), "\\Device\\Tape103", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst104", BRACK(FHDEV(DEV_TAPE_MAJOR, 232)), "\\Device\\Tape104", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst105", BRACK(FHDEV(DEV_TAPE_MAJOR, 233)), "\\Device\\Tape105", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst106", BRACK(FHDEV(DEV_TAPE_MAJOR, 234)), "\\Device\\Tape106", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst107", BRACK(FHDEV(DEV_TAPE_MAJOR, 235)), "\\Device\\Tape107", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst108", BRACK(FHDEV(DEV_TAPE_MAJOR, 236)), "\\Device\\Tape108", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst109", BRACK(FHDEV(DEV_TAPE_MAJOR, 237)), "\\Device\\Tape109", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst110", BRACK(FHDEV(DEV_TAPE_MAJOR, 238)), "\\Device\\Tape110", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst111", BRACK(FHDEV(DEV_TAPE_MAJOR, 239)), "\\Device\\Tape111", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst112", BRACK(FHDEV(DEV_TAPE_MAJOR, 240)), "\\Device\\Tape112", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst113", BRACK(FHDEV(DEV_TAPE_MAJOR, 241)), "\\Device\\Tape113", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst114", BRACK(FHDEV(DEV_TAPE_MAJOR, 242)), "\\Device\\Tape114", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst115", BRACK(FHDEV(DEV_TAPE_MAJOR, 243)), "\\Device\\Tape115", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst116", BRACK(FHDEV(DEV_TAPE_MAJOR, 244)), "\\Device\\Tape116", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst117", BRACK(FHDEV(DEV_TAPE_MAJOR, 245)), "\\Device\\Tape117", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst118", BRACK(FHDEV(DEV_TAPE_MAJOR, 246)), "\\Device\\Tape118", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst119", BRACK(FHDEV(DEV_TAPE_MAJOR, 247)), "\\Device\\Tape119", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst120", BRACK(FHDEV(DEV_TAPE_MAJOR, 248)), "\\Device\\Tape120", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst121", BRACK(FHDEV(DEV_TAPE_MAJOR, 249)), "\\Device\\Tape121", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst122", BRACK(FHDEV(DEV_TAPE_MAJOR, 250)), "\\Device\\Tape122", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst123", BRACK(FHDEV(DEV_TAPE_MAJOR, 251)), "\\Device\\Tape123", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst124", BRACK(FHDEV(DEV_TAPE_MAJOR, 252)), "\\Device\\Tape124", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst125", BRACK(FHDEV(DEV_TAPE_MAJOR, 253)), "\\Device\\Tape125", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst126", BRACK(FHDEV(DEV_TAPE_MAJOR, 254)), "\\Device\\Tape126", exists_ntdev, S_IFCHR, 真},
  {"/dev/nst127", BRACK(FHDEV(DEV_TAPE_MAJOR, 255)), "\\Device\\Tape127", exists_ntdev, S_IFCHR, 真},
  {"/dev/null", BRACK(FH_NULL), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {"/dev/ptmx", BRACK(FH_PTMX), "/dev/ptmx", exists, S_IFCHR, 真},
  {"/dev/pty0", BRACK(FHDEV(DEV_PTYS_MAJOR, 0)), "/dev/pty0", exists_pty, S_IFCHR, 真},
  {"/dev/pty1", BRACK(FHDEV(DEV_PTYS_MAJOR, 1)), "/dev/pty1", exists_pty, S_IFCHR, 真},
  {"/dev/pty2", BRACK(FHDEV(DEV_PTYS_MAJOR, 2)), "/dev/pty2", exists_pty, S_IFCHR, 真},
  {"/dev/pty3", BRACK(FHDEV(DEV_PTYS_MAJOR, 3)), "/dev/pty3", exists_pty, S_IFCHR, 真},
  {"/dev/pty4", BRACK(FHDEV(DEV_PTYS_MAJOR, 4)), "/dev/pty4", exists_pty, S_IFCHR, 真},
  {"/dev/pty5", BRACK(FHDEV(DEV_PTYS_MAJOR, 5)), "/dev/pty5", exists_pty, S_IFCHR, 真},
  {"/dev/pty6", BRACK(FHDEV(DEV_PTYS_MAJOR, 6)), "/dev/pty6", exists_pty, S_IFCHR, 真},
  {"/dev/pty7", BRACK(FHDEV(DEV_PTYS_MAJOR, 7)), "/dev/pty7", exists_pty, S_IFCHR, 真},
  {"/dev/pty8", BRACK(FHDEV(DEV_PTYS_MAJOR, 8)), "/dev/pty8", exists_pty, S_IFCHR, 真},
  {"/dev/pty9", BRACK(FHDEV(DEV_PTYS_MAJOR, 9)), "/dev/pty9", exists_pty, S_IFCHR, 真},
  {"/dev/pty10", BRACK(FHDEV(DEV_PTYS_MAJOR, 10)), "/dev/pty10", exists_pty, S_IFCHR, 真},
  {"/dev/pty11", BRACK(FHDEV(DEV_PTYS_MAJOR, 11)), "/dev/pty11", exists_pty, S_IFCHR, 真},
  {"/dev/pty12", BRACK(FHDEV(DEV_PTYS_MAJOR, 12)), "/dev/pty12", exists_pty, S_IFCHR, 真},
  {"/dev/pty13", BRACK(FHDEV(DEV_PTYS_MAJOR, 13)), "/dev/pty13", exists_pty, S_IFCHR, 真},
  {"/dev/pty14", BRACK(FHDEV(DEV_PTYS_MAJOR, 14)), "/dev/pty14", exists_pty, S_IFCHR, 真},
  {"/dev/pty15", BRACK(FHDEV(DEV_PTYS_MAJOR, 15)), "/dev/pty15", exists_pty, S_IFCHR, 真},
  {"/dev/pty16", BRACK(FHDEV(DEV_PTYS_MAJOR, 16)), "/dev/pty16", exists_pty, S_IFCHR, 真},
  {"/dev/pty17", BRACK(FHDEV(DEV_PTYS_MAJOR, 17)), "/dev/pty17", exists_pty, S_IFCHR, 真},
  {"/dev/pty18", BRACK(FHDEV(DEV_PTYS_MAJOR, 18)), "/dev/pty18", exists_pty, S_IFCHR, 真},
  {"/dev/pty19", BRACK(FHDEV(DEV_PTYS_MAJOR, 19)), "/dev/pty19", exists_pty, S_IFCHR, 真},
  {"/dev/pty20", BRACK(FHDEV(DEV_PTYS_MAJOR, 20)), "/dev/pty20", exists_pty, S_IFCHR, 真},
  {"/dev/pty21", BRACK(FHDEV(DEV_PTYS_MAJOR, 21)), "/dev/pty21", exists_pty, S_IFCHR, 真},
  {"/dev/pty22", BRACK(FHDEV(DEV_PTYS_MAJOR, 22)), "/dev/pty22", exists_pty, S_IFCHR, 真},
  {"/dev/pty23", BRACK(FHDEV(DEV_PTYS_MAJOR, 23)), "/dev/pty23", exists_pty, S_IFCHR, 真},
  {"/dev/pty24", BRACK(FHDEV(DEV_PTYS_MAJOR, 24)), "/dev/pty24", exists_pty, S_IFCHR, 真},
  {"/dev/pty25", BRACK(FHDEV(DEV_PTYS_MAJOR, 25)), "/dev/pty25", exists_pty, S_IFCHR, 真},
  {"/dev/pty26", BRACK(FHDEV(DEV_PTYS_MAJOR, 26)), "/dev/pty26", exists_pty, S_IFCHR, 真},
  {"/dev/pty27", BRACK(FHDEV(DEV_PTYS_MAJOR, 27)), "/dev/pty27", exists_pty, S_IFCHR, 真},
  {"/dev/pty28", BRACK(FHDEV(DEV_PTYS_MAJOR, 28)), "/dev/pty28", exists_pty, S_IFCHR, 真},
  {"/dev/pty29", BRACK(FHDEV(DEV_PTYS_MAJOR, 29)), "/dev/pty29", exists_pty, S_IFCHR, 真},
  {"/dev/pty30", BRACK(FHDEV(DEV_PTYS_MAJOR, 30)), "/dev/pty30", exists_pty, S_IFCHR, 真},
  {"/dev/pty31", BRACK(FHDEV(DEV_PTYS_MAJOR, 31)), "/dev/pty31", exists_pty, S_IFCHR, 真},
  {"/dev/pty32", BRACK(FHDEV(DEV_PTYS_MAJOR, 32)), "/dev/pty32", exists_pty, S_IFCHR, 真},
  {"/dev/pty33", BRACK(FHDEV(DEV_PTYS_MAJOR, 33)), "/dev/pty33", exists_pty, S_IFCHR, 真},
  {"/dev/pty34", BRACK(FHDEV(DEV_PTYS_MAJOR, 34)), "/dev/pty34", exists_pty, S_IFCHR, 真},
  {"/dev/pty35", BRACK(FHDEV(DEV_PTYS_MAJOR, 35)), "/dev/pty35", exists_pty, S_IFCHR, 真},
  {"/dev/pty36", BRACK(FHDEV(DEV_PTYS_MAJOR, 36)), "/dev/pty36", exists_pty, S_IFCHR, 真},
  {"/dev/pty37", BRACK(FHDEV(DEV_PTYS_MAJOR, 37)), "/dev/pty37", exists_pty, S_IFCHR, 真},
  {"/dev/pty38", BRACK(FHDEV(DEV_PTYS_MAJOR, 38)), "/dev/pty38", exists_pty, S_IFCHR, 真},
  {"/dev/pty39", BRACK(FHDEV(DEV_PTYS_MAJOR, 39)), "/dev/pty39", exists_pty, S_IFCHR, 真},
  {"/dev/pty40", BRACK(FHDEV(DEV_PTYS_MAJOR, 40)), "/dev/pty40", exists_pty, S_IFCHR, 真},
  {"/dev/pty41", BRACK(FHDEV(DEV_PTYS_MAJOR, 41)), "/dev/pty41", exists_pty, S_IFCHR, 真},
  {"/dev/pty42", BRACK(FHDEV(DEV_PTYS_MAJOR, 42)), "/dev/pty42", exists_pty, S_IFCHR, 真},
  {"/dev/pty43", BRACK(FHDEV(DEV_PTYS_MAJOR, 43)), "/dev/pty43", exists_pty, S_IFCHR, 真},
  {"/dev/pty44", BRACK(FHDEV(DEV_PTYS_MAJOR, 44)), "/dev/pty44", exists_pty, S_IFCHR, 真},
  {"/dev/pty45", BRACK(FHDEV(DEV_PTYS_MAJOR, 45)), "/dev/pty45", exists_pty, S_IFCHR, 真},
  {"/dev/pty46", BRACK(FHDEV(DEV_PTYS_MAJOR, 46)), "/dev/pty46", exists_pty, S_IFCHR, 真},
  {"/dev/pty47", BRACK(FHDEV(DEV_PTYS_MAJOR, 47)), "/dev/pty47", exists_pty, S_IFCHR, 真},
  {"/dev/pty48", BRACK(FHDEV(DEV_PTYS_MAJOR, 48)), "/dev/pty48", exists_pty, S_IFCHR, 真},
  {"/dev/pty49", BRACK(FHDEV(DEV_PTYS_MAJOR, 49)), "/dev/pty49", exists_pty, S_IFCHR, 真},
  {"/dev/pty50", BRACK(FHDEV(DEV_PTYS_MAJOR, 50)), "/dev/pty50", exists_pty, S_IFCHR, 真},
  {"/dev/pty51", BRACK(FHDEV(DEV_PTYS_MAJOR, 51)), "/dev/pty51", exists_pty, S_IFCHR, 真},
  {"/dev/pty52", BRACK(FHDEV(DEV_PTYS_MAJOR, 52)), "/dev/pty52", exists_pty, S_IFCHR, 真},
  {"/dev/pty53", BRACK(FHDEV(DEV_PTYS_MAJOR, 53)), "/dev/pty53", exists_pty, S_IFCHR, 真},
  {"/dev/pty54", BRACK(FHDEV(DEV_PTYS_MAJOR, 54)), "/dev/pty54", exists_pty, S_IFCHR, 真},
  {"/dev/pty55", BRACK(FHDEV(DEV_PTYS_MAJOR, 55)), "/dev/pty55", exists_pty, S_IFCHR, 真},
  {"/dev/pty56", BRACK(FHDEV(DEV_PTYS_MAJOR, 56)), "/dev/pty56", exists_pty, S_IFCHR, 真},
  {"/dev/pty57", BRACK(FHDEV(DEV_PTYS_MAJOR, 57)), "/dev/pty57", exists_pty, S_IFCHR, 真},
  {"/dev/pty58", BRACK(FHDEV(DEV_PTYS_MAJOR, 58)), "/dev/pty58", exists_pty, S_IFCHR, 真},
  {"/dev/pty59", BRACK(FHDEV(DEV_PTYS_MAJOR, 59)), "/dev/pty59", exists_pty, S_IFCHR, 真},
  {"/dev/pty60", BRACK(FHDEV(DEV_PTYS_MAJOR, 60)), "/dev/pty60", exists_pty, S_IFCHR, 真},
  {"/dev/pty61", BRACK(FHDEV(DEV_PTYS_MAJOR, 61)), "/dev/pty61", exists_pty, S_IFCHR, 真},
  {"/dev/pty62", BRACK(FHDEV(DEV_PTYS_MAJOR, 62)), "/dev/pty62", exists_pty, S_IFCHR, 真},
  {"/dev/pty63", BRACK(FHDEV(DEV_PTYS_MAJOR, 63)), "/dev/pty63", exists_pty, S_IFCHR, 真},
  {"/dev/pty64", BRACK(FHDEV(DEV_PTYS_MAJOR, 64)), "/dev/pty64", exists_pty, S_IFCHR, 真},
  {"/dev/pty65", BRACK(FHDEV(DEV_PTYS_MAJOR, 65)), "/dev/pty65", exists_pty, S_IFCHR, 真},
  {"/dev/pty66", BRACK(FHDEV(DEV_PTYS_MAJOR, 66)), "/dev/pty66", exists_pty, S_IFCHR, 真},
  {"/dev/pty67", BRACK(FHDEV(DEV_PTYS_MAJOR, 67)), "/dev/pty67", exists_pty, S_IFCHR, 真},
  {"/dev/pty68", BRACK(FHDEV(DEV_PTYS_MAJOR, 68)), "/dev/pty68", exists_pty, S_IFCHR, 真},
  {"/dev/pty69", BRACK(FHDEV(DEV_PTYS_MAJOR, 69)), "/dev/pty69", exists_pty, S_IFCHR, 真},
  {"/dev/pty70", BRACK(FHDEV(DEV_PTYS_MAJOR, 70)), "/dev/pty70", exists_pty, S_IFCHR, 真},
  {"/dev/pty71", BRACK(FHDEV(DEV_PTYS_MAJOR, 71)), "/dev/pty71", exists_pty, S_IFCHR, 真},
  {"/dev/pty72", BRACK(FHDEV(DEV_PTYS_MAJOR, 72)), "/dev/pty72", exists_pty, S_IFCHR, 真},
  {"/dev/pty73", BRACK(FHDEV(DEV_PTYS_MAJOR, 73)), "/dev/pty73", exists_pty, S_IFCHR, 真},
  {"/dev/pty74", BRACK(FHDEV(DEV_PTYS_MAJOR, 74)), "/dev/pty74", exists_pty, S_IFCHR, 真},
  {"/dev/pty75", BRACK(FHDEV(DEV_PTYS_MAJOR, 75)), "/dev/pty75", exists_pty, S_IFCHR, 真},
  {"/dev/pty76", BRACK(FHDEV(DEV_PTYS_MAJOR, 76)), "/dev/pty76", exists_pty, S_IFCHR, 真},
  {"/dev/pty77", BRACK(FHDEV(DEV_PTYS_MAJOR, 77)), "/dev/pty77", exists_pty, S_IFCHR, 真},
  {"/dev/pty78", BRACK(FHDEV(DEV_PTYS_MAJOR, 78)), "/dev/pty78", exists_pty, S_IFCHR, 真},
  {"/dev/pty79", BRACK(FHDEV(DEV_PTYS_MAJOR, 79)), "/dev/pty79", exists_pty, S_IFCHR, 真},
  {"/dev/pty80", BRACK(FHDEV(DEV_PTYS_MAJOR, 80)), "/dev/pty80", exists_pty, S_IFCHR, 真},
  {"/dev/pty81", BRACK(FHDEV(DEV_PTYS_MAJOR, 81)), "/dev/pty81", exists_pty, S_IFCHR, 真},
  {"/dev/pty82", BRACK(FHDEV(DEV_PTYS_MAJOR, 82)), "/dev/pty82", exists_pty, S_IFCHR, 真},
  {"/dev/pty83", BRACK(FHDEV(DEV_PTYS_MAJOR, 83)), "/dev/pty83", exists_pty, S_IFCHR, 真},
  {"/dev/pty84", BRACK(FHDEV(DEV_PTYS_MAJOR, 84)), "/dev/pty84", exists_pty, S_IFCHR, 真},
  {"/dev/pty85", BRACK(FHDEV(DEV_PTYS_MAJOR, 85)), "/dev/pty85", exists_pty, S_IFCHR, 真},
  {"/dev/pty86", BRACK(FHDEV(DEV_PTYS_MAJOR, 86)), "/dev/pty86", exists_pty, S_IFCHR, 真},
  {"/dev/pty87", BRACK(FHDEV(DEV_PTYS_MAJOR, 87)), "/dev/pty87", exists_pty, S_IFCHR, 真},
  {"/dev/pty88", BRACK(FHDEV(DEV_PTYS_MAJOR, 88)), "/dev/pty88", exists_pty, S_IFCHR, 真},
  {"/dev/pty89", BRACK(FHDEV(DEV_PTYS_MAJOR, 89)), "/dev/pty89", exists_pty, S_IFCHR, 真},
  {"/dev/pty90", BRACK(FHDEV(DEV_PTYS_MAJOR, 90)), "/dev/pty90", exists_pty, S_IFCHR, 真},
  {"/dev/pty91", BRACK(FHDEV(DEV_PTYS_MAJOR, 91)), "/dev/pty91", exists_pty, S_IFCHR, 真},
  {"/dev/pty92", BRACK(FHDEV(DEV_PTYS_MAJOR, 92)), "/dev/pty92", exists_pty, S_IFCHR, 真},
  {"/dev/pty93", BRACK(FHDEV(DEV_PTYS_MAJOR, 93)), "/dev/pty93", exists_pty, S_IFCHR, 真},
  {"/dev/pty94", BRACK(FHDEV(DEV_PTYS_MAJOR, 94)), "/dev/pty94", exists_pty, S_IFCHR, 真},
  {"/dev/pty95", BRACK(FHDEV(DEV_PTYS_MAJOR, 95)), "/dev/pty95", exists_pty, S_IFCHR, 真},
  {"/dev/pty96", BRACK(FHDEV(DEV_PTYS_MAJOR, 96)), "/dev/pty96", exists_pty, S_IFCHR, 真},
  {"/dev/pty97", BRACK(FHDEV(DEV_PTYS_MAJOR, 97)), "/dev/pty97", exists_pty, S_IFCHR, 真},
  {"/dev/pty98", BRACK(FHDEV(DEV_PTYS_MAJOR, 98)), "/dev/pty98", exists_pty, S_IFCHR, 真},
  {"/dev/pty99", BRACK(FHDEV(DEV_PTYS_MAJOR, 99)), "/dev/pty99", exists_pty, S_IFCHR, 真},
  {"/dev/pty100", BRACK(FHDEV(DEV_PTYS_MAJOR, 100)), "/dev/pty100", exists_pty, S_IFCHR, 真},
  {"/dev/pty101", BRACK(FHDEV(DEV_PTYS_MAJOR, 101)), "/dev/pty101", exists_pty, S_IFCHR, 真},
  {"/dev/pty102", BRACK(FHDEV(DEV_PTYS_MAJOR, 102)), "/dev/pty102", exists_pty, S_IFCHR, 真},
  {"/dev/pty103", BRACK(FHDEV(DEV_PTYS_MAJOR, 103)), "/dev/pty103", exists_pty, S_IFCHR, 真},
  {"/dev/pty104", BRACK(FHDEV(DEV_PTYS_MAJOR, 104)), "/dev/pty104", exists_pty, S_IFCHR, 真},
  {"/dev/pty105", BRACK(FHDEV(DEV_PTYS_MAJOR, 105)), "/dev/pty105", exists_pty, S_IFCHR, 真},
  {"/dev/pty106", BRACK(FHDEV(DEV_PTYS_MAJOR, 106)), "/dev/pty106", exists_pty, S_IFCHR, 真},
  {"/dev/pty107", BRACK(FHDEV(DEV_PTYS_MAJOR, 107)), "/dev/pty107", exists_pty, S_IFCHR, 真},
  {"/dev/pty108", BRACK(FHDEV(DEV_PTYS_MAJOR, 108)), "/dev/pty108", exists_pty, S_IFCHR, 真},
  {"/dev/pty109", BRACK(FHDEV(DEV_PTYS_MAJOR, 109)), "/dev/pty109", exists_pty, S_IFCHR, 真},
  {"/dev/pty110", BRACK(FHDEV(DEV_PTYS_MAJOR, 110)), "/dev/pty110", exists_pty, S_IFCHR, 真},
  {"/dev/pty111", BRACK(FHDEV(DEV_PTYS_MAJOR, 111)), "/dev/pty111", exists_pty, S_IFCHR, 真},
  {"/dev/pty112", BRACK(FHDEV(DEV_PTYS_MAJOR, 112)), "/dev/pty112", exists_pty, S_IFCHR, 真},
  {"/dev/pty113", BRACK(FHDEV(DEV_PTYS_MAJOR, 113)), "/dev/pty113", exists_pty, S_IFCHR, 真},
  {"/dev/pty114", BRACK(FHDEV(DEV_PTYS_MAJOR, 114)), "/dev/pty114", exists_pty, S_IFCHR, 真},
  {"/dev/pty115", BRACK(FHDEV(DEV_PTYS_MAJOR, 115)), "/dev/pty115", exists_pty, S_IFCHR, 真},
  {"/dev/pty116", BRACK(FHDEV(DEV_PTYS_MAJOR, 116)), "/dev/pty116", exists_pty, S_IFCHR, 真},
  {"/dev/pty117", BRACK(FHDEV(DEV_PTYS_MAJOR, 117)), "/dev/pty117", exists_pty, S_IFCHR, 真},
  {"/dev/pty118", BRACK(FHDEV(DEV_PTYS_MAJOR, 118)), "/dev/pty118", exists_pty, S_IFCHR, 真},
  {"/dev/pty119", BRACK(FHDEV(DEV_PTYS_MAJOR, 119)), "/dev/pty119", exists_pty, S_IFCHR, 真},
  {"/dev/pty120", BRACK(FHDEV(DEV_PTYS_MAJOR, 120)), "/dev/pty120", exists_pty, S_IFCHR, 真},
  {"/dev/pty121", BRACK(FHDEV(DEV_PTYS_MAJOR, 121)), "/dev/pty121", exists_pty, S_IFCHR, 真},
  {"/dev/pty122", BRACK(FHDEV(DEV_PTYS_MAJOR, 122)), "/dev/pty122", exists_pty, S_IFCHR, 真},
  {"/dev/pty123", BRACK(FHDEV(DEV_PTYS_MAJOR, 123)), "/dev/pty123", exists_pty, S_IFCHR, 真},
  {"/dev/pty124", BRACK(FHDEV(DEV_PTYS_MAJOR, 124)), "/dev/pty124", exists_pty, S_IFCHR, 真},
  {"/dev/pty125", BRACK(FHDEV(DEV_PTYS_MAJOR, 125)), "/dev/pty125", exists_pty, S_IFCHR, 真},
  {"/dev/pty126", BRACK(FHDEV(DEV_PTYS_MAJOR, 126)), "/dev/pty126", exists_pty, S_IFCHR, 真},
  {"/dev/pty127", BRACK(FHDEV(DEV_PTYS_MAJOR, 127)), "/dev/pty127", exists_pty, S_IFCHR, 真},
  {"/dev/random", BRACK(FH_RANDOM), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {"/dev/scd0", BRACK(FHDEV(DEV_CDROM_MAJOR, 0)), "\\Device\\CdRom0", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd1", BRACK(FHDEV(DEV_CDROM_MAJOR, 1)), "\\Device\\CdRom1", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd2", BRACK(FHDEV(DEV_CDROM_MAJOR, 2)), "\\Device\\CdRom2", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd3", BRACK(FHDEV(DEV_CDROM_MAJOR, 3)), "\\Device\\CdRom3", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd4", BRACK(FHDEV(DEV_CDROM_MAJOR, 4)), "\\Device\\CdRom4", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd5", BRACK(FHDEV(DEV_CDROM_MAJOR, 5)), "\\Device\\CdRom5", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd6", BRACK(FHDEV(DEV_CDROM_MAJOR, 6)), "\\Device\\CdRom6", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd7", BRACK(FHDEV(DEV_CDROM_MAJOR, 7)), "\\Device\\CdRom7", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd8", BRACK(FHDEV(DEV_CDROM_MAJOR, 8)), "\\Device\\CdRom8", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd9", BRACK(FHDEV(DEV_CDROM_MAJOR, 9)), "\\Device\\CdRom9", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd10", BRACK(FHDEV(DEV_CDROM_MAJOR, 10)), "\\Device\\CdRom10", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd11", BRACK(FHDEV(DEV_CDROM_MAJOR, 11)), "\\Device\\CdRom11", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd12", BRACK(FHDEV(DEV_CDROM_MAJOR, 12)), "\\Device\\CdRom12", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd13", BRACK(FHDEV(DEV_CDROM_MAJOR, 13)), "\\Device\\CdRom13", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd14", BRACK(FHDEV(DEV_CDROM_MAJOR, 14)), "\\Device\\CdRom14", exists_ntdev, S_IFBLK, 真},
  {"/dev/scd15", BRACK(FHDEV(DEV_CDROM_MAJOR, 15)), "\\Device\\CdRom15", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr0", BRACK(FHDEV(DEV_CDROM_MAJOR, 0)), "\\Device\\CdRom0", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr1", BRACK(FHDEV(DEV_CDROM_MAJOR, 1)), "\\Device\\CdRom1", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr2", BRACK(FHDEV(DEV_CDROM_MAJOR, 2)), "\\Device\\CdRom2", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr3", BRACK(FHDEV(DEV_CDROM_MAJOR, 3)), "\\Device\\CdRom3", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr4", BRACK(FHDEV(DEV_CDROM_MAJOR, 4)), "\\Device\\CdRom4", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr5", BRACK(FHDEV(DEV_CDROM_MAJOR, 5)), "\\Device\\CdRom5", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr6", BRACK(FHDEV(DEV_CDROM_MAJOR, 6)), "\\Device\\CdRom6", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr7", BRACK(FHDEV(DEV_CDROM_MAJOR, 7)), "\\Device\\CdRom7", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr8", BRACK(FHDEV(DEV_CDROM_MAJOR, 8)), "\\Device\\CdRom8", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr9", BRACK(FHDEV(DEV_CDROM_MAJOR, 9)), "\\Device\\CdRom9", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr10", BRACK(FHDEV(DEV_CDROM_MAJOR, 10)), "\\Device\\CdRom10", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr11", BRACK(FHDEV(DEV_CDROM_MAJOR, 11)), "\\Device\\CdRom11", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr12", BRACK(FHDEV(DEV_CDROM_MAJOR, 12)), "\\Device\\CdRom12", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr13", BRACK(FHDEV(DEV_CDROM_MAJOR, 13)), "\\Device\\CdRom13", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr14", BRACK(FHDEV(DEV_CDROM_MAJOR, 14)), "\\Device\\CdRom14", exists_ntdev, S_IFBLK, 真},
  {"/dev/sr15", BRACK(FHDEV(DEV_CDROM_MAJOR, 15)), "\\Device\\CdRom15", exists_ntdev, S_IFBLK, 真},
  {"/dev/st0", BRACK(FHDEV(DEV_TAPE_MAJOR, 0)), "\\Device\\Tape0", exists_ntdev, S_IFCHR, 真},
  {"/dev/st1", BRACK(FHDEV(DEV_TAPE_MAJOR, 1)), "\\Device\\Tape1", exists_ntdev, S_IFCHR, 真},
  {"/dev/st2", BRACK(FHDEV(DEV_TAPE_MAJOR, 2)), "\\Device\\Tape2", exists_ntdev, S_IFCHR, 真},
  {"/dev/st3", BRACK(FHDEV(DEV_TAPE_MAJOR, 3)), "\\Device\\Tape3", exists_ntdev, S_IFCHR, 真},
  {"/dev/st4", BRACK(FHDEV(DEV_TAPE_MAJOR, 4)), "\\Device\\Tape4", exists_ntdev, S_IFCHR, 真},
  {"/dev/st5", BRACK(FHDEV(DEV_TAPE_MAJOR, 5)), "\\Device\\Tape5", exists_ntdev, S_IFCHR, 真},
  {"/dev/st6", BRACK(FHDEV(DEV_TAPE_MAJOR, 6)), "\\Device\\Tape6", exists_ntdev, S_IFCHR, 真},
  {"/dev/st7", BRACK(FHDEV(DEV_TAPE_MAJOR, 7)), "\\Device\\Tape7", exists_ntdev, S_IFCHR, 真},
  {"/dev/st8", BRACK(FHDEV(DEV_TAPE_MAJOR, 8)), "\\Device\\Tape8", exists_ntdev, S_IFCHR, 真},
  {"/dev/st9", BRACK(FHDEV(DEV_TAPE_MAJOR, 9)), "\\Device\\Tape9", exists_ntdev, S_IFCHR, 真},
  {"/dev/st10", BRACK(FHDEV(DEV_TAPE_MAJOR, 10)), "\\Device\\Tape10", exists_ntdev, S_IFCHR, 真},
  {"/dev/st11", BRACK(FHDEV(DEV_TAPE_MAJOR, 11)), "\\Device\\Tape11", exists_ntdev, S_IFCHR, 真},
  {"/dev/st12", BRACK(FHDEV(DEV_TAPE_MAJOR, 12)), "\\Device\\Tape12", exists_ntdev, S_IFCHR, 真},
  {"/dev/st13", BRACK(FHDEV(DEV_TAPE_MAJOR, 13)), "\\Device\\Tape13", exists_ntdev, S_IFCHR, 真},
  {"/dev/st14", BRACK(FHDEV(DEV_TAPE_MAJOR, 14)), "\\Device\\Tape14", exists_ntdev, S_IFCHR, 真},
  {"/dev/st15", BRACK(FHDEV(DEV_TAPE_MAJOR, 15)), "\\Device\\Tape15", exists_ntdev, S_IFCHR, 真},
  {"/dev/st16", BRACK(FHDEV(DEV_TAPE_MAJOR, 16)), "\\Device\\Tape16", exists_ntdev, S_IFCHR, 真},
  {"/dev/st17", BRACK(FHDEV(DEV_TAPE_MAJOR, 17)), "\\Device\\Tape17", exists_ntdev, S_IFCHR, 真},
  {"/dev/st18", BRACK(FHDEV(DEV_TAPE_MAJOR, 18)), "\\Device\\Tape18", exists_ntdev, S_IFCHR, 真},
  {"/dev/st19", BRACK(FHDEV(DEV_TAPE_MAJOR, 19)), "\\Device\\Tape19", exists_ntdev, S_IFCHR, 真},
  {"/dev/st20", BRACK(FHDEV(DEV_TAPE_MAJOR, 20)), "\\Device\\Tape20", exists_ntdev, S_IFCHR, 真},
  {"/dev/st21", BRACK(FHDEV(DEV_TAPE_MAJOR, 21)), "\\Device\\Tape21", exists_ntdev, S_IFCHR, 真},
  {"/dev/st22", BRACK(FHDEV(DEV_TAPE_MAJOR, 22)), "\\Device\\Tape22", exists_ntdev, S_IFCHR, 真},
  {"/dev/st23", BRACK(FHDEV(DEV_TAPE_MAJOR, 23)), "\\Device\\Tape23", exists_ntdev, S_IFCHR, 真},
  {"/dev/st24", BRACK(FHDEV(DEV_TAPE_MAJOR, 24)), "\\Device\\Tape24", exists_ntdev, S_IFCHR, 真},
  {"/dev/st25", BRACK(FHDEV(DEV_TAPE_MAJOR, 25)), "\\Device\\Tape25", exists_ntdev, S_IFCHR, 真},
  {"/dev/st26", BRACK(FHDEV(DEV_TAPE_MAJOR, 26)), "\\Device\\Tape26", exists_ntdev, S_IFCHR, 真},
  {"/dev/st27", BRACK(FHDEV(DEV_TAPE_MAJOR, 27)), "\\Device\\Tape27", exists_ntdev, S_IFCHR, 真},
  {"/dev/st28", BRACK(FHDEV(DEV_TAPE_MAJOR, 28)), "\\Device\\Tape28", exists_ntdev, S_IFCHR, 真},
  {"/dev/st29", BRACK(FHDEV(DEV_TAPE_MAJOR, 29)), "\\Device\\Tape29", exists_ntdev, S_IFCHR, 真},
  {"/dev/st30", BRACK(FHDEV(DEV_TAPE_MAJOR, 30)), "\\Device\\Tape30", exists_ntdev, S_IFCHR, 真},
  {"/dev/st31", BRACK(FHDEV(DEV_TAPE_MAJOR, 31)), "\\Device\\Tape31", exists_ntdev, S_IFCHR, 真},
  {"/dev/st32", BRACK(FHDEV(DEV_TAPE_MAJOR, 32)), "\\Device\\Tape32", exists_ntdev, S_IFCHR, 真},
  {"/dev/st33", BRACK(FHDEV(DEV_TAPE_MAJOR, 33)), "\\Device\\Tape33", exists_ntdev, S_IFCHR, 真},
  {"/dev/st34", BRACK(FHDEV(DEV_TAPE_MAJOR, 34)), "\\Device\\Tape34", exists_ntdev, S_IFCHR, 真},
  {"/dev/st35", BRACK(FHDEV(DEV_TAPE_MAJOR, 35)), "\\Device\\Tape35", exists_ntdev, S_IFCHR, 真},
  {"/dev/st36", BRACK(FHDEV(DEV_TAPE_MAJOR, 36)), "\\Device\\Tape36", exists_ntdev, S_IFCHR, 真},
  {"/dev/st37", BRACK(FHDEV(DEV_TAPE_MAJOR, 37)), "\\Device\\Tape37", exists_ntdev, S_IFCHR, 真},
  {"/dev/st38", BRACK(FHDEV(DEV_TAPE_MAJOR, 38)), "\\Device\\Tape38", exists_ntdev, S_IFCHR, 真},
  {"/dev/st39", BRACK(FHDEV(DEV_TAPE_MAJOR, 39)), "\\Device\\Tape39", exists_ntdev, S_IFCHR, 真},
  {"/dev/st40", BRACK(FHDEV(DEV_TAPE_MAJOR, 40)), "\\Device\\Tape40", exists_ntdev, S_IFCHR, 真},
  {"/dev/st41", BRACK(FHDEV(DEV_TAPE_MAJOR, 41)), "\\Device\\Tape41", exists_ntdev, S_IFCHR, 真},
  {"/dev/st42", BRACK(FHDEV(DEV_TAPE_MAJOR, 42)), "\\Device\\Tape42", exists_ntdev, S_IFCHR, 真},
  {"/dev/st43", BRACK(FHDEV(DEV_TAPE_MAJOR, 43)), "\\Device\\Tape43", exists_ntdev, S_IFCHR, 真},
  {"/dev/st44", BRACK(FHDEV(DEV_TAPE_MAJOR, 44)), "\\Device\\Tape44", exists_ntdev, S_IFCHR, 真},
  {"/dev/st45", BRACK(FHDEV(DEV_TAPE_MAJOR, 45)), "\\Device\\Tape45", exists_ntdev, S_IFCHR, 真},
  {"/dev/st46", BRACK(FHDEV(DEV_TAPE_MAJOR, 46)), "\\Device\\Tape46", exists_ntdev, S_IFCHR, 真},
  {"/dev/st47", BRACK(FHDEV(DEV_TAPE_MAJOR, 47)), "\\Device\\Tape47", exists_ntdev, S_IFCHR, 真},
  {"/dev/st48", BRACK(FHDEV(DEV_TAPE_MAJOR, 48)), "\\Device\\Tape48", exists_ntdev, S_IFCHR, 真},
  {"/dev/st49", BRACK(FHDEV(DEV_TAPE_MAJOR, 49)), "\\Device\\Tape49", exists_ntdev, S_IFCHR, 真},
  {"/dev/st50", BRACK(FHDEV(DEV_TAPE_MAJOR, 50)), "\\Device\\Tape50", exists_ntdev, S_IFCHR, 真},
  {"/dev/st51", BRACK(FHDEV(DEV_TAPE_MAJOR, 51)), "\\Device\\Tape51", exists_ntdev, S_IFCHR, 真},
  {"/dev/st52", BRACK(FHDEV(DEV_TAPE_MAJOR, 52)), "\\Device\\Tape52", exists_ntdev, S_IFCHR, 真},
  {"/dev/st53", BRACK(FHDEV(DEV_TAPE_MAJOR, 53)), "\\Device\\Tape53", exists_ntdev, S_IFCHR, 真},
  {"/dev/st54", BRACK(FHDEV(DEV_TAPE_MAJOR, 54)), "\\Device\\Tape54", exists_ntdev, S_IFCHR, 真},
  {"/dev/st55", BRACK(FHDEV(DEV_TAPE_MAJOR, 55)), "\\Device\\Tape55", exists_ntdev, S_IFCHR, 真},
  {"/dev/st56", BRACK(FHDEV(DEV_TAPE_MAJOR, 56)), "\\Device\\Tape56", exists_ntdev, S_IFCHR, 真},
  {"/dev/st57", BRACK(FHDEV(DEV_TAPE_MAJOR, 57)), "\\Device\\Tape57", exists_ntdev, S_IFCHR, 真},
  {"/dev/st58", BRACK(FHDEV(DEV_TAPE_MAJOR, 58)), "\\Device\\Tape58", exists_ntdev, S_IFCHR, 真},
  {"/dev/st59", BRACK(FHDEV(DEV_TAPE_MAJOR, 59)), "\\Device\\Tape59", exists_ntdev, S_IFCHR, 真},
  {"/dev/st60", BRACK(FHDEV(DEV_TAPE_MAJOR, 60)), "\\Device\\Tape60", exists_ntdev, S_IFCHR, 真},
  {"/dev/st61", BRACK(FHDEV(DEV_TAPE_MAJOR, 61)), "\\Device\\Tape61", exists_ntdev, S_IFCHR, 真},
  {"/dev/st62", BRACK(FHDEV(DEV_TAPE_MAJOR, 62)), "\\Device\\Tape62", exists_ntdev, S_IFCHR, 真},
  {"/dev/st63", BRACK(FHDEV(DEV_TAPE_MAJOR, 63)), "\\Device\\Tape63", exists_ntdev, S_IFCHR, 真},
  {"/dev/st64", BRACK(FHDEV(DEV_TAPE_MAJOR, 64)), "\\Device\\Tape64", exists_ntdev, S_IFCHR, 真},
  {"/dev/st65", BRACK(FHDEV(DEV_TAPE_MAJOR, 65)), "\\Device\\Tape65", exists_ntdev, S_IFCHR, 真},
  {"/dev/st66", BRACK(FHDEV(DEV_TAPE_MAJOR, 66)), "\\Device\\Tape66", exists_ntdev, S_IFCHR, 真},
  {"/dev/st67", BRACK(FHDEV(DEV_TAPE_MAJOR, 67)), "\\Device\\Tape67", exists_ntdev, S_IFCHR, 真},
  {"/dev/st68", BRACK(FHDEV(DEV_TAPE_MAJOR, 68)), "\\Device\\Tape68", exists_ntdev, S_IFCHR, 真},
  {"/dev/st69", BRACK(FHDEV(DEV_TAPE_MAJOR, 69)), "\\Device\\Tape69", exists_ntdev, S_IFCHR, 真},
  {"/dev/st70", BRACK(FHDEV(DEV_TAPE_MAJOR, 70)), "\\Device\\Tape70", exists_ntdev, S_IFCHR, 真},
  {"/dev/st71", BRACK(FHDEV(DEV_TAPE_MAJOR, 71)), "\\Device\\Tape71", exists_ntdev, S_IFCHR, 真},
  {"/dev/st72", BRACK(FHDEV(DEV_TAPE_MAJOR, 72)), "\\Device\\Tape72", exists_ntdev, S_IFCHR, 真},
  {"/dev/st73", BRACK(FHDEV(DEV_TAPE_MAJOR, 73)), "\\Device\\Tape73", exists_ntdev, S_IFCHR, 真},
  {"/dev/st74", BRACK(FHDEV(DEV_TAPE_MAJOR, 74)), "\\Device\\Tape74", exists_ntdev, S_IFCHR, 真},
  {"/dev/st75", BRACK(FHDEV(DEV_TAPE_MAJOR, 75)), "\\Device\\Tape75", exists_ntdev, S_IFCHR, 真},
  {"/dev/st76", BRACK(FHDEV(DEV_TAPE_MAJOR, 76)), "\\Device\\Tape76", exists_ntdev, S_IFCHR, 真},
  {"/dev/st77", BRACK(FHDEV(DEV_TAPE_MAJOR, 77)), "\\Device\\Tape77", exists_ntdev, S_IFCHR, 真},
  {"/dev/st78", BRACK(FHDEV(DEV_TAPE_MAJOR, 78)), "\\Device\\Tape78", exists_ntdev, S_IFCHR, 真},
  {"/dev/st79", BRACK(FHDEV(DEV_TAPE_MAJOR, 79)), "\\Device\\Tape79", exists_ntdev, S_IFCHR, 真},
  {"/dev/st80", BRACK(FHDEV(DEV_TAPE_MAJOR, 80)), "\\Device\\Tape80", exists_ntdev, S_IFCHR, 真},
  {"/dev/st81", BRACK(FHDEV(DEV_TAPE_MAJOR, 81)), "\\Device\\Tape81", exists_ntdev, S_IFCHR, 真},
  {"/dev/st82", BRACK(FHDEV(DEV_TAPE_MAJOR, 82)), "\\Device\\Tape82", exists_ntdev, S_IFCHR, 真},
  {"/dev/st83", BRACK(FHDEV(DEV_TAPE_MAJOR, 83)), "\\Device\\Tape83", exists_ntdev, S_IFCHR, 真},
  {"/dev/st84", BRACK(FHDEV(DEV_TAPE_MAJOR, 84)), "\\Device\\Tape84", exists_ntdev, S_IFCHR, 真},
  {"/dev/st85", BRACK(FHDEV(DEV_TAPE_MAJOR, 85)), "\\Device\\Tape85", exists_ntdev, S_IFCHR, 真},
  {"/dev/st86", BRACK(FHDEV(DEV_TAPE_MAJOR, 86)), "\\Device\\Tape86", exists_ntdev, S_IFCHR, 真},
  {"/dev/st87", BRACK(FHDEV(DEV_TAPE_MAJOR, 87)), "\\Device\\Tape87", exists_ntdev, S_IFCHR, 真},
  {"/dev/st88", BRACK(FHDEV(DEV_TAPE_MAJOR, 88)), "\\Device\\Tape88", exists_ntdev, S_IFCHR, 真},
  {"/dev/st89", BRACK(FHDEV(DEV_TAPE_MAJOR, 89)), "\\Device\\Tape89", exists_ntdev, S_IFCHR, 真},
  {"/dev/st90", BRACK(FHDEV(DEV_TAPE_MAJOR, 90)), "\\Device\\Tape90", exists_ntdev, S_IFCHR, 真},
  {"/dev/st91", BRACK(FHDEV(DEV_TAPE_MAJOR, 91)), "\\Device\\Tape91", exists_ntdev, S_IFCHR, 真},
  {"/dev/st92", BRACK(FHDEV(DEV_TAPE_MAJOR, 92)), "\\Device\\Tape92", exists_ntdev, S_IFCHR, 真},
  {"/dev/st93", BRACK(FHDEV(DEV_TAPE_MAJOR, 93)), "\\Device\\Tape93", exists_ntdev, S_IFCHR, 真},
  {"/dev/st94", BRACK(FHDEV(DEV_TAPE_MAJOR, 94)), "\\Device\\Tape94", exists_ntdev, S_IFCHR, 真},
  {"/dev/st95", BRACK(FHDEV(DEV_TAPE_MAJOR, 95)), "\\Device\\Tape95", exists_ntdev, S_IFCHR, 真},
  {"/dev/st96", BRACK(FHDEV(DEV_TAPE_MAJOR, 96)), "\\Device\\Tape96", exists_ntdev, S_IFCHR, 真},
  {"/dev/st97", BRACK(FHDEV(DEV_TAPE_MAJOR, 97)), "\\Device\\Tape97", exists_ntdev, S_IFCHR, 真},
  {"/dev/st98", BRACK(FHDEV(DEV_TAPE_MAJOR, 98)), "\\Device\\Tape98", exists_ntdev, S_IFCHR, 真},
  {"/dev/st99", BRACK(FHDEV(DEV_TAPE_MAJOR, 99)), "\\Device\\Tape99", exists_ntdev, S_IFCHR, 真},
  {"/dev/st100", BRACK(FHDEV(DEV_TAPE_MAJOR, 100)), "\\Device\\Tape100", exists_ntdev, S_IFCHR, 真},
  {"/dev/st101", BRACK(FHDEV(DEV_TAPE_MAJOR, 101)), "\\Device\\Tape101", exists_ntdev, S_IFCHR, 真},
  {"/dev/st102", BRACK(FHDEV(DEV_TAPE_MAJOR, 102)), "\\Device\\Tape102", exists_ntdev, S_IFCHR, 真},
  {"/dev/st103", BRACK(FHDEV(DEV_TAPE_MAJOR, 103)), "\\Device\\Tape103", exists_ntdev, S_IFCHR, 真},
  {"/dev/st104", BRACK(FHDEV(DEV_TAPE_MAJOR, 104)), "\\Device\\Tape104", exists_ntdev, S_IFCHR, 真},
  {"/dev/st105", BRACK(FHDEV(DEV_TAPE_MAJOR, 105)), "\\Device\\Tape105", exists_ntdev, S_IFCHR, 真},
  {"/dev/st106", BRACK(FHDEV(DEV_TAPE_MAJOR, 106)), "\\Device\\Tape106", exists_ntdev, S_IFCHR, 真},
  {"/dev/st107", BRACK(FHDEV(DEV_TAPE_MAJOR, 107)), "\\Device\\Tape107", exists_ntdev, S_IFCHR, 真},
  {"/dev/st108", BRACK(FHDEV(DEV_TAPE_MAJOR, 108)), "\\Device\\Tape108", exists_ntdev, S_IFCHR, 真},
  {"/dev/st109", BRACK(FHDEV(DEV_TAPE_MAJOR, 109)), "\\Device\\Tape109", exists_ntdev, S_IFCHR, 真},
  {"/dev/st110", BRACK(FHDEV(DEV_TAPE_MAJOR, 110)), "\\Device\\Tape110", exists_ntdev, S_IFCHR, 真},
  {"/dev/st111", BRACK(FHDEV(DEV_TAPE_MAJOR, 111)), "\\Device\\Tape111", exists_ntdev, S_IFCHR, 真},
  {"/dev/st112", BRACK(FHDEV(DEV_TAPE_MAJOR, 112)), "\\Device\\Tape112", exists_ntdev, S_IFCHR, 真},
  {"/dev/st113", BRACK(FHDEV(DEV_TAPE_MAJOR, 113)), "\\Device\\Tape113", exists_ntdev, S_IFCHR, 真},
  {"/dev/st114", BRACK(FHDEV(DEV_TAPE_MAJOR, 114)), "\\Device\\Tape114", exists_ntdev, S_IFCHR, 真},
  {"/dev/st115", BRACK(FHDEV(DEV_TAPE_MAJOR, 115)), "\\Device\\Tape115", exists_ntdev, S_IFCHR, 真},
  {"/dev/st116", BRACK(FHDEV(DEV_TAPE_MAJOR, 116)), "\\Device\\Tape116", exists_ntdev, S_IFCHR, 真},
  {"/dev/st117", BRACK(FHDEV(DEV_TAPE_MAJOR, 117)), "\\Device\\Tape117", exists_ntdev, S_IFCHR, 真},
  {"/dev/st118", BRACK(FHDEV(DEV_TAPE_MAJOR, 118)), "\\Device\\Tape118", exists_ntdev, S_IFCHR, 真},
  {"/dev/st119", BRACK(FHDEV(DEV_TAPE_MAJOR, 119)), "\\Device\\Tape119", exists_ntdev, S_IFCHR, 真},
  {"/dev/st120", BRACK(FHDEV(DEV_TAPE_MAJOR, 120)), "\\Device\\Tape120", exists_ntdev, S_IFCHR, 真},
  {"/dev/st121", BRACK(FHDEV(DEV_TAPE_MAJOR, 121)), "\\Device\\Tape121", exists_ntdev, S_IFCHR, 真},
  {"/dev/st122", BRACK(FHDEV(DEV_TAPE_MAJOR, 122)), "\\Device\\Tape122", exists_ntdev, S_IFCHR, 真},
  {"/dev/st123", BRACK(FHDEV(DEV_TAPE_MAJOR, 123)), "\\Device\\Tape123", exists_ntdev, S_IFCHR, 真},
  {"/dev/st124", BRACK(FHDEV(DEV_TAPE_MAJOR, 124)), "\\Device\\Tape124", exists_ntdev, S_IFCHR, 真},
  {"/dev/st125", BRACK(FHDEV(DEV_TAPE_MAJOR, 125)), "\\Device\\Tape125", exists_ntdev, S_IFCHR, 真},
  {"/dev/st126", BRACK(FHDEV(DEV_TAPE_MAJOR, 126)), "\\Device\\Tape126", exists_ntdev, S_IFCHR, 真},
  {"/dev/st127", BRACK(FHDEV(DEV_TAPE_MAJOR, 127)), "\\Device\\Tape127", exists_ntdev, S_IFCHR, 真},
  {"/dev/stderr", BRACK(FH_DEV_FD), "/proc/self/fd/2", exists, S_IFLNK, 真},
  {"/dev/stdin", BRACK(FH_DEV_FD), "/proc/self/fd/0", exists, S_IFLNK, 真},
  {"/dev/stdout", BRACK(FH_DEV_FD), "/proc/self/fd/1", exists, S_IFLNK, 真},
  {"/dev/tty", BRACK(FH_TTY), "/dev/tty", exists, S_IFCHR, 真},
  {"/dev/ttyS0", BRACK(FHDEV(DEV_SERIAL_MAJOR, 0)), "\\??\\COM1", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS1", BRACK(FHDEV(DEV_SERIAL_MAJOR, 1)), "\\??\\COM2", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS2", BRACK(FHDEV(DEV_SERIAL_MAJOR, 2)), "\\??\\COM3", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS3", BRACK(FHDEV(DEV_SERIAL_MAJOR, 3)), "\\??\\COM4", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS4", BRACK(FHDEV(DEV_SERIAL_MAJOR, 4)), "\\??\\COM5", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS5", BRACK(FHDEV(DEV_SERIAL_MAJOR, 5)), "\\??\\COM6", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS6", BRACK(FHDEV(DEV_SERIAL_MAJOR, 6)), "\\??\\COM7", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS7", BRACK(FHDEV(DEV_SERIAL_MAJOR, 7)), "\\??\\COM8", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS8", BRACK(FHDEV(DEV_SERIAL_MAJOR, 8)), "\\??\\COM9", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS9", BRACK(FHDEV(DEV_SERIAL_MAJOR, 9)), "\\??\\COM10", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS10", BRACK(FHDEV(DEV_SERIAL_MAJOR, 10)), "\\??\\COM11", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS11", BRACK(FHDEV(DEV_SERIAL_MAJOR, 11)), "\\??\\COM12", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS12", BRACK(FHDEV(DEV_SERIAL_MAJOR, 12)), "\\??\\COM13", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS13", BRACK(FHDEV(DEV_SERIAL_MAJOR, 13)), "\\??\\COM14", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS14", BRACK(FHDEV(DEV_SERIAL_MAJOR, 14)), "\\??\\COM15", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS15", BRACK(FHDEV(DEV_SERIAL_MAJOR, 15)), "\\??\\COM16", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS16", BRACK(FHDEV(DEV_SERIAL_MAJOR, 16)), "\\??\\COM17", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS17", BRACK(FHDEV(DEV_SERIAL_MAJOR, 17)), "\\??\\COM18", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS18", BRACK(FHDEV(DEV_SERIAL_MAJOR, 18)), "\\??\\COM19", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS19", BRACK(FHDEV(DEV_SERIAL_MAJOR, 19)), "\\??\\COM20", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS20", BRACK(FHDEV(DEV_SERIAL_MAJOR, 20)), "\\??\\COM21", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS21", BRACK(FHDEV(DEV_SERIAL_MAJOR, 21)), "\\??\\COM22", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS22", BRACK(FHDEV(DEV_SERIAL_MAJOR, 22)), "\\??\\COM23", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS23", BRACK(FHDEV(DEV_SERIAL_MAJOR, 23)), "\\??\\COM24", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS24", BRACK(FHDEV(DEV_SERIAL_MAJOR, 24)), "\\??\\COM25", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS25", BRACK(FHDEV(DEV_SERIAL_MAJOR, 25)), "\\??\\COM26", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS26", BRACK(FHDEV(DEV_SERIAL_MAJOR, 26)), "\\??\\COM27", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS27", BRACK(FHDEV(DEV_SERIAL_MAJOR, 27)), "\\??\\COM28", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS28", BRACK(FHDEV(DEV_SERIAL_MAJOR, 28)), "\\??\\COM29", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS29", BRACK(FHDEV(DEV_SERIAL_MAJOR, 29)), "\\??\\COM30", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS30", BRACK(FHDEV(DEV_SERIAL_MAJOR, 30)), "\\??\\COM31", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS31", BRACK(FHDEV(DEV_SERIAL_MAJOR, 31)), "\\??\\COM32", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS32", BRACK(FHDEV(DEV_SERIAL_MAJOR, 32)), "\\??\\COM33", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS33", BRACK(FHDEV(DEV_SERIAL_MAJOR, 33)), "\\??\\COM34", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS34", BRACK(FHDEV(DEV_SERIAL_MAJOR, 34)), "\\??\\COM35", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS35", BRACK(FHDEV(DEV_SERIAL_MAJOR, 35)), "\\??\\COM36", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS36", BRACK(FHDEV(DEV_SERIAL_MAJOR, 36)), "\\??\\COM37", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS37", BRACK(FHDEV(DEV_SERIAL_MAJOR, 37)), "\\??\\COM38", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS38", BRACK(FHDEV(DEV_SERIAL_MAJOR, 38)), "\\??\\COM39", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS39", BRACK(FHDEV(DEV_SERIAL_MAJOR, 39)), "\\??\\COM40", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS40", BRACK(FHDEV(DEV_SERIAL_MAJOR, 40)), "\\??\\COM41", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS41", BRACK(FHDEV(DEV_SERIAL_MAJOR, 41)), "\\??\\COM42", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS42", BRACK(FHDEV(DEV_SERIAL_MAJOR, 42)), "\\??\\COM43", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS43", BRACK(FHDEV(DEV_SERIAL_MAJOR, 43)), "\\??\\COM44", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS44", BRACK(FHDEV(DEV_SERIAL_MAJOR, 44)), "\\??\\COM45", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS45", BRACK(FHDEV(DEV_SERIAL_MAJOR, 45)), "\\??\\COM46", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS46", BRACK(FHDEV(DEV_SERIAL_MAJOR, 46)), "\\??\\COM47", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS47", BRACK(FHDEV(DEV_SERIAL_MAJOR, 47)), "\\??\\COM48", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS48", BRACK(FHDEV(DEV_SERIAL_MAJOR, 48)), "\\??\\COM49", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS49", BRACK(FHDEV(DEV_SERIAL_MAJOR, 49)), "\\??\\COM50", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS50", BRACK(FHDEV(DEV_SERIAL_MAJOR, 50)), "\\??\\COM51", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS51", BRACK(FHDEV(DEV_SERIAL_MAJOR, 51)), "\\??\\COM52", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS52", BRACK(FHDEV(DEV_SERIAL_MAJOR, 52)), "\\??\\COM53", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS53", BRACK(FHDEV(DEV_SERIAL_MAJOR, 53)), "\\??\\COM54", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS54", BRACK(FHDEV(DEV_SERIAL_MAJOR, 54)), "\\??\\COM55", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS55", BRACK(FHDEV(DEV_SERIAL_MAJOR, 55)), "\\??\\COM56", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS56", BRACK(FHDEV(DEV_SERIAL_MAJOR, 56)), "\\??\\COM57", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS57", BRACK(FHDEV(DEV_SERIAL_MAJOR, 57)), "\\??\\COM58", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS58", BRACK(FHDEV(DEV_SERIAL_MAJOR, 58)), "\\??\\COM59", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS59", BRACK(FHDEV(DEV_SERIAL_MAJOR, 59)), "\\??\\COM60", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS60", BRACK(FHDEV(DEV_SERIAL_MAJOR, 60)), "\\??\\COM61", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS61", BRACK(FHDEV(DEV_SERIAL_MAJOR, 61)), "\\??\\COM62", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS62", BRACK(FHDEV(DEV_SERIAL_MAJOR, 62)), "\\??\\COM63", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS63", BRACK(FHDEV(DEV_SERIAL_MAJOR, 63)), "\\??\\COM64", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS64", BRACK(FHDEV(DEV_SERIAL_MAJOR, 64)), "\\??\\COM65", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS65", BRACK(FHDEV(DEV_SERIAL_MAJOR, 65)), "\\??\\COM66", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS66", BRACK(FHDEV(DEV_SERIAL_MAJOR, 66)), "\\??\\COM67", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS67", BRACK(FHDEV(DEV_SERIAL_MAJOR, 67)), "\\??\\COM68", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS68", BRACK(FHDEV(DEV_SERIAL_MAJOR, 68)), "\\??\\COM69", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS69", BRACK(FHDEV(DEV_SERIAL_MAJOR, 69)), "\\??\\COM70", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS70", BRACK(FHDEV(DEV_SERIAL_MAJOR, 70)), "\\??\\COM71", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS71", BRACK(FHDEV(DEV_SERIAL_MAJOR, 71)), "\\??\\COM72", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS72", BRACK(FHDEV(DEV_SERIAL_MAJOR, 72)), "\\??\\COM73", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS73", BRACK(FHDEV(DEV_SERIAL_MAJOR, 73)), "\\??\\COM74", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS74", BRACK(FHDEV(DEV_SERIAL_MAJOR, 74)), "\\??\\COM75", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS75", BRACK(FHDEV(DEV_SERIAL_MAJOR, 75)), "\\??\\COM76", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS76", BRACK(FHDEV(DEV_SERIAL_MAJOR, 76)), "\\??\\COM77", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS77", BRACK(FHDEV(DEV_SERIAL_MAJOR, 77)), "\\??\\COM78", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS78", BRACK(FHDEV(DEV_SERIAL_MAJOR, 78)), "\\??\\COM79", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS79", BRACK(FHDEV(DEV_SERIAL_MAJOR, 79)), "\\??\\COM80", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS80", BRACK(FHDEV(DEV_SERIAL_MAJOR, 80)), "\\??\\COM81", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS81", BRACK(FHDEV(DEV_SERIAL_MAJOR, 81)), "\\??\\COM82", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS82", BRACK(FHDEV(DEV_SERIAL_MAJOR, 82)), "\\??\\COM83", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS83", BRACK(FHDEV(DEV_SERIAL_MAJOR, 83)), "\\??\\COM84", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS84", BRACK(FHDEV(DEV_SERIAL_MAJOR, 84)), "\\??\\COM85", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS85", BRACK(FHDEV(DEV_SERIAL_MAJOR, 85)), "\\??\\COM86", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS86", BRACK(FHDEV(DEV_SERIAL_MAJOR, 86)), "\\??\\COM87", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS87", BRACK(FHDEV(DEV_SERIAL_MAJOR, 87)), "\\??\\COM88", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS88", BRACK(FHDEV(DEV_SERIAL_MAJOR, 88)), "\\??\\COM89", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS89", BRACK(FHDEV(DEV_SERIAL_MAJOR, 89)), "\\??\\COM90", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS90", BRACK(FHDEV(DEV_SERIAL_MAJOR, 90)), "\\??\\COM91", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS91", BRACK(FHDEV(DEV_SERIAL_MAJOR, 91)), "\\??\\COM92", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS92", BRACK(FHDEV(DEV_SERIAL_MAJOR, 92)), "\\??\\COM93", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS93", BRACK(FHDEV(DEV_SERIAL_MAJOR, 93)), "\\??\\COM94", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS94", BRACK(FHDEV(DEV_SERIAL_MAJOR, 94)), "\\??\\COM95", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS95", BRACK(FHDEV(DEV_SERIAL_MAJOR, 95)), "\\??\\COM96", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS96", BRACK(FHDEV(DEV_SERIAL_MAJOR, 96)), "\\??\\COM97", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS97", BRACK(FHDEV(DEV_SERIAL_MAJOR, 97)), "\\??\\COM98", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS98", BRACK(FHDEV(DEV_SERIAL_MAJOR, 98)), "\\??\\COM99", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS99", BRACK(FHDEV(DEV_SERIAL_MAJOR, 99)), "\\??\\COM100", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS100", BRACK(FHDEV(DEV_SERIAL_MAJOR, 100)), "\\??\\COM101", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS101", BRACK(FHDEV(DEV_SERIAL_MAJOR, 101)), "\\??\\COM102", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS102", BRACK(FHDEV(DEV_SERIAL_MAJOR, 102)), "\\??\\COM103", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS103", BRACK(FHDEV(DEV_SERIAL_MAJOR, 103)), "\\??\\COM104", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS104", BRACK(FHDEV(DEV_SERIAL_MAJOR, 104)), "\\??\\COM105", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS105", BRACK(FHDEV(DEV_SERIAL_MAJOR, 105)), "\\??\\COM106", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS106", BRACK(FHDEV(DEV_SERIAL_MAJOR, 106)), "\\??\\COM107", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS107", BRACK(FHDEV(DEV_SERIAL_MAJOR, 107)), "\\??\\COM108", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS108", BRACK(FHDEV(DEV_SERIAL_MAJOR, 108)), "\\??\\COM109", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS109", BRACK(FHDEV(DEV_SERIAL_MAJOR, 109)), "\\??\\COM110", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS110", BRACK(FHDEV(DEV_SERIAL_MAJOR, 110)), "\\??\\COM111", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS111", BRACK(FHDEV(DEV_SERIAL_MAJOR, 111)), "\\??\\COM112", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS112", BRACK(FHDEV(DEV_SERIAL_MAJOR, 112)), "\\??\\COM113", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS113", BRACK(FHDEV(DEV_SERIAL_MAJOR, 113)), "\\??\\COM114", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS114", BRACK(FHDEV(DEV_SERIAL_MAJOR, 114)), "\\??\\COM115", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS115", BRACK(FHDEV(DEV_SERIAL_MAJOR, 115)), "\\??\\COM116", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS116", BRACK(FHDEV(DEV_SERIAL_MAJOR, 116)), "\\??\\COM117", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS117", BRACK(FHDEV(DEV_SERIAL_MAJOR, 117)), "\\??\\COM118", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS118", BRACK(FHDEV(DEV_SERIAL_MAJOR, 118)), "\\??\\COM119", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS119", BRACK(FHDEV(DEV_SERIAL_MAJOR, 119)), "\\??\\COM120", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS120", BRACK(FHDEV(DEV_SERIAL_MAJOR, 120)), "\\??\\COM121", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS121", BRACK(FHDEV(DEV_SERIAL_MAJOR, 121)), "\\??\\COM122", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS122", BRACK(FHDEV(DEV_SERIAL_MAJOR, 122)), "\\??\\COM123", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS123", BRACK(FHDEV(DEV_SERIAL_MAJOR, 123)), "\\??\\COM124", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS124", BRACK(FHDEV(DEV_SERIAL_MAJOR, 124)), "\\??\\COM125", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS125", BRACK(FHDEV(DEV_SERIAL_MAJOR, 125)), "\\??\\COM126", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS126", BRACK(FHDEV(DEV_SERIAL_MAJOR, 126)), "\\??\\COM127", exists_ntdev, S_IFCHR, 真},
  {"/dev/ttyS127", BRACK(FHDEV(DEV_SERIAL_MAJOR, 127)), "\\??\\COM128", exists_ntdev, S_IFCHR, 真},
  {"/dev/urandom", BRACK(FH_URANDOM), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {"/dev/windows", BRACK(FH_WINDOWS), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {"/dev/zero", BRACK(FH_ZERO), "\\Device\\Null", exists_ntdev, S_IFCHR, 真},
  {":fifo", BRACK(FH_FIFO), "/dev/fifo", exists_internal, S_IFCHR, 假},
  {":pipe", BRACK(FH_PIPE), "/dev/pipe", exists_internal, S_IFCHR, 假},
  {":ptym0", BRACK(FHDEV(DEV_PTYM_MAJOR, 0)), "/dev/ptym0", exists_internal, S_IFCHR, 假},
  {":ptym1", BRACK(FHDEV(DEV_PTYM_MAJOR, 1)), "/dev/ptym1", exists_internal, S_IFCHR, 假},
  {":ptym2", BRACK(FHDEV(DEV_PTYM_MAJOR, 2)), "/dev/ptym2", exists_internal, S_IFCHR, 假},
  {":ptym3", BRACK(FHDEV(DEV_PTYM_MAJOR, 3)), "/dev/ptym3", exists_internal, S_IFCHR, 假},
  {":ptym4", BRACK(FHDEV(DEV_PTYM_MAJOR, 4)), "/dev/ptym4", exists_internal, S_IFCHR, 假},
  {":ptym5", BRACK(FHDEV(DEV_PTYM_MAJOR, 5)), "/dev/ptym5", exists_internal, S_IFCHR, 假},
  {":ptym6", BRACK(FHDEV(DEV_PTYM_MAJOR, 6)), "/dev/ptym6", exists_internal, S_IFCHR, 假},
  {":ptym7", BRACK(FHDEV(DEV_PTYM_MAJOR, 7)), "/dev/ptym7", exists_internal, S_IFCHR, 假},
  {":ptym8", BRACK(FHDEV(DEV_PTYM_MAJOR, 8)), "/dev/ptym8", exists_internal, S_IFCHR, 假},
  {":ptym9", BRACK(FHDEV(DEV_PTYM_MAJOR, 9)), "/dev/ptym9", exists_internal, S_IFCHR, 假},
  {":ptym10", BRACK(FHDEV(DEV_PTYM_MAJOR, 10)), "/dev/ptym10", exists_internal, S_IFCHR, 假},
  {":ptym11", BRACK(FHDEV(DEV_PTYM_MAJOR, 11)), "/dev/ptym11", exists_internal, S_IFCHR, 假},
  {":ptym12", BRACK(FHDEV(DEV_PTYM_MAJOR, 12)), "/dev/ptym12", exists_internal, S_IFCHR, 假},
  {":ptym13", BRACK(FHDEV(DEV_PTYM_MAJOR, 13)), "/dev/ptym13", exists_internal, S_IFCHR, 假},
  {":ptym14", BRACK(FHDEV(DEV_PTYM_MAJOR, 14)), "/dev/ptym14", exists_internal, S_IFCHR, 假},
  {":ptym15", BRACK(FHDEV(DEV_PTYM_MAJOR, 15)), "/dev/ptym15", exists_internal, S_IFCHR, 假},
  {":ptym16", BRACK(FHDEV(DEV_PTYM_MAJOR, 16)), "/dev/ptym16", exists_internal, S_IFCHR, 假},
  {":ptym17", BRACK(FHDEV(DEV_PTYM_MAJOR, 17)), "/dev/ptym17", exists_internal, S_IFCHR, 假},
  {":ptym18", BRACK(FHDEV(DEV_PTYM_MAJOR, 18)), "/dev/ptym18", exists_internal, S_IFCHR, 假},
  {":ptym19", BRACK(FHDEV(DEV_PTYM_MAJOR, 19)), "/dev/ptym19", exists_internal, S_IFCHR, 假},
  {":ptym20", BRACK(FHDEV(DEV_PTYM_MAJOR, 20)), "/dev/ptym20", exists_internal, S_IFCHR, 假},
  {":ptym21", BRACK(FHDEV(DEV_PTYM_MAJOR, 21)), "/dev/ptym21", exists_internal, S_IFCHR, 假},
  {":ptym22", BRACK(FHDEV(DEV_PTYM_MAJOR, 22)), "/dev/ptym22", exists_internal, S_IFCHR, 假},
  {":ptym23", BRACK(FHDEV(DEV_PTYM_MAJOR, 23)), "/dev/ptym23", exists_internal, S_IFCHR, 假},
  {":ptym24", BRACK(FHDEV(DEV_PTYM_MAJOR, 24)), "/dev/ptym24", exists_internal, S_IFCHR, 假},
  {":ptym25", BRACK(FHDEV(DEV_PTYM_MAJOR, 25)), "/dev/ptym25", exists_internal, S_IFCHR, 假},
  {":ptym26", BRACK(FHDEV(DEV_PTYM_MAJOR, 26)), "/dev/ptym26", exists_internal, S_IFCHR, 假},
  {":ptym27", BRACK(FHDEV(DEV_PTYM_MAJOR, 27)), "/dev/ptym27", exists_internal, S_IFCHR, 假},
  {":ptym28", BRACK(FHDEV(DEV_PTYM_MAJOR, 28)), "/dev/ptym28", exists_internal, S_IFCHR, 假},
  {":ptym29", BRACK(FHDEV(DEV_PTYM_MAJOR, 29)), "/dev/ptym29", exists_internal, S_IFCHR, 假},
  {":ptym30", BRACK(FHDEV(DEV_PTYM_MAJOR, 30)), "/dev/ptym30", exists_internal, S_IFCHR, 假},
  {":ptym31", BRACK(FHDEV(DEV_PTYM_MAJOR, 31)), "/dev/ptym31", exists_internal, S_IFCHR, 假},
  {":ptym32", BRACK(FHDEV(DEV_PTYM_MAJOR, 32)), "/dev/ptym32", exists_internal, S_IFCHR, 假},
  {":ptym33", BRACK(FHDEV(DEV_PTYM_MAJOR, 33)), "/dev/ptym33", exists_internal, S_IFCHR, 假},
  {":ptym34", BRACK(FHDEV(DEV_PTYM_MAJOR, 34)), "/dev/ptym34", exists_internal, S_IFCHR, 假},
  {":ptym35", BRACK(FHDEV(DEV_PTYM_MAJOR, 35)), "/dev/ptym35", exists_internal, S_IFCHR, 假},
  {":ptym36", BRACK(FHDEV(DEV_PTYM_MAJOR, 36)), "/dev/ptym36", exists_internal, S_IFCHR, 假},
  {":ptym37", BRACK(FHDEV(DEV_PTYM_MAJOR, 37)), "/dev/ptym37", exists_internal, S_IFCHR, 假},
  {":ptym38", BRACK(FHDEV(DEV_PTYM_MAJOR, 38)), "/dev/ptym38", exists_internal, S_IFCHR, 假},
  {":ptym39", BRACK(FHDEV(DEV_PTYM_MAJOR, 39)), "/dev/ptym39", exists_internal, S_IFCHR, 假},
  {":ptym40", BRACK(FHDEV(DEV_PTYM_MAJOR, 40)), "/dev/ptym40", exists_internal, S_IFCHR, 假},
  {":ptym41", BRACK(FHDEV(DEV_PTYM_MAJOR, 41)), "/dev/ptym41", exists_internal, S_IFCHR, 假},
  {":ptym42", BRACK(FHDEV(DEV_PTYM_MAJOR, 42)), "/dev/ptym42", exists_internal, S_IFCHR, 假},
  {":ptym43", BRACK(FHDEV(DEV_PTYM_MAJOR, 43)), "/dev/ptym43", exists_internal, S_IFCHR, 假},
  {":ptym44", BRACK(FHDEV(DEV_PTYM_MAJOR, 44)), "/dev/ptym44", exists_internal, S_IFCHR, 假},
  {":ptym45", BRACK(FHDEV(DEV_PTYM_MAJOR, 45)), "/dev/ptym45", exists_internal, S_IFCHR, 假},
  {":ptym46", BRACK(FHDEV(DEV_PTYM_MAJOR, 46)), "/dev/ptym46", exists_internal, S_IFCHR, 假},
  {":ptym47", BRACK(FHDEV(DEV_PTYM_MAJOR, 47)), "/dev/ptym47", exists_internal, S_IFCHR, 假},
  {":ptym48", BRACK(FHDEV(DEV_PTYM_MAJOR, 48)), "/dev/ptym48", exists_internal, S_IFCHR, 假},
  {":ptym49", BRACK(FHDEV(DEV_PTYM_MAJOR, 49)), "/dev/ptym49", exists_internal, S_IFCHR, 假},
  {":ptym50", BRACK(FHDEV(DEV_PTYM_MAJOR, 50)), "/dev/ptym50", exists_internal, S_IFCHR, 假},
  {":ptym51", BRACK(FHDEV(DEV_PTYM_MAJOR, 51)), "/dev/ptym51", exists_internal, S_IFCHR, 假},
  {":ptym52", BRACK(FHDEV(DEV_PTYM_MAJOR, 52)), "/dev/ptym52", exists_internal, S_IFCHR, 假},
  {":ptym53", BRACK(FHDEV(DEV_PTYM_MAJOR, 53)), "/dev/ptym53", exists_internal, S_IFCHR, 假},
  {":ptym54", BRACK(FHDEV(DEV_PTYM_MAJOR, 54)), "/dev/ptym54", exists_internal, S_IFCHR, 假},
  {":ptym55", BRACK(FHDEV(DEV_PTYM_MAJOR, 55)), "/dev/ptym55", exists_internal, S_IFCHR, 假},
  {":ptym56", BRACK(FHDEV(DEV_PTYM_MAJOR, 56)), "/dev/ptym56", exists_internal, S_IFCHR, 假},
  {":ptym57", BRACK(FHDEV(DEV_PTYM_MAJOR, 57)), "/dev/ptym57", exists_internal, S_IFCHR, 假},
  {":ptym58", BRACK(FHDEV(DEV_PTYM_MAJOR, 58)), "/dev/ptym58", exists_internal, S_IFCHR, 假},
  {":ptym59", BRACK(FHDEV(DEV_PTYM_MAJOR, 59)), "/dev/ptym59", exists_internal, S_IFCHR, 假},
  {":ptym60", BRACK(FHDEV(DEV_PTYM_MAJOR, 60)), "/dev/ptym60", exists_internal, S_IFCHR, 假},
  {":ptym61", BRACK(FHDEV(DEV_PTYM_MAJOR, 61)), "/dev/ptym61", exists_internal, S_IFCHR, 假},
  {":ptym62", BRACK(FHDEV(DEV_PTYM_MAJOR, 62)), "/dev/ptym62", exists_internal, S_IFCHR, 假},
  {":ptym63", BRACK(FHDEV(DEV_PTYM_MAJOR, 63)), "/dev/ptym63", exists_internal, S_IFCHR, 假},
  {":ptym64", BRACK(FHDEV(DEV_PTYM_MAJOR, 64)), "/dev/ptym64", exists_internal, S_IFCHR, 假},
  {":ptym65", BRACK(FHDEV(DEV_PTYM_MAJOR, 65)), "/dev/ptym65", exists_internal, S_IFCHR, 假},
  {":ptym66", BRACK(FHDEV(DEV_PTYM_MAJOR, 66)), "/dev/ptym66", exists_internal, S_IFCHR, 假},
  {":ptym67", BRACK(FHDEV(DEV_PTYM_MAJOR, 67)), "/dev/ptym67", exists_internal, S_IFCHR, 假},
  {":ptym68", BRACK(FHDEV(DEV_PTYM_MAJOR, 68)), "/dev/ptym68", exists_internal, S_IFCHR, 假},
  {":ptym69", BRACK(FHDEV(DEV_PTYM_MAJOR, 69)), "/dev/ptym69", exists_internal, S_IFCHR, 假},
  {":ptym70", BRACK(FHDEV(DEV_PTYM_MAJOR, 70)), "/dev/ptym70", exists_internal, S_IFCHR, 假},
  {":ptym71", BRACK(FHDEV(DEV_PTYM_MAJOR, 71)), "/dev/ptym71", exists_internal, S_IFCHR, 假},
  {":ptym72", BRACK(FHDEV(DEV_PTYM_MAJOR, 72)), "/dev/ptym72", exists_internal, S_IFCHR, 假},
  {":ptym73", BRACK(FHDEV(DEV_PTYM_MAJOR, 73)), "/dev/ptym73", exists_internal, S_IFCHR, 假},
  {":ptym74", BRACK(FHDEV(DEV_PTYM_MAJOR, 74)), "/dev/ptym74", exists_internal, S_IFCHR, 假},
  {":ptym75", BRACK(FHDEV(DEV_PTYM_MAJOR, 75)), "/dev/ptym75", exists_internal, S_IFCHR, 假},
  {":ptym76", BRACK(FHDEV(DEV_PTYM_MAJOR, 76)), "/dev/ptym76", exists_internal, S_IFCHR, 假},
  {":ptym77", BRACK(FHDEV(DEV_PTYM_MAJOR, 77)), "/dev/ptym77", exists_internal, S_IFCHR, 假},
  {":ptym78", BRACK(FHDEV(DEV_PTYM_MAJOR, 78)), "/dev/ptym78", exists_internal, S_IFCHR, 假},
  {":ptym79", BRACK(FHDEV(DEV_PTYM_MAJOR, 79)), "/dev/ptym79", exists_internal, S_IFCHR, 假},
  {":ptym80", BRACK(FHDEV(DEV_PTYM_MAJOR, 80)), "/dev/ptym80", exists_internal, S_IFCHR, 假},
  {":ptym81", BRACK(FHDEV(DEV_PTYM_MAJOR, 81)), "/dev/ptym81", exists_internal, S_IFCHR, 假},
  {":ptym82", BRACK(FHDEV(DEV_PTYM_MAJOR, 82)), "/dev/ptym82", exists_internal, S_IFCHR, 假},
  {":ptym83", BRACK(FHDEV(DEV_PTYM_MAJOR, 83)), "/dev/ptym83", exists_internal, S_IFCHR, 假},
  {":ptym84", BRACK(FHDEV(DEV_PTYM_MAJOR, 84)), "/dev/ptym84", exists_internal, S_IFCHR, 假},
  {":ptym85", BRACK(FHDEV(DEV_PTYM_MAJOR, 85)), "/dev/ptym85", exists_internal, S_IFCHR, 假},
  {":ptym86", BRACK(FHDEV(DEV_PTYM_MAJOR, 86)), "/dev/ptym86", exists_internal, S_IFCHR, 假},
  {":ptym87", BRACK(FHDEV(DEV_PTYM_MAJOR, 87)), "/dev/ptym87", exists_internal, S_IFCHR, 假},
  {":ptym88", BRACK(FHDEV(DEV_PTYM_MAJOR, 88)), "/dev/ptym88", exists_internal, S_IFCHR, 假},
  {":ptym89", BRACK(FHDEV(DEV_PTYM_MAJOR, 89)), "/dev/ptym89", exists_internal, S_IFCHR, 假},
  {":ptym90", BRACK(FHDEV(DEV_PTYM_MAJOR, 90)), "/dev/ptym90", exists_internal, S_IFCHR, 假},
  {":ptym91", BRACK(FHDEV(DEV_PTYM_MAJOR, 91)), "/dev/ptym91", exists_internal, S_IFCHR, 假},
  {":ptym92", BRACK(FHDEV(DEV_PTYM_MAJOR, 92)), "/dev/ptym92", exists_internal, S_IFCHR, 假},
  {":ptym93", BRACK(FHDEV(DEV_PTYM_MAJOR, 93)), "/dev/ptym93", exists_internal, S_IFCHR, 假},
  {":ptym94", BRACK(FHDEV(DEV_PTYM_MAJOR, 94)), "/dev/ptym94", exists_internal, S_IFCHR, 假},
  {":ptym95", BRACK(FHDEV(DEV_PTYM_MAJOR, 95)), "/dev/ptym95", exists_internal, S_IFCHR, 假},
  {":ptym96", BRACK(FHDEV(DEV_PTYM_MAJOR, 96)), "/dev/ptym96", exists_internal, S_IFCHR, 假},
  {":ptym97", BRACK(FHDEV(DEV_PTYM_MAJOR, 97)), "/dev/ptym97", exists_internal, S_IFCHR, 假},
  {":ptym98", BRACK(FHDEV(DEV_PTYM_MAJOR, 98)), "/dev/ptym98", exists_internal, S_IFCHR, 假},
  {":ptym99", BRACK(FHDEV(DEV_PTYM_MAJOR, 99)), "/dev/ptym99", exists_internal, S_IFCHR, 假},
  {":ptym100", BRACK(FHDEV(DEV_PTYM_MAJOR, 100)), "/dev/ptym100", exists_internal, S_IFCHR, 假},
  {":ptym101", BRACK(FHDEV(DEV_PTYM_MAJOR, 101)), "/dev/ptym101", exists_internal, S_IFCHR, 假},
  {":ptym102", BRACK(FHDEV(DEV_PTYM_MAJOR, 102)), "/dev/ptym102", exists_internal, S_IFCHR, 假},
  {":ptym103", BRACK(FHDEV(DEV_PTYM_MAJOR, 103)), "/dev/ptym103", exists_internal, S_IFCHR, 假},
  {":ptym104", BRACK(FHDEV(DEV_PTYM_MAJOR, 104)), "/dev/ptym104", exists_internal, S_IFCHR, 假},
  {":ptym105", BRACK(FHDEV(DEV_PTYM_MAJOR, 105)), "/dev/ptym105", exists_internal, S_IFCHR, 假},
  {":ptym106", BRACK(FHDEV(DEV_PTYM_MAJOR, 106)), "/dev/ptym106", exists_internal, S_IFCHR, 假},
  {":ptym107", BRACK(FHDEV(DEV_PTYM_MAJOR, 107)), "/dev/ptym107", exists_internal, S_IFCHR, 假},
  {":ptym108", BRACK(FHDEV(DEV_PTYM_MAJOR, 108)), "/dev/ptym108", exists_internal, S_IFCHR, 假},
  {":ptym109", BRACK(FHDEV(DEV_PTYM_MAJOR, 109)), "/dev/ptym109", exists_internal, S_IFCHR, 假},
  {":ptym110", BRACK(FHDEV(DEV_PTYM_MAJOR, 110)), "/dev/ptym110", exists_internal, S_IFCHR, 假},
  {":ptym111", BRACK(FHDEV(DEV_PTYM_MAJOR, 111)), "/dev/ptym111", exists_internal, S_IFCHR, 假},
  {":ptym112", BRACK(FHDEV(DEV_PTYM_MAJOR, 112)), "/dev/ptym112", exists_internal, S_IFCHR, 假},
  {":ptym113", BRACK(FHDEV(DEV_PTYM_MAJOR, 113)), "/dev/ptym113", exists_internal, S_IFCHR, 假},
  {":ptym114", BRACK(FHDEV(DEV_PTYM_MAJOR, 114)), "/dev/ptym114", exists_internal, S_IFCHR, 假},
  {":ptym115", BRACK(FHDEV(DEV_PTYM_MAJOR, 115)), "/dev/ptym115", exists_internal, S_IFCHR, 假},
  {":ptym116", BRACK(FHDEV(DEV_PTYM_MAJOR, 116)), "/dev/ptym116", exists_internal, S_IFCHR, 假},
  {":ptym117", BRACK(FHDEV(DEV_PTYM_MAJOR, 117)), "/dev/ptym117", exists_internal, S_IFCHR, 假},
  {":ptym118", BRACK(FHDEV(DEV_PTYM_MAJOR, 118)), "/dev/ptym118", exists_internal, S_IFCHR, 假},
  {":ptym119", BRACK(FHDEV(DEV_PTYM_MAJOR, 119)), "/dev/ptym119", exists_internal, S_IFCHR, 假},
  {":ptym120", BRACK(FHDEV(DEV_PTYM_MAJOR, 120)), "/dev/ptym120", exists_internal, S_IFCHR, 假},
  {":ptym121", BRACK(FHDEV(DEV_PTYM_MAJOR, 121)), "/dev/ptym121", exists_internal, S_IFCHR, 假},
  {":ptym122", BRACK(FHDEV(DEV_PTYM_MAJOR, 122)), "/dev/ptym122", exists_internal, S_IFCHR, 假},
  {":ptym123", BRACK(FHDEV(DEV_PTYM_MAJOR, 123)), "/dev/ptym123", exists_internal, S_IFCHR, 假},
  {":ptym124", BRACK(FHDEV(DEV_PTYM_MAJOR, 124)), "/dev/ptym124", exists_internal, S_IFCHR, 假},
  {":ptym125", BRACK(FHDEV(DEV_PTYM_MAJOR, 125)), "/dev/ptym125", exists_internal, S_IFCHR, 假},
  {":ptym126", BRACK(FHDEV(DEV_PTYM_MAJOR, 126)), "/dev/ptym126", exists_internal, S_IFCHR, 假},
  {":ptym127", BRACK(FHDEV(DEV_PTYM_MAJOR, 127)), "/dev/ptym127", exists_internal, S_IFCHR, 假}
};

常量 _device *cons_dev = dev_storage + 20;
常量 _device *console_dev = dev_storage + 148;
常量 _device *ptym_dev = dev_storage + 726;
常量 _device *ptys_dev = dev_storage + 300;
常量 _device *urandom_dev = dev_storage + 721;


静态 KR_device_t KR_find_keyword (常量 字符 *KR_keyword, 整数 KR_length)
{

  开关 (KR_length)
    {
    情况 4:
          如果 (strncmp (KR_keyword, "/dev", 4) == 0)
            {
{
返回 dev_storage + 0;

}
            }
          否则
            {
{
返回	NULL;

}
            }
    情况 5:
      开关 (KR_keyword [1])
        {
        情况 'p':
          如果 (strncmp (KR_keyword, ":pipe", 5) == 0)
            {
{
返回 dev_storage + 725;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 'f':
          如果 (strncmp (KR_keyword, ":fifo", 5) == 0)
            {
{
返回 dev_storage + 724;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        默认:
{
返回	NULL;

}
        }
    情况 6:
      开关 (KR_keyword [5])
        {
        情况 '9':
          如果 (strncmp (KR_keyword, ":ptym9", 6) == 0)
            {
{
返回 dev_storage + 735;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '8':
          如果 (strncmp (KR_keyword, ":ptym8", 6) == 0)
            {
{
返回 dev_storage + 734;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '7':
          如果 (strncmp (KR_keyword, ":ptym7", 6) == 0)
            {
{
返回 dev_storage + 733;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '6':
          如果 (strncmp (KR_keyword, ":ptym6", 6) == 0)
            {
{
返回 dev_storage + 732;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '5':
          如果 (strncmp (KR_keyword, ":ptym5", 6) == 0)
            {
{
返回 dev_storage + 731;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '4':
          如果 (strncmp (KR_keyword, ":ptym4", 6) == 0)
            {
{
返回 dev_storage + 730;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '3':
          如果 (strncmp (KR_keyword, ":ptym3", 6) == 0)
            {
{
返回 dev_storage + 729;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '2':
          如果 (strncmp (KR_keyword, ":ptym2", 6) == 0)
            {
{
返回 dev_storage + 728;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '1':
          如果 (strncmp (KR_keyword, ":ptym1", 6) == 0)
            {
{
返回 dev_storage + 727;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '0':
          如果 (strncmp (KR_keyword, ":ptym0", 6) == 0)
            {
{
返回 dev_storage + 726;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        默认:
{
返回	NULL;

}
        }
    情况 7:
      开关 (KR_keyword [5])
        {
        情况 'f':
          如果 (strncmp (KR_keyword, "/dev/fd", 7) == 0)
            {
{
返回 dev_storage + 151;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '9':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym99", 7) == 0)
                {
{
返回 dev_storage + 825;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym98", 7) == 0)
                {
{
返回 dev_storage + 824;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym97", 7) == 0)
                {
{
返回 dev_storage + 823;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym96", 7) == 0)
                {
{
返回 dev_storage + 822;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym95", 7) == 0)
                {
{
返回 dev_storage + 821;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym94", 7) == 0)
                {
{
返回 dev_storage + 820;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym93", 7) == 0)
                {
{
返回 dev_storage + 819;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym92", 7) == 0)
                {
{
返回 dev_storage + 818;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym91", 7) == 0)
                {
{
返回 dev_storage + 817;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym90", 7) == 0)
                {
{
返回 dev_storage + 816;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '8':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym89", 7) == 0)
                {
{
返回 dev_storage + 815;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym88", 7) == 0)
                {
{
返回 dev_storage + 814;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym87", 7) == 0)
                {
{
返回 dev_storage + 813;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym86", 7) == 0)
                {
{
返回 dev_storage + 812;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym85", 7) == 0)
                {
{
返回 dev_storage + 811;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym84", 7) == 0)
                {
{
返回 dev_storage + 810;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym83", 7) == 0)
                {
{
返回 dev_storage + 809;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym82", 7) == 0)
                {
{
返回 dev_storage + 808;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym81", 7) == 0)
                {
{
返回 dev_storage + 807;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym80", 7) == 0)
                {
{
返回 dev_storage + 806;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '7':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym79", 7) == 0)
                {
{
返回 dev_storage + 805;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym78", 7) == 0)
                {
{
返回 dev_storage + 804;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym77", 7) == 0)
                {
{
返回 dev_storage + 803;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym76", 7) == 0)
                {
{
返回 dev_storage + 802;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym75", 7) == 0)
                {
{
返回 dev_storage + 801;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym74", 7) == 0)
                {
{
返回 dev_storage + 800;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym73", 7) == 0)
                {
{
返回 dev_storage + 799;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym72", 7) == 0)
                {
{
返回 dev_storage + 798;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym71", 7) == 0)
                {
{
返回 dev_storage + 797;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym70", 7) == 0)
                {
{
返回 dev_storage + 796;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '6':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym69", 7) == 0)
                {
{
返回 dev_storage + 795;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym68", 7) == 0)
                {
{
返回 dev_storage + 794;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym67", 7) == 0)
                {
{
返回 dev_storage + 793;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym66", 7) == 0)
                {
{
返回 dev_storage + 792;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym65", 7) == 0)
                {
{
返回 dev_storage + 791;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym64", 7) == 0)
                {
{
返回 dev_storage + 790;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym63", 7) == 0)
                {
{
返回 dev_storage + 789;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym62", 7) == 0)
                {
{
返回 dev_storage + 788;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym61", 7) == 0)
                {
{
返回 dev_storage + 787;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym60", 7) == 0)
                {
{
返回 dev_storage + 786;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '5':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym59", 7) == 0)
                {
{
返回 dev_storage + 785;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym58", 7) == 0)
                {
{
返回 dev_storage + 784;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym57", 7) == 0)
                {
{
返回 dev_storage + 783;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym56", 7) == 0)
                {
{
返回 dev_storage + 782;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym55", 7) == 0)
                {
{
返回 dev_storage + 781;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym54", 7) == 0)
                {
{
返回 dev_storage + 780;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym53", 7) == 0)
                {
{
返回 dev_storage + 779;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym52", 7) == 0)
                {
{
返回 dev_storage + 778;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym51", 7) == 0)
                {
{
返回 dev_storage + 777;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym50", 7) == 0)
                {
{
返回 dev_storage + 776;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '4':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym49", 7) == 0)
                {
{
返回 dev_storage + 775;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym48", 7) == 0)
                {
{
返回 dev_storage + 774;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym47", 7) == 0)
                {
{
返回 dev_storage + 773;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym46", 7) == 0)
                {
{
返回 dev_storage + 772;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym45", 7) == 0)
                {
{
返回 dev_storage + 771;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym44", 7) == 0)
                {
{
返回 dev_storage + 770;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym43", 7) == 0)
                {
{
返回 dev_storage + 769;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym42", 7) == 0)
                {
{
返回 dev_storage + 768;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym41", 7) == 0)
                {
{
返回 dev_storage + 767;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym40", 7) == 0)
                {
{
返回 dev_storage + 766;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '3':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym39", 7) == 0)
                {
{
返回 dev_storage + 765;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym38", 7) == 0)
                {
{
返回 dev_storage + 764;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym37", 7) == 0)
                {
{
返回 dev_storage + 763;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym36", 7) == 0)
                {
{
返回 dev_storage + 762;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym35", 7) == 0)
                {
{
返回 dev_storage + 761;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym34", 7) == 0)
                {
{
返回 dev_storage + 760;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym33", 7) == 0)
                {
{
返回 dev_storage + 759;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym32", 7) == 0)
                {
{
返回 dev_storage + 758;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym31", 7) == 0)
                {
{
返回 dev_storage + 757;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym30", 7) == 0)
                {
{
返回 dev_storage + 756;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '2':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym29", 7) == 0)
                {
{
返回 dev_storage + 755;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym28", 7) == 0)
                {
{
返回 dev_storage + 754;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym27", 7) == 0)
                {
{
返回 dev_storage + 753;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym26", 7) == 0)
                {
{
返回 dev_storage + 752;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym25", 7) == 0)
                {
{
返回 dev_storage + 751;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym24", 7) == 0)
                {
{
返回 dev_storage + 750;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym23", 7) == 0)
                {
{
返回 dev_storage + 749;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym22", 7) == 0)
                {
{
返回 dev_storage + 748;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym21", 7) == 0)
                {
{
返回 dev_storage + 747;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym20", 7) == 0)
                {
{
返回 dev_storage + 746;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '1':
          开关 (KR_keyword [6])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, ":ptym19", 7) == 0)
                {
{
返回 dev_storage + 745;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, ":ptym18", 7) == 0)
                {
{
返回 dev_storage + 744;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, ":ptym17", 7) == 0)
                {
{
返回 dev_storage + 743;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, ":ptym16", 7) == 0)
                {
{
返回 dev_storage + 742;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, ":ptym15", 7) == 0)
                {
{
返回 dev_storage + 741;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, ":ptym14", 7) == 0)
                {
{
返回 dev_storage + 740;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, ":ptym13", 7) == 0)
                {
{
返回 dev_storage + 739;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym12", 7) == 0)
                {
{
返回 dev_storage + 738;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym11", 7) == 0)
                {
{
返回 dev_storage + 737;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym10", 7) == 0)
                {
{
返回 dev_storage + 736;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        默认:
{
返回	NULL;

}
        }
    情况 8:
      开关 (KR_keyword [7])
        {
        情况 'y':
          如果 (strncmp (KR_keyword, "/dev/tty", 8) == 0)
            {
{
返回 dev_storage + 592;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 'p':
          如果 (strncmp (KR_keyword, "/dev/dsp", 8) == 0)
            {
{
返回 dev_storage + 150;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '9':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st9", 8) == 0)
                {
{
返回 dev_storage + 470;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr9", 8) == 0)
                {
{
返回 dev_storage + 454;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd9", 8) == 0)
                {
{
返回 dev_storage + 161;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym119", 8) == 0)
                {
{
返回 dev_storage + 845;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym109", 8) == 0)
                {
{
返回 dev_storage + 835;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '8':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st8", 8) == 0)
                {
{
返回 dev_storage + 469;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr8", 8) == 0)
                {
{
返回 dev_storage + 453;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd8", 8) == 0)
                {
{
返回 dev_storage + 160;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym118", 8) == 0)
                {
{
返回 dev_storage + 844;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym108", 8) == 0)
                {
{
返回 dev_storage + 834;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '7':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st7", 8) == 0)
                {
{
返回 dev_storage + 468;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr7", 8) == 0)
                {
{
返回 dev_storage + 452;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd7", 8) == 0)
                {
{
返回 dev_storage + 159;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym127", 8) == 0)
                {
{
返回 dev_storage + 853;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym117", 8) == 0)
                {
{
返回 dev_storage + 843;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym107", 8) == 0)
                {
{
返回 dev_storage + 833;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '6':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st6", 8) == 0)
                {
{
返回 dev_storage + 467;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr6", 8) == 0)
                {
{
返回 dev_storage + 451;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd6", 8) == 0)
                {
{
返回 dev_storage + 158;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym126", 8) == 0)
                {
{
返回 dev_storage + 852;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym116", 8) == 0)
                {
{
返回 dev_storage + 842;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym106", 8) == 0)
                {
{
返回 dev_storage + 832;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '5':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st5", 8) == 0)
                {
{
返回 dev_storage + 466;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr5", 8) == 0)
                {
{
返回 dev_storage + 450;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd5", 8) == 0)
                {
{
返回 dev_storage + 157;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym125", 8) == 0)
                {
{
返回 dev_storage + 851;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym115", 8) == 0)
                {
{
返回 dev_storage + 841;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym105", 8) == 0)
                {
{
返回 dev_storage + 831;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '4':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st4", 8) == 0)
                {
{
返回 dev_storage + 465;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr4", 8) == 0)
                {
{
返回 dev_storage + 449;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd4", 8) == 0)
                {
{
返回 dev_storage + 156;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym124", 8) == 0)
                {
{
返回 dev_storage + 850;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym114", 8) == 0)
                {
{
返回 dev_storage + 840;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym104", 8) == 0)
                {
{
返回 dev_storage + 830;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '3':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st3", 8) == 0)
                {
{
返回 dev_storage + 464;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr3", 8) == 0)
                {
{
返回 dev_storage + 448;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd3", 8) == 0)
                {
{
返回 dev_storage + 155;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym123", 8) == 0)
                {
{
返回 dev_storage + 849;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym113", 8) == 0)
                {
{
返回 dev_storage + 839;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym103", 8) == 0)
                {
{
返回 dev_storage + 829;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '2':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st2", 8) == 0)
                {
{
返回 dev_storage + 463;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr2", 8) == 0)
                {
{
返回 dev_storage + 447;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd2", 8) == 0)
                {
{
返回 dev_storage + 154;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym122", 8) == 0)
                {
{
返回 dev_storage + 848;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym112", 8) == 0)
                {
{
返回 dev_storage + 838;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym102", 8) == 0)
                {
{
返回 dev_storage + 828;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '1':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st1", 8) == 0)
                {
{
返回 dev_storage + 462;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr1", 8) == 0)
                {
{
返回 dev_storage + 446;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd1", 8) == 0)
                {
{
返回 dev_storage + 153;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym121", 8) == 0)
                {
{
返回 dev_storage + 847;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym111", 8) == 0)
                {
{
返回 dev_storage + 837;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym101", 8) == 0)
                {
{
返回 dev_storage + 827;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '0':
          开关 (KR_keyword [6])
            {
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/st0", 8) == 0)
                {
{
返回 dev_storage + 461;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'r':
              如果 (strncmp (KR_keyword, "/dev/sr0", 8) == 0)
                {
{
返回 dev_storage + 445;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/fd0", 8) == 0)
                {
{
返回 dev_storage + 152;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, ":ptym120", 8) == 0)
                {
{
返回 dev_storage + 846;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, ":ptym110", 8) == 0)
                {
{
返回 dev_storage + 836;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, ":ptym100", 8) == 0)
                {
{
返回 dev_storage + 826;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        默认:
{
返回	NULL;

}
        }
    情况 9:
      开关 (KR_keyword [8])
        {
        情况 'x':
          如果 (strncmp (KR_keyword, "/dev/ptmx", 9) == 0)
            {
{
返回 dev_storage + 299;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 'o':
          如果 (strncmp (KR_keyword, "/dev/zero", 9) == 0)
            {
{
返回 dev_storage + 723;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 'l':
          开关 (KR_keyword [5])
            {
            情况 'n':
              如果 (strncmp (KR_keyword, "/dev/null", 9) == 0)
                {
{
返回 dev_storage + 298;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'f':
              如果 (strncmp (KR_keyword, "/dev/full", 9) == 0)
                {
{
返回 dev_storage + 168;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 'k':
          如果 (strncmp (KR_keyword, "/dev/disk", 9) == 0)
            {
{
返回 dev_storage + 149;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '9':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty9", 9) == 0)
                {
{
返回 dev_storage + 309;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst9", 9) == 0)
                {
{
返回 dev_storage + 179;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com9", 9) == 0)
                {
{
返回 dev_storage + 10;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd9", 9) == 0)
                {
{
返回 dev_storage + 438;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st99", 9) == 0)
                {
{
返回 dev_storage + 560;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st89", 9) == 0)
                {
{
返回 dev_storage + 550;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st79", 9) == 0)
                {
{
返回 dev_storage + 540;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st69", 9) == 0)
                {
{
返回 dev_storage + 530;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st59", 9) == 0)
                {
{
返回 dev_storage + 520;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st49", 9) == 0)
                {
{
返回 dev_storage + 510;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st39", 9) == 0)
                {
{
返回 dev_storage + 500;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st29", 9) == 0)
                {
{
返回 dev_storage + 490;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, "/dev/st19", 9) == 0)
                {
{
返回 dev_storage + 480;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '8':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty8", 9) == 0)
                {
{
返回 dev_storage + 308;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst8", 9) == 0)
                {
{
返回 dev_storage + 178;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com8", 9) == 0)
                {
{
返回 dev_storage + 9;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd8", 9) == 0)
                {
{
返回 dev_storage + 437;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st98", 9) == 0)
                {
{
返回 dev_storage + 559;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st88", 9) == 0)
                {
{
返回 dev_storage + 549;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st78", 9) == 0)
                {
{
返回 dev_storage + 539;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st68", 9) == 0)
                {
{
返回 dev_storage + 529;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st58", 9) == 0)
                {
{
返回 dev_storage + 519;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st48", 9) == 0)
                {
{
返回 dev_storage + 509;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st38", 9) == 0)
                {
{
返回 dev_storage + 499;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st28", 9) == 0)
                {
{
返回 dev_storage + 489;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, "/dev/st18", 9) == 0)
                {
{
返回 dev_storage + 479;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '7':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty7", 9) == 0)
                {
{
返回 dev_storage + 307;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst7", 9) == 0)
                {
{
返回 dev_storage + 177;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com7", 9) == 0)
                {
{
返回 dev_storage + 8;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd7", 9) == 0)
                {
{
返回 dev_storage + 436;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st97", 9) == 0)
                {
{
返回 dev_storage + 558;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st87", 9) == 0)
                {
{
返回 dev_storage + 548;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st77", 9) == 0)
                {
{
返回 dev_storage + 538;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st67", 9) == 0)
                {
{
返回 dev_storage + 528;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st57", 9) == 0)
                {
{
返回 dev_storage + 518;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st47", 9) == 0)
                {
{
返回 dev_storage + 508;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st37", 9) == 0)
                {
{
返回 dev_storage + 498;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st27", 9) == 0)
                {
{
返回 dev_storage + 488;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, "/dev/st17", 9) == 0)
                {
{
返回 dev_storage + 478;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '6':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty6", 9) == 0)
                {
{
返回 dev_storage + 306;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst6", 9) == 0)
                {
{
返回 dev_storage + 176;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com6", 9) == 0)
                {
{
返回 dev_storage + 7;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd6", 9) == 0)
                {
{
返回 dev_storage + 435;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st96", 9) == 0)
                {
{
返回 dev_storage + 557;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st86", 9) == 0)
                {
{
返回 dev_storage + 547;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st76", 9) == 0)
                {
{
返回 dev_storage + 537;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st66", 9) == 0)
                {
{
返回 dev_storage + 527;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st56", 9) == 0)
                {
{
返回 dev_storage + 517;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st46", 9) == 0)
                {
{
返回 dev_storage + 507;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st36", 9) == 0)
                {
{
返回 dev_storage + 497;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st26", 9) == 0)
                {
{
返回 dev_storage + 487;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, "/dev/st16", 9) == 0)
                {
{
返回 dev_storage + 477;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '5':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty5", 9) == 0)
                {
{
返回 dev_storage + 305;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst5", 9) == 0)
                {
{
返回 dev_storage + 175;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com5", 9) == 0)
                {
{
返回 dev_storage + 6;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd5", 9) == 0)
                {
{
返回 dev_storage + 434;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st95", 9) == 0)
                {
{
返回 dev_storage + 556;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st85", 9) == 0)
                {
{
返回 dev_storage + 546;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st75", 9) == 0)
                {
{
返回 dev_storage + 536;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st65", 9) == 0)
                {
{
返回 dev_storage + 526;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st55", 9) == 0)
                {
{
返回 dev_storage + 516;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st45", 9) == 0)
                {
{
返回 dev_storage + 506;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st35", 9) == 0)
                {
{
返回 dev_storage + 496;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st25", 9) == 0)
                {
{
返回 dev_storage + 486;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              开关 (KR_keyword [6])
                {
                情况 't':
                  如果 (strncmp (KR_keyword, "/dev/st15", 9) == 0)
                    {
{
返回 dev_storage + 476;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'r':
                  如果 (strncmp (KR_keyword, "/dev/sr15", 9) == 0)
                    {
{
返回 dev_storage + 460;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'd':
                  如果 (strncmp (KR_keyword, "/dev/fd15", 9) == 0)
                    {
{
返回 dev_storage + 167;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '4':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty4", 9) == 0)
                {
{
返回 dev_storage + 304;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst4", 9) == 0)
                {
{
返回 dev_storage + 174;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com4", 9) == 0)
                {
{
返回 dev_storage + 5;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd4", 9) == 0)
                {
{
返回 dev_storage + 433;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st94", 9) == 0)
                {
{
返回 dev_storage + 555;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st84", 9) == 0)
                {
{
返回 dev_storage + 545;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st74", 9) == 0)
                {
{
返回 dev_storage + 535;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st64", 9) == 0)
                {
{
返回 dev_storage + 525;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st54", 9) == 0)
                {
{
返回 dev_storage + 515;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st44", 9) == 0)
                {
{
返回 dev_storage + 505;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st34", 9) == 0)
                {
{
返回 dev_storage + 495;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st24", 9) == 0)
                {
{
返回 dev_storage + 485;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              开关 (KR_keyword [6])
                {
                情况 't':
                  如果 (strncmp (KR_keyword, "/dev/st14", 9) == 0)
                    {
{
返回 dev_storage + 475;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'r':
                  如果 (strncmp (KR_keyword, "/dev/sr14", 9) == 0)
                    {
{
返回 dev_storage + 459;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'd':
                  如果 (strncmp (KR_keyword, "/dev/fd14", 9) == 0)
                    {
{
返回 dev_storage + 166;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '3':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty3", 9) == 0)
                {
{
返回 dev_storage + 303;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst3", 9) == 0)
                {
{
返回 dev_storage + 173;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com3", 9) == 0)
                {
{
返回 dev_storage + 4;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd3", 9) == 0)
                {
{
返回 dev_storage + 432;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st93", 9) == 0)
                {
{
返回 dev_storage + 554;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st83", 9) == 0)
                {
{
返回 dev_storage + 544;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st73", 9) == 0)
                {
{
返回 dev_storage + 534;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st63", 9) == 0)
                {
{
返回 dev_storage + 524;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st53", 9) == 0)
                {
{
返回 dev_storage + 514;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st43", 9) == 0)
                {
{
返回 dev_storage + 504;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st33", 9) == 0)
                {
{
返回 dev_storage + 494;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st23", 9) == 0)
                {
{
返回 dev_storage + 484;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              开关 (KR_keyword [6])
                {
                情况 't':
                  如果 (strncmp (KR_keyword, "/dev/st13", 9) == 0)
                    {
{
返回 dev_storage + 474;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'r':
                  如果 (strncmp (KR_keyword, "/dev/sr13", 9) == 0)
                    {
{
返回 dev_storage + 458;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'd':
                  如果 (strncmp (KR_keyword, "/dev/fd13", 9) == 0)
                    {
{
返回 dev_storage + 165;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '2':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty2", 9) == 0)
                {
{
返回 dev_storage + 302;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst2", 9) == 0)
                {
{
返回 dev_storage + 172;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com2", 9) == 0)
                {
{
返回 dev_storage + 3;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd2", 9) == 0)
                {
{
返回 dev_storage + 431;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st92", 9) == 0)
                {
{
返回 dev_storage + 553;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st82", 9) == 0)
                {
{
返回 dev_storage + 543;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st72", 9) == 0)
                {
{
返回 dev_storage + 533;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st62", 9) == 0)
                {
{
返回 dev_storage + 523;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st52", 9) == 0)
                {
{
返回 dev_storage + 513;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st42", 9) == 0)
                {
{
返回 dev_storage + 503;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st32", 9) == 0)
                {
{
返回 dev_storage + 493;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st22", 9) == 0)
                {
{
返回 dev_storage + 483;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              开关 (KR_keyword [6])
                {
                情况 't':
                  如果 (strncmp (KR_keyword, "/dev/st12", 9) == 0)
                    {
{
返回 dev_storage + 473;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'r':
                  如果 (strncmp (KR_keyword, "/dev/sr12", 9) == 0)
                    {
{
返回 dev_storage + 457;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'd':
                  如果 (strncmp (KR_keyword, "/dev/fd12", 9) == 0)
                    {
{
返回 dev_storage + 164;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '1':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty1", 9) == 0)
                {
{
返回 dev_storage + 301;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst1", 9) == 0)
                {
{
返回 dev_storage + 171;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'm':
              如果 (strncmp (KR_keyword, "/dev/com1", 9) == 0)
                {
{
返回 dev_storage + 2;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd1", 9) == 0)
                {
{
返回 dev_storage + 430;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st91", 9) == 0)
                {
{
返回 dev_storage + 552;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st81", 9) == 0)
                {
{
返回 dev_storage + 542;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st71", 9) == 0)
                {
{
返回 dev_storage + 532;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st61", 9) == 0)
                {
{
返回 dev_storage + 522;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st51", 9) == 0)
                {
{
返回 dev_storage + 512;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st41", 9) == 0)
                {
{
返回 dev_storage + 502;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st31", 9) == 0)
                {
{
返回 dev_storage + 492;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st21", 9) == 0)
                {
{
返回 dev_storage + 482;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              开关 (KR_keyword [6])
                {
                情况 't':
                  如果 (strncmp (KR_keyword, "/dev/st11", 9) == 0)
                    {
{
返回 dev_storage + 472;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'r':
                  如果 (strncmp (KR_keyword, "/dev/sr11", 9) == 0)
                    {
{
返回 dev_storage + 456;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'd':
                  如果 (strncmp (KR_keyword, "/dev/fd11", 9) == 0)
                    {
{
返回 dev_storage + 163;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '0':
          开关 (KR_keyword [7])
            {
            情况 'y':
              如果 (strncmp (KR_keyword, "/dev/pty0", 9) == 0)
                {
{
返回 dev_storage + 300;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 't':
              如果 (strncmp (KR_keyword, "/dev/nst0", 9) == 0)
                {
{
返回 dev_storage + 170;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'd':
              如果 (strncmp (KR_keyword, "/dev/scd0", 9) == 0)
                {
{
返回 dev_storage + 429;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st90", 9) == 0)
                {
{
返回 dev_storage + 551;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st80", 9) == 0)
                {
{
返回 dev_storage + 541;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st70", 9) == 0)
                {
{
返回 dev_storage + 531;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st60", 9) == 0)
                {
{
返回 dev_storage + 521;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st50", 9) == 0)
                {
{
返回 dev_storage + 511;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st40", 9) == 0)
                {
{
返回 dev_storage + 501;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st30", 9) == 0)
                {
{
返回 dev_storage + 491;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st20", 9) == 0)
                {
{
返回 dev_storage + 481;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              开关 (KR_keyword [6])
                {
                情况 't':
                  如果 (strncmp (KR_keyword, "/dev/st10", 9) == 0)
                    {
{
返回 dev_storage + 471;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'r':
                  如果 (strncmp (KR_keyword, "/dev/sr10", 9) == 0)
                    {
{
返回 dev_storage + 455;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 'd':
                  如果 (strncmp (KR_keyword, "/dev/fd10", 9) == 0)
                    {
{
返回 dev_storage + 162;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        默认:
{
返回	NULL;

}
        }
    情况 10:
      开关 (KR_keyword [8])
        {
        情况 's':
          开关 (KR_keyword [9])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/cons9", 10) == 0)
                {
{
返回 dev_storage + 29;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/cons8", 10) == 0)
                {
{
返回 dev_storage + 28;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/cons7", 10) == 0)
                {
{
返回 dev_storage + 27;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/cons6", 10) == 0)
                {
{
返回 dev_storage + 26;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/cons5", 10) == 0)
                {
{
返回 dev_storage + 25;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/cons4", 10) == 0)
                {
{
返回 dev_storage + 24;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/cons3", 10) == 0)
                {
{
返回 dev_storage + 23;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/cons2", 10) == 0)
                {
{
返回 dev_storage + 22;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, "/dev/cons1", 10) == 0)
                {
{
返回 dev_storage + 21;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, "/dev/cons0", 10) == 0)
                {
{
返回 dev_storage + 20;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 'i':
          开关 (KR_keyword [5])
            {
            情况 's':
              如果 (strncmp (KR_keyword, "/dev/stdin", 10) == 0)
                {
{
返回 dev_storage + 590;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'c':
              如果 (strncmp (KR_keyword, "/dev/conin", 10) == 0)
                {
{
返回 dev_storage + 18;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 'e':
          如果 (strncmp (KR_keyword, "/dev/mixer", 10) == 0)
            {
{
返回 dev_storage + 169;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 'S':
          开关 (KR_keyword [9])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/ttyS9", 10) == 0)
                {
{
返回 dev_storage + 602;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/ttyS8", 10) == 0)
                {
{
返回 dev_storage + 601;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/ttyS7", 10) == 0)
                {
{
返回 dev_storage + 600;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/ttyS6", 10) == 0)
                {
{
返回 dev_storage + 599;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/ttyS5", 10) == 0)
                {
{
返回 dev_storage + 598;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/ttyS4", 10) == 0)
                {
{
返回 dev_storage + 597;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/ttyS3", 10) == 0)
                {
{
返回 dev_storage + 596;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/ttyS2", 10) == 0)
                {
{
返回 dev_storage + 595;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, "/dev/ttyS1", 10) == 0)
                {
{
返回 dev_storage + 594;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, "/dev/ttyS0", 10) == 0)
                {
{
返回 dev_storage + 593;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '9':
          开关 (KR_keyword [5])
            {
            情况 'p':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty99", 10) == 0)
                    {
{
返回 dev_storage + 399;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty98", 10) == 0)
                    {
{
返回 dev_storage + 398;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty97", 10) == 0)
                    {
{
返回 dev_storage + 397;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty96", 10) == 0)
                    {
{
返回 dev_storage + 396;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty95", 10) == 0)
                    {
{
返回 dev_storage + 395;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty94", 10) == 0)
                    {
{
返回 dev_storage + 394;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty93", 10) == 0)
                    {
{
返回 dev_storage + 393;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty92", 10) == 0)
                    {
{
返回 dev_storage + 392;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty91", 10) == 0)
                    {
{
返回 dev_storage + 391;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty90", 10) == 0)
                    {
{
返回 dev_storage + 390;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst99", 10) == 0)
                    {
{
返回 dev_storage + 269;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst98", 10) == 0)
                    {
{
返回 dev_storage + 268;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst97", 10) == 0)
                    {
{
返回 dev_storage + 267;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst96", 10) == 0)
                    {
{
返回 dev_storage + 266;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst95", 10) == 0)
                    {
{
返回 dev_storage + 265;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst94", 10) == 0)
                    {
{
返回 dev_storage + 264;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst93", 10) == 0)
                    {
{
返回 dev_storage + 263;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst92", 10) == 0)
                    {
{
返回 dev_storage + 262;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst91", 10) == 0)
                    {
{
返回 dev_storage + 261;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst90", 10) == 0)
                    {
{
返回 dev_storage + 260;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '8':
          开关 (KR_keyword [5])
            {
            情况 'p':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty89", 10) == 0)
                    {
{
返回 dev_storage + 389;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty88", 10) == 0)
                    {
{
返回 dev_storage + 388;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty87", 10) == 0)
                    {
{
返回 dev_storage + 387;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty86", 10) == 0)
                    {
{
返回 dev_storage + 386;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty85", 10) == 0)
                    {
{
返回 dev_storage + 385;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty84", 10) == 0)
                    {
{
返回 dev_storage + 384;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty83", 10) == 0)
                    {
{
返回 dev_storage + 383;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty82", 10) == 0)
                    {
{
返回 dev_storage + 382;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty81", 10) == 0)
                    {
{
返回 dev_storage + 381;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty80", 10) == 0)
                    {
{
返回 dev_storage + 380;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst89", 10) == 0)
                    {
{
返回 dev_storage + 259;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst88", 10) == 0)
                    {
{
返回 dev_storage + 258;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst87", 10) == 0)
                    {
{
返回 dev_storage + 257;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst86", 10) == 0)
                    {
{
返回 dev_storage + 256;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst85", 10) == 0)
                    {
{
返回 dev_storage + 255;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst84", 10) == 0)
                    {
{
返回 dev_storage + 254;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst83", 10) == 0)
                    {
{
返回 dev_storage + 253;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst82", 10) == 0)
                    {
{
返回 dev_storage + 252;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst81", 10) == 0)
                    {
{
返回 dev_storage + 251;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst80", 10) == 0)
                    {
{
返回 dev_storage + 250;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '7':
          开关 (KR_keyword [5])
            {
            情况 'p':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty79", 10) == 0)
                    {
{
返回 dev_storage + 379;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty78", 10) == 0)
                    {
{
返回 dev_storage + 378;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty77", 10) == 0)
                    {
{
返回 dev_storage + 377;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty76", 10) == 0)
                    {
{
返回 dev_storage + 376;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty75", 10) == 0)
                    {
{
返回 dev_storage + 375;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty74", 10) == 0)
                    {
{
返回 dev_storage + 374;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty73", 10) == 0)
                    {
{
返回 dev_storage + 373;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty72", 10) == 0)
                    {
{
返回 dev_storage + 372;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty71", 10) == 0)
                    {
{
返回 dev_storage + 371;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty70", 10) == 0)
                    {
{
返回 dev_storage + 370;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst79", 10) == 0)
                    {
{
返回 dev_storage + 249;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst78", 10) == 0)
                    {
{
返回 dev_storage + 248;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst77", 10) == 0)
                    {
{
返回 dev_storage + 247;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst76", 10) == 0)
                    {
{
返回 dev_storage + 246;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst75", 10) == 0)
                    {
{
返回 dev_storage + 245;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst74", 10) == 0)
                    {
{
返回 dev_storage + 244;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst73", 10) == 0)
                    {
{
返回 dev_storage + 243;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst72", 10) == 0)
                    {
{
返回 dev_storage + 242;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst71", 10) == 0)
                    {
{
返回 dev_storage + 241;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst70", 10) == 0)
                    {
{
返回 dev_storage + 240;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '6':
          开关 (KR_keyword [5])
            {
            情况 'p':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty69", 10) == 0)
                    {
{
返回 dev_storage + 369;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty68", 10) == 0)
                    {
{
返回 dev_storage + 368;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty67", 10) == 0)
                    {
{
返回 dev_storage + 367;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty66", 10) == 0)
                    {
{
返回 dev_storage + 366;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty65", 10) == 0)
                    {
{
返回 dev_storage + 365;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty64", 10) == 0)
                    {
{
返回 dev_storage + 364;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty63", 10) == 0)
                    {
{
返回 dev_storage + 363;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty62", 10) == 0)
                    {
{
返回 dev_storage + 362;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty61", 10) == 0)
                    {
{
返回 dev_storage + 361;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty60", 10) == 0)
                    {
{
返回 dev_storage + 360;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst69", 10) == 0)
                    {
{
返回 dev_storage + 239;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst68", 10) == 0)
                    {
{
返回 dev_storage + 238;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst67", 10) == 0)
                    {
{
返回 dev_storage + 237;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst66", 10) == 0)
                    {
{
返回 dev_storage + 236;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst65", 10) == 0)
                    {
{
返回 dev_storage + 235;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst64", 10) == 0)
                    {
{
返回 dev_storage + 234;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst63", 10) == 0)
                    {
{
返回 dev_storage + 233;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst62", 10) == 0)
                    {
{
返回 dev_storage + 232;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst61", 10) == 0)
                    {
{
返回 dev_storage + 231;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst60", 10) == 0)
                    {
{
返回 dev_storage + 230;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '5':
          开关 (KR_keyword [5])
            {
            情况 'p':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty59", 10) == 0)
                    {
{
返回 dev_storage + 359;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty58", 10) == 0)
                    {
{
返回 dev_storage + 358;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty57", 10) == 0)
                    {
{
返回 dev_storage + 357;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty56", 10) == 0)
                    {
{
返回 dev_storage + 356;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty55", 10) == 0)
                    {
{
返回 dev_storage + 355;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty54", 10) == 0)
                    {
{
返回 dev_storage + 354;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty53", 10) == 0)
                    {
{
返回 dev_storage + 353;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty52", 10) == 0)
                    {
{
返回 dev_storage + 352;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty51", 10) == 0)
                    {
{
返回 dev_storage + 351;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty50", 10) == 0)
                    {
{
返回 dev_storage + 350;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst59", 10) == 0)
                    {
{
返回 dev_storage + 229;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst58", 10) == 0)
                    {
{
返回 dev_storage + 228;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst57", 10) == 0)
                    {
{
返回 dev_storage + 227;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst56", 10) == 0)
                    {
{
返回 dev_storage + 226;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst55", 10) == 0)
                    {
{
返回 dev_storage + 225;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst54", 10) == 0)
                    {
{
返回 dev_storage + 224;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst53", 10) == 0)
                    {
{
返回 dev_storage + 223;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst52", 10) == 0)
                    {
{
返回 dev_storage + 222;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst51", 10) == 0)
                    {
{
返回 dev_storage + 221;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst50", 10) == 0)
                    {
{
返回 dev_storage + 220;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '4':
          开关 (KR_keyword [5])
            {
            情况 'p':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty49", 10) == 0)
                    {
{
返回 dev_storage + 349;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty48", 10) == 0)
                    {
{
返回 dev_storage + 348;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty47", 10) == 0)
                    {
{
返回 dev_storage + 347;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty46", 10) == 0)
                    {
{
返回 dev_storage + 346;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty45", 10) == 0)
                    {
{
返回 dev_storage + 345;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty44", 10) == 0)
                    {
{
返回 dev_storage + 344;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty43", 10) == 0)
                    {
{
返回 dev_storage + 343;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty42", 10) == 0)
                    {
{
返回 dev_storage + 342;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty41", 10) == 0)
                    {
{
返回 dev_storage + 341;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty40", 10) == 0)
                    {
{
返回 dev_storage + 340;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst49", 10) == 0)
                    {
{
返回 dev_storage + 219;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst48", 10) == 0)
                    {
{
返回 dev_storage + 218;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst47", 10) == 0)
                    {
{
返回 dev_storage + 217;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst46", 10) == 0)
                    {
{
返回 dev_storage + 216;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst45", 10) == 0)
                    {
{
返回 dev_storage + 215;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst44", 10) == 0)
                    {
{
返回 dev_storage + 214;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst43", 10) == 0)
                    {
{
返回 dev_storage + 213;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst42", 10) == 0)
                    {
{
返回 dev_storage + 212;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst41", 10) == 0)
                    {
{
返回 dev_storage + 211;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst40", 10) == 0)
                    {
{
返回 dev_storage + 210;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '3':
          开关 (KR_keyword [5])
            {
            情况 'p':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty39", 10) == 0)
                    {
{
返回 dev_storage + 339;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty38", 10) == 0)
                    {
{
返回 dev_storage + 338;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty37", 10) == 0)
                    {
{
返回 dev_storage + 337;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty36", 10) == 0)
                    {
{
返回 dev_storage + 336;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty35", 10) == 0)
                    {
{
返回 dev_storage + 335;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty34", 10) == 0)
                    {
{
返回 dev_storage + 334;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty33", 10) == 0)
                    {
{
返回 dev_storage + 333;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty32", 10) == 0)
                    {
{
返回 dev_storage + 332;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty31", 10) == 0)
                    {
{
返回 dev_storage + 331;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty30", 10) == 0)
                    {
{
返回 dev_storage + 330;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst39", 10) == 0)
                    {
{
返回 dev_storage + 209;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst38", 10) == 0)
                    {
{
返回 dev_storage + 208;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst37", 10) == 0)
                    {
{
返回 dev_storage + 207;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst36", 10) == 0)
                    {
{
返回 dev_storage + 206;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst35", 10) == 0)
                    {
{
返回 dev_storage + 205;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst34", 10) == 0)
                    {
{
返回 dev_storage + 204;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst33", 10) == 0)
                    {
{
返回 dev_storage + 203;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst32", 10) == 0)
                    {
{
返回 dev_storage + 202;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst31", 10) == 0)
                    {
{
返回 dev_storage + 201;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst30", 10) == 0)
                    {
{
返回 dev_storage + 200;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '2':
          开关 (KR_keyword [5])
            {
            情况 's':
              开关 (KR_keyword [9])
                {
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/st127", 10) == 0)
                    {
{
返回 dev_storage + 588;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/st126", 10) == 0)
                    {
{
返回 dev_storage + 587;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/st125", 10) == 0)
                    {
{
返回 dev_storage + 586;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/st124", 10) == 0)
                    {
{
返回 dev_storage + 585;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/st123", 10) == 0)
                    {
{
返回 dev_storage + 584;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/st122", 10) == 0)
                    {
{
返回 dev_storage + 583;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/st121", 10) == 0)
                    {
{
返回 dev_storage + 582;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/st120", 10) == 0)
                    {
{
返回 dev_storage + 581;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'p':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty29", 10) == 0)
                    {
{
返回 dev_storage + 329;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty28", 10) == 0)
                    {
{
返回 dev_storage + 328;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty27", 10) == 0)
                    {
{
返回 dev_storage + 327;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty26", 10) == 0)
                    {
{
返回 dev_storage + 326;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty25", 10) == 0)
                    {
{
返回 dev_storage + 325;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty24", 10) == 0)
                    {
{
返回 dev_storage + 324;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty23", 10) == 0)
                    {
{
返回 dev_storage + 323;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty22", 10) == 0)
                    {
{
返回 dev_storage + 322;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty21", 10) == 0)
                    {
{
返回 dev_storage + 321;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty20", 10) == 0)
                    {
{
返回 dev_storage + 320;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst29", 10) == 0)
                    {
{
返回 dev_storage + 199;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst28", 10) == 0)
                    {
{
返回 dev_storage + 198;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst27", 10) == 0)
                    {
{
返回 dev_storage + 197;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst26", 10) == 0)
                    {
{
返回 dev_storage + 196;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst25", 10) == 0)
                    {
{
返回 dev_storage + 195;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst24", 10) == 0)
                    {
{
返回 dev_storage + 194;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst23", 10) == 0)
                    {
{
返回 dev_storage + 193;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst22", 10) == 0)
                    {
{
返回 dev_storage + 192;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst21", 10) == 0)
                    {
{
返回 dev_storage + 191;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst20", 10) == 0)
                    {
{
返回 dev_storage + 190;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '1':
          开关 (KR_keyword [7])
            {
            情况 'y':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty19", 10) == 0)
                    {
{
返回 dev_storage + 319;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty18", 10) == 0)
                    {
{
返回 dev_storage + 318;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty17", 10) == 0)
                    {
{
返回 dev_storage + 317;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty16", 10) == 0)
                    {
{
返回 dev_storage + 316;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty15", 10) == 0)
                    {
{
返回 dev_storage + 315;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty14", 10) == 0)
                    {
{
返回 dev_storage + 314;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty13", 10) == 0)
                    {
{
返回 dev_storage + 313;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty12", 10) == 0)
                    {
{
返回 dev_storage + 312;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty11", 10) == 0)
                    {
{
返回 dev_storage + 311;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty10", 10) == 0)
                    {
{
返回 dev_storage + 310;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 't':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst19", 10) == 0)
                    {
{
返回 dev_storage + 189;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst18", 10) == 0)
                    {
{
返回 dev_storage + 188;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst17", 10) == 0)
                    {
{
返回 dev_storage + 187;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst16", 10) == 0)
                    {
{
返回 dev_storage + 186;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst15", 10) == 0)
                    {
{
返回 dev_storage + 185;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst14", 10) == 0)
                    {
{
返回 dev_storage + 184;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst13", 10) == 0)
                    {
{
返回 dev_storage + 183;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst12", 10) == 0)
                    {
{
返回 dev_storage + 182;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst11", 10) == 0)
                    {
{
返回 dev_storage + 181;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst10", 10) == 0)
                    {
{
返回 dev_storage + 180;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'm':
              开关 (KR_keyword [9])
                {
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/com16", 10) == 0)
                    {
{
返回 dev_storage + 17;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/com15", 10) == 0)
                    {
{
返回 dev_storage + 16;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/com14", 10) == 0)
                    {
{
返回 dev_storage + 15;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/com13", 10) == 0)
                    {
{
返回 dev_storage + 14;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/com12", 10) == 0)
                    {
{
返回 dev_storage + 13;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/com11", 10) == 0)
                    {
{
返回 dev_storage + 12;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/com10", 10) == 0)
                    {
{
返回 dev_storage + 11;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'd':
              开关 (KR_keyword [9])
                {
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/scd15", 10) == 0)
                    {
{
返回 dev_storage + 444;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/scd14", 10) == 0)
                    {
{
返回 dev_storage + 443;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/scd13", 10) == 0)
                    {
{
返回 dev_storage + 442;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/scd12", 10) == 0)
                    {
{
返回 dev_storage + 441;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/scd11", 10) == 0)
                    {
{
返回 dev_storage + 440;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/scd10", 10) == 0)
                    {
{
返回 dev_storage + 439;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 '1':
              开关 (KR_keyword [9])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/st119", 10) == 0)
                    {
{
返回 dev_storage + 580;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/st118", 10) == 0)
                    {
{
返回 dev_storage + 579;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/st117", 10) == 0)
                    {
{
返回 dev_storage + 578;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/st116", 10) == 0)
                    {
{
返回 dev_storage + 577;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/st115", 10) == 0)
                    {
{
返回 dev_storage + 576;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/st114", 10) == 0)
                    {
{
返回 dev_storage + 575;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/st113", 10) == 0)
                    {
{
返回 dev_storage + 574;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/st112", 10) == 0)
                    {
{
返回 dev_storage + 573;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/st111", 10) == 0)
                    {
{
返回 dev_storage + 572;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/st110", 10) == 0)
                    {
{
返回 dev_storage + 571;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '0':
          开关 (KR_keyword [9])
            {
            情况 '9':
              如果 (strncmp (KR_keyword, "/dev/st109", 10) == 0)
                {
{
返回 dev_storage + 570;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '8':
              如果 (strncmp (KR_keyword, "/dev/st108", 10) == 0)
                {
{
返回 dev_storage + 569;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '7':
              如果 (strncmp (KR_keyword, "/dev/st107", 10) == 0)
                {
{
返回 dev_storage + 568;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '6':
              如果 (strncmp (KR_keyword, "/dev/st106", 10) == 0)
                {
{
返回 dev_storage + 567;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '5':
              如果 (strncmp (KR_keyword, "/dev/st105", 10) == 0)
                {
{
返回 dev_storage + 566;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '4':
              如果 (strncmp (KR_keyword, "/dev/st104", 10) == 0)
                {
{
返回 dev_storage + 565;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '3':
              如果 (strncmp (KR_keyword, "/dev/st103", 10) == 0)
                {
{
返回 dev_storage + 564;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '2':
              如果 (strncmp (KR_keyword, "/dev/st102", 10) == 0)
                {
{
返回 dev_storage + 563;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '1':
              如果 (strncmp (KR_keyword, "/dev/st101", 10) == 0)
                {
{
返回 dev_storage + 562;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 '0':
              如果 (strncmp (KR_keyword, "/dev/st100", 10) == 0)
                {
{
返回 dev_storage + 561;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        默认:
{
返回	NULL;

}
        }
    情况 11:
      开关 (KR_keyword [9])
        {
        情况 'u':
          开关 (KR_keyword [5])
            {
            情况 's':
              如果 (strncmp (KR_keyword, "/dev/stdout", 11) == 0)
                {
{
返回 dev_storage + 591;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            情况 'c':
              如果 (strncmp (KR_keyword, "/dev/conout", 11) == 0)
                {
{
返回 dev_storage + 19;

}
                }
              否则
                {
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 'r':
          如果 (strncmp (KR_keyword, "/dev/stderr", 11) == 0)
            {
{
返回 dev_storage + 589;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 'o':
          如果 (strncmp (KR_keyword, "/dev/random", 11) == 0)
            {
{
返回 dev_storage + 428;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '9':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS99", 11) == 0)
                    {
{
返回 dev_storage + 692;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS98", 11) == 0)
                    {
{
返回 dev_storage + 691;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS97", 11) == 0)
                    {
{
返回 dev_storage + 690;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS96", 11) == 0)
                    {
{
返回 dev_storage + 689;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS95", 11) == 0)
                    {
{
返回 dev_storage + 688;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS94", 11) == 0)
                    {
{
返回 dev_storage + 687;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS93", 11) == 0)
                    {
{
返回 dev_storage + 686;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS92", 11) == 0)
                    {
{
返回 dev_storage + 685;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS91", 11) == 0)
                    {
{
返回 dev_storage + 684;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS90", 11) == 0)
                    {
{
返回 dev_storage + 683;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons99", 11) == 0)
                    {
{
返回 dev_storage + 119;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons98", 11) == 0)
                    {
{
返回 dev_storage + 118;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons97", 11) == 0)
                    {
{
返回 dev_storage + 117;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons96", 11) == 0)
                    {
{
返回 dev_storage + 116;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons95", 11) == 0)
                    {
{
返回 dev_storage + 115;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons94", 11) == 0)
                    {
{
返回 dev_storage + 114;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons93", 11) == 0)
                    {
{
返回 dev_storage + 113;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons92", 11) == 0)
                    {
{
返回 dev_storage + 112;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons91", 11) == 0)
                    {
{
返回 dev_storage + 111;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons90", 11) == 0)
                    {
{
返回 dev_storage + 110;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '8':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS89", 11) == 0)
                    {
{
返回 dev_storage + 682;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS88", 11) == 0)
                    {
{
返回 dev_storage + 681;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS87", 11) == 0)
                    {
{
返回 dev_storage + 680;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS86", 11) == 0)
                    {
{
返回 dev_storage + 679;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS85", 11) == 0)
                    {
{
返回 dev_storage + 678;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS84", 11) == 0)
                    {
{
返回 dev_storage + 677;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS83", 11) == 0)
                    {
{
返回 dev_storage + 676;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS82", 11) == 0)
                    {
{
返回 dev_storage + 675;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS81", 11) == 0)
                    {
{
返回 dev_storage + 674;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS80", 11) == 0)
                    {
{
返回 dev_storage + 673;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons89", 11) == 0)
                    {
{
返回 dev_storage + 109;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons88", 11) == 0)
                    {
{
返回 dev_storage + 108;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons87", 11) == 0)
                    {
{
返回 dev_storage + 107;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons86", 11) == 0)
                    {
{
返回 dev_storage + 106;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons85", 11) == 0)
                    {
{
返回 dev_storage + 105;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons84", 11) == 0)
                    {
{
返回 dev_storage + 104;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons83", 11) == 0)
                    {
{
返回 dev_storage + 103;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons82", 11) == 0)
                    {
{
返回 dev_storage + 102;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons81", 11) == 0)
                    {
{
返回 dev_storage + 101;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons80", 11) == 0)
                    {
{
返回 dev_storage + 100;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '7':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS79", 11) == 0)
                    {
{
返回 dev_storage + 672;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS78", 11) == 0)
                    {
{
返回 dev_storage + 671;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS77", 11) == 0)
                    {
{
返回 dev_storage + 670;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS76", 11) == 0)
                    {
{
返回 dev_storage + 669;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS75", 11) == 0)
                    {
{
返回 dev_storage + 668;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS74", 11) == 0)
                    {
{
返回 dev_storage + 667;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS73", 11) == 0)
                    {
{
返回 dev_storage + 666;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS72", 11) == 0)
                    {
{
返回 dev_storage + 665;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS71", 11) == 0)
                    {
{
返回 dev_storage + 664;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS70", 11) == 0)
                    {
{
返回 dev_storage + 663;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons79", 11) == 0)
                    {
{
返回 dev_storage + 99;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons78", 11) == 0)
                    {
{
返回 dev_storage + 98;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons77", 11) == 0)
                    {
{
返回 dev_storage + 97;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons76", 11) == 0)
                    {
{
返回 dev_storage + 96;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons75", 11) == 0)
                    {
{
返回 dev_storage + 95;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons74", 11) == 0)
                    {
{
返回 dev_storage + 94;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons73", 11) == 0)
                    {
{
返回 dev_storage + 93;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons72", 11) == 0)
                    {
{
返回 dev_storage + 92;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons71", 11) == 0)
                    {
{
返回 dev_storage + 91;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons70", 11) == 0)
                    {
{
返回 dev_storage + 90;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '6':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS69", 11) == 0)
                    {
{
返回 dev_storage + 662;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS68", 11) == 0)
                    {
{
返回 dev_storage + 661;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS67", 11) == 0)
                    {
{
返回 dev_storage + 660;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS66", 11) == 0)
                    {
{
返回 dev_storage + 659;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS65", 11) == 0)
                    {
{
返回 dev_storage + 658;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS64", 11) == 0)
                    {
{
返回 dev_storage + 657;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS63", 11) == 0)
                    {
{
返回 dev_storage + 656;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS62", 11) == 0)
                    {
{
返回 dev_storage + 655;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS61", 11) == 0)
                    {
{
返回 dev_storage + 654;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS60", 11) == 0)
                    {
{
返回 dev_storage + 653;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons69", 11) == 0)
                    {
{
返回 dev_storage + 89;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons68", 11) == 0)
                    {
{
返回 dev_storage + 88;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons67", 11) == 0)
                    {
{
返回 dev_storage + 87;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons66", 11) == 0)
                    {
{
返回 dev_storage + 86;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons65", 11) == 0)
                    {
{
返回 dev_storage + 85;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons64", 11) == 0)
                    {
{
返回 dev_storage + 84;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons63", 11) == 0)
                    {
{
返回 dev_storage + 83;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons62", 11) == 0)
                    {
{
返回 dev_storage + 82;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons61", 11) == 0)
                    {
{
返回 dev_storage + 81;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons60", 11) == 0)
                    {
{
返回 dev_storage + 80;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '5':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS59", 11) == 0)
                    {
{
返回 dev_storage + 652;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS58", 11) == 0)
                    {
{
返回 dev_storage + 651;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS57", 11) == 0)
                    {
{
返回 dev_storage + 650;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS56", 11) == 0)
                    {
{
返回 dev_storage + 649;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS55", 11) == 0)
                    {
{
返回 dev_storage + 648;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS54", 11) == 0)
                    {
{
返回 dev_storage + 647;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS53", 11) == 0)
                    {
{
返回 dev_storage + 646;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS52", 11) == 0)
                    {
{
返回 dev_storage + 645;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS51", 11) == 0)
                    {
{
返回 dev_storage + 644;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS50", 11) == 0)
                    {
{
返回 dev_storage + 643;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons59", 11) == 0)
                    {
{
返回 dev_storage + 79;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons58", 11) == 0)
                    {
{
返回 dev_storage + 78;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons57", 11) == 0)
                    {
{
返回 dev_storage + 77;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons56", 11) == 0)
                    {
{
返回 dev_storage + 76;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons55", 11) == 0)
                    {
{
返回 dev_storage + 75;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons54", 11) == 0)
                    {
{
返回 dev_storage + 74;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons53", 11) == 0)
                    {
{
返回 dev_storage + 73;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons52", 11) == 0)
                    {
{
返回 dev_storage + 72;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons51", 11) == 0)
                    {
{
返回 dev_storage + 71;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons50", 11) == 0)
                    {
{
返回 dev_storage + 70;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '4':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS49", 11) == 0)
                    {
{
返回 dev_storage + 642;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS48", 11) == 0)
                    {
{
返回 dev_storage + 641;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS47", 11) == 0)
                    {
{
返回 dev_storage + 640;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS46", 11) == 0)
                    {
{
返回 dev_storage + 639;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS45", 11) == 0)
                    {
{
返回 dev_storage + 638;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS44", 11) == 0)
                    {
{
返回 dev_storage + 637;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS43", 11) == 0)
                    {
{
返回 dev_storage + 636;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS42", 11) == 0)
                    {
{
返回 dev_storage + 635;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS41", 11) == 0)
                    {
{
返回 dev_storage + 634;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS40", 11) == 0)
                    {
{
返回 dev_storage + 633;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons49", 11) == 0)
                    {
{
返回 dev_storage + 69;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons48", 11) == 0)
                    {
{
返回 dev_storage + 68;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons47", 11) == 0)
                    {
{
返回 dev_storage + 67;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons46", 11) == 0)
                    {
{
返回 dev_storage + 66;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons45", 11) == 0)
                    {
{
返回 dev_storage + 65;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons44", 11) == 0)
                    {
{
返回 dev_storage + 64;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons43", 11) == 0)
                    {
{
返回 dev_storage + 63;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons42", 11) == 0)
                    {
{
返回 dev_storage + 62;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons41", 11) == 0)
                    {
{
返回 dev_storage + 61;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons40", 11) == 0)
                    {
{
返回 dev_storage + 60;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '3':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS39", 11) == 0)
                    {
{
返回 dev_storage + 632;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS38", 11) == 0)
                    {
{
返回 dev_storage + 631;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS37", 11) == 0)
                    {
{
返回 dev_storage + 630;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS36", 11) == 0)
                    {
{
返回 dev_storage + 629;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS35", 11) == 0)
                    {
{
返回 dev_storage + 628;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS34", 11) == 0)
                    {
{
返回 dev_storage + 627;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS33", 11) == 0)
                    {
{
返回 dev_storage + 626;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS32", 11) == 0)
                    {
{
返回 dev_storage + 625;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS31", 11) == 0)
                    {
{
返回 dev_storage + 624;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS30", 11) == 0)
                    {
{
返回 dev_storage + 623;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons39", 11) == 0)
                    {
{
返回 dev_storage + 59;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons38", 11) == 0)
                    {
{
返回 dev_storage + 58;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons37", 11) == 0)
                    {
{
返回 dev_storage + 57;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons36", 11) == 0)
                    {
{
返回 dev_storage + 56;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons35", 11) == 0)
                    {
{
返回 dev_storage + 55;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons34", 11) == 0)
                    {
{
返回 dev_storage + 54;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons33", 11) == 0)
                    {
{
返回 dev_storage + 53;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons32", 11) == 0)
                    {
{
返回 dev_storage + 52;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons31", 11) == 0)
                    {
{
返回 dev_storage + 51;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons30", 11) == 0)
                    {
{
返回 dev_storage + 50;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '2':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS29", 11) == 0)
                    {
{
返回 dev_storage + 622;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS28", 11) == 0)
                    {
{
返回 dev_storage + 621;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS27", 11) == 0)
                    {
{
返回 dev_storage + 620;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS26", 11) == 0)
                    {
{
返回 dev_storage + 619;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS25", 11) == 0)
                    {
{
返回 dev_storage + 618;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS24", 11) == 0)
                    {
{
返回 dev_storage + 617;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS23", 11) == 0)
                    {
{
返回 dev_storage + 616;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS22", 11) == 0)
                    {
{
返回 dev_storage + 615;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS21", 11) == 0)
                    {
{
返回 dev_storage + 614;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS20", 11) == 0)
                    {
{
返回 dev_storage + 613;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'p':
              开关 (KR_keyword [10])
                {
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty127", 11) == 0)
                    {
{
返回 dev_storage + 427;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty126", 11) == 0)
                    {
{
返回 dev_storage + 426;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty125", 11) == 0)
                    {
{
返回 dev_storage + 425;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty124", 11) == 0)
                    {
{
返回 dev_storage + 424;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty123", 11) == 0)
                    {
{
返回 dev_storage + 423;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty122", 11) == 0)
                    {
{
返回 dev_storage + 422;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty121", 11) == 0)
                    {
{
返回 dev_storage + 421;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty120", 11) == 0)
                    {
{
返回 dev_storage + 420;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [10])
                {
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst127", 11) == 0)
                    {
{
返回 dev_storage + 297;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst126", 11) == 0)
                    {
{
返回 dev_storage + 296;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst125", 11) == 0)
                    {
{
返回 dev_storage + 295;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst124", 11) == 0)
                    {
{
返回 dev_storage + 294;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst123", 11) == 0)
                    {
{
返回 dev_storage + 293;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst122", 11) == 0)
                    {
{
返回 dev_storage + 292;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst121", 11) == 0)
                    {
{
返回 dev_storage + 291;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst120", 11) == 0)
                    {
{
返回 dev_storage + 290;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons29", 11) == 0)
                    {
{
返回 dev_storage + 49;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons28", 11) == 0)
                    {
{
返回 dev_storage + 48;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons27", 11) == 0)
                    {
{
返回 dev_storage + 47;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons26", 11) == 0)
                    {
{
返回 dev_storage + 46;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons25", 11) == 0)
                    {
{
返回 dev_storage + 45;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons24", 11) == 0)
                    {
{
返回 dev_storage + 44;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons23", 11) == 0)
                    {
{
返回 dev_storage + 43;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons22", 11) == 0)
                    {
{
返回 dev_storage + 42;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons21", 11) == 0)
                    {
{
返回 dev_storage + 41;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons20", 11) == 0)
                    {
{
返回 dev_storage + 40;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '1':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS19", 11) == 0)
                    {
{
返回 dev_storage + 612;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS18", 11) == 0)
                    {
{
返回 dev_storage + 611;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS17", 11) == 0)
                    {
{
返回 dev_storage + 610;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS16", 11) == 0)
                    {
{
返回 dev_storage + 609;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS15", 11) == 0)
                    {
{
返回 dev_storage + 608;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS14", 11) == 0)
                    {
{
返回 dev_storage + 607;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS13", 11) == 0)
                    {
{
返回 dev_storage + 606;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS12", 11) == 0)
                    {
{
返回 dev_storage + 605;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS11", 11) == 0)
                    {
{
返回 dev_storage + 604;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS10", 11) == 0)
                    {
{
返回 dev_storage + 603;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'p':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty119", 11) == 0)
                    {
{
返回 dev_storage + 419;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty118", 11) == 0)
                    {
{
返回 dev_storage + 418;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty117", 11) == 0)
                    {
{
返回 dev_storage + 417;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty116", 11) == 0)
                    {
{
返回 dev_storage + 416;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty115", 11) == 0)
                    {
{
返回 dev_storage + 415;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty114", 11) == 0)
                    {
{
返回 dev_storage + 414;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty113", 11) == 0)
                    {
{
返回 dev_storage + 413;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty112", 11) == 0)
                    {
{
返回 dev_storage + 412;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty111", 11) == 0)
                    {
{
返回 dev_storage + 411;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty110", 11) == 0)
                    {
{
返回 dev_storage + 410;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst119", 11) == 0)
                    {
{
返回 dev_storage + 289;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst118", 11) == 0)
                    {
{
返回 dev_storage + 288;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst117", 11) == 0)
                    {
{
返回 dev_storage + 287;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst116", 11) == 0)
                    {
{
返回 dev_storage + 286;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst115", 11) == 0)
                    {
{
返回 dev_storage + 285;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst114", 11) == 0)
                    {
{
返回 dev_storage + 284;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst113", 11) == 0)
                    {
{
返回 dev_storage + 283;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst112", 11) == 0)
                    {
{
返回 dev_storage + 282;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst111", 11) == 0)
                    {
{
返回 dev_storage + 281;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst110", 11) == 0)
                    {
{
返回 dev_storage + 280;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons19", 11) == 0)
                    {
{
返回 dev_storage + 39;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons18", 11) == 0)
                    {
{
返回 dev_storage + 38;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons17", 11) == 0)
                    {
{
返回 dev_storage + 37;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons16", 11) == 0)
                    {
{
返回 dev_storage + 36;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons15", 11) == 0)
                    {
{
返回 dev_storage + 35;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons14", 11) == 0)
                    {
{
返回 dev_storage + 34;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons13", 11) == 0)
                    {
{
返回 dev_storage + 33;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons12", 11) == 0)
                    {
{
返回 dev_storage + 32;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons11", 11) == 0)
                    {
{
返回 dev_storage + 31;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons10", 11) == 0)
                    {
{
返回 dev_storage + 30;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '0':
          开关 (KR_keyword [5])
            {
            情况 'p':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/pty109", 11) == 0)
                    {
{
返回 dev_storage + 409;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/pty108", 11) == 0)
                    {
{
返回 dev_storage + 408;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/pty107", 11) == 0)
                    {
{
返回 dev_storage + 407;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/pty106", 11) == 0)
                    {
{
返回 dev_storage + 406;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/pty105", 11) == 0)
                    {
{
返回 dev_storage + 405;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/pty104", 11) == 0)
                    {
{
返回 dev_storage + 404;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/pty103", 11) == 0)
                    {
{
返回 dev_storage + 403;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/pty102", 11) == 0)
                    {
{
返回 dev_storage + 402;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/pty101", 11) == 0)
                    {
{
返回 dev_storage + 401;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/pty100", 11) == 0)
                    {
{
返回 dev_storage + 400;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'n':
              开关 (KR_keyword [10])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/nst109", 11) == 0)
                    {
{
返回 dev_storage + 279;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/nst108", 11) == 0)
                    {
{
返回 dev_storage + 278;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/nst107", 11) == 0)
                    {
{
返回 dev_storage + 277;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/nst106", 11) == 0)
                    {
{
返回 dev_storage + 276;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/nst105", 11) == 0)
                    {
{
返回 dev_storage + 275;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/nst104", 11) == 0)
                    {
{
返回 dev_storage + 274;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/nst103", 11) == 0)
                    {
{
返回 dev_storage + 273;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/nst102", 11) == 0)
                    {
{
返回 dev_storage + 272;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/nst101", 11) == 0)
                    {
{
返回 dev_storage + 271;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/nst100", 11) == 0)
                    {
{
返回 dev_storage + 270;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        默认:
{
返回	NULL;

}
        }
    情况 12:
      开关 (KR_keyword [10])
        {
        情况 'w':
          如果 (strncmp (KR_keyword, "/dev/windows", 12) == 0)
            {
{
返回 dev_storage + 722;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 'o':
          如果 (strncmp (KR_keyword, "/dev/urandom", 12) == 0)
            {
{
返回 dev_storage + 721;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 'l':
          如果 (strncmp (KR_keyword, "/dev/console", 12) == 0)
            {
{
返回 dev_storage + 148;

}
            }
          否则
            {
{
返回	NULL;

}
            }
        情况 '2':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [11])
                {
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS127", 12) == 0)
                    {
{
返回 dev_storage + 720;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS126", 12) == 0)
                    {
{
返回 dev_storage + 719;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS125", 12) == 0)
                    {
{
返回 dev_storage + 718;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS124", 12) == 0)
                    {
{
返回 dev_storage + 717;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS123", 12) == 0)
                    {
{
返回 dev_storage + 716;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS122", 12) == 0)
                    {
{
返回 dev_storage + 715;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS121", 12) == 0)
                    {
{
返回 dev_storage + 714;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS120", 12) == 0)
                    {
{
返回 dev_storage + 713;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [11])
                {
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons127", 12) == 0)
                    {
{
返回 dev_storage + 147;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons126", 12) == 0)
                    {
{
返回 dev_storage + 146;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons125", 12) == 0)
                    {
{
返回 dev_storage + 145;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons124", 12) == 0)
                    {
{
返回 dev_storage + 144;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons123", 12) == 0)
                    {
{
返回 dev_storage + 143;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons122", 12) == 0)
                    {
{
返回 dev_storage + 142;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons121", 12) == 0)
                    {
{
返回 dev_storage + 141;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons120", 12) == 0)
                    {
{
返回 dev_storage + 140;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '1':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [11])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS119", 12) == 0)
                    {
{
返回 dev_storage + 712;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS118", 12) == 0)
                    {
{
返回 dev_storage + 711;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS117", 12) == 0)
                    {
{
返回 dev_storage + 710;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS116", 12) == 0)
                    {
{
返回 dev_storage + 709;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS115", 12) == 0)
                    {
{
返回 dev_storage + 708;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS114", 12) == 0)
                    {
{
返回 dev_storage + 707;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS113", 12) == 0)
                    {
{
返回 dev_storage + 706;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS112", 12) == 0)
                    {
{
返回 dev_storage + 705;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS111", 12) == 0)
                    {
{
返回 dev_storage + 704;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS110", 12) == 0)
                    {
{
返回 dev_storage + 703;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [11])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons119", 12) == 0)
                    {
{
返回 dev_storage + 139;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons118", 12) == 0)
                    {
{
返回 dev_storage + 138;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons117", 12) == 0)
                    {
{
返回 dev_storage + 137;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons116", 12) == 0)
                    {
{
返回 dev_storage + 136;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons115", 12) == 0)
                    {
{
返回 dev_storage + 135;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons114", 12) == 0)
                    {
{
返回 dev_storage + 134;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons113", 12) == 0)
                    {
{
返回 dev_storage + 133;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons112", 12) == 0)
                    {
{
返回 dev_storage + 132;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons111", 12) == 0)
                    {
{
返回 dev_storage + 131;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons110", 12) == 0)
                    {
{
返回 dev_storage + 130;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        情况 '0':
          开关 (KR_keyword [5])
            {
            情况 't':
              开关 (KR_keyword [11])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/ttyS109", 12) == 0)
                    {
{
返回 dev_storage + 702;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/ttyS108", 12) == 0)
                    {
{
返回 dev_storage + 701;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/ttyS107", 12) == 0)
                    {
{
返回 dev_storage + 700;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/ttyS106", 12) == 0)
                    {
{
返回 dev_storage + 699;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/ttyS105", 12) == 0)
                    {
{
返回 dev_storage + 698;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/ttyS104", 12) == 0)
                    {
{
返回 dev_storage + 697;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/ttyS103", 12) == 0)
                    {
{
返回 dev_storage + 696;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/ttyS102", 12) == 0)
                    {
{
返回 dev_storage + 695;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/ttyS101", 12) == 0)
                    {
{
返回 dev_storage + 694;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/ttyS100", 12) == 0)
                    {
{
返回 dev_storage + 693;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            情况 'c':
              开关 (KR_keyword [11])
                {
                情况 '9':
                  如果 (strncmp (KR_keyword, "/dev/cons109", 12) == 0)
                    {
{
返回 dev_storage + 129;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '8':
                  如果 (strncmp (KR_keyword, "/dev/cons108", 12) == 0)
                    {
{
返回 dev_storage + 128;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '7':
                  如果 (strncmp (KR_keyword, "/dev/cons107", 12) == 0)
                    {
{
返回 dev_storage + 127;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '6':
                  如果 (strncmp (KR_keyword, "/dev/cons106", 12) == 0)
                    {
{
返回 dev_storage + 126;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '5':
                  如果 (strncmp (KR_keyword, "/dev/cons105", 12) == 0)
                    {
{
返回 dev_storage + 125;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '4':
                  如果 (strncmp (KR_keyword, "/dev/cons104", 12) == 0)
                    {
{
返回 dev_storage + 124;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '3':
                  如果 (strncmp (KR_keyword, "/dev/cons103", 12) == 0)
                    {
{
返回 dev_storage + 123;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '2':
                  如果 (strncmp (KR_keyword, "/dev/cons102", 12) == 0)
                    {
{
返回 dev_storage + 122;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '1':
                  如果 (strncmp (KR_keyword, "/dev/cons101", 12) == 0)
                    {
{
返回 dev_storage + 121;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                情况 '0':
                  如果 (strncmp (KR_keyword, "/dev/cons100", 12) == 0)
                    {
{
返回 dev_storage + 120;

}
                    }
                  否则
                    {
{
返回	NULL;

}
                    }
                默认:
{
返回	NULL;

}
                }
            默认:
{
返回	NULL;

}
            }
        默认:
{
返回	NULL;

}
        }
    情况 14:
          如果 (strncmp (KR_keyword, "/dev/clipboard", 14) == 0)
            {
{
返回 dev_storage + 1;

}
            }
          否则
            {
{
返回	NULL;

}
            }
    默认:
{
返回	NULL;

}
    }
}






#undef BRACK

常量 _device *dev_storage_end = dev_storage
				+ (大小 dev_storage / 大小 dev_storage[0]);

/* Convert disk/partition to major/minor */
静态 空
conv_dp_to_mm (整数 drive, 整数 part, _major_t &major, _minor_t &minor)
{
  如果 (part >= 16)
    {
      major = DEV_SD_HIGHPART_START + drive / 5;
      drive %= 5;
      minor = (part - 16) + 48 * drive;
      返回;
    }
  如果 (drive < ('q' - 'a'))      /* /dev/sda -to- /dev/sdp */
    major = DEV_SD_MAJOR;
  否则 如果 (drive < 32)		/* /dev/sdq -to- /dev/sdaf */
    {
      major = DEV_SD1_MAJOR;
      drive -= 'q' - 'a';
    }
  否则 如果 (drive < 48)		/* /dev/sdag -to- /dev/sdav */
    {
      major = DEV_SD2_MAJOR;
      drive -= 32;
    }
  否则 如果 (drive < 64)		/* /dev/sdaw -to- /dev/sdbl */
    {
      major = DEV_SD3_MAJOR;
      drive -= 48;
    }
  否则 如果 (drive < 80)		/* /dev/sdbm -to- /dev/sdcb */
    {
      major = DEV_SD4_MAJOR;
      drive -= 64;
    }
  否则 如果 (drive < 96)		/* /dev/sdcc -to- /dev/sdcr */
    {
      major = DEV_SD5_MAJOR;
      drive -= 80;
    }
  否则 如果 (drive < 112)		/* /dev/sdcs -to- /dev/sddh */
    {
      major = DEV_SD6_MAJOR;
      drive -= 96;
    }
  /* NOTE: This will cause multiple /dev/sddx entries in
	   /proc/partitions if there are more than 128 devices */
  否则				/* /dev/sddi -to- /dev/sddx */
    {
      major = DEV_SD7_MAJOR;
      drive -= 112;
    }
  minor = part + (drive * 16);
}

#define DISK_PREFIX	"/dev/sd"
#define DP_LEN		(sizeof (DISK_PREFIX) - 1)

静态 常量 字符 *hd_pattern = "\\Device\\Harddisk%u\\Partition%u";

空
device::parse (常量 字符 *s)
{
  size_t len = strlen (s);
  常量 _device *dev = KR_find_keyword (s, len);

  如果 (!dev)
    {
      /* /dev/sd* devices have 8192 entries, given that we support 128 disks
	 with up to 64 partitions.  Handling them with shilka raises the size
	 of devices.o from ~250K to ~2 Megs.  So we handle them here manually
	 to save this space. */
      整数 drive = 0, part = 0;
      常量 字符 *pos = s + DP_LEN;

      /* Generic check for /dev/sd[a-z] prefix */
      如果 (len <= DP_LEN || strncmp (s, DISK_PREFIX, DP_LEN)
	  || pos[0] < 'a' || pos[0] > 'z')
	跳转 no_disk;

      /* /dev/sdd[a-x]? */
      如果 (pos[0] == 'd' && pos[1] >= 'a' && pos[1] <= 'x')
	{
	  drive = 104 + (pos[1] - 'a');
	  ++pos;
	}
      /* /dev/sd[a-c][a-z]? */
      否则 如果 (pos[0] <= 'c' && pos[1] >= 'a' && pos[1] <= 'z')
	{
	  drive = 26 + (pos[0] - 'a') * 26 + (pos[1] - 'a');
	  ++pos;
	}
      否则
	drive = (pos[0] - 'a');
      /* Check next position in string for partition number. */
      ++pos;
      /* No partition number, equivalent to Windows partition 0. */
      如果 (!pos[0])
	;
      /* First digit must not be 0. */
      否则 如果 (pos[0] < '1' || pos[0] > '9')
	跳转 no_disk;
      否则 如果 (!pos[1])
	part = (pos[0] - '0');
      否则 如果 (pos[1] < '0' || pos[1] > '9' || pos[2] != '\0')
	跳转 no_disk;
      否则
	{
	  part = (pos[0] - '0') * 10 + (pos[1] - '0');
	  如果 (part > 63)
	    跳转 no_disk;
	}
      字符 buf[大小 *hd_pattern + 32];
      __small_sprintf (buf, hd_pattern, drive, part);
      native (buf, 假);
      如果 (exists_ntdev (*这个))
	{
	  name (s, 真);
	  conv_dp_to_mm (drive, part, d.major, d.minor);
	  native (buf, 真);
	  exists_func = exists_ntdev;
	  _mode = S_IFBLK;
	  lives_in_dev = dev_on_fs = 假;
	  返回;
	}
no_disk:
      *这个 = *fs_dev;
    }
  否则
    *这个 = *dev;
}

空
device::init ()
{
  /* nothing to do... yet */
}

空
device::parse (_major_t major, _minor_t minor)
{
  dev_t devn = FHDEV (major, minor);

  d.devn = 0;

  循环 (常量 _device *devidx = dev_storage; devidx < dev_storage_end; devidx++)
    如果 (devidx->d.devn == devn)
      {
	*这个 = *devidx;
	中断;
      }

  如果 (!*这个)
    d.devn = FHDEV (major, minor);
}

空
device::parse (dev_t dev)
{
  parse (_major (dev), _minor (dev));
}

空
device::parsedisk (整数 drive, 整数 part)
{
  字符 buf[大小 ("/dev/sddx63")], *bp;

  conv_dp_to_mm (drive, part, d.major, d.minor);
  bp = stpcpy (buf, "/dev/sd");
  如果 (drive >= 26)
    {
      drive -= 26;
      *bp++ = drive / 26 + 'a';
      drive %= 26;
    }
  *bp++ = drive + 'a';
  如果 (part)
    {
      如果 (part >= 10)
	{
	  *bp++ = part / 10 + '0';
	  part %= 10;
	}
      *bp++ = part + '0';
    }
  *bp = '\0';
  name (buf, 真);
}


