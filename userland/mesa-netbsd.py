#!/usr/bin/env python3
# patches for mesa 26.3.2 on netbsd with the amdgpu port run it in the source dir
import sys

def patch(path, old, new):
    s = open(path).read()
    if new in s:
        return
    if s.count(old) != 1:
        sys.exit(f"{path}: patch context not found")
    open(path, 'w').write(s.replace(old, new))

# x is setuid so MESA_LOADER_DRIVER_OVERRIDE gets ignored there if libdrm cant
# give the pci id the kernel name amdgpu still has to pick radeonsi
patch('src/loader/loader.c',
'''   driver = loader_get_pci_driver(fd);
   if (!driver)
      driver = loader_get_kernel_driver_name(fd);

   return driver;''',
'''   driver = loader_get_pci_driver(fd);
   if (!driver)
      driver = loader_get_kernel_driver_name(fd);
   if (driver && strcmp(driver, "amdgpu") == 0) {
      free(driver);
      driver = strdup("radeonsi");
   }

   return driver;''')

# the pci bus address is only info for radeonsi dont fail screen
# creation when the netbsd libdrm cant report it
patch('src/amd/common/ac_linux_drm.c',
'''      int r = drmGetDevice2(dev->fd, 0, &devinfo);
      if (r) {
         fprintf(stderr, "amdgpu: drmGetDevice2 failed.\\n");
         return -1;
      }
      info->pci.domain = devinfo->businfo.pci->domain;
      info->pci.bus = devinfo->businfo.pci->bus;
      info->pci.dev = devinfo->businfo.pci->dev;
      info->pci.func = devinfo->businfo.pci->func;

      drmFreeDevice(&devinfo);''',
'''      int r = drmGetDevice2(dev->fd, 0, &devinfo);
      if (r) {
         fprintf(stderr, "amdgpu: drmGetDevice2 failed (%d), PCI address unknown.\\n", r);
         info->pci.domain = info->pci.bus = info->pci.dev = info->pci.func = 0;
      } else {
         info->pci.domain = devinfo->businfo.pci->domain;
         info->pci.bus = devinfo->businfo.pci->bus;
         info->pci.dev = devinfo->businfo.pci->dev;
         info->pci.func = devinfo->businfo.pci->func;

         drmFreeDevice(&devinfo);
      }''')
print("mesa-netbsd patches applied")
