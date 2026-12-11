# Desain Rewrite C++ — Armies of War (moddable sejak awal)

- **Input:** `war_de_en_es_fr_it_pt_SonyEricsson_SatioU1.jar` (Glu Mobile, 2010), hasil decompile Vineflower 1.12.0 — 20 kelas, 22.957 baris. Analisis lengkap: `ANALYSIS.md`. Mod pemimpin: `LEADER-MOD.md`.
- **Status klaim:** ✅ = terverifikasi dari source hasil decompile / byte file; ⚠️ = belum terbukti. Ini dokumen desain — belum ada kode yang ditulis.

## Jawaban singkat atas pertanyaan user

**Bisa — dan paling murah dibangun sekalian saat rewrite, bukan ditempel belakangan.** Triknya satu: di versi C++, semua yang bisa diubah dipisah dari mesin game dan dibaca dari file luar (JSON + PNG) saat game jalan. Modding = mengedit file itu, tanpa compile ulang. Kalau moddability ditempel setelah rewrite selesai, semua konstanta sudah terlanjur jadi angka di kode C++ dan harus dibongkar lagi satu per satu.

## 1. Prinsip desain

1. **Engine vs data.** Engine C++ hanya berisi: mesin state (`ST_*`), dadu, kartu, AI, renderer, audio, save/load. Semua isi game (peta, pemimpin, teks, sprite, angka balance) tinggal di file data. ✅ Engine tidak boleh berisi satu pun konstanta isi game.
2. **BYO-JAR, seperti Tribes/FreeSO.** JAR asli tidak pernah dibundel. Converter satu kali mengekstrak JAR milik user menjadi *data pack* terbuka (JSON + PNG + MIDI). Repo publik hanya berisi engine + converter + format data.
3. **Mod = override per ID, bukan edit file dasar.** Mod tidak pernah menyentuh data pack asli; mod menimpa entri tertentu berdasarkan ID-nya. Mod yang rusak dimatikan dengan pesan jelas, bukan crash diam-diam.
4. **Format mod = format yang dipakai game sendiri.** Tidak ada SDK khusus: modder mengedit file yang sama dengan yang dibaca game. Dokumentasi format tinggal di repo (`MOD-FORMAT.md`, mengikuti pola Tribes).
5. **Jujur soal batas.** Yang bisa di-mod adalah konten + balance. Logika baru (fase baru, jenis kartu baru, AI baru) tetap butuh ubah kode.

## 2. Arsitektur

```
┌─────────────────────────────────────────────────────┐
│ Shell: SDL2 (Windows/Linux) / SDL2 + Java tipis     │
│ (Android, pola Tribes: 1 file Java MIDI + storage)  │
├─────────────────────────────────────────────────────┤
│ Engine C++ (tidak berisi data game):                │
│  state machine ST_* · dadu · kartu · AI · render    │
│  audio MIDI · save/load · input (keyboard/sentuh)   │
├─────────────────────────────────────────────────────┤
│ Data pack (hasil converter, dari JAR user):         │
│  map.json · leaders.json · armies.json ·            │
│  strings.json · sprites/*.png · audio/*.mid         │
├─────────────────────────────────────────────────────┤
│ Mod loader: mods/<nama>/ — override per ID di atas  │
│ data pack, sesuai urutan aktif. Validasi + log.     │
└─────────────────────────────────────────────────────┘
```

- Tick logika ~10–16 Hz + render tiap frame (pola asli `h.D()`, sama seperti Tribes) — logika pelan, render cepat.
- Layar dinamis sejak awal: ✅ ukuran tidak hardcoded di aslinya (`h.h(w,h)`), jadi engine memakai ukuran canvas apa adanya; Satio asli 360×640 portrait, HP modern tinggal mengikuti.
- Audio: 13 MIDI standar dipakai ulang langsung (✅ semua `MThd`, total 31.053 B) — tidak ada format notasi yang harus dipecahkan.

## 3. Format data pack (hasil converter)

Satu folder `data/` hasil konversi `.glu` → format terbuka. Contoh isi (nama/ID memakai data asli yang sudah terverifikasi):

