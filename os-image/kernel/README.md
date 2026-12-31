# The pager's kernel: 6.12.121-MahanPi (SIP Pager build)

Built on the test bench (cross-compiling PC) from Linux 6.12.121 with the
IoTCPlusPlus patches 0001-0010 and the two below; booted on a pager on
31 Dec 2026 (panel, network, sound, relay, RTC and the four front keys).

| file | md5 | here |
|---|---|---|
| `board-SIPPager-6.12.dts` | 04fd5c586bb9dd2cbb33360b7fcd265f | yes |
| `0011-sun8i-mixer-v3s-no-mod-rate.patch` | 5b2ae460f3cf491a83876ad70799fc1b | yes |
| `0012-sun4i-lradc-keys-longer-first-delay.patch` | fb99def0f1ff9a4fcaf68d2f74c6ee3d | yes |
| `config-6.12-SIPPager` | d44b104faffed1698c9bd364f2c9275a | made by the steps below |

- **0011**: the V3s mixer without `.mod_rate = 150000000` (sun8i_mixer.c).
- **0012**: the LRADC reads the key's voltage once per press; with the
  driver's 2 x 4 ms it read it before it had settled and reported the wrong
  key. 15 x 4 ms: all four keys gave their own code every time.
- **config**: IoTCPlusPlus `os-image/config-6.12` (commit 5157641, md5
  a2a6371a44f5e99c74dd8a57a4e63e1e) with the display built in (`=y`); every
  option that changes is switched on, none is switched off.

## Building it

In a Linux 6.12.121 tree with patches 0001-0010 (IoTCPlusPlus) and 0011, 0012:

    cp config-6.12 .config
    ./scripts/config -e DRM -e DRM_FBDEV_EMULATION --set-val DRM_FBDEV_OVERALLOC 100 -e DRM_SUN4I -d DRM_SUN4I_HDMI -d DRM_SUN4I_BACKEND -d DRM_SUN6I_DSI -d DRM_SUN8I_DW_HDMI -e DRM_SUN8I_MIXER -e DRM_SUN8I_TCON_TOP -e DRM_PANEL_SIMPLE
    make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- LOCALVERSION= olddefconfig
    md5sum .config      # d44b104faffed1698c9bd364f2c9275a with gcc 13.3.0-6ubuntu2~24.04.2
    make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- LOCALVERSION= -j4 zImage modules

The md5 of `.config` matches only with that gcc, whose version is written
into the file. The dtb is built from `board-SIPPager-6.12.dts` (it needs the
tree's `sun8i-v3s.dtsi`); the modules' folder is `6.12.121-MahanPi`.

The screen is `/dev/fb0` (sun4i-drmdrmfb, XRGB8888, 480 x 272, stride 1920);
the backlight is `/sys/class/backlight/backlight` (0 to 10).
