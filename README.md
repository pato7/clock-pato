# clock-pato

**Language:** **English** | [Slovenčina](README.sk.md)

Ultra-lightweight native Win32 taskbar clock overlay (an ElevenClock alternative) written in pure C for Windows 11 (**ARM64** and **x64**), cross-compiled from WSL using `llvm-mingw`.

## Download & Run (No Build Needed)

Prebuilt portable binaries are available under [Releases](https://github.com/pato7/clock-pato/releases):
- **Windows 11 ARM64** (e.g. Snapdragon X): `clock-pato-arm64.exe`
- **Windows 11 x64** (Intel / AMD): `clock-pato-x64.exe`

Just download the matching `.exe` into any folder and run it — no installer or build required. On first launch, `clock-pato.ini` is automatically created next to the executable. Launching the `.exe` again while already running opens the **Settings** dialog.

> **Note (Autostart & Windows Defender):**
> - Enabling **Start with Windows** in Settings creates a standard `clock-pato.lnk` shortcut in `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup` (`shell:startup`) — the app never writes to the `HKCU\...\Run` registry key.
> - Because the binary is not code-signed, Windows Defender / SmartScreen may show a warning on first run; if you build locally, consider adding your target folder (e.g. `%USERPROFILE%\Programs\clock-pato`) to **Windows Security** exclusions.

## Features

- **Custom 2-line clock & date format** (defaults to `%#H:%M:%S` and `%a %#d. %#m. %Y`, e.g. `9:49:29` / `Sun 27. 12. 2026`, localized via Windows `GetLocaleInfoEx`).
- **Dynamic Windows 11 alignment:** automatically detects the native taskbar clock via `IUIAutomation` (`primary_right_offset=-1`, `secondary_right_offset=-1`), adapting to the notification bell, Show Desktop strip, and secondary monitors.
- **Configurable multi-monitor placement:** `all`, `primary`, or `secondary`, with Per-Monitor DPI V2 scaling.
- **Native Windows 11 look:** median-filtered taskbar background color sampling (Light & Dark mode sync), GDI ClearType (`Segoe UI` 9 pt / 12 px), hover pill highlight, reliable Z-order right above `Shell_TrayWnd`, auto-hide for fullscreen apps, and automatic recovery after `explorer.exe` restart.
- **Dedicated system metrics widget (RAM, power W, temperature, fan RPM):**
  - On the primary taskbar (`show_metrics=1`), renders as a separate widget left of `TrayNotifyWnd` (or anchored to the left edge via `metrics_position=left`) with automatic collision avoidance for other taskbar widgets (e.g. TrafficMonitor / NetSpeed).
  - **RAM** natively via `GlobalMemoryStatusEx`.
  - **Power (W)** via **HWiNFO Gadget Registry** (`HKCU\Software\HWiNFO64\VSB`, no 12-hour limit in HWiNFO Free), falling back to **HWiNFO Shared Memory** (`Global\HWiNFO_SENS_SM2`) and native `SystemBatteryState`.
  - **CPU/SoC temperature** and **fan RPM:** via HWiNFO Gadget, with native fallbacks using Windows Thermal Zones (`pdh.dll`) and ASUS ACPI (`\\.\ATKACPI` DSTS `0x00110013`) without administrator privileges.
  - All available metrics and active HWiNFO Gadget sensors are always shown in the hover tooltip.
- **Modern Windows 11 Settings UI:** ComCtl32 v6 manifest (`clock_pato.manifest`), Light/Dark theme sync, card layout with live clock & telemetry preview, and DPI-aware dynamic window sizing.
- **Automatic updates (portable self-update):** checks GitHub Releases in the background after startup and shows a tray notification when a newer version is available; **Right-click → Check for updates...** downloads the matching architecture (`ARM64` / `x64`), verifies the PE header, safely swaps the running portable `.exe`, and restarts automatically.
- **Controls:** left-click opens Windows Calendar (`Win+N`, configurable), middle-click copies time & date, right-click opens the context menu.

## Configuration (`clock-pato.ini`)

`clock-pato.ini` lives right next to the `.exe` (see [`clock-pato.example.ini`](clock-pato.example.ini)). All common options can also be edited in **Right-click → Settings...** (or by launching the `.exe` a second time).

### `[General]` keys

| Key | Default | Description |
| :--- | :--- | :--- |
| `line1` | `%#H:%M:%S` | First clock line format |
| `line2` | `%a %#d. %#m. %Y` | Second clock line format (empty = single-line clock) |
| `monitors` | `all` | Target monitors: `all`, `primary`, `secondary` |
| `font_name` | `Segoe UI` | Taskbar font family |
| `font_size` | `12` | Logical font size in px at 96 DPI (`12` = 9 pt, range `8`–`28`) |
| `font_weight` | `400` | Font weight (`400` = Normal, `600` = SemiBold, `700` = Bold) |
| `primary_right_offset` | `-1` | Primary taskbar right offset (`-1` = auto via UIA, `>=0` = manual px) |
| `secondary_right_offset` | `-1` | Secondary taskbar right offset (`-1` = auto, `>=0` = manual px) |
| `offset_x` / `offset_y` | `0` / `0` | Fine position nudge in logical px |
| `padding_x` | `4` | Horizontal inner padding (px) |
| `min_width` | `76` | Minimum clock box width (px) |
| `left_click` | `calendar` | Left-click action: `calendar` (`Win+N`), `copy`, `none` |
| `tray_icon` | `1` | Show system tray icon (`1` / `0`) |
| `hide_fullscreen` | `1` | Auto-hide when a fullscreen app is active on that monitor (`1` / `0`) |
| `show_metrics` | `0` | Show RAM/power metrics widget on taskbar (`1` / `0`; tooltip is always active) |
| `metrics_position` | `right` | Primary taskbar metrics placement: `right` (left of tray) or `left` (left edge) |
| `metrics_line1` | `{ram_used}/{ram_total}G` | First line of the metrics widget |
| `metrics_line2` | `{power}` | Second line of the metrics widget |
| `hwinfo_sensor` | *(empty)* | Preferred HWiNFO power sensor label (e.g. `System`; empty = auto-select) |
| `temp_sensor` | *(empty)* | Optional temperature sensor/zone filter (e.g. `tz99`, `tz0`, or HWiNFO label; empty = auto CPU zone) |
| `auto_color_metrics` | `0` | Automatically colorize temperature, power, RAM, and fan RPM by thresholds (`1` / `0`) |
| `check_updates` | `1` | Check GitHub Releases automatically on startup (`1` / `0`) |

### Date & Time Format Tokens (`line1`, `line2`)

- `%H` / `%#H` — 24-hour (`00`–`23`) / unpadded (`9`)
- `%I` / `%#I` — 12-hour, `%p` — `AM`/`PM`
- `%M`, `%S` — minutes, seconds (`%#M`, `%#S` unpadded)
- `%d` / `%#d`, `%m` / `%#m` — day, month (`%Y` = 2026, `%y` = 26)
- `%a` / `%A` — localized short / full weekday name
- `%b` / `%B` — localized short / full month name
- `%V` — ISO week number

### Metric Placeholders (`metrics_line1`, `metrics_line2`)

| Unitless | Example | With unit | Example |
| :--- | :--- | :--- | :--- |
| `{ram_used}` / `{ram_free}` / `{ram_total}` | `30.9` / `17.1` / `48` | `{ram_pct}` | `64%` |
| `{ram_pct_val}` | `64` | `{bat_pct}` | `79%` |
| `{w}` *(or `{power_val}`)* | `15.3` | `{power}` | `15.3 W` |
| `{temp}` *(or `{cpu_temp_val}`)* | `44` | `{cpu_temp}` | `44 °C` |
| `{rpm}` *(or `{fan_val}`)* | `2300` | `{fan}` | `2300 RPM` |
| `{rpm_k}` | `2.3` | *(thousands of RPM, e.g. `{rpm_k}k`)* | — |
| `{bat_val}` | `79` | — | — |
| `{hw_val:Name}` | `15.3` | `{hw:Name}` | `15.3 W` |

Compact unitless example:
- `metrics_line1={ram_used}G  {temp}°` → `30.9G  44°`
- `metrics_line2={w}W  {rpm_k}k` → `15.3W  2.3k`

#### Inline Styling & Dynamic Thresholds (`metrics_line1`, `metrics_line2`)
- **Bold:** `<b>...</b>`
- **Colors:** `<red>`, `<orange>`, `<yellow>`, `<green>`, `<blue>`, `<gray>` (auto-tuned for Light & Dark taskbars) or custom hex `<#RRGGBB>...</#>`
- **Dynamic threshold tags:** `<auto_temp>` (`<at>`), `<auto_w>` (`<aw>`), `<auto_ram>` (`<ar>`), `<auto_rpm>` (`<af>`) — normal below warn, orange at warn, red + bold at critical.
- **Thresholds in `clock-pato.ini` (defaults):** `temp_warn=65`, `temp_crit=80`, `power_warn=25`, `power_crit=40`, `ram_warn=75`, `ram_crit=90`, `rpm_warn=2800`, `rpm_crit=4000`.
- Or simply enable **auto_color_metrics=1** (also a checkbox in Settings) to colorize `{temp}`, `{w}`, `{ram_used}`, `{rpm}` automatically without manual tags.
- Example: `metrics_line2={ram_used}G • <b><auto_w>{w} W</auto_w></b>`

### HWiNFO Gadget Setup (No 12-Hour Limit)

To read wattage (or any other sensor) from **HWiNFO Free** without the 12-hour Shared Memory timeout:
1. Open HWiNFO **Sensor Settings → HWiNFO Gadget**.
2. Check **Enable Reporting to Gadget**.
3. Select the sensor you want (e.g. `System`) and check **Report value in Gadget** (`Yes`).
4. Click **OK** — `clock-pato` reads live values directly from `HKCU\Software\HWiNFO64\VSB`.

## Building from Source (WSL)

Cross-compile from WSL without installing Visual Studio on Windows:

### Prerequisites
- `llvm-mingw` installed at `~/.local/opt/llvm-mingw/bin` (`aarch64-w64-mingw32-clang` and `x86_64-w64-mingw32-clang`)
- `python3` *(only needed if `clock_pato.ico` is missing and must be regenerated via `generate_icon.py`)*

### Build

```bash
./build.sh
```

Output:
- `build/clock-pato-arm64.exe`
- `build/clock-pato-x64.exe`
