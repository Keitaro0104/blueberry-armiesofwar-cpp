# Mod pemimpin Armies of War — hasil pelacakan (2026-12-08)

Disiapkan dari decompile di `~/workspace/armies-of-war/decompiled/` dan
`~/workspace/armies-of-war/ANALYSIS.md`. Bukan tebakan: setiap nama di bawah
ini dibaca langsung dari byte agregat `.glu` lewat parser TOC format Glu.

## Koreksi penting: `o.a` BUKAN nama pemimpin

Pesan asisten sebelumnya (2026-12-08 12:49 WITA) bilang enam ID di `o.java`
baris 6 adalah nama pemimpin. Itu **keliru**. Isi keenam ID itu, di semua
bahasa, adalah nama benua:

| Slot | Entri | Inggris (`9.glu`) |
|---|---|---|
| 0 | 631 | South America |
| 1 | 428 | North America |
| 2 | 501 | Africa |
| 3 | 442 | Europe |
| 4 | 426 | Oceania |
| 5 | 644 | Asia |

Buktinya: `o.c = {4, 9, 6, 7, 4, 12}` = jumlah wilayah per benua, dan
`o.d` mengelompokkan wilayah per benua dengan jumlah yang sama persis
(4 wilayah Amerika Selatan, 9 Amerika Utara, dst). Pemakaian satu-satunya
di kode: `h.java:3095` — `Z(570360218) + " " + Z(o.a[...])` =
"Select one of your bases in <Benua>". Mengganti `o.a` hanya mengganti
nama benua, bukan pemimpin.

## Nama pemimpin yang sebenarnya: `ir[]` di `h.java:734`

```java
private static final int[] ir = {570360080, 570360379, 570360436,
    570360157, 570360204, 570360134};
```

Ditampilkan di layar pilih pasukan (`h.java:14448`, `Z(ir[eH])`).
Nama-nama ini **identik di ketujuh bahasa** (kecuali aksen María López
di es/ptbr), jadi cukup ganti di semua agregat bahasa supaya apa pun
locale HP-nya, nama baru yang muncul:

| Slot `eH` | ID string | Entri | Nama sekarang |
|---|---|---|---|
| 0 | 570360080 | 272 | John McArthur |
| 1 | 570360379 | 571 | Maria Lopez |
| 2 | 570360436 | 628 | Friedrich Schneider |
| 3 | 570360157 | 349 | Abdul-Aalim |
| 4 | 570360204 | 396 | Katerina Sokolova |
| 5 | 570360134 | 326 | Rong Yong |

Nama pasukan (warna) di sebelahnya, `is[]` di `h.java:735`
(`h.java:14463`): Blue / Green / Black / Yellow / Red / White Army —
ini juga bisa diganti kalau mau, tapi bukan nama pemimpin.

## Pemetaan bahasa (dari INIT_DATA, entri 261 di `1c.glu`)

| Bahasa | Agregat |
|---|---|
| en | `9.glu` |
| fr | `4.glu` |
| it | `1.glu` |
| de | `3.glu` |
| es | `a.glu` |
| pt | `5.glu` |
| ptbr | `8.glu` |

## Potret pemimpin: sudah terlacak juga

Dua PNG per pemimpin di agregat `2.glu` (`it[]`/`iu[]`, `h.java:736-737`,
dimuat di `h.java:13347-13348` dan `13359-13360` untuk layar pilih pasukan):

| Pemimpin | `it[]` (210×120) entri | `iu[]` (~120×210) entri |
|---|---|---|
| John McArthur | 587 | 404 |
| Maria Lopez | 380 | 299 |
| Friedrich Schneider | 294 | 598 |
| Abdul-Aalim | 388 | 540 |
| Katerina Sokolova | 312 | 592 |
| Rong Yong | 578 | 653 |

Keduanya PNG murni (magic `89 50 4E 47`, terverifikasi per entri).
`it` berformat lanskap 210×120 untuk keenamnya; `iu` potret tegak
dengan ukuran sedikit berbeda-beda per pemimpin (91–130 × 200–214),
jadi ukuran persis bukan syarat keras saat mengganti.

## Cara mod-nya (untuk nanti, setelah user memberi 6 nama baru)

- String di agregat adalah UTF-8 mentah tanpa prefix panjang
  (`h.Z()` membaca seluruh entri sebagai string), jadi **nama baru boleh
  lebih panjang/pendek** dari aslinya.
- Ganti 6 entri di ketujuh agregat bahasa, lalu bangun ulang TOC-nya
  (offset entri sesudahnya bergeser; format TOC sudah ter-parse dan
  terverifikasi: entri tersimpan urut TOC, ada 4 entri kosong
  ber-offset sama di `9.glu`, dan `2.glu` memakai offset 32-bit).
- Potret opsional: timpa PNG di entri `2.glu` yang sama, jaga dimensi
  mendekati aslinya.
- JAR hasil mod dibuka di J2ME Loader/freej2me — tidak perlu signing ulang.

## Yang masih dibutuhkan dari user

Enam nama pengganti (satu per slot, urutan seperti tabel di atas).
Opsional: ganti juga nama pasukan (`is[]`) dan/atau potretnya atau tidak.
