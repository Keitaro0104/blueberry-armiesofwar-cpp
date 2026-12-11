# Analisis Arsitektur — Armies of War (J2ME) untuk rencana port Android

- **Input:** `war_de_en_es_fr_it_pt_SonyEricsson_SatioU1.jar` (917.275 B, SHA-256 `4edaa22089fb3bc18307313a85e07e9d6905b4d9ab9f61a45c7b8f3d58eed829`), Armies of War v1.0.0, Glu Mobile LTD, MIDP-2.0/CLDC-1.0, build Sony Ericsson Satio U1, 6 bahasa di nama file (de/en/es/fr/it/pt).
- **Metode:** decompile dengan Vineflower 1.12.0 (jalur yang sama seperti analisis TNA/Bonk/Chuzzle). Hasil decompile: `decompiled/` — **20 kelas, total 22.957 baris** Java hasil decompile.
- **Status klaim:** bagian bertanda ✅ terverifikasi langsung dari source hasil decompile atau dari byte file; bagian bertanda ⚠️ masih dugaan/butuh bukti lanjutan. Tidak ada aset game asli yang disertakan di repo publik mana pun — ini catatan analisis lokal saja.

## 1. Game-nya apa

✅ **Strategy board game ala Risk, bukan arcade.** Ini terbaca langsung dari mesin state di `h.java` (`String[] b`, mulai `h.java:25`): fase giliran `ST_DISTRIBUTE_UNITS_*` (bagi pasukan), `ST_BATTLE_SELECT_SOURCE / ST_BATTLE_SELECT_DEST / ST_CONFIRM_BATTLE / ST_BATTLE_DICE_ROLL / ST_BATTLE_RESULT` (serang pakai dadu), `ST_MOVE_UNITS_*` (pindah pasukan), `ST_RECEIVE_CARD / ST_EXCHANGE_CARD` (kartu), `ST_AI_*` untuk semua fase yang sama versi AI, plus `ST_TUTORIAL_*` (tutorial terpandu, ~20 state), `ST_CHOOSE_YOUR_ARMY`, `ST_NEW_GAME_CONFIGURATION`, `ST_HISTORY_PRESENTATION`, dan mode multiplayer (`ST_NEW_MULTIPLAYER_GAME_CONFIGURATION`, `ST_CHOOSE_YOUR_ARMY_MULTIPLAYER`).

✅ **Peta = 6 benua.** `d.java` menyimpan tabel benua: `b` = 6 baris (satu per benua) berisi daftar wilayah + bonus, dan `c` = ID string nama benua/wilayah per benua. `b.java` berisi aturan kemenangan per wilayah: kasus 0–5 = "satu benua utuh masih punya wilayah musuh", kasus 6–11 = kombinasi benua, kasus 12+ = ambang jumlah wilayah (≥24) — jadi ada beberapa kondisi menang yang berbeda, bukan cuma "kuasai semua".

✅ **Dadu = `java.util.Random`.** `h.java:398` `cm = new Random(System.currentTimeMillis())`; lemparan dadu di `h.java:9087` (`cm.nextInt() % 6`) dan AI di `h.java:9147` memakai peluang persen (`% 100 < d.a[...]`). Tidak ada RNG kustom — port-nya tinggal pakai RNG standar.

## 2. Daftar kelas dan peran

