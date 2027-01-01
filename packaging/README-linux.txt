Patella-Plus, a client for servers of Tibia 7.40, 7.72, 8.00, 8.60 and 10.98: choose the version in the login window. It is
built on Patella-Modern, a modernized reconstruction of the Tibia 7.72 client.

This package has no game data. For each version you play you need your own copy of its files Tibia.dat, Tibia.spr and
Tibia.pic, and a server to connect to. They belong to CipSoft GmbH and are not distributed here. Each version has a
folder of its own in the data folder:
  data/772, data/800, data/860, data/1098
  data/740   the files of 7.55 (and Objects.tbl, where your server has an item list of its own)
The files of 7.72 may also lie in the data folder itself. Tibia.cfg is optional (its options are imported once).

The client also starts without them, in its own look. When you log in, it says which files it needs and where they go.

The client looks for the data folder, in this order:
  1. --data <folder> on the command line
  2. the working folder, if it has Tibia.dat or one of the folders above
  3. the folder of the program, if it has them
  4. the DataFolder key of a Patella.ini (the working folder's, then the program's)
Patella.ini, the settings file, is written next to the data files.

Servers have to use the usual Open Tibia RSA key. For one with a key of its own, put RsaModulus=<the number> into
Patella.ini.

Linux: run bin/Patella from the folder with your data files, or start it with --data <folder>; or the same with the
AppImage (the AppImage needs FUSE and bash, or run it with --appimage-extract-and-run). --xdg-config keeps Patella.ini in
$XDG_CONFIG_HOME/patella instead.

You need:
  - a C library of glibc 2.38 or newer (the program's newest needed symbol version; a distribution from 2023 or later);
  - the Vulkan loader, libvulkan.so.1, and a Vulkan 1.3 driver (a GPU's, or Mesa's lavapipe from your distribution's
    mesa-vulkan-drivers for "CPU");
  - X11 or Wayland (their client libraries, which any desktop has).

A build from this project's CI has neutral placeholder cursors: the original ones are CipSoft's.
Licences: share/doc/patella (LICENSE, NOTICE, licenses).
