# clock-pato

Ultra-ľahký natívny Win32 klon hodín v taskbare (náhrada za ElevenClock) napísaný v čistom C pre Windows 11 (**ARM64** aj **x64**), cross-kompilovaný z WSL cez `llvm-mingw`.

## Funkcie

- **Vlastný 2-riadkový formát hodín a dátumu** (predvolene `%#H:%M:%S` a `%a %#d. %#m. %Y` → napr. `9:49:29` / `so 26. 12. 2026`, lokalizované cez Windows `GetLocaleInfoEx`).
- **Dynamická poloha na Windows 11:** automatická detekcia natívnych hodín cez `IUIAutomation` (`primary_right_offset=-1`, `secondary_right_offset=-1`) — samo sa prispôsobí zvončeku notifikácií, Show Desktop aj sekundárnym monitorom.
- **Konfigurovateľné monitory:** `all` (všetky taskbary), `primary` (len hlavný), `secondary` (len sekundárne), s Per-Monitor DPI V2 škálovaním.
- **Natívny vzhľad Windows 11:** mediánové vzorkovanie farby pozadia taskbaru (Light aj Dark mód), GDI ClearType (`Segoe UI` 9 pt / 12 px), hover pill efekt, spoľahlivé udržiavanie Z-orderu tesne nad `Shell_TrayWnd`, auto-hide pri fullscreen aplikáciách a obnova po reštarte `explorer.exe`.
- **Samostatný widget systémových metrík (RAM, spotreba W, teplota, ventilátor):**
  - Na hlavnom taskbare sa pri `show_metrics=1` zobrazuje ako samostatný blok vľavo od `TrayNotifyWnd` a automaticky sa vyhýba iným taskbar widgetom (napr. TrafficMonitor / NetSpeed).
  - **RAM** natívne cez `GlobalMemoryStatusEx`.
  - **Spotreba (W)** prioritne cez **HWiNFO Gadget Registry** (`HKCU\Software\HWiNFO64\VSB`, bez 12h limitu v HWiNFO Free), ďalej **HWiNFO Shared Memory** (`Global\HWiNFO_SENS_SM2`), s fallbackom na natívny `SystemBatteryState`.
  - **Teplota CPU/SoC** a **otáčky ventilátora:** prioritne z HWiNFO Gadgetu, natívny fallback cez Windows Thermal Zones (`pdh.dll`) a ASUS ACPI (`\\.\ATKACPI` DSTS `0x00110013`) bez administrátorských práv.
  - **Placeholdery s jednotkou:** `{ram_pct}`, `{power}`, `{bat_pct}`, `{cpu_temp}`, `{fan}`, `{hw:Názov}`
  - **Placeholdery bez jednotiek:** `{ram_used}`, `{ram_free}`, `{ram_total}`, `{ram_pct_val}`, `{w}` (`{power_val}`), `{bat_val}`, `{temp}` (`{cpu_temp_val}`), `{rpm}` (`{fan_val}`), `{rpm_k}`, `{hw_val:Názov}`
  - Všetky dostupné metriky aj zapnuté HWiNFO Gadget senzory sa vždy zobrazujú v tooltipe.
- **Moderné Nastavenia (Windows 11):** ComCtl32 v6 manifest (`clock_pato.manifest`), svetlý/tmavý režim podľa systému, kartový layout so živým náhľadom hodín a telemetrie, dynamický výpočet rozmerov pre ľubovoľné DPI.
- **Ovládanie:** ľavý klik na hodiny otvorí Windows Kalendár (`Win+N`, konfigurovateľné), stredný klik skopíruje čas a dátum, pravý klik otvorí kontextové menu, opakované spustenie `.exe` otvorí okno Nastavení.

## Build (z WSL)

```bash
./build.sh
```

Výstup:
- `build/clock-pato-arm64.exe`
- `build/clock-pato-x64.exe`

## Konfigurácia (`clock-pato.ini`)

Súbor `clock-pato.ini` sa automaticky vytvorí vedľa `.exe` pri prvom spustení (vzor: `clock-pato.example.ini`). Všetky hlavné voľby sa dajú meniť aj cez **Pravý klik → Nastavenia...**.
