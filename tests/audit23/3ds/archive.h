#pragma once
#include <sys/stat.h>
#include <stdint.h>
static inline int archive_getmtime(const char *name,uint64_t *value){struct stat st;if(stat(name,&st))return -1;*value=(uint64_t)st.st_mtime;return 0;}
