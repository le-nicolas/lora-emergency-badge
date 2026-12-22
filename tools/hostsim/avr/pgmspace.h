#ifndef HOSTSIM_PGMSPACE_H
#define HOSTSIM_PGMSPACE_H

#include <cstring>

typedef const char *PGM_P;
#define PSTR(text) (text)
inline int strcmp_P(const char *left, PGM_P right) { return std::strcmp(left, right); }

#endif
