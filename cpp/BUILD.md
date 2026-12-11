# Armies of War — C++ Rewrite, Fase 2 + 2b: BUILD.md

Fondasi engine C++ (Fase 2): game bisa boot, memuat data pack, menampilkan
peta Risk (skema), dan memuat mod. **Fase 2b (logika game penuh) SELESAI
2026-12-10** — `src/gen/game_engine.*` + `src/engine_tests.cpp`: state
machine inti, pertempuran, kartu, AI, efek cheat, save/load, dan simulasi
game penuh headless. **Sambung SDL ke engine SELESAI 2026-12-10** —
`aow_sdl` memainkan engine lewat `ShellGame` (tap driver): game penuh
bisa dimainkan di layar. Yang belum: menu setup / tutorial /
multiplayer, render sprite asli, audio. Lihat `TODO.md`.

## Yang sudah terbukti (bukan klaim)

- Build lokal jalan (g++ 13.3, CMake 3.28, libpng, SDL2 2.30.0).
- `aow_headless` memuat + memvalidasi data pack (42 wilayah, 6 benua,
  79 edge, 6 pemimpin, 6 pasukan, 7 bahasa × 305 string, 535 sprite PNG,
  13 MIDI), menerapkan mod contoh, menjalankan self-test, dan menulis
  screenshot peta `out/map.png` + log `out/run.log`.
- **Fase 2b (2026-12-10):** `aow_headless` menjalankan **189 self-test**
  (92 fondasi + 84 engine baru + 13 shell tap-driver) dan **simulasi game
  penuh**: 3 pemain (1 human + 2 AI), seed 8675309 → pemain 1 menang
  objektif 13 di ronde 192; replay seed sama deterministik; save/load di
  ronde 5 lalu lanjut main bersih (seed 13579 → pemain 0 menang objektif
  8). Semua lewat API publik `GameEngine` (`newGame`, fase
  distribute/battle/move/cards, `runAiTurn`, `fireCheat`/`pressSkipKey`,
  save/load format l.java).
- **Sambung SDL (2026-12-10):** `aow_sdl` menjalankan engine yang sama
  lewat tap API (`ShellGame`): satu game penuh dimainkan dari shell
  tanpa layar nyata — test headless menggerakkan alur yang sama dengan
  yang dipakai jari (seed 8675309 → pemain 0 menang objektif 11
  "Conquer Asia and South America" di ronde 7, 1 eliminasi; replay
  deterministik). Gate wajib-tukar ditegakkan (SELESAI menolak tangan
  penuh), ketiga cheat menyala via keypad + `fireCheat`, lompat cheat 0
  ke state 138 teruji. Render live tiga fase dilihat langsung lewat
  screenshot `out/shell_distribute.png`, `out/shell_exchange.png`,
  `out/shell_battle.png` (pemilik + unit dari engine, panel tukar kartu,
  tombol SELESAI / AKHIRI SERANG). Dummy driver: 58 tick, exit bersih.
- Cross-check `--verify-glu`: isi `119.glu` (widget), `185.glu` (badge),
  `187.glu` (marker) dibaca ulang dari `extracted/` dan dibandingkan
  dengan `data/map.json` — cocok.
- `aow_sdl` membuka jendela 1280×720, tick logika 10 Hz, render tiap
  frame; klik/hover memilih wilayah, roda mouse zoom, seret menggeser.
  Game hidup dari `GameEngine` (bukan demo): setup asli o.a (14/14/14
  wilayah, 1 unit tiap wilayah, pool ronde pertama 7 tiap pemain),
  fase mengikuti engine, giliran AI berjalan satu per tick dengan
  langkah yang terlihat (300 ms, 40 ms saat fast-forward).

## Yang BELUM terbukti / masih skema

- Peta yang dirender adalah **skema** (titik + garis + badge), BUKAN artwork
  peta asli. Artwork asli dirakit dari sprite fN (sistem sprite Glu, belum
  di-decode — Fase 2b). Warna benua di skema adalah palet buatan, bukan
  warna asli.
- Badge pasukan memakai warna r.a yang dicocokkan **berdasarkan nama warna**
  (pemetaan index asli r.a[w] belum tertelusur). Nilai RGB-nya terverifikasi;
  urutannya bisa tertukar antar pasukan.
