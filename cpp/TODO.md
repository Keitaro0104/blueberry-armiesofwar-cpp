# TODO — setelah Fase 2b (logika game penuh, 2026-12-10) + sambung SDL

Fase 2 adalah fondasi: boot, data pack, peta skema, mod loader. **Fase 2b
(logika game penuh) SELESAI 2026-12-10** — `src/gen/game_engine.*` +
`src/engine_tests.cpp`: build bersih 0 warning, self-test headless
**189/189 lulus** (92 fondasi + 84 Fase 2b + 13 shell tap-driver),
simulasi game penuh 3 pemain berakhir dengan pemenang (ronde 192,
objektif 13; replay deterministik; save/load ronde 5 bersih). Yang di
bawah ini masih BELUM ada dan tidak boleh diklaim sudah jalan.

## Mesin game (h.java — 14.692 baris, dikerjakan per irisan)

- [x] State machine inti (SELESAI 2026-12-10): setup game baru (o.a +
      ronde pertama state 152/160), fase distribute / attack / move /
      cards, giliran AI (state 127–138 + aI()), state 138 (AI turn
      summary). Bukti: simulasi headless end-to-end (setup -> distribute
      -> attack -> move -> cards -> giliran AI -> cek menang).
      SISA: menu utama, layar setup (ST_NEW_GAME_CONFIGURATION sebagai UI),
      tutorial, multiplayer (cabang H=true belum diimplementasikan —
      engine selalu single-player, `humanPlayers` dari `newGame()`).
- [x] Pertempuran (SELESAI 2026-12-10): perbandingan dadu + korban
      TERLACAK — dadu diurutkan menurun, dibandingkan pairwise, seri
      (penyerang <= bertahan) membuat PENYERANG kehilangan unit
      (h.java:9129–9133, cj[0]=kerugian penyerang, cj[1]=bertahan).
      Penyerang min(unit-1,3), bertahan min(unit,3). Dadu curang gg
      (penyerang selalu 6, bertahan 0–4). Auto-resolve AI h.j
      (bertahan kalah dengan peluang a[E]% = 37/42/48). Okupasi,
      eliminasi + reassignment objektif (b.b) terimplementasi.
      SISA RUNTIME: eliminasi pemain TIDAK terjadi di ketiga game
      simulasi, jadi jalur eliminasi/reassignment belum teruji runtime
      (hanya terimplementasi + tercatat di log sim bila terjadi).
- [x] Kartu (SELESAI 2026-12-10): bagi kartu h.o (tangan menyimpan ROW
      deck, bukan id kartu), batas tangan 5, set 3-sama ATAU 3-beda +
      wildcard tipe 3, nilai tukar e.d/e.c — termasuk quirk tukar
      pertama game = 2 (e.d dihitung SEBELUM r++), +2 untuk wilayah
      kartu yang dimiliki (state 106), wajib tukar saat tangan penuh
      (state 126). Deck 44 baris (h.m). Self-test: nilai tukar,
      gate wajib-tukar, batas tangan.
- [x] AI d.java (SELESAI 2026-12-10): tabel b (phase lists) dan c
      (string id -> daftar wilayah d[benua][slot], 19 dari 42 wilayah)
      dipetakan ke state AI; d.e/d.f/d.g/d.h/d.i + target benua d.h
      (cabang hunt 90% / vendetta / switch objektif / override fokus);
      giliran AI penuh via `runAiTurn(onStep)`. Quirk direproduksi
      setia: bonus benua ganda AI (B via e.d + d.b di d.e) dan bug
      sort o.b (slot 5 = count benua 4) — keduanya BUTUH runtime
      check vs game asli (lihat `data/rules.json` _todo).
- [x] l.java extraRows (SELESAI 2026-12-10): `load()` membaca 44 baris
      deck; save/load round-trip terverifikasi field-per-field
      (termasuk deck + tangan); `g[]`/RNG tidak diserialisasi — load
      membangun ulang g[] sebagai player 0 human, sisanya AI (sesuai
      aslinya); `humanPlayers` adalah setting sesi, bukan save state.
      BUG YANG DITEMUKAN TES: `load()` sempat membangun g[] dari
      `humanPlayers` hasil reset (2) sehingga player 1 ikut jadi human
      setelah reload — diperbaiki 2026-12-10.