**`map.json`** — 42 wilayah, 6 benua (`o.c = {4, 9, 6, 7, 4, 12}`), kondisi menang `b.java` sebagai data:
```json
{
  "continents": [
    {"id": 0, "name_id": 631, "bonus": 5, "territories": [0, 1, 2, 3]}
  ],
  "territories": [
    {"id": 0, "name_id": 98, "continent": 0, "x": 120, "y": 200,
     "neighbors": [1, 5, 9]}
  ],
  "win_conditions": [
    {"type": "continent_control", "continents": [0, 1]},
    {"type": "territory_count", "min": 24}
  ]
}
```
⚠️ `neighbors` (adjacency) dan `x`/`y` (koordinat layar tiap wilayah) adalah **data yang belum ditemukan di mana pun** — bukan di `a.java`, bukan di `o.e`/`o.f` sejauh terlacak. Kemungkinan ada di entri biner salah satu `.glu`. Ini dependensi terbesar desain ini (lihat §7).

**`leaders.json`** — ✅ sudah terlacak penuh (`ir[]`, `h.java:734`):
```json
[
  {"slot": 0, "name_id": 272, "name": "John McArthur",
   "portrait": "sprites/leaders/mcarthur.png",
   "portrait_small": "sprites/leaders/mcarthur_small.png"},
  {"slot": 1, "name_id": 571, "name": "Maria Lopez",
   "portrait": "sprites/leaders/lopez.png",
   "portrait_small": "sprites/leaders/lopez_small.png"}
]
```
Slot 2–5: Friedrich Schneider (628), Abdul-Aalim (349), Katerina Sokolova (396), Rong Yong (326). Nama identik di ketujuh bahasa (kecuali aksen María López di es/ptbr). Potret: ✅ `it[]`/`iu[]` (`h.java:736-737`), dua PNG per pemimpin di `2.glu` — `it` 210×120 (entri 587/380/294/388/312/578), `iu` tegak ~120×210 (404/299/598/540/592/653), urutan slot sama.

**`armies.json`** — ✅ `is[]`, `h.java:735`: Blue / Green / Black / Yellow / Red / White Army (nama + warna + pola).

**`strings.json`** — per bahasa (en/fr/it/de/es/pt/ptbr). Pemetaan bahasa dari INIT_DATA entri 261 di `1c.glu`: en=9.glu, fr=4.glu, it=1.glu, de=3.glu, es=a.glu, pt=5.glu, ptbr=8.glu. ⚠️ 7 file agregat berbagi TOC 305 entri identik — pemetaan file ↔ bahasa baru Italia (=1) yang terverifikasi dari byte; sisanya dari INIT_DATA, belum dicek satu per satu.

**`sprites/`** — PNG hasil ekstrak: 10 file `.glu` PNG mentah + isi `2.glu` (56 PNG) + `7.glu`. ⚠️ Sistem sprite Glu (46 palet, 1.333 tint, 20 spritemap, 23 archetype) adalah risiko rewrite terbesar. Keputusan pragmatis desain ini: **lewati sistem tint/palet — ekstrak PNG hasil akhir dan gambar langsung.** Kalau satu sprite ternyata hanya benar bila di-tint saat runtime, itu ketahuan di fase uji render dan ditangani per kasus.

**`audio/`** — 13 `.mid` apa adanya + peta ID → momen (menu, dadu, menang — ⚠️ pemetaan ini belum dikerjakan).

**`rules.json`** — angka balance sebagai data, bukan konstanta kode: jumlah dadu penyerang/bertahan, nilai tukar kartu, rumus pasukan bonus per benua/wilayah, tabel peluang AI (`h.java:9147`, `% 100 < ...`) dan tabel AI per benua (`d.java` `b`/`c` — ⚠️ arti pastinya belum ditelusuri sampai angka).

## 4. Mod loader

```
mods/
  contoh-pemimpin-baru/
    mod.json            ← nama, versi, deskripsi, game yang ditarget
    leaders.json        ← hanya entri yang diubah, keyed by slot
    sprites/leaders/    ← PNG pengganti, nama file = yang ditimpa
  peta-baru/
    mod.json
    map.json            ← peta lengkap (v2, setelah §7 terpecahkan)
    sprites/map.png
  strings-id-baru/
    mod.json
    strings.json        ← hanya string yang diubah, keyed by ID
```