| Kelas | File | Peran (terverifikasi) |
|---|---|---|
| `War` | `decompiled/War.java` (61 baris) | MIDlet + `Runnable`. Entry point; `startApp` menampilkan canvas `k` lewat `h.x()`; `pauseApp` → `h.d(true)`; `run()` menangani `platformRequest` (upsell/demo) dan `notifyDestroyed`. |
| `h` | `decompiled/h.java` (14.692 baris) | **Inti segalanya**: mesin state (149 kemunculan nama `ST_*`, 103 unik), game loop, loader resource `.glu`, string lokal (`Z(int)`), audio MIDI, RMS, input keyboard/sentuh, render, Glu framework (palet, sprite, archetype). Animasi memakai tabel keyframe `dQ`/`dR` (23 set, koordinat = `10 * readShort()`, `h.java:11208`). |
| `k` | `decompiled/k.java` (88 baris) | `Canvas` fullscreen + `Runnable` + `CommandListener`. Semua event diteruskan ke `h`: `paint` → `h.f(Graphics)`, `pointerPressed/Dragged/Released` → `h.z/B/A`, `keyPressed/Released/Repeated` → `h.d/K`, `sizeChanged` → `h.h(w,h)`. |
| `f` | `decompiled/f.java` (2.359 baris) | Layar/popup UI (switch besar per kode layar, `case -15/-14/...`); mengelola dua animasi `s` + teks judul `d`. |
| `c` | `decompiled/c.java` (1.567 baris) | Layar permainan / HUD: tabel rect sprite dadu & ikon (`a`, `b`), state pilihan pemain, string status. |
| `o` | `decompiled/o.java` (843 baris) | Data peta: 6 ID string nama pemain (`a`), **42 ID string nama wilayah (`b`)**, `c = {4, 9, 6, 7, 4, 12}` (ukuran 6 benua, total 42), `o` (42 ID resource), `e`/`f` (tabel 56 entri — ⚠️ pemakaiannya belum terlacak). |
| `r` | `decompiled/r.java` (677 baris) | Widget UI generik (kotak/panel): warna, posisi, anak `r[]`, field `s` (sprite animasi). |
| `d` | `decompiled/d.java` (737 baris) | Data benua & aturan AI per benua (lihat §1). |
| `l` | `decompiled/l.java` (281 baris) | **State permainan tersimpan**: singleton `l.a()`; `b()` reset (default 3 pemain? `D = 3`, `b = 2`); `a(DataOutputStream, int)` / `a(DataInputStream)` = serialisasi save game lengkap (pemain, wilayah, pasukan, kartu, 18 flag `h.an(...)`, giliran). |
| `e` | `decompiled/e.java` (288 baris) | Helper hitung wilayah/pasukan (`a(l, int)`, `b(r, int)`, `c(int)`). |
| `a` | `decompiled/a.java` (346 baris) | Renderer font kustom: tabel glyph dari resource (file font + `j` sprite), `drawChar` per karakter, tabel aksen Eropa (`čČžŽůŮřŘéÉàÀóÓçÇãÃáÁúÚíÍñÑâÂêÊîÎôÔûÛöÖèÈòÒüÜäÄõÕùÙìÌ`). |
| `j` | `decompiled/j.java` (117 baris) | Pembungkus `Image` dengan flag bit (lebar/tinggi dikode di `int b`, `drawRegion`/`drawImage`). |
| `s` | `decompiled/s.java` (337 baris) | Animasi sprite: frame dari `h.dR` (durasi per frame), `d(int)` majukan frame, `a(Graphics)` gambar. |
| `b` | `decompiled/b.java` (277 baris) | Nama & kondisi menang per wilayah (lihat §1). |
| `q` | `decompiled/q.java` (88 baris) | **Detektor kode rahasia/cheat**: 3 urutan tombol (`int[][] a` = kode key), sekali cocok memanggil `h.q = true`, `h.o(h.ad)` ×5, atau `h.M()`/`h.O()`. ✅ Efek ketiganya terpetakan penuh 2026-12-10 (lihat `data/cheats.json`): kode 0 = 3-6-9, lompat ke ringkasan giliran AI; kode 1 = 1-2-3, bagi 5 kartu; kode 2 = 6-6-6, dadu curang. |
| `g` | `decompiled/g.java` (104 baris) | Helper matematika (clamp/potong). |
| `n`, `p` | `n.java` (45), `p.java` (45 baris) | Struktur data kecil (list/penanda). |
| `i`, `m` | `i.java` (3), `m.java` (2 baris) | Interface kosong / penanda (`m extends i`). |

✅ Yang penting untuk port: hanya ada 20 kelas dan ~23 ribu baris — di antara Chuzzle (2 kelas / 10 ribu baris) dan TNA (25 kelas / 27 ribu baris). Tapi satu kelas (`h`, 14.692 baris) menampung framework Glu + mesin game sekaligus, jadi pekerjaan rename/rapikan terpusat di sana.

## 3. Layar & scaling — kabar baik untuk port Android

