# Cracktivat0r
A utility for deleting setup.app from all types of iDevices (32bit or 64bit) running iOS 7.0 to iOS 10.2.1 to bypass the iCloud activation lock screen.

Works on **macOS** and **Windows** — the Windows binaries it needs are bundled in [`bin/`](bin), so nothing has to be installed first.

**Requirements :**
- **macOS** — Xcode command line tools (`xcode-select --install`), [Homebrew](https://brew.sh/) with `libimobiledevice` and `sshpass`, and **Legacy iOS Kit** by _LukeZGD_.
- **Windows** — [Git for Windows](https://gitforwindows.org/) (provides Git Bash and OpenSSH) and the **Apple Mobile Device Support** driver that ships with [iTunes](https://www.apple.com/itunes/) or the Microsoft Store **Apple Devices** app, so Windows can see the iDevice over USB.

_**[Notice : This tool has only been tested on iPhone 6 and 5S running (iOS 8.0) and (iOS 7.1.2). And platform macOS Big Sur, Intel macbook pro (mid-2014). Modern macs are not yet tested]**_

**Links :** 1) Homebrew Missing Package Manager; https://brew.sh/ 2) Legacy iOS Kit; https://github.com/LukeZGD/Legacy-iOS-Kit. 3) Git for Windows; https://gitforwindows.org/

## Usage

**macOS** — open a terminal window and drag and drop the `cracktivat0r.sh` script onto it.

**Windows** — right-click the folder you cloned/downloaded the repo into and choose **Git Bash Here**, boot an SSH Ramdisk on the iDevice with Legacy iOS Kit, then run:

```sh
./cracktivat0r.sh
```

If Windows does not see the device, check that **Apple Mobile Device Service** is running (`services.msc`) and that the USB cable is a data cable, not a charge-only one.

The script looks for `iproxy` and `sshpass` on your `PATH` first and falls back to the copies in `bin/`, so an existing Homebrew or MSYS2 install keeps working.

There you go, the script will then automatically delete the setup.app from the root filesystem of your iDevice and auto reboot to the home screen.

_**ENJOY YOUR NEWLY UNLOCKED iDEVICE!**_
