# Embedded Linux: Raspberry Pi OS Lite, no desktop

openui-qt draws with Qt Quick, so a board can show a model's answer straight on its display with Qt's
`eglfs` platform: OpenGL ES through KMS, with no X11, no Wayland and no browser. This page gives the
steps for Raspberry Pi OS Lite (64-bit) and a systemd unit that starts the app at boot.

**Nothing on this page has been run on a Raspberry Pi.** CI runs it on GitHub-hosted arm64 and x86_64
virtual machines (Ubuntu 22.04 and 24.04) and in Debian 13 containers. The next section says exactly
what CI checks and what it does not.

## What has been checked, and what has not

Checked by CI, on GitHub-hosted runners:

| Check | Where |
| --- | --- |
| Build, every test, the replay smoke (`--check`: a rendered tree, no render errors, no QML warnings) and `openui-chat --check` (its UI loads, and HTTPS is available) on Linux arm64 with Qt 6.8.3 | CI, job `Linux arm64` (`ubuntu-24.04-arm`) |
| The replay smoke under `linuxfb`, drawing into the VM's framebuffer `/dev/fb0`, whose contents are read back as `linuxfb-device.png` | CI, `Linux arm64`, artifact `smoke-linux-arm64` |
| The replay smoke under `eglfs` with `eglfs_kms` on the VM's KMS device, rendered by Mesa in software (llvmpipe); the app's last frame is `eglfs.png` | CI, `Linux arm64`, artifact `smoke-linux-arm64` |
| Build, every test and the replay smoke with Debian 13's own Qt (6.8.2) on arm64, installed with the build command below as written | CI, job `Debian 13 arm64 (Debian's Qt)` |
| The arm64 AppImage, built on `ubuntu-24.04-arm`, run offscreen, under `linuxfb` and under `eglfs` | Release workflow, `Linux arm64` |
| The AppImages in a clean Debian 13 container with only the runtime packages below: every bundled library resolves, the replay smoke passes, and `openui-chat --check` finds OpenSSL for HTTPS (and fails with libssl hidden, so the check is known to work) | Release workflow, both Linux jobs |
| The kiosk unit below, as written: systemd starts `openui-chat` under `eglfs` as an unprivileged user and it is still running, never restarted, 20 seconds later | Release workflow, both Linux jobs |

Not tested anywhere:

- **Any Raspberry Pi.** No step on this page has run on Pi hardware or on a Raspberry Pi OS image.
- **The Pi's GPU.** CI's `eglfs` runs used Mesa's software renderer. On a Pi, Mesa's V3D driver does
  the work; whether openui-qt renders correctly and fast enough on it is unknown.
- **Real displays and input.** CI's virtual display has no HDMI or DSI panel, and CI disables input.
  Touch, keyboard and mouse under `eglfs` have not been tried.
- **The Pi 5's two DRM devices**, and the KMS config below that picks one.
- **Performance** on any board, and the memory a build on the device needs.
- **32-bit Raspberry Pi OS.** There is no armhf build.

## Requirements

- A Raspberry Pi that runs the 64-bit OS, such as a Pi 3, 4, 5 or Zero 2 W.
- **Raspberry Pi OS Lite (64-bit), release 13 ("Trixie")**, which is Debian 13. The arm64 AppImages
  need glibc 2.39 or newer, and the source build needs Qt 6.8; Raspberry Pi OS 12 ("Bookworm") has
  glibc 2.36 and Qt 6.4, so neither route works there.
- The KMS display driver, which is the default (`dtoverlay=vc4-kms-v3d` in
  `/boot/firmware/config.txt`).

Write the image with Raspberry Pi Imager, turn on SSH and create a user. Then, on the Pi, give that
user the display, GPU and input devices, and log in again:

```sh
sudo usermod -aG video,render,input "$USER"
```

## Run the prebuilt apps (AppImage)

Install the runtime libraries, the same list the release workflow installs in a clean Debian 13:

```sh
sudo apt update
sudo apt install -y --no-install-recommends libegl1 libgl1 libglx0 libopengl0 libx11-6 libx11-xcb1 libxcb1 libice6 libsm6 libcom-err2 libdrm2 libgbm1 libfontconfig1 libfreetype6 libgpg-error0 libwayland-client0 fonts-dejavu-core libegl-mesa0 libgl1-mesa-dri libssl3t64 ca-certificates
```

Download both apps from the [latest release](https://github.com/0xNoramiya/openui-qt/releases/latest)
and unpack them into `/opt`. Unpacking avoids FUSE, which Raspberry Pi OS Lite does not install. An
AppImage unpacks readable by your user only, so the last two lines give the apps to root and let
every user run them, which the kiosk unit below needs:

```sh
for app in replay chat; do
  curl -fLO "https://github.com/0xNoramiya/openui-qt/releases/latest/download/openui-$app-linux-arm64.AppImage"
  chmod +x "openui-$app-linux-arm64.AppImage"
  "./openui-$app-linux-arm64.AppImage" --appimage-extract >/dev/null
  sudo mv squashfs-root "/opt/openui-$app"
  sudo chown -R root:root "/opt/openui-$app"
  sudo chmod -R a+rX,go-w "/opt/openui-$app"
