# walls-cli

A cli version of Walls Cave Survey software. The command is `wallsc`; the guide for LLM agents is [AGENTS.md](AGENTS.md) (English).

## wallsc: Walls motoru, komut satırından

Özgün Walls kaynaklarını (ayrıştırıcı, sapma/datum hesabı, döngü dengeleme, veritabanı
kütüphaneleri) **değiştirmeden** Linux'ta derler ve GUI olmadan çalıştırır.

## Derleme

Gerekenler: `clang`, `make`, 32 bit kütüphaneler (Arch: `lib32-glibc lib32-gcc-libs`).

    git clone --recurse-submodules https://github.com/05Arda/walls-cli
    cd walls-cli
    make -j

Özgün kaynaklar bu depoda değildir; `walls/` submodule'ü
[wallscavesurvey/walls](https://github.com/wallscavesurvey/walls) deposuna bağlanır. Submodule boşsa bir üst
klasördeki Walls kaynakları kullanılır.

Çıktı: `build/wallsc` (statik 32 bit x86; x86 ve x86-64 Linux'ta çalışır).

## Kullanım

    build/wallsc summary  "Proje.wpj" --encoding cp1254
    build/wallsc check    "Proje.wpj"
    build/wallsc loops    "Proje.wpj" --limit 10
    build/wallsc stations "Proje.wpj" --json
    build/wallsc export   "Proje.wpj" svg harita.svg
    build/wallsc export   "Proje.wpj" shp cikti/magara
    build/wallsc import   eski.mak yeni/proje.wpj
    build/wallsc replace-lines "Proje.wpj" ANKET 12 "A1	A2	10.5	45	-5" --expect A1 --write

Değişiklik yapan komutlar `--write` verilmedikçe yalnızca önizleme gösterir; yazarken eski dosyanın tarihli
bir `.bak` kopyasını bırakır.

Tüm komutlar: `build/wallsc help`. LLM'ler için kılavuz: `AGENTS.md`. Hızlı sınama: `make test`.

## Ne özgün, ne yeni

| Parça | Kaynak |
|---|---|
| `.srv` ayrıştırıcı, `.wpj` belirteçleyici | `Walls32/wall-srv.cpp`, `trx_str/cfg.c` (değiştirilmeden) |
| Sapma, datum, UTM | `wallmag.cpp`, `gpslib`, `res/igrf.bin` (değiştirilmeden) |
| Döngü dengeleme | `Walls32/wallnet` (değiştirilmeden) |
| Dosya/veritabanı | `dbf_file`, `trx_file`, `trx_csh` (değiştirilmeden) |
| SVG, shapefile, VRML, SEF yazıcıları | `wallsvg`, `wallshp`, `wall-wrl.cpp`, `wallexp` (eski DLL'ler) |
| Dışa aktarma ve raporların uygulama tarafı | `expshp.cpp`, `expwrl.cpp`, `expsef.cpp`, `seglist.cpp`, `lrudshp.cpp`, `hull2d.cpp` ve `plotlrud.cpp`, `seghier.cpp` dosyalarının çizim içermeyen bölümü |
| SEF ve Compass içe aktarma | `wallsef`, `wallcss` (eski DLL'ler) |
| İletiler ve rapor biçimleri | `Walls.rc` metin tablosu |
| Pencere sınıflarının yerine geçenler, segment ağacı | `compat/review/review_shim.h`, `src/review.cpp` |
| Proje ve anket düzenleme, coğrafi hesap komutları | `src/edit.cpp`, `src/geo.cpp` (yeni; hesaplar `wallmag.cpp`) |
| Derleme akışı, istatistikler | `src/engine.cpp`: `compile.cpp`'nin MFC'siz aktarımı |
| Proje ağacı | `src/project.cpp`: `Prjdoc.cpp` mantığının aktarımı |
| Windows yerine geçen parçalar | `compat/`, `src/platform.c` |

Özgün dosyalar değiştirilmez. Derleme sırasında `build/` içindeki kopyalarda şu uyarlamalar yapılır (hepsi
`Makefile` içinde görünür): `PASCAL` için `__stdcall`, MSVC'nin kabul ettiği birkaç tür dönüşümü, `wall-wrl.cpp`
için standart `va_list` ve `expshp.cpp` için alan boyuna uyan önek kopyası. Sonuncusu bir hata düzeltmesidir: Walls
8 karakterden uzun önekleri 10 baytlık alana taşırır. Benzer biçimde, VRML'de mutlak değeri 0,1'den küçük
koordinatlar Walls'ın MSVC `_fcvt` kullanımından bağımsız olarak doğru yazılır.

## Doğrulama (13.12.2026)

Walls 2.2.4.0 ile karşılaştırma, Kaua North Maze (1493 ölçüm, 503 döngü):

- `.NTP` (2666 çizim noktası) ve `.NTN` kayıtları bayt bayt aynı.
- `.NTV` ve `.NTS` kayıtlarında yalnızca 13 alan farklı; en büyük fark 2×10⁻¹⁵ m (son bit).
- Walls'ın ekranda gösterdiği 1076 travers istatistiği (F-oranı, UVE, float/bridge durumu) ve 42
  ölçüm satırı aynı. Tek fark: Walls iki traverste duruma bağlantı numarası ekler (`<FLT-006>`),
  `wallsc` yalnızca durumu yazar.
- Süre yaklaşık 30 ms, bellek 13 MB.

Yöntem: Walls ayrı bir Wine prefix'inde ekransız (`Graphics=null`) çalıştırıldı ve derle komutu
pencere iletisiyle gönderildi.

Dışa aktarma, Walls'ın KRMNDR için ürettiği dosyalarla karşılaştırıldı:

- VRML bayt bayt aynı.
- SVG, aynı ölçekte yalnızca tarih satırı ve ölçeğin yuvarlanmasından gelen 0,001 birimlik farklar içerir.
- Kaua SEF olarak dışa, sonra yeniden içe aktarıldığında 1493 ölçüm ve 990 istasyon korunur (uzunluk farkı 6 mm).
- Shapefile, SVG birleştirme ve Compass içe aktarma çalıştırıldı, ancak özgün Walls çıktısıyla karşılaştırılmadı.

## Sınırlar

- Yalnızca Linux x86/x86-64. Motorda 32 bit x86 assembly ve 32 bit `long` varsayımı var; ARM ve
  macOS için bu kısımların yeniden yazılması gerekir. Windows derlemesi denenmedi.
- GPS'ten indirme, yazdırma, bitmap/metafile ve renk geçişleri yok. Profil görünümü SVG'ye aktarılamaz (Walls'ta da öyle).
- Özgün depoda lisans dosyası bulunmuyor; dağıtmadan önce sahiplerine danışın.
