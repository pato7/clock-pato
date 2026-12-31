# clock-pato

**Jazyk:** [English](README.md) | **Slovenčina**

Ultra-ľahký natívny Win32 klon hodín v taskbare (náhrada za ElevenClock) napísaný v čistom C pre Windows 11 (**ARM64** aj **x64**), cross-kompilovaný z WSL cez `llvm-mingw`.

## Stiahnutie a spustenie (bez buildu)

Hotové binárky nájdeš v sekcii [Releases](https://github.com/pato7/clock-pato/releases):
- **Windows 11 ARM64** (napr. Snapdragon X): `clock-pato-arm64.exe`
- **Windows 11 x64** (Intel / AMD): `clock-pato-x64.exe`

Stačí stiahnuť príslušný `.exe` do ľubovoľného priečinka a spustiť — nič netreba inštalovať ani kompilovať. Pri prvom spustení sa vedľa `.exe` automaticky vytvorí `clock-pato.ini`. Opakované spustenie `.exe` otvorí okno **Nastavenia**.

> **Poznámka (Autostart a Windows Defender):**
> - Automatické spúšťanie po štarte Windowsu (v **Nastaveniach**) vytvára štandardnú skratku `clock-pato.lnk` v priečinku `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup` (`shell:startup`) — aplikácia nezapisuje do registra `HKCU\...\Run`.
> - Keďže binárka nie je digitálne podpísaná certifikátom, Windows Defender / SmartScreen môže pri prvom spustení zobraziť upozornenie; ak používaš vlastný build, odporúča sa pridať cieľový priečinok (napr. `%USERPROFILE%\Programs\clock-pato`) do výnimiek v **Windows Security**.

## Funkcie

- **Vlastný 2-riadkový formát hodín a dátumu** (predvolene `%#H:%M:%S` a `%a %#d. %#m. %Y` → napr. `9:49:29` / `so 26. 12. 2026`, lokalizované cez Windows `GetLocaleInfoEx`).
- **Dynamická poloha na Windows 11:** automatická detekcia natívnych hodín cez `IUIAutomation` (`primary_right_offset=-1`, `secondary_right_offset=-1`) — samo sa prispôsobí zvončeku notifikácií, Show Desktop aj sekundárnym monitorom.
- **Konfigurovateľné monitory:** `all` (všetky taskbary), `primary` (len hlavný), `secondary` (len sekundárne), s Per-Monitor DPI V2 škálovaním.
- **Natívny vzhľad Windows 11:** mediánové vzorkovanie farby pozadia taskbaru (Light aj Dark mód), GDI ClearType (`Segoe UI` 9 pt / 12 px), hover pill efekt, spoľahlivé udržiavanie Z-orderu tesne nad `Shell_TrayWnd`, auto-hide pri fullscreen aplikáciách a obnova po reštarte `explorer.exe`.
- **Samostatný widget systémových metrík (RAM, spotreba W, teplota, ventilátor):**
  - Na hlavnom taskbare sa pri `show_metrics=1` zobrazuje ako samostatný blok vľavo od `TrayNotifyWnd` (alebo pri ľavom okraji pri `metrics_position=left`) a automaticky sa vyhýba iným taskbar widgetom (napr. TrafficMonitor / NetSpeed).
  - **RAM** natívne cez `GlobalMemoryStatusEx`.
  - **Spotreba (W)** prioritne cez **HWiNFO Gadget Registry** (`HKCU\Software\HWiNFO64\VSB`, bez 12h limitu v HWiNFO Free), ďalej **HWiNFO Shared Memory** (`Global\HWiNFO_SENS_SM2`), s fallbackom na natívny `SystemBatteryState`.
  - **Teplota CPU/SoC** a **otáčky ventilátora:** prioritne z HWiNFO Gadgetu, natívny fallback cez Windows Thermal Zones (`pdh.dll`) a ASUS ACPI (`\\.\ATKACPI` DSTS `0x00110013`) bez administrátorských práv.
  - Všetky dostupné metriky aj zapnuté HWiNFO Gadget senzory sa vždy zobrazujú v tooltipe po prejdení myšou.
- **Moderné Nastavenia (Windows 11):** ComCtl32 v6 manifest (`clock_pato.manifest`), svetlý/tmavý režim podľa systému, kartový layout so živým náhľadom hodín a telemetrie, dynamický výpočet rozmerov pre ľubovoľné DPI.
- **Automatické aktualizácie (portable self-update):** po štarte na pozadí skontroluje GitHub Releases a pri novšej verzii upozorní notifikáciou; cez **Pravý klik → Skontrolovať aktualizácie...** dokáže stiahnuť novú binárku pre správnu architektúru (`ARM64` / `x64`), bezpečne nahradiť bežiaci `.exe` súbor a automaticky sa reštartovať.
- **Ovládanie:** ľavý klik na hodiny otvorí Windows Kalendár (`Win+N`, konfigurovateľné), stredný klik skopíruje čas a dátum, pravý klik otvorí kontextové menu.

## Konfigurácia (`clock-pato.ini`)

Súbor `clock-pato.ini` leží priamo vedľa `.exe` (vzor je v [`clock-pato.example.ini`](clock-pato.example.ini)). Všetky hlavné položky sa dajú meniť aj graficky cez **Pravý klik → Nastavenia...** (alebo opätovným spustením `.exe`).

### Položky v sekcii `[General]`

| Kľúč | Predvolená hodnota | Popis |
| :--- | :--- | :--- |
| `line1` | `%#H:%M:%S` | Formát 1. riadku hodín |
| `line2` | `%a %#d. %#m. %Y` | Formát 2. riadku (prázdne = len 1 riadok) |
| `monitors` | `all` | Kde zobraziť hodiny: `all`, `primary`, `secondary` |
| `font_name` | `Segoe UI` | Názov písma na taskbare |
| `font_size` | `12` | Veľkosť písma v logických px pri 96 DPI (`12` = 9 pt, rozsah `8`–`28`) |
| `font_weight` | `400` | Hrúbka písma (`400` = Normal, `600` = SemiBold, `700` = Bold) |
| `primary_right_offset` | `-1` | Odsadenie od pravého okraja na hlavnom monitore (`-1` = auto cez UIA, `>=0` = ručné px) |
| `secondary_right_offset` | `-1` | Odsadenie od pravého okraja na sekundárnych monitoroch (`-1` = auto, `>=0` = ručné px) |
| `offset_x` / `offset_y` | `0` / `0` | Jemný posun polohy v logických px |
| `padding_x` | `4` | Vnútorný vodorovný okraj hodín (px) |
| `min_width` | `76` | Minimálna šírka boxu hodín (px) |
| `left_click` | `calendar` | Akcia ľavého kliku na hodiny: `calendar` (`Win+N`), `copy`, `none` |
| `tray_icon` | `1` | Zobraziť ikonu v systémovej lište (`1` / `0`) |
| `hide_fullscreen` | `1` | Automaticky skryť pri fullscreen aplikácii na danom monitore (`1` / `0`) |
| `show_metrics` | `0` | Zobraziť widget RAM/spotreby na taskbare (`1` / `0`; tooltip funguje vždy) |
| `metrics_position` | `right` | Pozícia widgetu metrík na hlavnom taskbare: `right` (vľavo od tray) alebo `left` (ľavý okraj taskbaru) |
| `metrics_line1` | `{ram_used}/{ram_total}G` | 1. riadok widgetu metrík |
| `metrics_line2` | `{power}` | 2. riadok widgetu metrík |
| `hwinfo_sensor` | *(prázdne)* | Názov wattového senzora v HWiNFO (napr. `System`; prázdne = automatický výber) |
| `temp_sensor` | *(prázdne)* | Voliteľný filter teplotného senzora/zóny (napr. `tz99`, `tz0` alebo HWiNFO názov; prázdne = auto CPU zóna) |
| `auto_color_metrics` | `0` | Automatické farebné zvýraznenie teploty, spotreby, RAM a otáčok podľa prahov (`1` / `0`) |
| `check_updates` | `1` | Automatická kontrola nových vydaní na GitHub Releases po štarte (`1` / `0`) |

### Formátovacie značky času a dátumu (`line1`, `line2`)

- `%H` / `%#H` — hodina 00–23 / bez úvodnej nuly (`9`)
- `%I` / `%#I` — 12-hodinový formát, `%p` — `AM`/`PM`
- `%M`, `%S` — minúty, sekundy (`%#M`, `%#S` bez nuly)
- `%d` / `%#d`, `%m` / `%#m` — deň, mesiac (`%Y` = 2026, `%y` = 26)
- `%a` / `%A` — skrátený / celý názov dňa v týždni podľa jazyka Windowsu (`so`, `sobota`)
- `%b` / `%B` — skrátený / celý názov mesiaca
- `%V` — číslo ISO týždňa

### Placeholdery metrík (`metrics_line1`, `metrics_line2`)

| Bez jednotky | Príklad | S jednotkou | Príklad |
| :--- | :--- | :--- | :--- |
| `{ram_used}` / `{ram_free}` / `{ram_total}` | `30.9` / `17.1` / `48` | `{ram_pct}` | `64%` |
| `{ram_pct_val}` | `64` | `{bat_pct}` | `79%` |
| `{w}` *(alebo `{power_val}`)* | `15.3` | `{power}` | `15.3 W` |
| `{temp}` *(alebo `{cpu_temp_val}`)* | `44` | `{cpu_temp}` | `44 °C` |
| `{rpm}` *(alebo `{fan_val}`)* | `2300` | `{fan}` | `2300 RPM` |
| `{rpm_k}` | `2.3` | *(tisíce ot./min, napr. `{rpm_k}k`)* | — |
| `{bat_val}` | `79` | — | — |
| `{hw_val:Názov}` | `15.3` | `{hw:Názov}` | `15.3 W` |

Príklad kompaktného zobrazenia bez jednotiek:
- `metrics_line1={ram_used}G  {temp}°` → `30.9G  44°`
- `metrics_line2={w}W  {rpm_k}k` → `15.3W  2.3k`

#### Inline štýly (tučné písmo, farby) a dynamické prahy
- **Tučné písmo:** `<b>...</b>`
- **Farby:** `<red>`, `<orange>`, `<yellow>`, `<green>`, `<blue>`, `<gray>` (automaticky vyladené pre svetlý aj tmavý taskbar) alebo ľubovoľná hex farba `<#RRGGBB>...</#>`
- **Dynamické prahové tagy:** `<auto_temp>` (`<at>`), `<auto_w>` (`<aw>`), `<auto_ram>` (`<ar>`), `<auto_rpm>` (`<af>`) — pod prahom normálna farba, nad `warn` oranžová, nad `crit` červená + tučná.
- **Prahy v `clock-pato.ini` (predvolené):** `temp_warn=65`, `temp_crit=80`, `power_warn=25`, `power_crit=40`, `ram_warn=75`, `ram_crit=90`, `rpm_warn=2800`, `rpm_crit=4000`.
- Alebo stačí zapnúť **`auto_color_metrics=1`** (aj priamo checkboxom v Nastaveniach) a `{temp}`, `{w}`, `{ram_used}`, `{rpm}` sa zafarbia automaticky aj bez písania tagov.
- Príklad: `metrics_line2={ram_used}G • <b><auto_w>{w} W</auto_w></b>`

### Nastavenie HWiNFO Gadget (bez 12-hodinového limitu)

Ak chceš brať spotrebu vo wattoch (alebo ľubovoľný ďalší senzor) z **HWiNFO** aj v bezplatnej verzii bez 12-hodinového limitu Shared Memory:
1. V HWiNFO otvor **Sensor Settings → HWiNFO Gadget**.
2. Zaškrtni **Enable Reporting to Gadget**.
3. Vyber požadovaný senzor (napr. `System`) a zaškrtni **Report value in Gadget** (`Yes`).
4. Klikni **OK** — `clock-pato` číta hodnoty priamo z `HKCU\Software\HWiNFO64\VSB`.

## Build zo zdrojového kódu (WSL)

Ak chceš aplikáciu kompilovať sám z WSL (bez nutnosti inštalovať Visual Studio na Windows):

### Požiadavky
- `llvm-mingw` nainštalovaný v `~/.local/opt/llvm-mingw/bin` (obsahuje `aarch64-w64-mingw32-clang` a `x86_64-w64-mingw32-clang`)
- `python3` *(len ak neexistuje `clock_pato.ico` a treba ju vygenerovať cez `generate_icon.py`)*

### Kompilácia

```bash
./build.sh
```

Výstup:
- `build/clock-pato-arm64.exe`
- `build/clock-pato-x64.exe`