- Setup pasukan di layar SDL memakai **engine asli**
  (`GameEngine::newGame` — o.a: 14/14/14 wilayah, 1 unit tiap wilayah,
  pool ronde pertama 7 tiap pemain, total 63 unit setelah ronde 1).
  Ronde pertama: human menaruh via tap; pemain AI ronde pertama
  didistribusikan otomatis oleh engine (`maybeAdvanceFromDistribute`).
  Peta demo round-robin hanya dipakai `aow_headless` untuk screenshot
  `out/map.png` (tanpa live state).
- Input cheat TIDAK memakai keyboard sama sekali (keputusan user 9 Des):
  kunci cheat hanya bisa dimasukkan lewat keypad sentuh di layar (lihat
  "Input cheat" di bawah). Tabel Glu-Key-Trans tidak lagi relevan — tidak
  ada tombol fisik yang dipetakan.
- Posisi badge memakai inversi fit kuadrat-terkecil (residu s.d. ~9 px di
  ruang peta, ~4 px di layar pada skala fit).

## Kebutuhan build

| Kebutuhan | Status lokal | Keterangan |
|---|---|---|
| g++ / clang (C++17) | g++ 13.3.0 | `g++ --version` |
| CMake ≥ 3.16 | 3.28.3 | |
| libpng dev | ada | `libpng-dev` |
| SDL2 dev (untuk `aow_sdl`) | **2.30.0 — terpasang via apt** | `libsdl2-dev libsdl2-image-dev` |

Awalnya SDL2 dev tidak ada di VM ini. Instalasi via apt berhasil
(`sudo apt-get install -y libsdl2-dev libsdl2-image-dev`, exit 0; update
sempat gagal mengambil 2 mirror `noble-updates`/`noble-security` tapi
paket tetap terpasang dari mirror lain). Kalau SDL2 dev tidak ada, CMake
tetap membangun `aow_headless` dan melewati `aow_sdl` dengan pesan jelas.

## Cara build

```sh
cd ~/workspace/armies-of-war/cpp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

Hasil: `build/aow_headless` (selalu) dan `build/aow_sdl` (kalau SDL2 ada).

## Cara menjalankan

```sh
cd ~/workspace/armies-of-war/cpp/build
# Headless: validasi + self-test + screenshot peta
./aow_headless
# -> ../out/map.png, ../out/run.log

# Interaktif (butuh tampilan / X):
./aow_sdl [--players N] [--humans N] [--difficulty N] [--seed N]
#   default: 3 pemain, 1 human, difficulty 0, seed acak (waktu).
#   --seed N selain 0 memainkan ulang game yang sama.
#   ketuk wilayah .... aksi sesuai fase: TARUH PASUKAN +1 (bonus benua
#                      dulu bila ada) | SERANG pilih sumber (>=2 unit)
#                      lalu wilayah musuh di sebelahnya, lalu ketuk
#                      wilayah taklukan untuk okupasi | PINDAH pilih
#                      sumber lalu wilayah sendiri di sebelahnya
#   panel tukar ...... (fase TUKAR KARTU) ketuk slot kartu (maks 3),
#                      TUKAR menukar set yang dipilih; SELESAI
#                      mengonfirmasi — tangan penuh 5 kartu WAJIB tukar
#                      dulu (SELESAI menolak sampai tukar dilakukan)
#   tombol aksi fase . (kanan bawah area peta) SELESAI / AKHIRI SERANG /
#                      AKHIRI GILIRAN; saat giliran AI: SKIP (lompat ke
#                      ringkasan giliran AI bila cheat 0 ON, kalau tidak
#                      fast-forward)
#   klik kiri ........ pilih wilayah (info di panel bawah) | klik kanan:
#                      batal pilih | roda mouse: zoom | seret: geser |
#                      F: pas layar | F5: simpan (aow_save.bin) |
#                      F9: muat | R: game baru | S: skip | Esc/Q: keluar
#   tombol CHEAT (kanan atas): on/off mode cheat; saat ON, keypad muncul
#   dan tombolnya mengirim kunci cheat (K1-K2-K3 = kode 0, K4-K5-K1 =
#   kode 1, K2-K2-K2 = kode 2, K3-K3-K3 = kode 3 mod contoh) — efeknya
#   BENAR-BENAR jalan lewat GameEngine::fireCheat, bukan lagi log-only.
#   Keyboard TIDAK bisa memasukkan cheat (keputusan user; tombol 1-5
#   sengaja tidak berbuat apa-apa). HUD atas: tick, ronde, CHEAT ON/OFF,
#   Q ON/OFF, DADU NORMAL/CURANG, FF saat fast-forward.

