#!/bin/sh
# install.sh KERNEL FIRMWAREDIR
# run as root on netbsd after mesa-build.sh
# KERNEL is the built netbsd kernel from the RX9070 config
# FIRMWAREDIR is the amdgpu dir from linux-firmware
# the old kernel stays in the boot menu as fallback
set -e
[ $# -eq 2 ] || { echo "usage: $0 KERNEL FIRMWAREDIR"; exit 1; }
D=$(cd "$(dirname "$0")" && pwd)
install -m 555 "$1" /netbsd.rx9070
# /dev/dri/card0 minor 0 and renderD128 minor 128 for x and mesa
(cd /dev && sh MAKEDEV drm0)
mkdir -p /libdata/firmware/amdgpu
cp "$2"/*.bin /libdata/firmware/amdgpu/

# boot.cfg the RX9070 kernel first and the old one second
B=/boot.cfg
[ -f $B.orig ] || cp $B $B.orig
cat > $B <<'CFG'
menu=NetBSD with amdgpu (RX 9070 XT):gop 1920x1080;boot netbsd.rx9070
menu=NetBSD (old kernel no GPU driver):gop 1920x1080;boot netbsd
menu=NetBSD (old kernel single user):gop 1920x1080;boot netbsd -s
menu=Drop to boot prompt:prompt
default=1
timeout=5
clear=1
CFG
# efi boots read the boot.cfg next to the loader on the esp so copy it there too
# mount your esp on /esp first if you boot with efi
for f in /esp/boot.cfg /esp/EFI/*/boot.cfg; do
	if [ -f $f ]; then cp $B $f; fi
done

# mesa 26 has radeonsi for rdna4 netbsd own mesa 21 has no driver for this card
# x and gl programs find libGL libEGL libgbm through the links in /usr/X11R7/lib
# so point those at mesa 26 the old targets get saved in /usr/pkg/mesa26/base-links
PATH=$PATH:/usr/pkg/bin:/usr/pkg/sbin
pkg_info -qe llvm || pkgin -y install llvm
[ -f /usr/pkg/mesa26/base-links ] && cp /usr/pkg/mesa26/base-links /var/tmp/base-links.keep
rm -rf /usr/pkg/mesa26
tar xzpf /var/tmp/mesa26.tgz -C /
[ -f /var/tmp/base-links.keep ] && mv /var/tmp/base-links.keep /usr/pkg/mesa26/base-links
M=/usr/pkg/mesa26/lib
cd /usr/X11R7/lib
if [ ! -f /usr/pkg/mesa26/base-links ]; then
	for l in libGL.so libGL.so.3 libEGL.so libEGL.so.0 libgbm.so libgbm.so.1 libGLESv2.so libGLESv2.so.2; do
		[ -h $l ] && echo "$l $(readlink $l)"
	done > /usr/pkg/mesa26/base-links
fi
ln -sf $M/libGL.so.1 libGL.so;   ln -sf $M/libGL.so.1 libGL.so.3
ln -sf $M/libEGL.so.1 libEGL.so; ln -sf $M/libEGL.so.1 libEGL.so.0
# pkgsrc programs link against the usual mesa sonames
ln -sf $M/libGL.so.1 libGL.so.1; ln -sf $M/libEGL.so.1 libEGL.so.1
ln -sf $M/libgbm.so.1 libgbm.so; ln -sf $M/libgbm.so.1 libgbm.so.1
ln -sf $M/libGLESv2.so.2 libGLESv2.so; ln -sf $M/libGLESv2.so.2 libGLESv2.so.2
# libdrm x links netbsd libdrm.so.3 and mesa the patched libdrm.so.2
# in one process x copy would win so both names point at the patched one same api
grep -q '^libdrm.so.3 ' /usr/pkg/mesa26/base-links || \
	for l in libdrm.so libdrm.so.3 libdrm_amdgpu.so libdrm_amdgpu.so.1; do
		[ -h $l ] && echo "$l $(readlink $l)"
	done >> /usr/pkg/mesa26/base-links
ln -sf $M/libdrm.so.2 libdrm.so; ln -sf $M/libdrm.so.2 libdrm.so.3
ln -sf $M/libdrm_amdgpu.so.1 libdrm_amdgpu.so; ln -sf $M/libdrm_amdgpu.so.1 libdrm_amdgpu.so.1
# x glx loads <driver>_dri.so from its own dir and netbsd mesa 21 there
# crashes x once glamor runs mesa 26 in the same process the mesa 26 dril
# stub is made for x servers that load dri drivers
cd /usr/X11R7/lib/modules/dri
grep -q '^dri/radeonsi_dri.so ' /usr/pkg/mesa26/base-links || \
	for f in radeonsi swrast kms_swrast; do
		for l in ${f}_dri.so ${f}_dri.so.0; do
			[ -h $l ] && echo "dri/$l $(readlink $l)"
		done
	done >> /usr/pkg/mesa26/base-links
for f in radeonsi swrast kms_swrast; do
	ln -sf /usr/pkg/mesa26/lib/dri/${f}_dri.so ${f}_dri.so
	ln -sf /usr/pkg/mesa26/lib/dri/${f}_dri.so ${f}_dri.so.0
done
# only the modesetting screen on the gpu no extra wsfb screen
[ -f /etc/X11/xorg.conf ] && [ ! -f /etc/X11/xorg.conf.orig ] && cp /etc/X11/xorg.conf /etc/X11/xorg.conf.orig
install -m 644 "$D/xorg.conf" /etc/X11/xorg.conf
# mesa picks the driver by pci id through libdrm force radeonsi in case that fails
grep -q MESA_LOADER_DRIVER_OVERRIDE /etc/profile || echo 'export MESA_LOADER_DRIVER_OVERRIDE=radeonsi' >> /etc/profile
echo "done reboot and pick the first boot menu entry"