- **Override per ID.** Mod berisi delta, bukan salinan seluruh data pack. Contoh: mod pemimpin hanya berisi 6 entri `leaders.json` + 12 PNG — bukan 1.500 string.
- **Urutan load:** data pack → mod aktif sesuai urutan (mod yang belakangan menimpa yang lebih dulu). Konflik dua mod pada ID yang sama: yang terakhir menang, dan dicatat di log.
- **Validasi saat load:** skema JSON dicek; referensi putus (mis. `portrait` menunjuk file yang tidak ada, `neighbors` menunjuk wilayah yang tidak ada) = mod dimatikan + baris log yang menyebut file, ID, dan alasan. Tidak ada crash diam-diam, tidak ada fallback senyap ke data asli tanpa jejak.
- **Log:** setiap override dicatat (`MOD: <nama-mod> leaders slot 2: "Friedrich Schneider" -> "..."`), mengikuti pola `tribes-log.txt` di Tribes.
- **Tidak ada scripting di v1.** Mod = data. Logika baru tetap butuh kode (lihat §5).

## 5. Apa yang bisa di-mod

| Kategori | v1 (sejak awal) | v2 (setelah §7) | Tidak bisa (butuh kode) |
|---|---|---|---|
| Pemimpin | ✅ nama, potret, pasukan | — | — |
| Pasukan | ✅ nama, warna | — | — |
| Teks | ✅ semua string per bahasa | — | — |
| Sprite | ✅ ganti PNG apa pun per path | — | — |
| Audio | ✅ ganti MIDI per nama | — | — |
| Balance | ✅ dadu, kartu, bonus, peluang AI | — | — |
| Kondisi menang | ✅ sebagai data (`b.java` kasus 0–19) | — | — |
| Statistik negara/wilayah | ✅ bonus benua, unit awal, ambang menang (`map.json` + `rules.json`) | — | — |
| Cheat | ✅ 3 kode asli `q.java` dipertahankan sebagai data (`cheats.json`); mod bisa tambah cheat sendiri | — | — |
| Peta | ⚠️ ganti nama/bonus wilayah | ✅ peta baru lengkap (adjacency + gambar) | — |
| Aturan | — | — | ❌ fase baru, jenis kartu baru |
| AI | — | — | ❌ strategi AI baru (angka boleh) |

## 6. Contoh mod pertama: ganti pemimpin

Ini mod yang user minta — di versi C++ jadi contoh paling sederhana, bukan pekerjaan `.glu` lagi:

1. Salin folder `mods/contoh-pemimpin-baru/` dari template.
2. Edit `leaders.json`: ganti 6 `name` (boleh beda panjang — string agregat aslinya UTF-8 mentah tanpa prefix panjang, dan di C++ tidak ada batasan itu sama sekali).
3. Taruh 12 PNG potret baru (6 lanskap 210×120 + 6 tegak ~120×210, dimensi mendekati aslinya).
4. Aktifkan mod, jalankan — log mencatat 6 override. Selesai; tidak ada rebuild, tidak ada TOC yang dihitung ulang, tidak ada signing.

Bandingkan dengan mod JAR J2ME-nya (LEADER-MOD.md): ganti 6 entri di ketujuh agregat bahasa + bangun ulang TOC (9.glu punya 4 entri kosong ber-offset sama, 2.glu memakai offset 32-bit) + repack + uji di J2ME Loader. Mod C++ menghilangkan seluruh langkah itu.

**Statistik negara & cheat (permintaan user 9 Des).** "Negara" di game ini = wilayah/benua: bonus per benua, jumlah unit awal, dan ambang syarat menang semuanya sudah data di `map.json` + `rules.json` (§3) — mod tinggal ubah angkanya, tanpa sentuh kode. Cheat: aslinya sudah ada — `q.java` adalah detektor 3 urutan tombol (ketiga efeknya ✅ terpetakan penuh 2026-12-10, lihat `data/cheats.json`: kode 0 = 3-6-9 lompat ke ringkasan giliran AI, kode 1 = 1-2-3 bagi 5 kartu, kode 2 = 6-6-6 dadu curang). Di versi C++, cheat dipertahankan dan dijadikan data (`cheats.json`: urutan tombol → efek), jadi mod bisa menambah cheat sendiri tanpa ubah kode. **Format efek (`effect_spec`, sejak Fase 2b 2026-12-10):** setiap entri cheat membawa `effect_spec` yang dibaca `GameEngine::fireCheat()` — `{"kind": "toggle_flag", "flag": "q"}` (kode 0, flip h.q), `{"kind": "deal_cards", "count": 5}` (kode 1), `{"kind": "toggle_rigged_dice"}` (kode 2, flip gg), `{"kind": "jump_to_state", "state": 138}` (lompat ke ringkasan giliran AI — dipakai mod contoh id 3), atau `{"kind": "none"}`. Format ini HARUS bisa menyatakan lompatan state (pakai kode 0 sebagai template), bukan sekadar on/off — itu syarat yang diputuskan saat pemetaan kode 0. Mod loader memvalidasi `effect_spec` sebelum menerapkan override; spes yang rusak membuat seluruh entri dilewati + tercatat di log. Generator: `tools/glu2pack.py build_cheats`.

