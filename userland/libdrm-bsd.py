#!/usr/bin/env python3
# libdrm 2.4.134 patch for the openbsd based amdgpu ports on netbsd and illumos
# run it in the libdrm source dir without it drmGetDevice2 fails with -EINVAL
# and then mesa egl aka glamor refuses the device
#  - the drm major comes from /dev/dri/card0 netbsd uses 180 not the libdrm 34
#    illumos gets it from add_drv so libdrm never mknods a wrong node as root
#  - pci ids come from the openbsd DRM_IOCTL_GET_PCIINFO which the ports keep
#  - illumos every open gets a clone minor primary 256-767 render 768-1279
#    so map it back to the node it was opened through
import sys

P = 'xf86drm.c'
s = open(P).read()
if 'drm_rt_major' in s:
    sys.exit(0)

def rep(old, new, count=1):
    global s
    if s.count(old) != count:
        sys.exit(f'{P}: context not found ({s.count(old)}x): {old[:60]!r}')
    s = s.replace(old, new)

rep('''#ifndef DRM_MAJOR
#define DRM_MAJOR 226 /* Linux */
#endif
''', '''#ifndef DRM_MAJOR
#define DRM_MAJOR 226 /* Linux */
#endif

#if defined(__NetBSD__) || defined(__sun)
static int drm_rt_major(void)
{
    static int maj = -1;
    struct stat st;

    if (maj < 0 && stat("/dev/dri/card0", &st) == 0)
        maj = major(st.st_rdev);
    return maj;
}
#undef DRM_MAJOR
#define DRM_MAJOR drm_rt_major()
#endif

#ifdef __sun
static unsigned drm_sun_minor(dev_t d)
{
    unsigned m = (unsigned)(d & 0xffffffffu);

    if (m >= 256 && m < 768)
        return 0;
    if (m >= 768 && m < 1280)
        return 128;
    return m;
}
#undef minor
#define minor(d) drm_sun_minor(d)
#endif
''')

OB = 'defined(__OpenBSD__) || defined(__DragonFly__)'
NB = 'defined(__OpenBSD__) || defined(__DragonFly__) || defined(__NetBSD__) || defined(__sun)'
rep('#if ' + OB + '\nstruct drm_pciinfo {', '#if ' + NB + '\nstruct drm_pciinfo {')
rep('#elif ' + OB + ' || defined(__FreeBSD__)\n    return DRM_BUS_PCI;',
    '#elif ' + NB + ' || defined(__FreeBSD__)\n    return DRM_BUS_PCI;')
rep('#elif ' + OB + '\n    struct drm_pciinfo pinfo;', '#elif ' + NB + '\n    struct drm_pciinfo pinfo;', 2)

open(P, 'w').write(s)
print('libdrm-bsd patches applied')
