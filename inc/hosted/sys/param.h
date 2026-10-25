#ifndef _V32CC_HOSTED_SYS_PARAM_H
#define _V32CC_HOSTED_SYS_PARAM_H
#include <limits.h>
#define MAXPATHLEN PATH_MAX
#define MAXNAMLEN NAME_MAX
#define NOFILE OPEN_MAX
#define HZ 60
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#endif
