# Changelog

All notable changes to this project will be documented in this file.
The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.4.0] - 2026-12-31

### Added
- Inline rich-text formatting in metric lines (`metrics_line1`, `metrics_line2`) with live preview in Settings:
  - Bold text via `<b>...</b>`.
  - Named colors (`<red>`, `<orange>`, `<yellow>`, `<green>`, `<blue>`, `<gray>`, automatically tuned for Light & Dark taskbars) and arbitrary hex colors (`<#RRGGBB>...</#>`).
  - Dynamic threshold color tags: `<auto_temp>` (`<at>`), `<auto_w>` (`<aw>`), `<auto_ram>` (`<ar>`), `<auto_rpm>` (`<af>`), shifting from default → orange (warn) → red+bold (critical).
- Added **Dynamické farby pri vysokej teplote / spotrebe / RAM** (`auto_color_metrics=1`) toggle plus inline **Prahy výkon W (warn/crit)** and **Prahy RAM % (warn/crit)** fields directly in Settings (with live preview updates) and full threshold customization in `clock-pato.ini`.
- Metric decimal numbers (`{power}`, `{w}`, `{ram_used}`, `{ram_free}`, `{rpm_k}`, `{hw:...}`) now automatically follow the Windows user locale decimal separator (`LOCALE_SDECIMAL`, e.g. `,` on Slovak/Czech/German locales, `.` on US English).

### Removed
- Removed intrusive hover tooltips on the clock and metrics taskbar overlays so hovering over them never obstructs menus or clicks.

## [0.3.2] - 2026-12-31

### Fixed
- Fixed clock overlay partially covering the icon to its left (e.g. battery / Control Center) on laptops where the Windows 11 notification bell is enabled and the native clock slot is narrower than the formatted date string: strictly clamps the left edge to the sibling icon boundary and automatically scales down the font size (auto-fit, minimum 8 px) when a line exceeds the available slot width.

## [0.3.1] - 2026-12-30

### Fixed
- Fixed Windows Thermal Zones temperature reading (`{cpu_temp}` / `{temp}`) picking up hot peripheral/PMIC outlier zones (such as `\_sb.tz37` reporting ~90 °C on Snapdragon X during charging) instead of CPU cores: now prefers primary CPU thermal zones (`tz0`–`tz6`, `tz99`, `thm0`, `tz00`/`tz01`, `cpu`/`pkg`) and filters out single-sensor outliers > 20 °C above the median.
- Added optional `temp_sensor` key in `clock-pato.ini` to pin a specific thermal zone (e.g. `tz99`, `tz0`) or HWiNFO Gadget temperature sensor, and included the selected temperature source name in the hover tooltip.

## [0.3.0] - 2026-12-28

### Added
- Built-in **Pomocník / Dokumentácia** quick reference dialog listing all date/time format tokens and metric placeholders (both unitless and with units), plus direct **Dokumentácia** button in Settings and **Pomocník / Dokumentácia...** item in the context menu linking to the online GitHub documentation.

### Fixed
- Fixed GitHub Releases self-updater failing to extract `browser_download_url` because `strchr(hit, '}')` stopped at the nested `"uploader": { ... }` object before reaching `browser_download_url`; replaced with balanced JSON brace matching (`find_json_obj_end`) plus direct release download URL fallback.
- Fixed WinHTTP asset download for long presigned redirect URLs by expanding URL/path/query buffers to 4096 chars and explicitly concatenating `lpszUrlPath` + `lpszExtraInfo` with `WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS`.

## [0.2.2] - 2026-12-28

### Fixed
- Fixed clock and metrics overlays flickering when clicking taskbar icons such as **Show hidden icons (`^`)** by creating `ClockPatoOverlay` popups owned by `Shell_TrayWnd` / `Shell_SecondaryTrayWnd`, ensuring the Windows window manager atomically keeps them above the taskbar with zero delay.

## [0.2.1] - 2026-12-28

### Fixed
- Fixed left-aligned metrics widget (`metrics_position=left`) overlapping Windows 11 XAML taskbar widgets (such as the Widgets / Weather button or left-aligned Start/Search) and third-party floating overlay widgets by extending the existing UIA `RawViewWalker` pass to capture left-side XAML taskbar buttons and adding top-level taskbar overlay collision avoidance via `EnumWindows`.

## [0.2.0] - 2026-12-27

### Added
- Native GitHub Releases update checker and portable self-updater via WinHTTP (`winhttp.dll`):
  - Automatic background check 15 seconds after startup (`check_updates=1`) with tray balloon notification when a newer version is available.
  - Manual **Skontrolovať aktualizácie...** item in the context menu with one-click download, PE header verification, in-place portable `.exe` replacement (`.exe` → `.old` → `.new` → `.exe`), automatic relaunch (`--updated`), and cleanup of `.old`.

