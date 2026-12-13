# Cascadia integration

Vela builds on [Project Cascadia](https://github.com/rzxvx/Project-Cascadia). The GPLv2 license is included. This is a downstream selection from 48 open proposals reviewed on 12 December 2026. Every row links to the proposal and the specific source snapshot. Thanks to the authors for their work.

## Desktop package

The installation overlays helpers in `/usr/local/bin` so they take precedence in the desktop. The system bus helper covers the updated Bluetooth path. Changing upstream's early boot order requires rebuilding the image. The NTP lease hooks use `/etc/udhcpc/post-bound` and `post-renew`. The shutdown action requires confirmation in Settings. The keyboard adopts an existing process. From #95 Vela uses the C rotation helper with an added screen-lock check. Vela keeps its own Home, keyboard and lock handlers. #114 supplies a development test only.

| Proposal | Author | Source snapshot |
|---|---|---|
| [#116 a5 wifi: start DHCP even when the network takes over 20 seconds to appear](https://github.com/rzxvx/Project-Cascadia/pull/116) | Kukeromo | [5e693469d903](https://github.com/rzxvx/Project-Cascadia/commit/5e693469d9033585344ea3eafc0b427aa65d3193) |
| [#120 a5 desktop: change or forget saved Wi-Fi networks from the touch menu](https://github.com/rzxvx/Project-Cascadia/pull/120) | Kukeromo | [5afcf927de29](https://github.com/rzxvx/Project-Cascadia/commit/5afcf927de29256b4f861bdafc33eb749ed8e30c) |
| [#124 a5 bluetooth: refuse ambiguous names and verify device state](https://github.com/rzxvx/Project-Cascadia/pull/124) | Kukeromo | [8fedfefa1c52](https://github.com/rzxvx/Project-Cascadia/commit/8fedfefa1c52a50db2f151f19ea3cbd18efcda85) |
| [#121 a5 desktop: display Bluetooth pairing codes and confirmations on P105](https://github.com/rzxvx/Project-Cascadia/pull/121) | Kukeromo | [757db1ae4993](https://github.com/rzxvx/Project-Cascadia/commit/757db1ae499362bb23c6a37dec65c244de2c5ee2) |
| [#126 a5: coordinate system D-Bus startup across Bluetooth, labwc and XFCE](https://github.com/rzxvx/Project-Cascadia/pull/126) | Kukeromo | [e83aa45fcbe3](https://github.com/rzxvx/Project-Cascadia/commit/e83aa45fcbe3322a39e955716a6adf833049f8fd) |
| [#101 a5 desktop: prevent duplicate keyboards on rapid taps](https://github.com/rzxvx/Project-Cascadia/pull/101) | Kukeromo | [a5271763a38e](https://github.com/rzxvx/Project-Cascadia/commit/a5271763a38e9157398af8e73ced2b913d6eeaf9) |
| [#98 a5: add a read-only charging report for the iPad mini](https://github.com/rzxvx/Project-Cascadia/pull/98) | Kukeromo | [f937bab400ab](https://github.com/rzxvx/Project-Cascadia/commit/f937bab400ab02b56555ac143aaec09012fd1d73) |
| [#97 a5 desktop: add a confirmed Shut Down action to the touch menu](https://github.com/rzxvx/Project-Cascadia/pull/97) | Kukeromo | [614ea1bfc7be](https://github.com/rzxvx/Project-Cascadia/commit/614ea1bfc7befd60ca186d591e401e66086aeb03) |
| [#95 a5 desktop: C autorotate, Home uinput, bottom swipe-up OSK, and Wayland auto-OSK](https://github.com/rzxvx/Project-Cascadia/pull/95) | tyz30007 | [00f14819ccfd](https://github.com/rzxvx/Project-Cascadia/commit/00f14819ccfd56f0ddb59f9722ebb1d4da99077b) |
| [#125 a5: sync the clock when Wi-Fi joins after the boot window](https://github.com/rzxvx/Project-Cascadia/pull/125) | Kukeromo | [37a34cf3137e](https://github.com/rzxvx/Project-Cascadia/commit/37a34cf3137ec913aef2594e7ea2e26157a24228) |
| [#114 a5 desktop: test keyboard rotation and dismissal on a headless display](https://github.com/rzxvx/Project-Cascadia/pull/114) | Kukeromo | [d3b54d72f258](https://github.com/rzxvx/Project-Cascadia/commit/d3b54d72f25855546b3aa05f21d71433d70a239c) |

## Optional build overlay

Run the following with a full upstream Git checkout containing commit `c277add24f9b5e5606a116595e59d653fa18f8a0`. Use a new output directory outside any other checkout. The command exports that commit and applies the series without altering the original checkout.

```sh
kernel/apply.sh /path/to/Project-Cascadia /tmp/vela-p105-source
```

The eight patches apply together to this export. The Vela configuration also enables [Landlock](https://docs.kernel.org/6.12/userspace-api/landlock.html) and seccomp, plus user, PID, network, UTS and IPC namespaces for bubblewrap. The upstream P105 configuration disabled namespaces. The current Codex workspace sandbox needs them. The separate app tool uses the unprivileged Vela runner even when the shell sandbox is unavailable. The desktop installer does not change a running kernel. Test it with mini-check. After configuring a new kernel, run kernel/check.sh against its .config to verify that the required options and Landlock LSM survived olddefconfig. The upstream build picks up both 0008 patch files by glob. These are build inputs. The desktop installer leaves the boot image, storage drivers, kernel and Mesa untouched. Rebuild the affected kernel, Mesa and initramfs components together following the exported tree's A5 instructions. Confirm the microphone and mixer configuration on real hardware before relying on voice. The ARM kernel and device tree [compiled successfully](kernel/BUILD.md). The [optional live capture module](kernel/p105-live/) passed a physical P105 audio test with the existing kernel. The complete replacement boot image remains untested.

| Proposal | Author | Source snapshot |
|---|---|---|
| [#100 a5: support the iPad mini 1 built-in microphone](https://github.com/rzxvx/Project-Cascadia/pull/100) | Kukeromo | [93ecad40937d](https://github.com/rzxvx/Project-Cascadia/commit/93ecad40937d71f49b5e8a3ff51b18953285fe06) |
| [#115 a5 p105: expose the iPad mini ambient light sensor through IIO](https://github.com/rzxvx/Project-Cascadia/pull/115) | Kukeromo | [d7f45ff75db2](https://github.com/rzxvx/Project-Cascadia/commit/d7f45ff75db2ae0a29574fed78447c2365c2e308) |
| [#92 a5 dts: enable L2C-310 hardware prefetch on P105 (matching K93)](https://github.com/rzxvx/Project-Cascadia/pull/92) | tyz30007 | [4b8f7da53f5e](https://github.com/rzxvx/Project-Cascadia/commit/4b8f7da53f5eb20e5e5430682b5134a7c01551a0) |
| [#93 a5: add LZ4 zram swap, CONFIG_PREEMPT + HZ=250, and gate NFS-only stage2 hooks](https://github.com/rzxvx/Project-Cascadia/pull/93) | tyz30007 | [f8e568ac90f9](https://github.com/rzxvx/Project-Cascadia/commit/f8e568ac90f970537c63aad9eaf1c4993264804e) |
| [#106 a5 sgx: fix apple_sgx_job use-after-free and arm/fence ordering in sgx_job_push](https://github.com/rzxvx/Project-Cascadia/pull/106) | tyz30007 | [8e9739d3b40f](https://github.com/rzxvx/Project-Cascadia/commit/8e9739d3b40fd9d5dfa13a979f384db4b98790fc) |
| [#131 a5 mesa: reclaim idle SGX buffers on GEM_CREATE memory pressure](https://github.com/rzxvx/Project-Cascadia/pull/131) | Kukeromo | [9788b25d5d55](https://github.com/rzxvx/Project-Cascadia/commit/9788b25d5d55e93e407f440789261c6ed7f40349) |
| [#74 a5 dwc2: three USB gadget fixes (network stops after one byte on ttyACM, a burst, or a host suspend)](https://github.com/rzxvx/Project-Cascadia/pull/74) | tyz30007 | [8e340ad04266](https://github.com/rzxvx/Project-Cascadia/commit/8e340ad042667c40004674febd5dc9cbee7e010a) |
| [#119 a5 host: verify the USB network interface and profile on Linux reconnect](https://github.com/rzxvx/Project-Cascadia/pull/119) | Kukeromo | [6a2c48ddc7ca](https://github.com/rzxvx/Project-Cascadia/commit/6a2c48ddc7ca289cf7a086b0453a21a15d139af0) |

## Scope of testing

The integration tree passed 88 tests across Wi-Fi, Bluetooth, pairing, charge reporting, shutdown, system bus, time sync, SGX reclaim and host link. The zram setup test covered ten failure cases. The keyboard takeover and rapid-toggle test ran in an isolated ARM desktop. Mocked radio and power tests validate control flow. Physical radios, button timing, charging, memory pressure and USB suspend still need an iPad.

Storage layout, NAND admission, voltage scaling, experimental suspend, video drivers, firmware provisioning and other board ports stay outside this desktop release. No changes were sent to upstream PRs.

The Vela sources also include an independently patched [OpenAI Codex CLI 0.177.4](https://github.com/openai/codex/releases/tag/rust-v0.177.4). See [the port](devices/a5/tools/desktop/mini/port/) for changes, build scripts and the offline test. The binary bundle carries its license and notices. Inter is distributed under its [SIL Open Font License](assets/OFL.txt).