✅ **Tidak ada ukuran layar hardcoded.** Berbeda dengan Chuzzle (240×432 hardcoded), di sini `h.h(int w, int h)` (`h.java:8503`) mengambil ukuran canvas apa adanya (`aP = w`, `aO = h`, `aS/aR` = setengahnya) dan membuat double-buffer `Image.createImage(w, h)` bila perlu. `k` fullscreen, `sizeChanged` → `h.h`. Artinya layout game ini sudah dinamis terhadap ukuran layar — Satio U1 aslinya 360×640 portrait, tapi kodenya tidak mengunci angka itu.

⚠️ Ada jalur orientasi paksa: properti JAD `Glu-Force-Orientation` (`h.java:8369-…`) bisa memaksa landscape/portrait dengan swap lebar-tinggi — tapi di MANIFEST game ini properti itu **tidak ada**, jadi jalur itu tidak aktif di build ini. Yang aktif hanya default dinamis.

✅ **Loop utama ~10 ms + sleep adaptif.** `h.D()` (`h.java:8553`): tiap iterasi `am/dt` (update), `J` (input), `al` (animasi), lalu `repaint()` + `serviceRepaints()`; sleep `max(60, 100 - elapsed)` ms dari properti `Glu-Minimum-Delay` (default 60). Jadi tick logika ~10–16 Hz dengan render tiap frame — pola yang sama seperti GOW/Tribes (logika pelan, render cepat) dan gampang dipetakan ke SDL2.

✅ **Input polling + sentuh.** `k.pointerPressed/Dragged/Released` hanya mencatat posisi ke `h.z/B/A`; keyboard dipetakan lewat `Glu-Left/Right/Back-Key-Code` dan `Glu-Key-Trans` (tidak ada di manifest build ini → default). Jadi sentuh Android tinggal dipetakan ke tiga callback pointer itu, sama seperti Chuzzle.

## 4. Resource: format `.glu` (Glu Mobile)

✅ **Loader `h.X(int)` / `h.Y(int)` (`h.java:10905-…`) adalah format kontainer Glu, bukan file mentah.**

- ID resource dikode bit: bit atas memilih jenis (`.glu` / `.mid` / `.mp3` / `.mmf` / `.wav` / `.qcp` / `.ott`) dan nama file-nya `"/" + hex(id & 32767) + ext` — makanya file di JAR bernama `1.glu`, `2.glu`, `1a.glu`, `108.mid`, dst.
- File `.glu` yang diawali flag `0x8000`/`0x4000` adalah **agregat ber-TOC**: u16 flag, u16 jumlah entri, lalu daftar ID (u16, atau urut bila flag sekuensial) + daftar offset (u16, atau u32 bila flag `0x4000`). `Y()` membaca TOC itu dan `X()` mengambil satu entri dengan `skip` + baca.
- **10 file `.glu` ternyata PNG mentah** (magic `89 50 4E 47` di offset 0): `16b`, `1a2`, `1af`, `1d7`, `1d9`, `1db`, `208`, `22a`, `236`, `25d` — sprite/gambar yang disimpan tanpa kontainer.
- **7 file agregat berbagi TOC 305 entri yang sama** (`1`, `3`, `4`, `5`, `8`, `9`, `a` — masing-masing ~20–23 KB, ID entri identik, isi berbeda): ⚠️ kemungkinan besar paket per bahasa / per varian, tapi pemetaan file ↔ bahasa (de/en/es/fr/it/pt = 6 bahasa vs 7 file) **belum terverifikasi** — jangan ditebak dari nama file.
- **Agregat besar = sprite:** `2.glu` (235.229 B, 57 entri, 56 signature PNG di dalamnya, gambar palet 8-bit ukuran puluhan px) dan `7.glu` (105.649 B, 2 entri PNG). `c.glu` (165 entri) dan `f.glu` (12 entri) juga agregat sprite.
- ✅ **Data init terverifikasi dari `h.Y()` (`h.java:11117-…`)**, dibaca dari resource `50332303` (0x300028F): **46 palet, 17 pack, 448 gambar sprite, 1.333 tint, 1.540 image-sprite, 22 rect-sprite, 1.562 sprite total, 20 spritemap, 23 archetype.** Ini angka-angka yang dipakai `s`/`j` saat render — jadi sprite game ini sistematis (palet + tint + spritemap), bukan sekadar gambar lepas.
- ✅ **Skema ID resource** (terverifikasi dari `h.X`/`h.W`, `h.java:10832-10980`): bit `0x20000000` = anggota agregat; byte 2 (bit 16–23) = nomor agregat (nama file heksadesimal, mis. 28 → `1c.glu`) atau `0xFF` = agregat bahasa aktif (`dp[dr]`); 15 bit bawah = ID entri dalam agregat. Tipe `0x06000000` = ID yang dipetakan ulang lewat tabel lokal `dq`. **INIT_DATA** = ID `0x201c0105` → entri 261 agregat `1c.glu`: memuat tabel remap `dq`, daftar kode bahasa `dn`, nama bahasa `do`, dan nomor agregat per bahasa `dp`. Bahasa dipilih dari atribut JAD `Glu-Locale` (`h.c(String)`, `h.java:10855`).
- ✅ **Agregat 1 = string Italia** (terverifikasi dari byte): entri-entri berisi "Per gioco", "Avvia il", "Uscire e" — jadi `dp[dr]` untuk Italia = 1. Nomor agregat untuk 5 bahasa lain belum diekstrak.
- ✅ **Total 523 signature PNG** di semua agregat; gambar layar penuh 640×360 ditemukan di `2.glu` (2 buah) dan `7.glu` (1 buah) — ⚠️ apakah itu peta dunia, layar judul, atau latar, belum dipastikan dengan membuka gambarnya.
- ⚠️ **Belum dipecahkan:** isi tiap entri agregat (peta wilayah? teks? font?) — entri-entri di file 305-entri itu berisi data biner berpola (bukan teks UTF-8 polos), dan string game diambil lewat `h.Z(int)` yang membaca resource sebagai UTF-8, jadi teksnya tersebar sebagai resource bernomor, bukan satu file bahasa. Pemetaan ID string → arti butuh pembacaan `W()` (INIT_DATA: daftar nama + ID di `h.java:10829`, resource `538706181`) yang belum dikerjakan di analisis ini.

