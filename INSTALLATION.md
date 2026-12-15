# Installation and Updating
## Update Rockbox
1. Download the latest `rockbox.apk` here: https://github.com/rockbox-y1/rockbox/releases
2. Connect your Y1 and run:
```
adb install rockbox.apk
```

**Note:** If this is the first time you install Rockbox on your Y, or if just want to have a fresh install follow the steps for `Full Installation` below.

## Full Installation
### 1. Flash ATA ROM

Two options for this are available. MTKClient works better for *nix.

#### (a) MTKClient

1. Install MTKClient: https://github.com/bkerler/mtkclient
2. Download an ATA firmware for the Y1 (rom.zip, when in doubt, ask the Innioasis support for one)
3. Unpack the archive:
```
mkdir rom && cd rom
unzip ../rom.zip
```
4. Turn of the device, disconnect from the PC
5. Start the flashing process:
```
cd rom
python ../mtk.py w logo,uboot,bootimg,recovery,android,usrdata logo.bin,lk.bin,boot.img,recovery.img,system.img,userdata.img
```
6. Connect the device via USB
7. Unplug the device when the process has finished
8. Power on the device

#### (b) SPFlash Tool

1. Download an ATA firmware for the Y1 (rom.zip, when in doubt, ask the Innioasis support for one)
2. Unpack the archive
3. Install SP Flash Tool v5.1904: https://spflashtool.com/download/
4. Start SP Flash Tool
5. Follow the [official firmware flashing instructions](https://support.timmkoo.com/download/flashing_tutorial/Flashing_tutorial-Y1_EN%20v2.0.7-20241021.pdf) but use the MT6572_Android_scatter.txt from the rom.zip file

### 2. Initial Setup and Rockbox Installation

1. **(optional)** Root the device (see https://xdaforums.com/t/root-framaroot-a-one-click-apk-to-root-some-devices.2130276/):
```
wget https://supersuroot.org/downloads/supersu-2-82.apk
adb install supersu-2-82.apk
adb install Framaroot-1.9.3.apk
adb shell monkey -p com.alephzain.framaroot -c android.intent.category.LAUNCHER 1
# wait for it to start
adb shell input keyevent DPAD_DOWN
adb shell input keyevent DPAD_CENTER
# wait for the success message
adb shell monkey -p eu.chainfire.supersu -c android.intent.category.LAUNCHER 1
# follow instructions, once done
adb reboot
```
2. Update keymap file to be able to navigate systems menus
```
adb remount
adb push android/scripts/Rockbox.kl /system/usr/keylayout/Generic.kl Generic.kl
adb shell chmod 644 /system/usr/keylayout/Generic.kl
adb reboot
```
3. Uninstall any apps you do not want
```
# list packages
adb shell pm list packages
# uninstall package
adb uninstall <package>
# or if that fails
adb shell pm disable-user <package>
```
4. Download the latest `rockbox.apk` here: https://github.com/rockbox-y1/rockbox/releases
5. Connect your Y1 and run:
```
adb install rockbox.apk
```
6. Launch Rockbox via your Launcher or:
```
adb shell monkey -p org.rockbox -c android.intent.category.LAUNCHER 1
```