### Fixed
- Fixed Settings live preview box (`Živý náhľad`) dynamically expanding to fit longer metric strings + clock without overflowing outside the gray rounded box, with clean ellipsis clipping as a safety guard.

## [0.1.2] - 2026-12-27

### Added
- Added configurable primary-taskbar metrics placement (`metrics_position=right` / `left`, also available as **Pozícia metrík** in Settings) so the metrics widget can be anchored to the left edge of the taskbar with automatic collision avoidance for existing left-edge widgets (e.g. TrafficMonitor).

### Fixed
- Fixed native Windows 11 clock alignment on builds with split clock/notification buttons (`SystemTray.OmniButtonLeft` / `SystemTray.OmniButtonRight`) where searching only for `SystemTray.OmniButton` failed and fell back to a fixed right offset, exposing the native date on the left and covering the notification bell.
- Replaced single-element `SystemTray.OmniButton` UIA lookup with a single-pass `RawViewWalker` traversal supporting `TimeInnerTextBlock`/`DateInnerTextBlock`, `SystemTray.DateTimeIconContent`, `SystemTray.OmniButtonLeft`, `NotificationCenterButton`, `ClockButton`, `SystemTray.OmniButton`, and Win32 `TrayClockWClass`/`ClockButton`, plus automatic left/right sibling button boundary clamping (so extra padding does not overlap the battery or notification bell icons).
- Fixed Settings dialog Dark Mode rendering: owner-drawn rounded Fluent checkboxes (replacing light-themed ComCtl32 black-on-dark labels and white unchecked boxes), native `DarkMode_CFD` theming for ComboBoxes, and wider card/label layout so labels and metric hints are not clipped.

## [0.1.1] - 2026-12-26

### Changed
- Switched Windows autostart from Registry `HKCU\...\Run` to a standard `.lnk` shortcut in the user Startup folder (`shell:startup\clock-pato.lnk`) via `IShellLinkW`, avoiding false-positive Windows Defender `Behavior:Win32/Persistence.A!ml` detections on unsigned binaries.
- Documented Startup-folder autostart and Windows Defender exclusion note in `README.md` and `AGENTS.md`.

## [0.1.0] - 2026-12-26

### Added
- Initial native Win32 C taskbar clock overlay for Windows 11 (ARM64 + x64).
- Customizable 2-line clock format (`%#H:%M:%S` and `%a %#d. %#m. %Y` by default) with localized weekday/month names via `GetLocaleInfoEx` and ISO week `%V`.
- Dynamic native Windows 11 clock alignment via `IUIAutomation` (`SystemTray.OmniButton` → `TimeInnerTextBlock`/`DateInnerTextBlock`, `primary_right_offset=-1` / `secondary_right_offset=-1`) adapting automatically to the notification bell and Show Desktop strip.
- Reliable Z-order maintenance directly above `Shell_TrayWnd` / `Shell_SecondaryTrayWnd` without covering Start menu or popups; re-launching the executable opens Settings.
- Configurable multi-monitor placement (`all`, `primary`, `secondary`) and Per-Monitor DPI V2 scaling.
- Median-filtered taskbar background color sampling, Light/Dark theme sync, `Segoe UI` ClearType rendering, hover highlight, and rich tooltip.
- Fullscreen and auto-hide taskbar detection plus automatic recovery on `explorer.exe` restart.
- Separate primary-taskbar metrics widget placed left of `TrayNotifyWnd` with automatic collision avoidance for other taskbar widgets (e.g. TrafficMonitor).
- System metrics: RAM (`GlobalMemoryStatusEx`), Power/W via HWiNFO Gadget Registry (`HKCU\Software\HWiNFO64\VSB`, no 12h limit), HWiNFO Shared Memory (`Global\HWiNFO_SENS_SM2`), and native `SystemBatteryState` fallback; CPU/SoC temperature (HWiNFO or Windows Thermal Zones via `pdh.dll`); fan RPM (HWiNFO or native ASUS `\\.\ATKACPI`).
- Both unit-formatted (`{power}`, `{cpu_temp}`, `{fan}`, `{hw:Name}`) and unitless (`{w}`, `{temp}`, `{rpm}`, `{rpm_k}`, `{ram_used}`, `{hw_val:Name}`) metric placeholders.
- Modern Windows 11 Settings dialog with ComCtl32 v6 manifest (`clock_pato.manifest`), Light/Dark theme support, card layout, live clock & telemetry preview, and DPI-aware dynamic sizing.
- System tray icon, autostart toggle (`HKCU\...\Run`), `clock-pato.ini` persistence, and multi-resolution vector-rendered app icon (`generate_icon.py` -> `clock_pato.ico`).
