# MAP-DATA-FINDINGS.md — Armies of War: data peta (Fase 0)

> **Status: ADJACENCY + KOORDINAT KETEMU.** Semua klaim di bawah ini terverifikasi di level byte
> dari file `.glu` yang diekstrak dari JAR user (`war_de_en_es_fr_it_pt_SonyEricsson_SatioU1.jar`,
> SHA-256 `4edaa220…d829`, 917.275 byte) dan dari decompile Vineflower di `decompiled/`.
> Satu-satunya pertanyaan yang masih terbuka adalah transformasi persis antara dua ruang
> koordinat (lihat §5) — kedua tabelnya sendiri sudah terverifikasi penuh.
>
> Data peta yang sudah jadi, siap dipakai converter: [`map.json`](map.json) (42 wilayah, adjacency,
> kedua tabel koordinat, 57 marker, header peta, pemetaan bahasa).
> Plot verifikasi visual: [`map_widgets_markers.png`](map_widgets_markers.png) (posisi widget 119.glu
> + marker 187.glu), [`map_badges.png`](map_badges.png) (koordinat badge 185.glu).

## 1. Ringkasan

| Pertanyaan | Jawaban | Bukti |
|---|---|---|
| Wilayah mana bertetangga dengan mana? | **SOLVED** — 42 wilayah, 79 edge, simetris penuh | `119.glu`, dibaca `o.a()` (o.java:571) |
| Koordinat layar tiap wilayah? | **SOLVED, dua tabel** — posisi widget di ruang peta 2608×1121 (`119.glu`) dan posisi badge angka pasukan di ruang tersendiri (`185.glu`) | `o.a()` + `o.g()` (o.java:772); pemakaian runtime di h.java:6702/7032/7146 |
| Ukuran peta? | **2608 × 1121** | `187.glu`, `o.c()` (o.java:673): 5 int32 pertama `g=2608, h=1121, i=241, j=160, k=160` |
| Marker apa yang tersebar di peta? | **SOLVED** — 56 sprite peta (posisi di `187.glu`, jenis di `o.e[]`, frame di `o.f[]`) | `o.c()`; identitas visual sprite belum di-decode (§7) |
| File `.glu` mana yang berisi apa? | **SOLVED** — inventaris lengkap 68 file `.glu` di §6 | parser TOC + sampel isi entri |
| 7 agregat 305-entri ↔ bahasa? | **SOLVED** — `INIT_DATA` (1c.glu entri 261): en=9, fr=4, it=1, de=3, es=a, pt=5, ptbr=8 | h.Y(), h.java:11117; dikonfirmasi byte string |
| Peta dunia itu gambar tunggal? | **BUKAN** — peta dirakit dari sprite (sprite 15 = fN, frame 0–7); 3 gambar 640×360 di 2.glu/7.glu adalah art judul/latar, bukan peta | dilihat langsung (2.glu#296, #457; 7.glu#295) |

## 2. Format `.glu` (koreksi parser — penting)

TOC agregat ternyata **pasangan terjalin (id, offset)**, bukan blok [semua ID][semua offset].
Bukti dari `h.Y()` (h.java:10994–11040): tiap iterasi loop membaca satu ID lalu satu offset.

```
u16 flag        0x8000 = ID berurutan (ada u16 start_id setelah count)
                0x4000 = offset 32-bit (bukan 16-bit)
u16 count
[u16 start_id]  jika flag 0x8000
count × (u16 id + (u16|u32) offset)     <- TERJALIN
u32 end_offset
```

Ukuran header dh = 4 + count×2 + 4 (+count×2 jika offset 32-bit) (+2 jika sequential)
(+count×2 jika ID eksplisit). Dengan koreksi ini **semua agregat valid ter-parse bersih**
(mono=True, within=True, end == ukuran file), termasuk 1.glu (305 entri) dan 2.glu
(57 entri, offset 32-bit). File yang lolos uji header tapi gagal uji mono/within/end
(119.glu, 188.glu, 197.glu, 232.glu, 290.glu, 291.glu, 29c.glu, 2a6.glu) **bukan agregat**
— itu stream mentah yang kebetulan diawali byte mirip header.

Skema ID resource (h.java X/W/Y, baris 10832–11040):

| Bit/pola | Arti |
|---|---|
| bit 0x20000000 (2^29) set | anggota agregat: byte 2 (bit 16–23) = nomor agregat (0xFF = agregat bahasa aktif `dp[dr]`), 15 bit bawah = ID entri |
| bit clear | file langsung `"/" + hex(id & 32767) + ext`, ext dari `(id & 0x1F000000)`: 0x0A000000=.mp3, 0x0B000000=.mid, 0x0C000000=.mmf, 0x0D000000=.wav, 0x0E000000=.qcp, 0x0F000000=.ott, default `.glu` |
| `(id & 0x1F000000)==0x06000000` | remap lewat `dq[id & 32767]` |
| ID 33554432 (0x02000000) | sentinel resource kosong/null |

Contoh: `119.glu` ← ID 33554713 (0x02000119); `185.glu` ← 33554821; `187.glu` ← 33554823;
`INIT_DATA` = 0x201C0105 → agregat 28 (1c.glu), entri 261.

## 3. Adjacency + posisi widget — `119.glu` (1.140 byte)

**Pembaca:** `o.a()` (o.java:571), resource 33554713 = file langsung `/119.glu`.
**Format:** int32 count=42, lalu per record: `[byte x=indeks wilayah, byte y=indeks benua,
byte z=tipe 0–3, int32 l=X, int32 m=Y, byte jlen, jlen×int32 j[]]`.
**Konsumsi byte: 1140/1140 tepat** (tidak ada byte sisa, tidak ada yang kurang).
Record i == wilayah i (terverifikasi: byte x berurutan 0–41).
Byte benua cocok dengan `o.d` untuk **semua 42 wilayah** (silang-cek independen).

**Adjacency = `r.j[]`. Bukti pemakaian runtime:**
- `h.D(int,int)` (h.java:6078) mengembalikan true **iff** `var1` ada di `P.a[var0].j` — dipakai
  cek serangan oleh `h.c()`.
- `aG(var0)` (h.java:6523) dan `h.i()` mengiterasi `P.a[R].j` sebagai tetangga.

**Statistik adjacency (terverifikasi):** simetris penuh (nol pasangan asimetris), tidak ada indeks
di luar 0–41, derajat min 2 / maks 8 / rata-rata 3,76, **total 79 edge**.

**Posisi widget (l, m):** ruang peta virtual 2608×1121 (l 150–2310, m 228–861).
Kolom `z` (tipe 0–3) ter-decode tapi artinya belum dipetakan ke perilaku runtime
(lihat §7) — distribusi: z=1 ada 21 wilayah, z=2 ada 20, z=0 ada 1 (t5 Siberia), z=3 ada 0.

## 4. Koordinat badge angka pasukan — `185.glu` (337 byte)

**Pembaca:** `o.g()` (o.java:772), resource 33554821 = `/185.glu`.
**Format:** byte count=42, lalu 42×(int32, int32). **Konsumsi: 1 + 42×8 = 337/337 tepat.**
Baris-barisnya dalam urutan `o.o` dan dipetakan ke indeks wilayah lewat `o.b`
(`o.g()` mencocokkan `b[var3] == o[var2]`).
Rentang: x 54–470, y 19–210.

**Pemakaian runtime (terverifikasi dari h.java):**
- h.java:6702 — menggambar badge jumlah pasukan (kotak berwarna per pemilik
  `l.a().f[P.a[var10].w]` + digit unit) di `(mapX + M.n[][1] − scrollX + s.j[2],
  mapY + M.n[][2] − scrollY + s.j[1])`.
- h.java:7032 — memusatkan kamera ke wilayah via `al = s.j[0] + M.n[][1] − aS;
  am = s.j[1] + M.n[][2] − aR`.
- h.java:7146 — pass render ketiga juga memakai `M.n`.

`M.n` di sini adalah tabel 185.glu. `s.j` adalah bounding box int[6]
`[minX, minY, maxX, maxY, width, height]` dari sprite terakhir yang diaktifkan
(s.java, 337 baris; `s.a()` no-arg mereset ekstrem lalu mengakumulasi rect part di koordinat
absolut). Di loop badge, var13 = `s.j[2]` (frame 1 maxX) dan var14 = `s.j[1]` (frame 1 minY)
ditambahkan ke koordinat `M.n`. Frame 1 di sini = frame 1 sprite peta fN (e/f fN tidak pernah
di-set, default 0,0 — jadi bbox-nya dalam koordinat lokal).

## 5. Header peta + 57 marker — `187.glu` (477 byte)

**Pembaca:** `o.c()` (o.java:673), resource 33554823 = `/187.glu`.
**Format:** 5 int32 **`g=2608, h=1121, i=241, j=160, k=160`**, lalu byte count=57,
lalu 57×(int32, int32). **Konsumsi: 21 + 57×8 = 477/477 tepat.**
`g,h` = ukuran peta 2608×1121; batas scroll memakai `g−i` dan `h−j−k`.

**Quirk terverifikasi:** kode membatasi ke `e.length` = 56, jadi **pasangan ke-57 (944, 933)
tidak pernah dibaca** — 8 byte terakhir file tidak terpakai.

**Marker (56 yang dipakai):** posisi dalam ruang 2608×1121 yang sama dengan widget
(x 0–2477, y 142–943). Jenis sprite dari `o.e[]` (o.java): 6 pertama = `[6, 5, 10, 7, 9, 8]`,
50 sisanya semua sprite 21. Frame animasi dari `o.f[]`: 25× frame 0, 22× frame 1, 9× frame 2.
Ke-6 marker pertama disimpan juga di `o.m[]` dan dibuat ulang oleh `o.h()`.
Jarak marker ke wilayah terdekat kebanyakan 50–190 (min 42, maks 366) — marker tersebar
di dekat wilayah tapi tidak tepat di atasnya. **Apa yang digambarkan tiap sprite belum
di-decode** (butuh decode sistem sprite Glu — §7). Jangan klaim marker = pohon/gunung/kota
tanpa bukti itu.

## 6. Hubungan badge ↔ widget — SATU PETA, DUA RUANG (fit linear)

Kedua tabel membentuk **bentuk peta dunia yang sama** (plot: `map_widgets_markers.png`
dan `map_badges.png` — klaster kiri = Amerika, tengah = Eropa/Afrika, kanan = Asia/Oseania).
Fit least-squares per sumbu (42 titik):

```
badge_x = 0,1931 × widget_l + 25,4    RMSE = 3,0 px   maks |residu| = 9,0 px
badge_y = 0,2983 × widget_m − 46,6    RMSE = 2,4 px   maks |residu| = 5,3 px
```

Fit affine 2D nyaris tidak memperbaiki (RMSE 2,9 / 2,3) — transformasinya praktis
per-sumbu, dengan **jitter ±3 px (maks 9 px) yang konsisten dengan penempatan manual**
(designer menggeser badge beberapa piksel supaya tidak tumpang tindih) atau pembulatan
dari skala+offset yang tidak bulat. Perbandingan bbox: badge 416×191 vs widget 2160×633
→ rasio 0,1926 / 0,3017, cocok dengan koefisien fit.

**Kesimpulan praktis untuk rewrite:** pakai kedua tabel apa adanya dari `map.json`
(pos widget = anchor peta, badge = anchor angka pasukan). Jangan hitung badge dari widget
dengan rumus — residu sampai 9 px akan menggeser badge; dan jangan buang salah satu tabel.
**Yang masih terbuka:** asal-usul persis ruang badge (skala 0,193/0,298 tidak cocok dengan
640/2608 = 0,2454 atau 360/1121 = 0,3211 — jadi bukan sekadar skala gambar 640×360;
kemungkinan terkait bbox frame sprite peta, yang belum di-decode). Ini **tidak memblokir**
rewrite: renderer baru cukup memakai tabel badge langsung dengan offset kalibrasi sendiri.

## 7. Tabel peta lengkap (42 wilayah)

Nama dalam bahasa Inggris dari agregat 9.glu (ID string `0x21FF0000 | entri`).
Benua: 0=South America, 1=North America, 2=Africa, 3=Europe, 4=Oceania, 5=Asia.
Kolom `z` = byte tipe dari 119.glu (arti belum dipetakan — §8).

| # | Wilayah | Benua | z | Tetangga | Pos widget (l, m) | Pos badge (x, y) |
|---|---|---|---|---|---|---|
| 0 | Greenland | North America | 2 | 2, 6, 9 | (878, 228) | (186, 19) |
| 1 | Alaska | North America | 1 | 2, 7, 8 | (165, 236) | (54, 24) |
| 2 | Mackenzie | North America | 1 | 0, 1, 7, 10 | (363, 255) | (95, 30) |
| 3 | Dudinka | Asia | 2 | 5, 11, 13, 20 | (1657, 265) | (342, 33) |
| 4 | Sweden | Europe | 1 | 14, 16 | (1174, 289) | (253, 39) |
| 5 | Siberia | Asia | 1 | 3, 8, 13 | (1833, 298) | (378, 38) |
| 6 | Iceland | Europe | 3 | 0, 16 | (984, 303) | (212, 46) |
| 7 | Vancouver | North America | 1 | 1, 2, 10, 12 | (275, 310) | (75, 45) |
| 8 | Vladivostok | Asia | 2 | 1, 5, 13, 23, 24 | (2094, 322) | (435, 50) |
| 9 | Labrador | North America | 1 | 0, 10, 17 | (599, 327) | (142, 53) |
| 10 | Ottawa | North America | 1 | 2, 7, 9, 12, 17 | (446, 339) | (115, 58) |
| 11 | Omsk | Asia | 1 | 3, 14, 20, 21, 24 | (1583, 345) | (330, 51) |
| 12 | California | North America | 1 | 7, 10, 17, 22 | (178, 372) | (65, 66) |
| 13 | Tchita | Asia | 1 | 3, 5, 8, 20, 24 | (1943, 378) | (402, 66) |
| 14 | Moscow | Europe | 2 | 4, 11, 19, 21, 25 | (1396, 380) | (292, 65) |
| 15 | Germany | Europe | 0 | 16, 18, 19 | (1143, 383) | (248, 71) |
| 16 | England | Europe | 3 | 4, 6, 15, 18 | (920, 393) | (203, 68) |
| 17 | New York | North America | 1 | 9, 10, 12, 22 | (379, 414) | (98, 79) |
| 18 | Iberia | Europe | 0 | 15, 16, 19, 26, 28 | (1083, 422) | (232, 83) |
| 19 | Poland | Europe | 1 | 14, 15, 18, 25, 26 | (1267, 427) | (272, 81) |
| 20 | Mongolia | Asia | 0 | 3, 11, 13, 24 | (1884, 435) | (386, 81) |
| 21 | Aral | Asia | 2 | 11, 14, 24, 25, 27 | (1620, 439) | (336, 83) |
| 22 | Mexico | North America | 0 | 12, 17, 30 | (150, 478) | (57, 97) |
| 23 | Japan | Asia | 3 | 8, 24 | (2310, 495) | (469, 98) |
| 24 | China | Asia | 2 | 8, 11, 13, 20, 21, 23, 27, 29 | (2018, 499) | (414, 106) |
| 25 | Middle East | Asia | 1 | 14, 19, 21, 26, 27 | (1448, 527) | (305, 108) |
| 26 | Egypt | Africa | 1 | 18, 19, 25, 28, 31 | (1220, 542) | (267, 115) |
| 27 | India | Asia | 1 | 21, 24, 25, 29, 34 | (1755, 568) | (363, 121) |
| 28 | Algeria | Africa | 2 | 18, 26, 31, 32, 35 | (1044, 572) | (230, 126) |
| 29 | Vietnam | Asia | 0 | 24, 27, 33 | (1974, 600) | (409, 134) |
| 30 | Gran Colombia | South America | 1 | 22, 32, 36 | (412, 601) | (109, 129) |
| 31 | Sudan | Africa | 2 | 26, 28, 35, 38, 40 | (1363, 618) | (294, 141) |
| 32 | Brazil | South America | 2 | 28, 30, 36, 39 | (603, 698) | (142, 161) |
| 33 | Borneo | Oceania | 3 | 29, 37, 41 | (2090, 700) | (432, 161) |
| 34 | Sumatra | Oceania | 0 | 27, 41 | (1920, 705) | (396, 167) |
| 35 | Congo | Africa | 2 | 28, 31, 40 | (1222, 714) | (260, 167) |
| 36 | Andes | South America | 1 | 30, 32, 39 | (443, 726) | (110, 169) |
| 37 | New Guinea | Oceania | 0 | 33, 41 | (2297, 780) | (470, 183) |
| 38 | Madagascar | Africa | 3 | 31, 40 | (1472, 799) | (309, 189) |
| 39 | Del Plata | South America | 1 | 32, 36 | (498, 821) | (120, 202) |
| 40 | South Africa | Africa | 2 | 31, 35, 38 | (1249, 830) | (264, 200) |
| 41 | Australia | Oceania | 2 | 33, 34, 37 | (2081, 861) | (428, 210) |

**Cek geografi (silang-cek independen, semua cocok):** Greenland (t0) bertetangga dengan
Mackenzie, Iceland, Labrador; Alaska (t1) dengan Mackenzie, Vancouver, Vladivostok (selat Bering);
Japan (t23) dengan Vladivostok + China; Mexico (t22) dengan California, New York, Gran Colombia.
Urutan benua di `o.a` = [South America, North America, Africa, Europe, Oceania, Asia]
(verifikasi nama: entri 631/428/501/442/426/644 di agregat 9) dan ukuran benua `o.c` =
{4, 9, 6, 7, 4, 12} cocok dengan jumlah wilayah per benua di tabel di atas
(SA: t30,32,36,39; NA: t0,1,2,7,9,10,12,17,22; Afrika: t26,28,31,35,38,40;
Eropa: t4,6,14,15,16,18,19; Oseania: t33,34,37,41; Asia: t3,5,8,11,13,20,21,23,24,25,27,29).

## 8. Pemetaan bahasa — `INIT_DATA` (1c.glu entri 261, 143 byte)

**Pembaca:** `h.Y()` (h.java:11117), resource 0x201C0105 → agregat 28 (1c.glu), entri 261.
**Format:** dq_len=1, dq=[0], nlang=7, lalu 7 entri pemetaan. **Konsumsi: 143/143 tepat.**

| Bahasa | Agregat | File | Entri string (contoh) |
|---|---|---|---|
| English | 9 | `9.glu` | 625 = "Please switch to other\|screen mode…" |
| Français | 4 | `4.glu` | — |
| Italiano | 1 | `1.glu` | 625 = "Per giocare a questo gioco, cambiare…" |
| Deutsch | 3 | `3.glu` | — |
| Español | 10 | `a.glu` | — |
| Português | 5 | `5.glu` | — |
| Português (Brasil) | 8 | `8.glu` | — |

Tiap agregat bahasa: **305 entri, ID entri identik antar bahasa** (mis. entri 272 = nama
pemimpin slot 0 di semua bahasa: "John McArthur" di en; "María López" beraksen di es/ptbr).
Per agregat: 3–4 entri berukuran 0 dan 1 entri non-UTF-8 (biner/kosong) — sisanya string
UTF-8 mentah tanpa prefix panjang (nama baru boleh beda panjang saat mod). Karakter `|`
di dalam string = pemisah baris.

**Nama pemimpin (verifikasi ulang dari agregat 9, `ir[]` h.java:734):**
slot 0 John McArthur (entri 272), slot 1 Maria Lopez (571), slot 2 Friedrich Schneider (628),
slot 3 Abdul-Aalim (349), slot 4 Katerina Sokolova (396), slot 5 Rong Yong (326).
Portret: `it[]` 210×120 (entri 2.glu 587/380/294/388/312/578) dan `iu[]` ~120×210
(entri 2.glu 404/299/598/540/592/653) — detail lengkap di `LEADER-MOD.md`.
Nama army (`is[]`, h.java:735): Blue/Green/Black/Yellow/Red/White Army.

**Entri lain di 1c.glu (6 entri total):**

| Entri | Ukuran | Isi (sejauh diketahui) |
|---|---|---|
| 256 | 10 B | tabel biner kecil, belum dipetakan |
| 257 | 38 B | **keyset** — dibaca `h.aa(622592257)` (h.java:12670); isinya merujuk nomor file PNG mentah (0x1d9, 0x16b, 0x232, 0x1af, 0x197, 0x1d7, 0x208…) |
| 258 | 6 B | **keyset** — dibaca `h.aa(622592258)` (h.java:12698) |
| 259 | 1.134 B | tabel biner berpola (`01 1b 21 ff 02 63 21 ff…`), belum dipetakan |
| 260 | 10 B | tabel biner kecil, belum dipetakan |
| 261 | 143 B | INIT_DATA (pemetaan bahasa di atas) |

## 9. Inventaris `.glu` — 68 file (dari `extracted/`)

Klasifikasi: **agregat valid** (TOC ter-parse bersih: mono + within + end==size),
**PNG mentah** (magic `\x89PNG`), **stream mentah** (biner, dibaca langsung oleh kode).
File lain di JAR: 13× `.mid` (MIDI standar, total 31.053 byte), 20× `.class` (kode game),
`i64x64.png` (ikon, 1.600 byte), `META-INF/` (manifest).

### 9.1 Agregat bahasa (7 file, 305 entri, flag 0x0000)

| File | Ukuran | Bahasa (dari INIT_DATA) |
|---|---|---|
| `1.glu` | 22.695 | Italiano |
| `3.glu` | 20.757 | Deutsch |
| `4.glu` | 23.713 | Français |
| `5.glu` | 20.386 | Português |
| `8.glu` | 21.336 | Português (Brasil) |
| `9.glu` | 21.402 | English |
| `a.glu` | 22.792 | Español |

### 9.2 Agregat sprite/gambar + init (20 file valid)

| File | Ukuran | Entri | Catatan |
|---|---|---|---|
| `2.glu` | 235.229 | 57 (offset 32-bit) | Paket sprite utama: 56 PNG + entri 302 (palet 256 warna, 1.024 B: `00 00 00 ff 07 01 01 ff 21 03 03 ff…`). Isi: 2 gambar 640×360 (#296 battlefield rusak + tiang bendera, #457 prajurit siluet saat senja — keduanya art judul/latar, BUKAN peta), 6 portret `it` 210×120, 6 portret `iu` ~120×210, ~40 sprite kecil. |
| `7.glu` | 105.649 | 2 (offset 32-bit) | #295 = PNG 640×360 (104.733 B, kolase prajurit+tank, art judul/latar); #489 = PNG kecil 896 B. |
| `c.glu` | 38.751 | 165 (sequential) | Agregat sprite (sequential). |
| `f.glu` | 51.772 | 12 (sequential) | Agregat sprite (sequential). |
| `10.glu` | 28.176 | 9 (sequential) | Agregat sprite/animasi. |
| `11.glu` | 29.454 | 6 (sequential) | Agregat sprite/animasi. |
| `12.glu` | 58.444 | 9 (sequential) | Agregat sprite/animasi. |
| `13.glu` | 21.027 | 8 (sequential) | Agregat sprite/animasi. |
| `14.glu` | 4.871 | 17 (sequential) | Agregat sprite/animasi. |
| `15.glu` | 7.924 | 20 (sequential) | Agregat sprite/animasi. |
| `16.glu` | 4.257 | 22 (sequential) | Agregat sprite/animasi. |
| `17.glu` | 44.500 | 71 (sequential) | Agregat sprite/animasi. |
| `18.glu` | 1.152 | 1 (sequential) | Agregat sprite/animasi. |
| `19.glu` | 4.906 | 16 (sequential) | Agregat sprite/animasi. |
| `1a.glu` | 5.155 | 31 (sequential) | Agregat sprite/animasi. |
| `1b.glu` | 848 | 7 (sequential) | Agregat sprite/animasi. |
| `b.glu` | 5.918 | 34 (sequential) | Agregat sprite/animasi. |
| `d.glu` | 2.768 | 12 (sequential) | Agregat sprite/animasi. |
| `e.glu` | 26.655 | 8 (sequential) | Agregat sprite/animasi. |
| `1c.glu` | 1.373 | 6 | Init data (lihat §8). |

> Catatan: isi tiap entri agregat sequential di atas **belum diklasifikasi satu per satu**
> (PNG vs keyframe vs tabel). Yang terverifikasi: struktur TOC-nya valid dan jumlah entrinya.
> Klasifikasi per-entri butuh decode sistem sprite (lihat §10).

### 9.3 PNG mentah (11 file — bukan agregat)

`16b.glu` (970 B), `1a2.glu` (494 B), `1af.glu` (26.240 B), `1d7.glu` (5.379 B),
`1d9.glu` (1.772 B), `1db.glu` (1.251 B), `208.glu` (26.240 B — ukuran sama dengan 1af.glu),
`22a.glu` (251 B), `236.glu` (3.425 B), `25d.glu` (6.530 B), plus `i64x64.png` (ikon).
Total PNG dari semua sumber (agregat + mentah): **523 blob PNG** — cocok dengan hitungan
di ANALYSIS.md. Dimensi terbanyak: 13×16 (12), 16×16 (10), 95×126 (9), 14×16 (9),
210×120 (6 = portret `it`), 12×16 (6).

### 9.4 Stream mentah — data peta & init (4 file, SOLVED)

| File | Ukuran | Pembaca | Isi |
|---|---|---|---|
| `119.glu` | 1.140 | `o.a()` o.java:571 | Pohon widget: adjacency + posisi + benua + tipe z (§3) |
| `185.glu` | 337 | `o.g()` o.java:772 | Koordinat badge 42 wilayah (§4) |
| `187.glu` | 477 | `o.c()` o.java:673 | Header peta 2608×1121 + 57 posisi marker (§5) |
| `28f.glu` | 14.962 | `h.Y()` (resource 50332303) | Data init sprite: 46 palet, 17 pack, 448 gambar, 1.333 tint, 1.540 image-sprite, 22 rect-sprite, 1.562 sprite, 20 spritemap, 23 archetype |

### 9.5 Stream mentah — font & lain-lain (belum dipetakan penuh)

| File | Ukuran | Hipotesis (⚠️ belum terverifikasi) | Alasan |
|---|---|---|---|
| `188.glu` | 1.730 | Data font bitmap (varian 1) | Byte awal `02 00 00 01 09 09 01 01 00 96 00 02 00 d0 21 22 23 24…` — struktur mirip loader font `a.java` (byte count, u16 var6/var7, readUTF, record glyph) |
| `197.glu` | 1.697 | Data font bitmap (varian 2) | Hampir identik dengan 188.glu, beda byte 4–5 (`10 10` vs `09 09`) dan byte 12 (`0xcd` vs `0xd0`) |
| `232.glu` | 1.730 | Data font bitmap (varian 3) | Hampir identik dengan 188.glu, byte 4–5 = `12 12` |
| `290.glu`–`2a6.glu` (23 file: 290,291,292,293,294,295,296,297,298,299,29a,29b,29c,29d,29e,29f,2a0,2a1,2a2,2a3,2a4,2a5,2a6) | 224–7.599 | Data metrik glyph font kustom (`a.java`: `a(int var1, int var2)` membaca gambar font lewat `h.B(var1)` + metrik lewat `h.X(var2)`: byte count, 2 byte skip, byte, b, g, h, 2× u16, readUTF, record glyph) | Pola byte berpola (`04 69 ff fd…` di 292.glu); ID desimal file-file ini tidak muncul literal di decompile — kemungkinan dimuat lewat ID yang dihitung runtime atau remap `dq` |
| `6.glu` | 10 | Stream kecil, belum dipetakan | Isi `80 00 00 00 00 00 00 00 00 0a` |

## 10. Yang masih terbuka (jujur: belum ketemu / belum di-decode)

1. **Asal-usul persis ruang koordinat badge** (§6) — kedua tabel terverifikasi, tapi kenapa
   skalanya 0,193/0,298 dan offsetnya (+25,4 / −46,6) belum dijelaskan dari kode.
   Tidak memblokir rewrite (pakai tabel langsung).
2. **Identitas visual 56 marker peta** — posisi + sprite ID + frame sudah ada (§5);
   gambar sprite 6/5/10/7/9/8 dan 21 butuh decode sistem sprite Glu
   (palet + tint + spritemap di `28f.glu` + agregat sequential §9.2).
3. **Arti byte `z` (0–3) di record 119.glu** — ter-decode (z=1: 21 wilayah, z=2: 20, z=0: 1
   yaitu Siberia t5, z=3: 0) tapi belum dilacak pemakaiannya di runtime. Kandidat: tipe
   wilayah (darat/laut/ibu kota?) — jangan tebak sebelum ada bukti pemakaian.
4. **Isi per-entri agregat sequential** (§9.2) — TOC valid, tapi tiap entri belum
   diklasifikasi (PNG / keyframe / tabel). Perlu parser entri lanjutan.
5. **Entri 1c.glu 256/259/260** — tabel biner kecil (10 / 1.134 / 10 byte), pemakai belum dilacak.
6. **File font §9.5** — hipotesis font bitmap belum dibuktikan dengan decode penuh
   (perlu jalankan loader `a.java` terhadap file-file itu dan cocokkan glyph).
7. **Efek 3 kode cheat `q.java`** — di luar lingkup Fase 0 (data peta), tetap terbuka.
8. **Posisi label benua** — `fl[0..11]` di h.java:6621–6644 adalah (minX, minY) frame
   4,6,5,3,7,2 sprite peta fN; nilainya hidup di data sprite, belum diekstrak.

## 11. Implikasi untuk rewrite (Fase 1)

- **Fase 0 SELESAI untuk data peta.** `map.json` di folder ini sudah berisi semua yang
  dibutuhkan converter: 42 wilayah (nama EN + entri string + benua + tetangga + 2 posisi),
  6 benua, header peta, 57 marker (+ sprite/frame), pemetaan bahasa.
- Peta dunia = **Bumi gaya Risk** (bukan peta fiktif) — nama wilayah sudah dalam bahasa Inggris
  dan cocok dengan geografi (silang-cek §7).
- Peta **bukan satu gambar**: converter harus mengekstrak sprite peta fN (frame 0–7) dari
  sistem sprite, bukan mencari satu PNG peta (tidak ada).
- Badge angka pasukan memakai tabel `185.glu` langsung — jangan dihitung dari posisi widget.
- Marker 187.glu (56 sprite) ikut ke `map.json` sebagai data dekorasi; visualnya menyusul
  setelah decode sprite (§10 butir 2).
- Perkiraan ukuran `map.json` untuk modder: satu wilayah = nama + benua + daftar tetangga
  (ID) + pos + badge — persis skema `REWRITE-DESIGN.md` §3 (map.json + rules.json).

## 12. Metode & alat

- Parser TOC (koreksi pasangan terjalin): `/tmp/glu_parse.py` — semua agregat valid
  ter-parse dengan `mono=True, within=True, end==ukuran file`.
- Decoder peta: `/tmp/decode_map.py`, `/tmp/decode_map2.py` — konsumsi byte 1140/1140,
  337/337, 477/477, 143/143 (semua tepat, tanpa sisa).
- Nama: `/tmp/names.py` — resolusi ID string `0x21FF0000|entri` terhadap agregat 9.glu;
  semua 42 nama + 6 benua + 6 pemimpin ter-resolve.
- Fit + plot: `/tmp/fit_plot.py` — least-squares per sumbu + affine 2D; plot PNG di folder ini.
- PNG inventory: `/tmp/extract_png.py` — 523 blob PNG, histogram dimensi.
- Semua kerja read-only terhadap JAR asli; tidak ada aset asli yang dibundel ke repo publik
  mana pun dan tidak ada yang di-push.
