# AGENTS.md — clock-pato

Natívny Win32 klon hodín v taskbare (náhrada za ElevenClock) v C pre Windows 11 (**ARM64** aj **x64**), cross-kompilovaný z WSL cez `llvm-mingw`.

## Pracovný postup

- Nikdy necommitovať priamo na `main` a nepushovať na `main` — všetky zmeny cez vetvu a PR (`gh pr create`).
- Najviac **1 otvorený PR** naraz. Používateľ merguje PR na GitHube.
- SemVer v `VERSION` + história v `CHANGELOG.md` (Keep a Changelog, bez `[Unreleased]`).
- **GitHub Release po každom code PR** (rozhodnutie používateľa 30. 12. 2026): po mergnutí každého PR, ktorý mení kód (zvyšuje `VERSION`), na čistom `main` spustiť `./build.sh` a hneď vydať GitHub Release `v<VERSION>` s priloženými oboma binárkami (`build/clock-pato-arm64.exe` a `build/clock-pato-x64.exe`), aby na všetkých PC okamžite fungoval vstavaný self-update. Pri PR len s dokumentáciou sa release nevytvára.

## Nastavenia projektu

| Premenná | Hodnota |
| :--- | :--- |
| `VERSION_SOURCE` | `VERSION` (injektované do `APP_VERSION` cez `build.sh`) |
| `CHANGELOG` | `CHANGELOG.md` |
| `BUILD_CMD` | `./build.sh` (kompiluje `build/clock-pato-arm64.exe` + `build/clock-pato-x64.exe` s `-Wall -Wextra`) |
| `LINT_CMD` | `./build.sh` (0 warningov pri `-Wall -Wextra`) |
| `WIN_DEPLOY_PATH` | `%USERPROFILE%\Programs\clock-pato\clock-pato-<arch>.exe` (z WSL `/mnt/c/Users/<user>/Programs/clock-pato/`) |

## Rozhodnutia používateľa

- **Predvolený formát hodín** (rozhodnutie používateľa 26. 12. 2026):
  - 1. riadok: `%#H:%M:%S`
  - 2. riadok: `%a %#d. %#m. %Y`
- **Písmo a vykresľovanie** (rozhodnutie používateľa 26. 12. 2026): `Segoe UI`, 12 px (= 9 pt pri 96 DPI), `FW_NORMAL` (400), GDI `CLEARTYPE_QUALITY`, čierna v light téme — vizuálne zladené 1:1 s TrafficMonitorom a systémovým trayom.
- **Dynamické umiestnenie** (rozhodnutie používateľa 26. 12. 2026): `primary_right_offset=-1` / `secondary_right_offset=-1` používa UIA detekciu natívnych hodín (`SystemTray.OmniButton`), aby sa hodiny samy prispôsobili zvončeku notifikácií a Show Desktop.
- **Monitory/taskbar:** konfigurovateľné (`all` / `primary` / `secondary`).
- **Metriky (RAM, spotreba W, teplota, ventilátor)** (rozhodnutie používateľa 26. 12. 2026):
  - Na hlavnom taskbare samostatný widget vľavo od `TrayNotifyWnd` s automatickým vyhýbaním sa iným widgetom (TrafficMonitor).
  - Zdroje: RAM (`GlobalMemoryStatusEx`), spotreba W cez HWiNFO Gadget Registry (`HKCU\Software\HWiNFO64\VSB`, bez 12h limitu) → fallback HWiNFO Shared Memory (`Global\HWiNFO_SENS_SM2`) → fallback `SystemBatteryState`; teplota cez HWiNFO alebo Windows Thermal Zones (`pdh.dll`); ventilátor cez HWiNFO alebo ASUS `\\.\ATKACPI` (`0x00110013`).
  - Placeholdery s jednotkou aj bez jednotiek (`{w}`, `{temp}`, `{rpm}`, `{rpm_k}`, `{hw_val:...}`).
- **Autostart bez registrov** (rozhodnutie používateľa 26. 12. 2026): spúšťanie po štarte Windowsu riešiť výhradne cez `.lnk` skratku v `CSIDL_STARTUP` (`%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\clock-pato.lnk`), nikdy nie cez `HKCU\...\Run` (spúšťa falošnú Defender detekciu `Behavior:Win32/Persistence.A!ml` pre nepodpísané `.exe`).
- **Bez hover tooltipu** (rozhodnutie používateľa 31. 12. 2026): pri bežnom prejdení myšou nad hodiny/metriky nezobrazovať žiadny prekrývny tooltip, aby neprekážal pri otváraní menu.
- **WSL → Windows príkazy:** vždy použiť `timeout` okolo `taskkill.exe` / `cmd.exe` / `powershell.exe` s `</dev/null`, aby nezostali visieť background tasky na WSL interop fd.
