<div align="center">

<img src="docs/images/icon.png" width="104" alt="KVM Assistant icon" />

# KVM Assistant

A KVM virtual machine manager for deepin / UOS 25

**English** · [简体中文](README.md)

[![Latest release](https://img.shields.io/github/v/release/GBooter/kvm-assistant?display_name=tag)](https://github.com/GBooter/kvm-assistant/releases/latest)
[![License](https://img.shields.io/github/license/GBooter/kvm-assistant)](LICENSE)
![Platform](https://img.shields.io/badge/platform-deepin%20%7C%20UOS%2025-0088cc)
![Language](https://img.shields.io/badge/language-English%20%7C%20中文-brightgreen)

</div>

> This is a community open-source project and is **not an official deepin application**.

**KVM Assistant** is a KVM virtual machine manager built for deepin / UOS 25 with **Qt 6 / DTK 6 QML** and **libvirt**. It offers a VMware Workstation–style master/detail layout and tabbed console with built-in SPICE display, covering environment checks, VM creation and installation, day-to-day power operations, snapshots, networking, storage and ISO management in one place.

## Screenshots

| Built-in SPICE console | External virt-viewer window |
| :---: | :---: |
| ![Main window with built-in SPICE console](docs/images/console.png) | ![External virt-viewer window](docs/images/external-viewer.png) |
| Render the VM display directly in a main-window tab, with fit-to-window, fullscreen, screenshot, send-key and change-ISO actions | Optionally display the VM in an external virt-viewer window; closing it returns to the built-in console automatically |

| Environment Manager | Network Editor |
| :---: | :---: |
| ![Environment Manager](docs/images/environment.png) | ![Network Editor](docs/images/network-editor.png) |
| All nine environment checks at a glance, with one-click install or repair for missing items | Customize NAT / host-only subnets and manage private networks for VM-to-VM communication |

## Features

### Environment Manager

- **Nine checks**: CPU virtualization, KVM kernel module, `/dev/kvm`, required packages, libvirtd service, user group permissions, `default` network, `default` storage pool and Windows 11 readiness (OVMF / vTPM).
- **One-click actions**: install missing items, repair or uninstall environment components, with progress and logs; privileged steps are authorized through a polkit prompt.

### Virtual Machine Management

- **6-step creation wizard**: configuration type → installation media → guest OS → name and location → hardware → summary. Supports Typical / Custom modes, automatic guest OS detection and Windows 11 UEFI / TPM hints.
- **Full power and lifecycle control**: start, shut down, reboot, pause, resume, force off and boot into firmware. Destructive actions are grouped separately and require confirmation.
- **Snapshots and maintenance**: take, revert to, clone and delete snapshots; clone VMs, export backups, rename, add notes, view logs and delete.
- **VM library**: folders, search, sorting, favorites and drag-and-drop organization; the library panel width is resizable.

### Built-in SPICE Console

- Tabbed embedded SPICE display with fit-to-window, fullscreen, screenshots, common key combinations (e.g. Ctrl+Alt+Del), change ISO and external display switching.
- Closing a tab or switching to Home only disconnects the display; it **never changes the VM power state**.
- Optionally use an external `virt-viewer` window; closing it automatically returns to the built-in console.

### Network Editor

- Accessible from **Edit › Network Editor…** or **VM Settings › Network Adapter › Manage Networks…**.
- Edit the subnet of the **NAT (default)** and **host-only (hostonly0)** networks. Suggested defaults are `192.168.1.0/24` and `192.168.10.0/24` respectively.
- Before saving, the subnet is checked against host interfaces and other virtual networks; conflicting configurations are reported and blocked, and a non-conflicting candidate is suggested automatically when the default conflicts.
- Create or delete **private networks** (`forward mode='none'`): VMs attached to the same private network can talk to each other but cannot reach external networks.
- When changing a subnet, NICs of running VMs using that network are hot-detached and re-attached automatically, with rollback if any step fails.

### ISO Library and Storage Pools

- **ISO library**: scan directories, import / download images, favorites, search, compute SHA-256, clean unused entries and attach an ISO to a VM optical drive in one click.
- Local ISOs are stored as path references only; **user files are never moved or copied**. When QEMU cannot read a selected local ISO, the app asks first and then grants minimal read access via POSIX ACL.
- **Storage pools**: create, inspect and delete storage pools, and view capacity and volumes.

### Appearance and Language

- Light / dark themes that follow the system or can be chosen manually, with all colors managed centrally in `Tokens.qml`.
- Switch between Simplified Chinese and English at runtime; the choice is persisted.

## Installation

### Requirements

- deepin / UOS 25 (amd64)
- DTK 6.7+, Qt 6.8+, libvirt / QEMU-KVM runtime

### Install from Release

Download the latest `.deb` package from [Releases](https://github.com/GBooter/kvm-assistant/releases/latest) (e.g. `kvm-assistant_2.0.21-1_amd64.deb`), then run:

```bash
sudo apt install ./kvm-assistant_2.0.21-1_amd64.deb
```

`apt` resolves dependencies automatically, including `libdtk6declarative`, `libspice-client-glib-2.0-8`, `qml6-module-qtquick-shapes`, `libvirt0`, `aria2`, `acl` and other system packages.

### Build from Source

Install build dependencies (deepin / UOS 25; see `debian/control`):

```bash
sudo apt install build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-declarative-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
  libdtk6core-dev libdtk6gui-dev libdtk6declarative-dev \
  libvirt-dev libosinfo-1.0-dev libspice-client-glib-2.0-dev \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts \
  qml6-module-qtquick-window qml6-module-qtquick-shapes qml6-module-qtquick-dialogs \
  qml6-module-qt-labs-folderlistmodel qml6-module-qtquick-controls2-styles-chameleon
```

Configure, build and run:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DKVM_REQUIRE_SPICE=ON
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
./build/src/kvm-assistant
```

> Note: the built-in SPICE console requires the `spice-client-glib-2.0` development package. If it is missing, set `-DKVM_REQUIRE_SPICE=OFF` to build in fallback mode using an external viewer. Official Release packages include the built-in SPICE console.

## Usage

On first launch, open the **Environment Manager** to run the nine checks. Once everything is ready, create a VM via **File › New Virtual Machine…** or the toolbar button.

Common shortcuts:

| Shortcut | Action |
| --- | --- |
| `Ctrl+N` | New virtual machine |
| `Ctrl+O` | Import virtual machine |
| `Ctrl+G` | Open settings for the current VM |
| `Ctrl+Alt+Enter` | Enter / exit fullscreen console (`Esc` also exits fullscreen) |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Next / previous tab |
| `Ctrl+W` | Close current tab |
| `F5` | Refresh |
| `Ctrl+Q` | Quit |

Inside a VM console, press `Ctrl+Alt` to release the mouse and keyboard back to the host.

## Project Layout

| Path | Description |
| --- | --- |
| `src/base/` | libvirt data layer and dedicated worker thread (read/write, events, network logic) |
| `src/view/` | Controllers (shell state, power, config, snapshots, storage, ISO, console, network, etc.) |
| `src/qml/` | Qt 6 / DTK 6 QML UI (main window, dialogs, settings pages, wizard, tool pages) |
| `src/console/` | Pure SPICE console logic and GLib event bridge |
| `src/helper/` | polkit privileged helper `setup-helper` |
| `tests/` | CTest unit tests plus QML matrix / theme probe tests |
| `resources/` | Icons, desktop entry, polkit policy, DConfig metadata, man page |
| `debian/` | Debian packaging and changelog |
| `store/` | Historical release notes |
| `evidence/` | UI screenshots and verification evidence |

## License

Licensed under [GPL-3.0-or-later](LICENSE). This community project is not affiliated with deepin officially.
