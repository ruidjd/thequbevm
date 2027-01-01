<p align="center">
  <img src="assets/qube.svg" alt="QubeVM" width="140"/>
</p>

<h1 align="center">QubeVM</h1>

<p align="center">Run Windows on ARM64 on Android</p>

## What it does

QubeVM boots Windows on ARM64 through UEFI on its own engine, `libvm.so`.
It supports qcow2 and VHD (fixed and dynamic) images, virtio-blk and NVMe disks, USB and a virtual display.

## Requirements

- Android 11 or later
- ARM64 device

## Build

    ./gradlew :qubevm:assembleRelease

## License

GNU General Public License v3.0, see [COPYING](COPYING).

QubeVM is forked from the [Limbo PC Emulator](https://github.com/limboemu/limbo).
The engine comes from [WindowsiOS](https://github.com/ammaarreshi/WindowsiOS).