**Input cheat di versi sentuh (keputusan user 9 Des).** Game-nya full touch, jadi urutan tombol fisik `q.java` tidak bisa ditekan langsung. Solusi: satu tombol toggle on/off yang khusus untuk input cheat — saat ON, muncul panel/keypad cheat yang mengirim urutan tombol yang sama (mask bit yang sama di `cheats.json`) ke detektor `q.c()`; saat OFF, kembali ke permainan normal. Tombol ini hanya untuk input cheat, tidak ada fungsi lain. Detektor cheat-nya sendiri tidak berubah (cocokkan urutan, salah satu tombol → reset). Konsekuensi arsitektur: input cheat harus berupa event abstrak (bukan kode keyboard yang di-hardwire), supaya keypad sentuh dan keyboard PC bisa sama-sama mengumpan detektor yang sama. Kabar baik: aslinya sudah punya input pointer (`k.pointerPressed/Dragged/Released` → `h.z/B/A`), jadi sentuh memang jalur input asli game ini, bukan tambahan. **Implementasi Fase 2 (9 Des):** `cpp/src/input.h` — `InputEvent` (`PointerDown/Move/Up`, `CheatKey` bermask mentah, `CheatModeToggle`), `CheatInput` (satu-satunya konsumen `CheatKey`; kunci diabaikan saat mode OFF), `routePointerDown()` (satu-satunya penentu arti ketukan); tombol toggle + keypad di `cpp/src/render/map_view.*` (tombol K1–K5 diturunkan dari `cheats.json` yang dimuat, bukan hardcoded); detektor `CheatDetector` dibangun dari `cheats.json`; TIDAK ADA jalur keyboard ke detektor (tombol 1–5 sengaja tidak berbuat apa-apa). Bukti: 29 self-test event + routing di `aow_headless` (77/77 lulus) + `cpp/out/map_cheat.png`. Keypad lengkap (tombol ramah sentuh, animasi, dukungan mod untuk `cheats.json`) adalah Fase 2b — lihat `cpp/TODO.md`.

## 7. Urutan kerja (Fase 0–3)

**Fase 0 — Pecahkan data peta ✅ SELESAI 2026-12-09 (terverifikasi penuh).** Bukti di `MAP-DATA-FINDINGS.md` + `map.json` (sudah dicek ulang: 42 wilayah, 79 edge, simetris penuh, 0 tautan asimetris). Adjacency dari `119.glu` (1.140 B, dibaca `o.a()`): count=42, per record `[wilayah, benua, z, X, Y, jlen, jlen×tetangga]`, konsumsi byte 1140/1140 tepat; pemakaian runtime `h.D(int,int)` membuktikan `r.j[]` = tetangga (cek serangan). Koordinat dua tabel: posisi widget ruang peta 2608×1121 (`119.glu`) + posisi badge angka pasukan (`185.glu`, 337 B = 1+42×8 tepat). Header peta `187.glu`: g=2608, h=1121 + 56 marker sprite. Nama 42 wilayah ter-resolve dari agregat 9.glu (peta Bumi gaya Risk). Pemetaan bahasa SOLVED dari INIT_DATA (1c.glu entri 261): en=9, fr=4, it=1, de=3, es=a, pt=5, ptbr=8. Inventaris .glu lengkap (68 file) + koreksi parser (TOC = pasangan terjalin (id, offset)). Masih terbuka (§10 dokumen): asal-usul persis ruang badge (tidak memblokir), identitas visual 56 marker, arti byte `z`, isi entri agregat sequential, entri 1c.glu 256/259/260, file font, efek 3 kode cheat, posisi label benua.