done
```

Watch a bundled response stream onto the display. You can start it over SSH: `eglfs` needs no
terminal of its own (CI's runs had none), and it draws on the screen, not in the terminal.

```sh
QT_QPA_PLATFORM=eglfs /opt/openui-replay/AppRun :/streams/dashboard.oui
```

The bundled streams are `:/streams/dashboard.oui`, `:/streams/forms.oui` and
`:/streams/report.oui`. Without one, the app lists them. Stop it with Ctrl+C.

Chat with a model. It needs a keyboard on the Pi, and an API key for any OpenAI-compatible endpoint
(`OPENUI_BASE_URL` and `OPENUI_MODEL` choose it; the default is Thesys):

```sh
OPENUI_API_KEY=... QT_QPA_PLATFORM=eglfs /opt/openui-chat/AppRun
```

## Build on the Pi instead (Debian's Qt)

Debian 13, which Raspberry Pi OS 13 is built on, has Qt 6.8.2, which is enough. CI runs this exact
command in a Debian 13 arm64 container, then builds and runs every test:

```sh
sudo apt install -y --no-install-recommends build-essential cmake ninja-build git ca-certificates qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-declarative-private-dev qt6-shadertools-dev libqt6opengl6 qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-shapes qml6-module-qtquick-effects qml6-module-qtquick-templates qml6-module-qtqml-workerscript qml6-module-qtquick-window qml6-module-qttest libegl-mesa0 libgl1-mesa-dri fonts-dejavu-core
```

```sh
git clone --depth 1 https://github.com/0xNoramiya/openui-qt.git
cd openui-qt
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENUI_BUILD_TESTS=OFF
cmake --build build
QT_QPA_PLATFORM=eglfs build/examples/replay/openui-replay :/streams/dashboard.oui
```

With Debian's Qt, CMake prints warnings that a QML plugin "will not be linked". They are about static
plugins; Debian's Qt is shared and loads those plugins at run time. On a board with 1 GB of memory or
less, build with `cmake --build build --parallel 1`.

## Display settings

`eglfs` takes the whole screen. These environment variables adjust it:

| Variable | Use |
| --- | --- |
| `QT_QPA_EGLFS_INTEGRATION=eglfs_kms` | Use KMS with GBM, the integration CI runs. Qt may pick it anyway; setting it makes sure. |
| `QT_QPA_EGLFS_HIDECURSOR=1` | No mouse pointer, for touch screens. |
| `QT_QPA_EGLFS_KMS_CONFIG=/etc/openui/kms.json` | Which DRM device and screen to use (below). |
| `QT_QPA_PLATFORM=linuxfb` | Instead of `eglfs`: software rendering into `/dev/fb0`, with no GPU. Slower; a fallback if `eglfs` will not start. |

**If the screen stays black, or Qt says it found no DRM device or no connected screen** (untested,
and likeliest on a Pi 5, where one DRM device drives the display and another only renders): list the
devices that have screens attached,

```sh
ls /sys/class/drm/ | grep -- '-'    # for example card1-HDMI-A-1: card1 drives HDMI-A-1
```

and point Qt at that device:

```sh
sudo install -d /etc/openui
echo '{ "device": "/dev/dri/card1" }' | sudo tee /etc/openui/kms.json
QT_QPA_EGLFS_KMS_CONFIG=/etc/openui/kms.json QT_QPA_PLATFORM=eglfs /opt/openui-replay/AppRun
```

## Start at boot (kiosk)

This unit starts `openui-chat` on the display at boot, as a user that can reach the display, the GPU
and input devices and nothing else, and restarts it if it exits. The release workflow installs this
unit exactly as written here, on GitHub's x86_64 and arm64 runners (not on a Pi), and checks that the
app is still running and has not been restarted 20 seconds after it starts.

Create the user, and a key file only root can read (systemd reads it before it switches user):

```sh
sudo useradd --system --create-home --shell /usr/sbin/nologin kiosk
sudo install -d /etc/openui
sudo install -m 600 /dev/null /etc/openui/chat.env
sudo nano /etc/openui/chat.env    # one line: OPENUI_API_KEY=...
```

Save this as `/etc/systemd/system/openui-kiosk.service`:

```ini kiosk
[Unit]
Description=openui-chat on the display (eglfs)
Wants=network-online.target
After=network-online.target systemd-user-sessions.service getty@tty1.service
Conflicts=getty@tty1.service

[Service]
User=kiosk
SupplementaryGroups=video render input
EnvironmentFile=/etc/openui/chat.env
Environment=QT_QPA_PLATFORM=eglfs
Environment=QT_QPA_EGLFS_INTEGRATION=eglfs_kms
Environment=QT_QPA_EGLFS_HIDECURSOR=1
Environment=LANG=C.UTF-8
ExecStart=/opt/openui-chat/AppRun
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
```

Then start it, and start it at every boot:

```sh
sudo systemctl daemon-reload
sudo systemctl enable --now openui-kiosk
journalctl -u openui-kiosk -f    # its output
```

`Conflicts=getty@tty1.service` stops the text login on the first console, which would otherwise
fight the app for the screen. To show a bundled response instead of the chat, change `ExecStart` to
`/opt/openui-replay/AppRun :/streams/dashboard.oui`. If you needed a KMS config above, add
`Environment=QT_QPA_EGLFS_KMS_CONFIG=/etc/openui/kms.json`.