## 5. Audio — paling gampang sejauh ini

✅ **13 file MIDI standar, semua diawali `MThd`.** `108.mid` (204 B) sampai `22c.mid` (9.159 B), total 31.053 B. Diputar lewat `Manager.createPlayer(InputStream, "audio/midi")` (`h.java:8802-…`, `aJ(int)` memilih MIME dari bit ID: `.mid` → `audio/midi`, `.mp3` → `audio/mpeg`, selain itu WAV). Tidak ada format notasi misterius seperti `mb` di Chuzzle — semua musik/efek adalah MIDI biasa yang bisa dipakai ulang langsung di Android (via pemutar Java, pola yang sama seperti GOW).

⚠️ Pemetaan ID MIDI → momen pemakaian (musik menu, efek dadu, kemenangan) belum dipetakan; nama file-nya hanya nomor hex, bukan nama deskriptif.

## 6. Bahasa & teks

- Nama file JAR menyebut 6 bahasa: de, en, es, fr, it, pt. `h.c(...)` (`h.java:8369`) membaca properti `Glu-Locale` dari JAD/manifest — ⚠️ di MANIFEST build ini properti itu **tidak ada**, jadi bahasa default kemungkinan mengikuti locale HP (`ST_LANGUAGE` ada sebagai state awal).
- Font kustom `a.java` mendukung aksen Eropa Barat/Tengah (tabel `w` di atas) — teks Jerman/Prancis/Spanyol/Italia/Portugis dirender per glyph, bukan font sistem.
- ⚠️ Belum diverifikasi: bahasa mana yang jadi default, dan apakah 7 file agregat 305-entri itu paket bahasanya.

## 7. Simpanan

✅ **Dua jalur simpanan, keduanya terverifikasi di kode:**

- **Pengaturan** via RMS (`h.A()`/`h.B()`, `h.java:8490-…`): 512 byte, byte pertama boolean suara (`bY`), lalu data pengaturan; `RecordStore` dibuka lewat `aO(int)` + `m/a` (`h.java:9468-…`).
- **Save game** via `l.a(DataOutputStream)` / `l.a(DataInputStream)` (`l.java:115/181`): menulis pemain, wilayah, pasukan, kartu, 18 flag, giliran, dan posisi — format biner berurutan, bisa dipetakan 1:1 ke file di Android.
- ⚠️ Nama record store dan isi persis tiap slot save belum dipetakan ke baris spesifik (pola `aO` + nomor slot).

