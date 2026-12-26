/*!
 * @file sqlite_os_vita.c
 * SQLite is only used by the editor of Jak 2 and 3, which isn't available on the Vita.
 */
#include "third-party/sqlite3/sqlite3.h"

int sqlite3_os_init(void) {
  return SQLITE_CANTOPEN;
}

int sqlite3_os_end(void) {
  return SQLITE_OK;
}