**Fase 1 — Converter + data pack ✅ SELESAI 2026-12-09 (terverifikasi ulang langsung).** Converter `tools/glu2pack.py` (1.217 baris, Python stdlib saja), dijalankan 3× termasuk dari `rm -rf data`, hasil identik. Data pack `data/` (555 file, 2,9 MB): map.json verbatim Fase 0; leaders.json 6 pemimpin + 12 PNG potret; armies.json 6 pasukan (RGB null + TODO); strings.json 7 bahasa × 305 entri (`|` mentah, kosong/non-UTF-8 → null + `_meta`); sprites/ 535 PNG (0 rusak, dicek PIL); audio/ 13 MIDI byte-identik; rules.json hanya angka terverifikasi + 8 TODO (per 2026-12-10 tinggal 4 TODO — lihat `data/rules.json`); cheats.json 3 kode q.java sebagai data; VALIDATION.md 2.295 baris (dihasilkan converter). **Bonus terpecahkan di Fase 1:** reinforcement = max(wilayah/2, 3) + bonus benua {SA:2, NA:5, Afrika:3, Eropa:5, Oseania:2, Asia:7}; tukar kartu 4, 6, 8, 10, 12, 15, 25, 30, 35…; dadu d6, penyerang min(unit-1, 3), bertahan min(unit, 3) — bertahan boleh 3 dadu, beda dari Risk klasik (h.java:3642). **Ketiga cheat terpetakan (update 2026-12-10):** kode 1 = bagi 5 kartu ke pemain giliran; kode 2 = dadu curang (penyerang selalu 6, bertahan tak pernah 6); kode 0 = 3-6-9, selama giliran AI tombol skip lompat langsung ke ST_AI_TURN_SUMMARY (138), tanpa itu tombol yang sama hanya fast-forward giliran AI + popup "PROCESSING..." — plus koreksi: cabang q=false bukan quit-to-menu/save. Tombol fisik ketiganya (3-6-9 / 1-2-3 / 6-6-6) terpetakan dari h.L(). **Quirk misi eliminasi (terverifikasi dari b.java + strings.json):** cek (f==N) dan teks (a[N]) menyebut pasukan beda untuk 5 dari 6 misi 0–5 — mis. misi 0 dimenangkan dengan mengeliminasi slot 0 (Blue) tapi teksnya "Destroy the Green Army."; hanya misi 3 yang cocok (Yellow). rules.json mencatat kedua slot per misi + larangan "memperbaiki" teks diam-diam; rewrite setia harus mereproduksi keduanya apa adanya. Agregat "sequential" ternyata 100% PNG; tiap agregat bahasa menyimpan 1 PNG (entri 459, 183×73). Validasi bersih: 294 string dirujuk kode, 4 "hilang" terjelaskan (304/466 kosong di semua bahasa; 310 kosong hanya di Spanyol; 459 = PNG). Masih TODO (per 2026-12-10): label E, RGB pasukan, identitas visual marker, posisi label benua — ditambah 2 RUNTIME CHECK di `rules.json` (bonus benua ganda AI + bug sort o.b). TERSELESAIKAN di Fase 2b: perbandingan dadu + korban (seri = penyerang kalah unit, h.java:9129–9133), flag l.F/l.s (l.F = bonus tukar kartu; l.s = 'conquered this turn'), tabel AI d.java (b/c/d/e/f/g/h/i), komposisi deck (44 baris, tangan menyimpan ROW), unit awal (1/wilayah + pool ronde pertama = base reinforcement), dan nilai tukar yang DITERIMA ternyata mulai dari 2 — bukan 4 (e.d dihitung SEBELUM r++; urutan 4,6,8… adalah nilai tukar BERIKUTNYA, e.c).

**Fase 2 — Engine + mod loader ✅ FONDASI SELESAI 2026-12-09 (terverifikasi ulang langsung).** Proyek C++ di `cpp/` (CMake, `aow_sdl` + `aow_headless`): build bersih 0 warning/0 error; headless self-test **79/79 lulus, exit 0** (dijalankan ulang sendiri dari `cpp/build`); data-pack loader + validasi; map renderer (peta 1280×720, node wilayah + garis adjacency + badge + panel bawah nama wilayah & potret pemimpin); mod loader dengan mod contoh `cpp/mods/contoh-pemimpin-baru/` (leaders.json + mod.json) yang termuat ("1 mod(s) applied"); main loop ~10 Hz (dummy driver 29 tick, keluar bersih). **Input cheat (keputusan user 9 Des) selesai di fondasi ini:** lapisan input abstrak penuh (`cpp/src/input.h/cpp`) — `PointerDown/Move/Up`, `CheatKey` (mask bit mentah Glu), `CheatModeToggle`; tombol "CHEAT: ON/OFF" kanan atas (satu-satunya fungsi: toggle); saat ON muncul panel KEYPAD 5 tombol K1–K5 + petunjuk urutan dari `cheats.json`; detektor data-driven (`gen/cheat_detector.*`, posisi cocok per kode); pemetaan keyboard 1–5 **dihapus total** (tombol 1–5 kini tidak berbuat apa-apa); ketukan keypad saat OFF diteruskan ke peta. Bukti visual: `cpp/out/map.png` + `cpp/out/map_cheat.png` (dilihat langsung). Masih jujur belum (TODO.md): panel masih menutupi sebagian peta, `aow_sdl` baru diuji dummy driver — uji layar nyata masih terbuka. SELESAI sejak 2026-12-10 (lihat Fase 2b di bawah): mod loader menerapkan override `cheats.json`, ketiga efek cheat tersambung ke mesin (termasuk format `effect_spec` untuk cheat mod id 3+).

