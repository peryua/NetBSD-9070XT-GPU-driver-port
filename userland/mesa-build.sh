#!/bin/sh
# builds patched libdrm 2.4.134 and mesa 26.3.2 radeonsi llvmpipe glx egl gbm
# into /usr/pkg/mesa26 and packs it as /var/tmp/mesa26.tgz
# run as root on netbsd 11 from this dir
set -ex
D=$(cd "$(dirname "$0")" && pwd)
export PATH=$PATH:/usr/pkg/bin:/usr/pkg/sbin
export PKG_PATH=https://cdn.netbsd.org/pub/pkgsrc/packages/NetBSD/x86_64/11.0/All
P=/usr/pkg/mesa26
pkg_add -U pkgin llvm libclc meson ninja-build py313-mako py313-yaml py313-packaging pkgconf bison flex python313 || true
for p in llvm-config meson ninja python3.13; do command -v $p; done

mkdir -p /var/tmp/mb && cd /var/tmp/mb
ftp -Vo mesa.tar.xz https://archive.mesa3d.org/mesa-26.3.2.tar.xz
ftp -Vo libdrm.tar.xz https://dri.freedesktop.org/libdrm/libdrm-2.4.134.tar.xz
echo "a517285df253e605b5f5cb3ed600c2b2d44540e32ce46aa118d244bec89b103d  mesa.tar.xz" > sums
echo "ac5e74d157830eb8bee44c6a6bf3ad49774ef0dd2a72bdad74a8f20308b52a95  libdrm.tar.xz" >> sums
while read h f; do [ "$(cksum -a sha256 -q $f)" = "$h" ] || { echo "bad checksum $f"; exit 1; }; done < sums
rm -rf mesa-26.3.2 libdrm-2.4.134
xz -dc mesa.tar.xz | tar xf -
xz -dc libdrm.tar.xz | tar xf -
ln -sf python3.13 /usr/pkg/bin/python3

# netbsd own libdrm cant identify the port device drmGetDevice2 gives -EINVAL
# and then mesa egl fails so build a patched one install.sh points the
# /usr/X11R7/lib libdrm links at it so x and mesa share it
(cd libdrm-2.4.134 && python3.13 $D/libdrm-bsd.py && \
 meson setup build --prefix=$P -Damdgpu=enabled -Dradeon=disabled -Dintel=disabled \
    -Dnouveau=disabled -Dvmwgfx=disabled -Dtests=false -Dman-pages=disabled \
    -Dvalgrind=disabled -Dc_link_args=-Wl,-R$P/lib && ninja -C build install)
export PKG_CONFIG_PATH=$P/lib/pkgconfig:/usr/X11R7/lib/pkgconfig:/usr/pkg/lib/pkgconfig
cd mesa-26.3.2
# netbsd fixes elf.h has no STN_UNDEF libc alloca is a broken stub so use
# the builtin and ld.elf_so on amd64 has no TLSDESC relocs so keep the
# classic tls dialect meson would pick gnu2 and then x segfaults
sed -i '1i\
#ifndef STN_UNDEF\
#define STN_UNDEF 0\
#endif' src/amd/common/ac_rtld.c
python3.13 $D/mesa-netbsd.py
NB="-Dalloca=__builtin_alloca -mtls-dialect=gnu -I/usr/X11R7/include"
meson setup build -Dc_args="$NB" -Dcpp_args="$NB" --prefix=$P --buildtype=release \
    -Dgallium-drivers=radeonsi,llvmpipe -Dvulkan-drivers= -Dplatforms=x11 \
    -Dglx=dri -Degl=enabled -Dgbm=enabled -Dgles1=disabled -Dgles2=enabled \
    -Dllvm=enabled -Dshared-llvm=enabled -Dvideo-codecs= -Dvalgrind=disabled \
    -Dlibunwind=disabled -Dlmsensors=disabled -Dzstd=disabled \
    -Dc_link_args=-Wl,-R$P/lib -Dcpp_link_args=-Wl,-R$P/lib
ninja -C build -j$(sysctl -n hw.ncpu)
ninja -C build install
cd /
tar czf /var/tmp/mesa26.tgz usr/pkg/mesa26
ls -l /var/tmp/mesa26.tgz