# Tanpa tampilan (server/VM): jalankan SDL dengan dummy driver
# (jendela tidak terlihat, tapi loop + render tetap jalan):
SDL_VIDEODRIVER=dummy ./aow_sdl
```

Opsi `aow_headless`:

```
--datapack DIR   data pack (default ../data)
--mods DIR       folder mod (default ../mods)
--out FILE       PNG hasil render (default ../out/map.png)
--width N --height N   ukuran canvas (default 1280x720)
--verify-glu DIR .glu mentah untuk cross-check (default ../extracted)
--no-verify-glu  lewati cross-check .glu
--log FILE       file log (default ../out/run.log)
```

## Cara memasang mod

1. Buat folder `cpp/mods/<nama-mod>/`.
2. Isi `mod.json` (wajib ada `name`):
   ```json
   {"name": "Nama Mod", "version": "1.0.0", "description": "..."}
   ```
3. Tambahkan file override (semua opsional, hanya field yang ada yang
   diganti):
   - `leaders.json` — array `[{slot, name, names_by_lang, portrait,
     portrait_standing}]`
   - `strings.json` — `{"<lang>": {"<entry>": "<teks>"}}`
   - `rules.json` — digabung (deep-merge) ke rules; yang langsung hidup di
     Fase 2: `reinforcement.continent_bonus` dan `defaults`; kunci lain
     tersimpan di dokumen rules gabungan untuk Fase 2b.
   - `map.json` — `{"territories": [{id, name_en, neighbors, continent}],
     "continents": [{id, bonus}]}`
   - `cheats.json` — `{"cheats": [{id, keys: [m1, m2, m3], effect,
     effect_status, ...}]}` — bentuk yang sama dengan
     `data/cheats.json`; id yang sudah ada di-override per field, id ==
     jumlah cheat menambah kode baru (lihat mod contoh
     `contoh-cheat-baru/`).
4. Jalankan program. Setiap override tercatat di log dengan awalan `MOD:`,
   termasuk konflik (mod yang belakangan menang):
   ```
   MOD: applying mod 'Contoh Pemimpin Baru' v1.0.0
   MOD: Contoh Pemimpin Baru leaders slot 2: "Friedrich Schneider" -> "Jenderal Schneider"
   ```
5. Mod rusak (mod.json hilang/tanpa `name`, atau JSON override tidak valid)
   **dimatikan** dengan alasan jelas di log (`MOD: disabled mod ...`) dan
   mod lain tetap dimuat.

Mod contoh: `mods/contoh-pemimpin-baru/` — mengganti nama pemimpin slot 2
menjadi "Jenderal Schneider" di semua bahasa.

## Input cheat (event abstrak — keputusan user 9 Des 2026)

Game ini full touch, jadi input cheat **tidak boleh** di-hardwire ke
keyboard. Arsitekturnya (REWRITE-DESIGN.md §6):

- **Satu-satunya jalur ke detektor adalah event abstrak** (`src/input.h`):
  `InputEvent` dengan jenis `PointerDown/Move/Up`, `CheatKey` (satu mask
  bit mentah Glu, sama seperti di `data/cheats.json`), dan
  `CheatModeToggle`. Konsumen tidak pernah melihat kode SDL atau posisi
  mouse mentah — hanya event ini. Tidak ada jalur keyboard ke detektor di
  mana pun (tombol 1–5 sengaja tidak berbuat apa-apa).
- **Tombol toggle CHEAT** (kanan atas, `MapView::cheatToggleRect()`):
  satu-satunya fungsinya adalah on/off mode cheat. Saat ON, panel keypad
  muncul; saat OFF, kembali ke permainan normal dan keypad hilang. Keluar
  dari mode cheat membatalkan urutan yang baru setengah dimasukkan.
- **Keypad** (`MapView::drawCheatUI()`): satu tombol per mask berbeda,
  dibangun dari `cheats.json` yang dimuat (`cheatKeysFromPack()`), bukan
  hardcoded — untuk data dasar: K1=131072, K2=16384, K3=2048, K4=524288,
  K5=262144. Urutan (juga ditulis sebagai petunjuk di bawah keypad):
  kode 0 = K1-K2-K3, kode 1 = K4-K5-K1, kode 2 = K2-K2-K2, kode 3 (mod
  contoh) = K3-K3-K3. Ketukan keypad menyala saat ditekan (pointerPressed), sama seperti satu tick
  `q.c()` dengan tombol itu ditekan.
- **Router** (`routePointerDown()`): satu-satunya tempat yang memutuskan
  arti sebuah ketukan — tombol toggle dulu, lalu keypad (hanya saat mode
  ON), lalu peta. Ketukan pada keypad saat mode OFF diteruskan ke peta,
  bukan ke detektor.
- **Detektor data-driven**: `CheatDetector` dibangun dari `cheats.json`
  yang dimuat (bukan tabel hardcoded), jadi mod bisa menambah kode cheat
  sendiri (dukungan mod-loader selesai 2026-12-10; mod contoh
  `contoh-cheat-baru/` menambah kode id 3 = K3 K3 K3). Tabel `q.java`
  tetap menjadi default saat tidak ada data pack.
- **Efek mesin (Fase 2b, SELESAI 2026-12-10)**: setiap cheat membawa
  `effect_spec` di `cheats.json` — `toggle_flag` q (kode 0),
  `deal_cards` 5 (kode 1), `toggle_rigged_dice` (kode 2),
  `jump_to_state` 138 (mod contoh id 3), `none`. `GameEngine::fireCheat`
  menerapkannya; `pressSkipKey()` = tombol skip asli (az): giliran
  manusia mengakhiri fase, giliran AI lompat ke state 138 (q ON) atau
  fast-forward (q OFF). Mod loader memvalidasi `effect_spec`; spes rusak
  membuat entri dilewati + tercatat di log.
- **Yang masih Fase 2b** (lihat TODO.md): animasi tekan; pilihan
  pemimpin human (HUD hanya nama army — `leaderId` engine adalah tipe
  AI 0-2, bukan pemimpin bernama); simpan/muat F5/F9 belum diuji
  end-to-end (baru save/load engine-nya).

Bukti: `aow_headless` menjalankan 29 self-test event cheat + routing
(tanpa jendela) + 13 self-test mod-cheat + 84 self-test engine baru
+ 13 self-test shell tap-driver (total **189/189**), dan menulis
`out/map_cheat.png` (toggle + keypad terlihat saat mode ON) serta
`out/shell_*.png` (render live tiga fase).

## Struktur kode

```
cpp/
  CMakeLists.txt
  BUILD.md            (file ini)
  TODO.md             (yang belum dikerjakan — Fase 2b)
  mods/               (mod contoh)
  out/                (map.png + map_cheat.png + run.log hasil headless)
  src/
    json.h/.cpp       parser JSON minimal (vendored, tanpa nlohmann)
    game_data.h/.cpp  loader + validasi data pack
    mod_loader.h/.cpp mod loader (§4 REWRITE-DESIGN.md)
    app_init.h/.cpp   startup bersama headless + SDL
    input.h/.cpp      event input abstrak + CheatInput + router ketukan
    shell_game.h/.cpp tap driver: engine hidup di shell SDL (Fase 2b)
    main_headless.cpp smoke test + screenshot + self-test
    main_sdl.cpp      jendela SDL2 interaktif (playable shell)
    gen/              terjemahan mekanis kelas decompile:
      glu_archive.*   h.X/h.Y/W + o.a/o.c/o.g (stream 119/185/187)
      fixed_math.*    g.java (fixed-point 6-bit, tabel sinus)
      save_state.*    l.java (state + serialisasi save/load)
      rules.*         e.java + predikat r.java
      win_objectives.* b.java (20 objektif menang)
      cheat_detector.* q.java (3 kode cheat, urutan dari data/cheats.json)
      ai_tables.h     d.java (tabel AI b/c + bobot fase + string AI)
      card_table.h    h.java ay (44 baris kartu, wildcard 42-43)
      game_engine.*   mesin game penuh Fase 2b (state machine, dadu,
                      kartu, AI, cheat, save/load; ~1.760 baris)
    engine_tests.*    tes engine + simulasi game penuh headless
    render/
      canvas.h/.cpp   pixel buffer + PNG (libpng) + font bitmap 3x5
      map_view.h/.cpp scene peta skema + picking + zoom/pan + UI cheat