- [x] Penyambungan engine ke `aow_sdl` (SELESAI 2026-12-10): `main_sdl.cpp`
      menjalankan `GameEngine` lewat `ShellGame` (tap driver): newGame
      default 3 pemain / 1 human / difficulty 0 (CLI `--players /
      --humans / --difficulty / --seed`), tap per fase (distribute +1,
      battle pilih-serang-okupasi, move, tukar kartu via slot + TUKAR),
      HUD (fase, pemain, reinforcement, kartu, dadu terakhir,
      objektif, status cheat), MapView menggambar STATE ENGINE (pemilik
      + unit + highlight battle), giliran AI satu per tick via
      `runAiTurn(onStep)` dengan render + pompa event tiap langkah
      (300 ms, 40 ms saat fast-forward), efek cheat lewat
      `fireCheat` (bukan log-only), tombol aksi fase (SELESAI / AKHIRI
      SERANG / AKHIRI GILIRAN / SKIP), simpan/muat F5/F9
      (`aow_save.bin`). Bukti: self-test **189/189** termasuk 13 cek
      shell — satu game penuh lewat tap API (seed 8675309: pemain 0
      menang objektif 11 "Conquer Asia and South America" ronde 7,
      1 eliminasi; replay deterministik), gate wajib-tukar ditegakkan,
      ketiga cheat menyala via keypad; dummy driver 58 tick + exit
      bersih; screenshot live `out/shell_distribute.png`,
      `out/shell_exchange.png`, `out/shell_battle.png` dilihat langsung.
      SISA: menu setup / tutorial / multiplayer (di luar irisan ini);
      simpan/muat shell (F5/F9) belum diuji end-to-end — baru
      save/load engine-nya yang teruji; pilihan pemimpin human belum
      ada (lihat bawah); uji di layar nyata + HP Android belum.
- [ ] Pilihan pemimpin human + highlight potret pemain aktif: engine
      `leaderId` adalah TIPE AI (0-2, tabel d.java) BUKAN pemimpin
      bernama — human = -1 — jadi HUD shell hanya menampilkan nama
      army ("BLUE ARMY", tanpa " - ?") dan strip potret TIDAK
      di-highlight (highlight lama sempat memakai leaderId sebagai
      indeks potret: salah — tipe 0-2 akan menyorot 3 potret pertama
      apa pun army-nya; sudah dihapus 2026-12-10). Pemetaan
      pemimpin-bernama <-> army belum terverifikasi dari decompile;
      jangan ditebak. Milik menu setup (ST_NEW_GAME_CONFIGURATION).
- [ ] Simpan/muat shell (F5/F9): wrapper file `aow_save.bin` belum
      diuji end-to-end (baru save/load engine-nya yang teruji di sim).
      Perilaku engine yang berlaku: `load()` mereset
      `pendingOccupation_` — save yang dibuat di antara takluk dan
      okupasi akan me-restore wilayah taklukan dengan 0 unit (tidak
      crash; wilayah tetap milik penyerang). Perlu keputusan: apakah
      itu perlu diperbaiki di format save (Fase 2b) atau dibiarkan.
- [ ] Render asli: sistem sprite Glu (palette + tint + spritemap + frame
      fN) untuk merakit artwork peta dari sprite, bukan skema titik-garis.
      Font asli (a.java) menggantikan font bitmap 3x5.
- [ ] Audio: 13 MIDI via SDL_mixer (atau backend lain); mapping
      Manager.createPlayer (h.java:8824).
- [ ] Input sentuh (canvas k): pointerPressed/Dragged/Released sudah
      jadi event abstrak (`PointerDown/Move/Up`); yang belum: gestur
      (tap vs drag panjang, multi-sentuh) dan ukuran target sentuh.
      TIDAK ADA pemetaan keyboard ke cheat — Glu-Key-Trans sudah tidak
      relevan (keputusan user 9 Des: keypad sentuh mengirim mask
      langsung; lihat "Input cheat" di bawah).
- [ ] Peta membungkus horizontal (o.a(): `x += g / -= g`) — skema saat ini
      tidak membungkus.
- [x] Efek cheat 0 (h.q, h.java:5444) — TERPETAKAN PENUH 2026-12-10
      DAN TERSAMBUNG KE MESIN (Fase 2b): h.q hanya ditulis q.a()
      (toggle tiap 3-6-9) dan hanya dibaca di az() h.java:5444. Selama
      giliran AI (g()==false), tombol skip ("+" softkey, bit 22/4194304):
      q=true -> langsung lompat ke ST_AI_TURN_SUMMARY (138, F=false);
      q=false -> v=true, fast-forward giliran AI + popup "PROCESSING..."
      (-15). Di giliran manusia cheat 0 tidak berpengaruh. Koreksi
      catatan lama: cabang q=false BUKAN quit-to-menu dan BUKAN save —
      a(l.a()) hanya reset widget UI. Detail + tombol fisik (3-6-9 /
      1-2-3 / 6-6-6) ada di data/cheats.json (generator:
      tools/glu2pack.py build_cheats). Penyambungan: `GameEngine::fireCheat`
      + `pressSkipKey()` + `runAiTurn()` memeriksa `aiJumpToSummary_` tiap
      langkah; self-test: lompat ke 138 (hanya langkah "exchange" yang
      jalan) + fast-forward tanpa lompat. Efek cheat 1 (bagi 5 kartu) dan
      2 (rigged dice) juga tersambung; ketiganya teruji di sim (cheat 1
      sekali, cheat 2 sekali, cheat 0 di giliran AI pertama).