## 8. Estimasi jujur pekerjaan tulis ulang ke C++ (model GOW Betrayal)

**Yang mudah / sudah jelas:**
- Game strategi berbasis state machine + giliran, bukan arcade real-time — logikanya (bagi pasukan, serang dadu, pindah, kartu, AI) terpisah rapi per state `ST_*` dan bisa ditulis ulang state demi state, lalu diuji satu fase demi satu fase.
- Layar dinamis (tidak hardcoded) — scaling ke HP modern hampir gratis: canvas mengikuti ukuran, double-buffer dibuat ulang saat resize.
- Audio 100% MIDI standar — tidak ada format notasi yang harus dipecahkan (bandingkan `mb` Chuzzle).
- RNG standar, input polling + sentuh sudah ada di aslinya.
- Save game formatnya serial biner sederhana di `l.java`.

**Yang berisiko / tidak jelas:**
- **Framework Glu di `h.java` (14.692 baris):** palet + tint + spritemap + archetype (46/1.333/20/23) adalah sistem render sprite yang harus dipahami dulu sebelum sprite bisa digambar ulang — ini pekerjaan terbesar, bukan logika Risk-nya. Alternatif pragmatis: ekstrak PNG hasil akhir dari agregat (`2.glu`/`7.glu` + 10 PNG mentah) dan gambar langsung, lewati sistem tint/palet.
- **Format `.glu` agregat:** TOC-nya sudah terpecahkan (`Y()`), tapi isi tiap entri (peta, teks, font, data wilayah) belum dipetakan — termasuk 7 file 305-entri yang kemungkinan paket bahasa. Tanpa ini, teks & peta belum bisa direproduksi. Secara khusus: **adjacency + koordinat wilayah belum ditemukan di mana pun** (lihat §8) — ini penentu layak-tidaknya port peta.
- **AI:** ada di state `ST_AI_*` + peluang di `d.java`/`h.java:9147`, tapi strategi AI per fase belum ditelusuri — port yang "terasa sama" butuh ini.
- **Nama ter-obfuscate:** semua field/method satu huruf; `h` saja 14.692 baris — rename yang benar butuh membaca dengan konteks, seperti biasa.
- **Aturan detail:** rumus pasukan bonus per benua/wilayah, nilai tukar kartu, dan syarat menang per skenario (`b.java` kasus 0–19) sudah terlihat strukturnya tapi belum ditelusuri sampai angka pastinya.

**Yang masih butuh bukti sebelum klaim:**
- Pemetaan 7 file agregat 305-entri ↔ bahasa (baru Italia = agregat 1 yang terverifikasi).
- Isi entri agregat: mana peta, mana teks, mana font.
- **Data peta (pertanyaan terbuka terbesar): tabel adjacency wilayah dan koordinat layar tiap wilayah belum ditemukan.** Bukan di `a.java` (itu font bitmap — sempat diduga peta), bukan di `o.e`/`o.f` sejauh yang terlacak. Kemungkinan ada di entri biner salah satu `.glu` atau di array `h` — harus dipecahkan sebelum tulis ulang logika peta/AI.
- Tick rate pasti loop utama (jejak 60–100 ms, belum dikonfirmasi sebagai tick global).
- Efek 3 kode rahasia di `q.java`.
- Verifikasi runtime: semua di atas analisis statis — belum ada yang dijalankan (tidak ada emulator J2ME yang dipakai di analisis ini).

**Perkiraan kasar (bukan janji):** fondasi decompile sudah selesai; pekerjaan tulis ulang C++ + SDL2 + shell Android mengikuti pola GOW/Tribes diperkirakan **lebih besar dari Chuzzle tapi lebih kecil dari TNA** — Chuzzle 2 kelas/10 ribu baris vs ini 20 kelas/23 ribu baris, dengan satu kelas raksasa framework. Jalur ketidakpastian yang harus dipecahkan dulu: format entri `.glu` (peta + teks) dan sistem sprite Glu (palet/tint/spritemap) — sebelum menulis ulang render/logika.