```

## Self-test yang dijalankan `aow_headless`

- Save/load round-trip (l.java): serialize → deserialize → field sama;
  `continentCounts` dibangun ulang oleh `recomputeCounts()`; save ulang
  byte-identik.
- Rules (e.java): urutan trade-in 4,6,8,10,12,15,25,30,35; validasi set
  kartu (sama/beda/wildcard); reinforcement dasar + bonus benua; 79 edge;
  objektif 13 (18 wilayah ≥2 unit).
- Fixed-point (g.java): sin/cos di 0/64/128/192; sin 45° ≈ 45.
- Cheat (q.java): ketiga kode menyala; kunci salah me-reset matcher;
  kode 2 on lalu off.
- Cheat via event abstrak (input.h): 29 test — keypad K1..K5 diturunkan
  dari `cheats.json`; kunci diabaikan saat mode OFF; toggle ON/OFF;
  ketiga kode menyala lewat event `CheatKey`; urutan setengah jalan
  dibatalkan saat keluar mode; event pointer tidak menyentuh detektor.
- Mod-cheat (mod_loader.cpp): 13 test — mod contoh menambah kode id 3
  (K3 K3 K3, keypad tetap 5 tombol, `effect_spec` jump_to_state 138);
  mod sintetis meng-override teks cheat 1 tanpa mengubah kuncinya,
  menambah id 4, dan entri berkunci 2 / id lompat / tanpa id dilewati.
- Engine (game_engine.*, engine_tests.cpp): 84 test — newGame 14/14/14 +
  1 unit/wilayah + pool ronde pertama 7 (total 63); ronde pertama
  selesai; kartu (cheat 1 bagi 5, gate wajib-tukar, tukar pertama = 2,
  B = base + 4, +2 wilayah kartu, batas tangan 5); dadu (seri = penyerang
  kalah, 6 vs 1, 1 vs 6 — via fixed-dice hook); conquest + okupasi;
  tombol skip (battle -> move -> giliran AI); giliran AI selesai +
  maju ke pemain berikut; cheat 0 lompat ke 138 vs fast-forward; cheat 2
  rigged dice (penyerang selalu 6, bertahan tak pernah 6); cheat mod 3
  lompat ke 138; save/load round-trip field-per-field (44 baris deck) +
  g[] dibangun ulang (player 0 human, sisanya AI) + engine hasil load
  main 2 ronde lagi; **simulasi game penuh** (menang ronde 192 +
  deterministik + save/load ronde 5).
- Shell tap-driver (`shell_game.*`, engine_tests.cpp §13): 13 test —
  newGame + HUD non-kosong + tangan kosong; urutan keypad salah tidak
  menyala; ronde pertama selesai via tap; **satu game penuh lewat tap
  API** (seed 8675309 → pemain 0 menang objektif 11 ronde 7, 1
  eliminasi; replay deterministik); gate wajib-tukar ditegakkan;
  cheat 0/1/2 menyala via keypad + `fireCheat` (lompat ke 138 saat
  skip di giliran AI).
- Routing ketukan (`routePointerDown`, tanpa jendela): ketuk tombol
  CHEAT -> `CheatModeToggle`; ketuk K1/K5 -> `CheatKey` dengan mask yang
  benar; ketuk peta -> `PointerDown`; ketuk keypad saat mode OFF ->
  `PointerDown` (bukan `CheatKey`).
- `--verify-glu`: semua TOC `.glu` di `extracted/` ter-parse; widget/badge/
  marker cocok dengan `data/map.json` (termasuk quirk marker ke-57 yang
  tidak dibaca reader asli).

Exit code 0 = pack valid + semua self-test lulus. Bukan 0 = ada yang gagal
(lihat `out/run.log`).
