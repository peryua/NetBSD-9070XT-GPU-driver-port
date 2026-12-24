netbsd 9070xt gpu driver port  

amdgpu driver for the amd radeon rx 9070 xt on netbsd 11.1  
its the openbsd 8.0 drm code amdgpu ttm scheduler and drm core  
running on netbsd through a shim layer so the openbsd code barely changed  
tested on real hardware with a 9070 xt x11 runs on it with mesa 26 radeonsi  

how it works  

sys/dev/pci/drm is the openbsd drm tree with the netbsd changes  
include/nbsd/obsd.h gets force included into every file and maps the openbsd  
kernel api mutex rwlock malloc timeout and so on to netbsd stuff  
nbsd_task.c does the openbsd task queues on netbsd kthreads  
nbsd_sched.c does the sleep and wakeup stuff the linux code needs  
drm_linux.c is the openbsd linux compat layer moved over to netbsd uvm  
amdgpu attaches at pci then dri at amdgpu and amdgpufb runs genfb on the  
fbdev buffer so the text console keeps working after the driver takes over  
firmware gets loaded with firmload from /libdata/firmware/amdgpu  
netbsd/RX9070 is the kernel config its GENERIC without the netbsd drm drivers  
userland has the mesa 26 build with a patched libdrm and the install script  

how to put it into a netbsd install  

you need the netbsd 11.1 source tree in /usr/src and the tools built  
run build.sh -U -m amd64 tools for that  

1 link the drm dir into the source tree  
&nbsp;&nbsp;ln -s /path/to/this/repo/sys/dev/pci/drm /usr/src/sys/dev/pci/drm  

2 add this line at the end of /usr/src/sys/dev/pci/files.pci  
&nbsp;&nbsp;include "dev/pci/drm/files.drm"  

3 in /usr/src/sys/external/bsd/drm2/pci/files.drmkms_pci comment out  
&nbsp;&nbsp;the line that includes files.amdgpu  

4 in /usr/src/sys/conf/majors add  
&nbsp;&nbsp;device-major drm char 180 drmbase | drmkms | dri  

4b apply the kernel patch in netbsd/patches  
&nbsp;&nbsp;cd /usr/src && patch -p1 < /path/to/this/repo/netbsd/patches/cpu-pat.diff  

5 copy netbsd/RX9070 to /usr/src/sys/arch/amd64/conf/RX9070  

6 build the kernel ctf has to be off ctfmerge segfaults on the amdgpu objects  
&nbsp;&nbsp;./build.sh -U -m amd64 -j32 -V MKCTF=no -V CTFMERGE=true -V CTFCONVERT=true kernel=RX9070  
&nbsp;&nbsp;it prints where the netbsd kernel file ended up  

7 get linux-firmware from git.kernel.org you need its amdgpu dir  

8 on the netbsd box as root build mesa it takes a while  
&nbsp;&nbsp;sh userland/mesa-build.sh  

9 then install everything  
&nbsp;&nbsp;sh userland/install.sh /path/to/that/netbsd /path/to/linux-firmware/amdgpu  

10 reboot pick the first boot menu entry then startx  

the old kernel stays in the boot menu so if something breaks just pick that one  
install.sh keeps the old boot.cfg xorg.conf and mesa links as .orig and  
/usr/pkg/mesa26/base-links  

stuff that doesnt work yet  
no suspend resume  
only the 9070 xt firmware path is tested the ryzen igpu is left to genfb  

license  
the netbsd glue is bsd 2 clause see LICENSE  
every other file keeps the license at its top mostly mit  

<img src="screenshot.png">

screenshot