- [ ] Tabel atan internal g.java (field b/c/d/e, 1024 byte) — diterjemahkan
      kalau ada pemanggil di h.java.
- [ ] r.java tabel K (7 baris, tidak dipakai) dan arti byte z (0–3) di
      widget: tetap belum dipetakan — jangan ditebak.
- [ ] Marker 187.glu: identitas visual 56 marker (sprite o.e/o.f) belum
      dipetakan; asal skala badge belum dipetakan.
- [ ] Posisi label benua (fl[0..11], h.java:6621–6644) belum dipetakan.

## Input cheat (lanjutan — jalur event sudah benar di Fase 2)

- [ ] Keypad lengkap (polish): tombol ramah sentuh SELESAI 2026-12-09
      (toggle 108×46 + 5 tombol 100×46, pitch 52 — self-test 2 cek baru
      mengunci >= 44 px; screenshot `out/map_cheat.png` diperbarui).
      Sisa: animasi tekan/lepas, label urutan per kode yang lebih jelas,
      panel tidak menutupi wilayah peta (saat ini overlay di kanan atas).
- [x] Mod-loader untuk `cheats.json`: SELESAI 2026-12-10 — mod bisa
      menambah kode cheat (id baru = pack size, kunci tepat 3 mask) atau
      meng-override field cheat yang sudah ada; keypad dibangun ulang
      dari daftar cheat hasil mod (`cheatKeysFromPack`); mod contoh
      `mods/contoh-cheat-baru/` menambah kode id 3 (K3 K3 K3, memakai
      mask yang sudah ada jadi keypad tetap 5 tombol); self-test kini
      **176/176** (13 cek baru: tambah id, override teks, skip entri
      berkunci 2 / id lompat / tanpa id).
- [x] Efek mesin untuk kode cheat mod (id 3+): SELESAI 2026-12-10 —
      format `effect_spec` di `cheats.json` (`CheatEffectSpec`,
      `src/game_data.*`): `toggle_flag` (flag `"q"`), `deal_cards`
      (count ≥ 1), `toggle_rigged_dice`, `jump_to_state` (state 138
      saja), `none`. Kode asli: 0 = toggle_flag q, 1 = deal_cards 5,
      2 = toggle_rigged_dice. Mod contoh `contoh-cheat-baru/` id 3 =
      jump_to_state 138 (teruji: giliran AI langsung ke summary).
      Mod loader memvalidasi `effect_spec` sebelum menerapkan override;
      spes rusak membuat entri dilewati + tercatat di log. Lihat
      REWRITE-DESIGN.md §6 untuk format lengkap.

## Mod loader (lanjutan)

- [ ] Override sprite per ID (ganti PNG pemimpin/peta) — saat ini hanya
      path portrait yang bisa diganti, file-nya harus disediakan mod.
- [ ] Override audio per ID (ganti MIDI).
- [ ] Override map baru (v2): peta/level baru penuh setelah data peta
      baru bisa dibuat (butuh converter balik map.json -> 119.glu).
- [ ] Validasi mod terhadap skema (field tak dikenal diperingatkan, bukan
      diam-diam diabaikan).

## Verifikasi yang masih terbuka

- [ ] Jalur eliminasi + reassignment objektif (b.b) di runtime:
      terimplementasi di engine; eliminasi SUDAH terjadi sekali di
      game shell seed 8675309 (1 eliminasi, game lanjut sampai menang,
      invarian terjaga) — tapi asersi reassignment-nya (+14 untuk
      objektif yang menarget slot tereliminasi, `eliminatedFlag` l.d
      untuk pemain human) BELUM ditulis. Butuh satu game di mana
      pemain human mengeliminasi lawan yang menjadi target objektif
      pemain lain, lalu cek kedua nilai itu.
- [ ] Runtime check vs game asli (lihat `data/rules.json` _todo):
      bonus benua ganda AI + bug sort o.b — bandingkan satu giliran AI
      panjang di game asli dengan engine.
- [ ] Uji `aow_sdl` di layar nyata (bukan dummy driver): klik, zoom,
      pan, dan tampilan teks pada 1280×720. Dummy driver teruji
      2026-12-10 (58 tick, exit bersih); render live tiga fase sudah
      dilihat lewat screenshot `out/shell_*.png` (bukan layar nyata).
- [ ] Uji di HP Android (build NDK + SDL2 Android) — di luar Fase 2.
- [ ] Bandingkan render skema dengan screenshot game asli (posisi badge
      dan marker) — residu fit ±9 px perlu dikonfirmasi visual.