**Fase 2b — Logika game penuh ✅ SELESAI 2026-12-10 (terverifikasi ulang langsung).** `cpp/src/gen/game_engine.*` (~1.760 baris): state machine inti (setup o.a + ronde pertama, exchange/distribute/battle/move/cards, giliran AI state 127–138 + `aI()`, state 138 summary), pertempuran (dadu + aturan seri + rigged gg + auto-resolve h.j + okupasi + eliminasi + reassignment objektif b.b), kartu (bagi h.o, batas tangan 5, set 3-sama/3-beda + wildcard, nilai tukar e.d/e.c termasuk quirk tukar pertama = 2), AI penuh (tabel d.a/b/c, target benua d.h, distribusi d.b/c/d/e, picker serangan h()/i()/c(), cap d.h, okupasi d.i, move d.a), efek cheat tersambung (`fireCheat` + `pressSkipKey` + `effect_spec` untuk mod), save/load format l.java termasuk 44 baris deck (round-trip terverifikasi; `g[]`/RNG tidak diserialisasi — load membangun ulang g[] sebagai player 0 human, sisanya AI, sesuai aslinya). **Bukti:** build bersih 0 warning; self-test headless **176/176 lulus** (92 fondasi + 84 baru: state machine, dadu, kartu, cheat, AI, save/load); **simulasi game penuh headless**: 3 pemain (1 human + 2 AI), seed 8675309 → pemain 1 menang objektif 13 di ronde 192, 0 eliminasi, replay seed sama deterministik (pemenang + ronde identik), save/load di ronde 5 lalu lanjut main bersih (seed 13579 → pemain 0 menang objektif 8). Quirk yang direproduksi setia: bonus benua ganda AI + bug sort o.b (keduanya butuh runtime check vs game asli — lihat `rules.json` _todo). Yang belum: eliminasi pemain TIDAK terjadi di ketiga game simulasi, jadi jalur eliminasi + reassignment objektif terimplementasi tapi belum teruji runtime; `aow_sdl` BELUM disambung ke engine (masih menampilkan peta demo — irisan berikut); menu utama / layar setup / tutorial / multiplayer belum ada (engine hanya API `newGame()`); render sprite asli, audio MIDI, gestur lanjutan, pembungkusan peta, dan build Android tetap di luar lingkup (TODO.md).

**Fase 3 — Mod contoh + uji.** Mod pemimpin (§6) sebagai bukti pertama; lalu mod peta (v2) setelah Fase 0 selesai.

## 8. Estimasi jujur (bukan janji)

- Ukuran: lebih besar dari Chuzzle (2 kelas / 10 ribu baris) tapi lebih kecil dari TNA (25 kelas / 27 ribu baris). Satu kelas raksasa (`h`, 14.692 baris) berisi framework Glu + mesin game sekaligus — rename/rapikan terpusat di sana.
- Risiko terbesar, berurutan: (1) data peta belum ditemukan — penentu layak-tidaknya port yang bisa dimainkan; (2) sistem sprite Glu — dimitigasi dengan bypass PNG (§3); (3) AI per fase belum ditelusuri — port yang "terasa sama" butuh ini; (4) angka detail aturan (bonus, tukar kartu, syarat menang) baru terlihat strukturnya, belum sampai angka pastinya.
- Yang belum diklaim: efek 3 kode rahasia `q.java`; tick rate pasti loop utama (jejak 60–100 ms); bahasa default; pemetaan 7 agregat ↔ bahasa selain Italia.
- Semua di atas analisis statis — belum ada yang dijalankan.

## 9. Yang masih butuh keputusan user

1. Lanjut ke **Fase 0 (pecahkan data peta)** sekarang, atau review desain ini dulu?
2. (Nanti, saat Fase 2 mulai) nama repo + target pertama: Windows dulu (pola Tribes) atau langsung Android?
