#ifndef _DEBUG_H_
#define _DEBUG_H_

void set_debug_level(int debug_level);
int dprintf(int debug_level, const char *fmt, ...);

#endif
