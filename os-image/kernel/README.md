# The pager's kernel: 6.12.121-MahanPi-SIPPager

Built on the test bench (cross-compiling PC) from Linux 6.12.121 with the
IoTCPlusPlus patches 0001-0010 and the two below; booted on a pager on
31 Dec 2026 (panel, network, sound, relay, RTC and the four front keys).

| file | md5 | here |
|---|---|---|
| `board-SIPPager-6.12.dts` | 04fd5c586bb9dd2cbb33360b7fcd265f | yes |
| `0011-sun8i-mixer-v3s-no-mod-rate.patch` | 5b2ae460f3cf491a83876ad70799fc1b | not yet |
| `0012-sun4i-lradc-keys-longer-first-delay.patch` | fb99def0f1ff9a4fcaf68d2f74c6ee3d | yes |
| `config-6.12-SIPPager` | d44b104faffed1698c9bd364f2c9275a | not yet |

- **0011**: the V3s mixer without `.mod_rate = 150000000` (sun8i_mixer.c).
- **0012**: the LRADC reads the key's voltage once per press; with the
  driver's 2 x 4 ms it read it before it had settled and reported the wrong
  key. 15 x 4 ms: all four keys gave their own code every time.
- **config**: DRM, DRM_FBDEV_EMULATION, DRM_SUN4I, SUN8I_MIXER, TCON_TOP and
  DRM_PANEL_SIMPLE built in (`=y`).

The screen is `/dev/fb0` (sun4i-drmdrmfb, XRGB8888, 480 x 272, stride 1920);
the backlight is `/sys/class/backlight/backlight` (0 to 10).
