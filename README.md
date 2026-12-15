# Samov Streamer

All-in-one VST3 plugin na počúvanie mixu na diaľku: nekomprimované PCM 16/24-bit cez Cloudflare Tunnel do webového prehrávača. Klient nič neinštaluje.

```
DAW → Samov Streamer.vst3 ─┬─ lock-free FIFO → sender thread → PCM pakety (10 ms)
                         ├─ HTTP/WebSocket server 127.0.0.1:<náhodný port>  (web prehrávač + /listen)
                         └─ cloudflared (zabalený v plugine) → https://….trycloudflare.com → prehliadač
```

## Inštalácia

Hotové buildy: GitHub → **Actions** → posledný úspešný beh **Build** → *Artifacts*.

**Inštalátor (odporúčané):** `SamovStreamer-Setup-Windows` (.exe) / `SamovStreamer-Installer-macOS` (.pkg) – dvojklik, plugin sa nainštaluje do systémového VST3 priečinka a stará verzia sa odstráni. Inštalátory nie sú podpísané:

- Windows: SmartScreen → *Ďalšie informácie* → *Spustiť aj tak*.
- macOS: dvojklik → hlásenie o neznámom vývojárovi → *Systémové nastavenia → Súkromie a bezpečnosť → Otvoriť aj tak*.

**Ručne:** samotný `Samov Streamer.vst3` je vo vnútri inštalátora; ak ho treba bez inštalátora, zostav ho podľa časti *Build zo zdrojákov*.


Pri aktualizácii z verzie „Mix Streamer“ najprv zmaž starý priečinok `Mix Streamer.vst3` (plugin má rovnaké ID, projekty ostávajú kompatibilné).

Na macOS plugin nie je notarizovaný. Po skopírovaní spusti:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Samov Streamer.vst3"
```

`cloudflared` je priamo v plugine (`Contents/Resources`). Netreba Node.js ani žiadny server.

## Použitie

1. Vlož **Samov Streamer** na master bus ako posledný insert.
2. Spusti prehrávanie. Po ~0,5 s audia sa spustí server a tunel; stav prejde *Starting tunnel…* → *Online* (3–10 s).
3. **Copy Link** a pošli link klientovi. Klient stlačí Play; pri slabom pripojení zvolí High (500 ms).

Stavy pluginu: *Waiting for audio* (nič nebeží), *Starting tunnel…*, *Online*, *Tunnel offline – retrying* (bez internetu, opakuje s back-off), *cloudflared not found*, *Another instance is streaming* (streamuje vždy len jedna inštancia).

Log tunela: `%TEMP%\samov-streamer-cloudflared.log` / `$TMPDIR/samov-streamer-cloudflared.log`.

## Stála adresa (vlastná doména, Cloudflare named tunnel)

Bez nastavenia plugin používa dočasný tunel `https://<náhodné-slová>.trycloudflare.com/` (nový pri každom spustení, DNS sa môže zverejňovať aj vyše minúty).

S vlastnou doménou v Cloudflare:

1. Cloudflare → Zero Trust → Networks → Tunnels → vytvor tunel (typ Cloudflared), konektor neinštaluj, skopíruj len **token**.
2. Public hostname: napr. `listen.example.sk` → Service **HTTP**, URL **`127.0.0.1:18765`** (nie `localhost`, server počúva len na IPv4), Path prázdny.
3. V plugine **Link setup** → hostname + token → Save.

Link má tvar `https://listen.example.sk/<kód>/`. Kód je nový pri každom spustení pluginu, starý link ukáže stránku „Tento odkaz už nie je aktívny“. Token sa ukladá len v profile používateľa (`%APPDATA%\Samov Streamer\`, `~/Library/Application Support/Samov Streamer/`), nie do projektu; v logu je maskovaný. Ten istý tunel môže byť nastavený na PC aj Macu, nesmú však streamovať naraz.

## Build zo zdrojákov

JUCE 8.0.15 sa stiahne cez CMake FetchContent.

```bash
cd plugin
```

macOS (Universal arm64 + x86_64):

```bash
cmake -B build -G Xcode && cmake --build build --config Release
```

Windows (Visual Studio 2022):

```bash
cmake -B build -A x64 && cmake --build build --config Release
```

Lokálny build neobsahuje `cloudflared` – plugin ho potom hľadá v systéme (winget / Homebrew / PATH), alebo v `MIXSTREAMER_CLOUDFLARED`.

Testy: `-DMIXSTREAMER_BUILD_TESTS=ON`, potom `MixStreamerHeadlessTest` (s `MIXSTREAMER_NO_TUNNEL=1` bez tunela; `--serve 60` streamuje testovací sínus pre skúšku v prehliadači).

## Poznámky

- Bitrate na poslucháča: 48 kHz/24-bit ≈ 2,3 Mbit/s, 16-bit ≈ 1,5 Mbit/s.
- 16-bit s TPDF ditherom, 24-bit bit-exact.
- Prehrávač kompenzuje drift hodín DAW/klient (±0,2 %) a v prípade potreby prevzorkuje (Hermite).
- Quick tunnel dostane pri každom spustení novú URL. Stála URL = named tunnel na vlastnej doméne (zatiaľ neimplementované).
- Bez autentifikácie – kto má link, počúva.
- Server počúva len na 127.0.0.1, z LAN nie je dostupný; von ide výhradne cez tunel.
