# Cascadia storage picker for iOS 9

An optional interface for the existing iOS Cascadia application. It targets only the Wi-Fi iPad mini 1 (P105, iPad2,5), the matching 32 GB layout and the existing 13G36 boot installation. The Linux Vela installer leaves the iOS app and partition map alone.

Open **Cascadia → Storage**. The slider and the size buttons choose a larger Linux allocation in steps of 256 MiB. The projection reserves at least 1 GiB free on iOS and at least 2 GiB for the Data volume. The iOS filesystem may require more space to relocate files. **Review iOS storage** opens system settings, where the owner can decide which apps and documents to keep. Use **Refresh available space** after any change.

**Review change → Save target** rechecks the device, helper response, manifest and available space. It writes a small request in the app user’s preferences directory. **Clear saved target** deletes the request. A request is a size selection, separate from authorizing and performing a destructive operation. Changing the slider, sending a URL or opening this app never writes a partition table. The original hold-to-boot flow is retained.

## Build the two frontend files

Use a trusted copy of the [Cascadia source](https://github.com/rzxvx/Project-Cascadia) with the matching devices/a5/app sources. The development build used commit 8d784a143df42ff345a27f391be0a2dda2952aa9 of the 32 GB branch, an ARMv7 clang/cctools installation and an independently obtained iPhoneOS10.3 SDK with a 9.3 deployment target.

```sh
export IPAD_TOOLCHAIN=/path/to/armv7-toolchain
bash ios-storage/build.sh /path/to/Project-Cascadia/devices/a5/app /path/to/output
node ios-storage/test-ui.cjs /path/to/output
```

The UI test uses Playwright Core, Chromium and synthetic storage reports. It verifies the picker, warning, consent controls and return to the original launcher in both orientations. The native limits test builds with a standard C11 compiler. The build never modifies the original app, system helper or boot payload. Keep a verified copy of the installed frontend before updating it.

## USB handoff and safety

The read-only host planner consumes the request as untrusted input. Its private input directory must contain `org.cascadia.storage-request.json`, a fresh `hfs.txt` from the iOS Data volume, and `primary.bin` and `secondary.bin`, the two current 4096-byte LwVM headers. Use the corresponding kernelcache from the same iPad, with Cascadia’s Python validator and Unicorn available. Keep these files off public repositories.

```sh
export CASCADIA_KC=/path/to/kernelcache.13G36.macho
python3 ios-storage/prepare-growth.py /private/input --cascadia /path/to/Project-Cascadia --output /private/review
```

The planner checks the two header copies, device and HFS geometry, free space, identities and retained chunk addresses. It validates the proposed header with iOS’s own validator. A request with duplicate fields, a changed starting capacity or a stale Data size is refused. Only chunks released by Data can extend Linux. The output is private and has no write command. It does not establish that the media, backup, boot path or filesystems are healthy.

## Independent host check

Use the same verified 32 GB Cascadia checkout to compile the read-only checker on the host. Keep the executable and reports in a private directory.

```sh
drv=/path/to/Project-Cascadia/devices/a5/patches/files/drivers/mtd/nand/apple
cc -std=gnu11 -O2 -I"$drv" ios-storage/audit-map.c "$drv/sftl_lwvm.c" -o /private/audit-map
/private/audit-map /private/review/from.bin /private/review/proposed.bin
python3 ios-storage/check-plans.py /private/input --cascadia /path/to/Project-Cascadia --audit-map /private/audit-map
```

The checker uses Linux’s actual address translator to compare each 4 KiB block. It checks for duplicate addresses, moved blocks, and writes that would extend outside the released 32 MiB chunks. The last Data chunk can be only partly occupied. The checker accounts for its unused suffix and the corresponding unused space in the new final Data chunk.

The test uses temporary copies. It checks the exact free-space cutoff, mismatched header copies, invalid selections, and a second increase starting from a simulated intermediate layout. **Always make a new plan from the current iPad.** Two plans that end at the same capacity can assign different physical chunks when their starting layouts differ.

A real operation is a separate maintenance workflow. It needs verified recovery copies, filesystem checks, an iOS-side Data shrink, a clean iOS restart and recheck, a verified two-copy map update in a suitable maintenance boot, and an offline Linux filesystem grow. It must preserve every retained mapping. Never use a fresh installation or volume fill as an in-place upgrade. Decreasing the size of Linux needs a separate, currently unsupported workflow.
