#ifndef _V32CC_HOSTED_SYS_SYSMACROS_H
#define _V32CC_HOSTED_SYS_SYSMACROS_H
/* a device number is major * 256 + minor (v32nix's majors: inc/param.h CDEV_*) */
#define major(d)       (((d) >> 8) & 0xFF)
#define minor(d)       ((d) & 0xFF)
#define makedev(ma, mi) ((((ma) & 0xFF) << 8) | ((mi) & 0xFF))
#endif
