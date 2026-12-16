# Glue-Forge · Mastering Bus Compressor — v1.0.0

Beatolog Audio. SSL G-Bus'ın sıkı VCA karakteri ile Shadow Hills'in optik kademesi ve
transformer rengini birleştiren mastering glue kompresörü.

## Faz 1'de neler var

| Bölüm | Açıklama |
|---|---|
| **Opto kademesi** | Shadow Hills tarzı, VCA'dan önce. ~10 ms attack, programa bağlı release (60 ms → uzun sıkıştırmada ~1.5 s, hücre "hafızası"), en fazla 8 dB. Açılıp kapatılabilir. |
| **VCA kademesi** | SSL G-Bus tarzı feed-forward, stereo bağlı, 1.5 ms RMS dedektör, 3 dB yumuşak diz. |
| **Threshold** | Panel −15…+15 → −25…+5 dBFS (RMS). Panel 0 = −10 dBFS. |
| **Ratio** | 1.5 / 2 / 4 / 10 : 1 |
| **Attack** | 0.1 / 0.3 / 1 / 3 / 10 / 30 ms |
| **Release** | 0.1 / 0.3 / 0.6 / 1.2 s · **AUTO** (SSL: kısa vurgular hızlı, uzun sıkıştırma yavaş döner) · **DUAL** (Shadow Hills: hızlı ilk kademe + 2.5 s kuyruk) |
| **Make-Up** | 0…+15 dB |
| **Mix** | %0–100 paralel kompresyon. Dry da aynı oversampling süzgeçlerinden geçer → faz/tarak sorunu yok. |
| **Transformer** | Nickel (temiz) · Iron (kalın alt, yumuşak üst) · Steel (doygun). Doğrusal kısım korunur, yalnız harmonik eklenir; alt frekans daha çok doyar (gerçek trafo gibi). |
| **SC HPF** | Off / 60 / 90 / 150 Hz (12 dB/okt). Basın kompresörü gereksiz tetiklemesini engeller. |
| **COMP IN** | Kapalıyken kazanç azaltımı tıksız biçimde (20 ms) devreden çıkar; transformer rengi kalır (donanımdaki gibi). |
| **Oversampling** | Canlıda 2x, render'da otomatik 4x (doğrusal faz FIR). Gecikme iki modda da aynı: 60 örnek (44.1 kHz'de 1.36 ms) — render'a geçince DAW gecikme telafisi bozulmaz. |
| **CPU** | Tam plugin (oversampling dahil), 48 kHz stereo: Off %1.1 · 2x %1.9 · 4x %3.1 · 8x %5.7 (tek çekirdek). |

Transformer harmonikleri (−6 dBFS tepe, ölçülen):

| Tip | 50 Hz THD | 1 kHz THD |
|---|---|---|
| Nickel | 0.04 % | 0.03 % |
| Iron | 0.69 % | 0.20 % |
| Steel | 2.4 % | 0.71 % |

Frekans cevabı (küçük sinyal): Nickel düz; Iron +0.35 dB @45 Hz, −0.25 dB @14 kHz rafı; Steel +0.6 / −0.5 dB.

## Kurulum dosyası (DMG / PKG)

Ayrıntılar `KURULUM.txt` içinde. Kısaca:
- **GitHub:** Actions > "Build macOS installer" > Run workflow → testler, derleme, auval, pluginval → DMG + PKG "Artifacts"ta.
- **Kendi Mac'inde:** `Kurulum-Olustur.command` dosyasına çift tıkla → `installer/out`.

Kurulum AU + VST3 + CLAP içerir (universal: Apple silicon + Intel), ücretsiz ve imzasızdır (ad-hoc imza).

## Mac'te derleme

Gereken: Xcode (Command Line Tools), CMake 3.22+.

```bash
cd GlueForge
# Diğer Beatolog projelerindeki JUCE'yi kullanmak için -DJUCE_PATH=/yol/JUCE ekle (yoksa JUCE 8.0.4 indirilir)
cmake -B build -G Xcode
cmake --build build --config Release
```

Derleme bitince AU ve VST3 otomatik olarak `~/Library/Audio/Plug-Ins/Components` ve `.../VST3` klasörlerine kopyalanır.

AU doğrulaması:
```bash
auval -v aufx GlFg Btlg
```

### AAX (Pro Tools)
```bash
cmake -B build -G Xcode -DAAX_SDK_PATH=/yol/aax-sdk
```
AAX SDK, Avid geliştirici sitesinden ücretsiz alınır. Not: imzasız AAX yalnız **Pro Tools Developer** sürümünde açılır; normal Pro Tools için PACE (wraptool) imzası gerekir.

### Üretici kodu
`CMakeLists.txt` içinde `PLUGIN_MANUFACTURER_CODE Btlg`. Diğer Beatolog pluginlerinde farklı bir kod kullandıysan
aynısını yaz, böylece DAW'larda hepsi aynı üretici altında listelenir. `PLUGIN_CODE GlFg` benzersiz kalmalı.

## Testler

```bash
cmake -B build-test -DGF_BUILD_HOST_TEST=ON
cmake --build build-test --target GlueCoreTests GlueForgeHostTest
./build-test/GlueCoreTests                        # 30+ DSP testi (eğri, oran, attack/release, THD, tık, kararlılık)
./build-test/GlueForgeHostTest_artefacts/Release/GlueForgeHostTest ~/Library/Audio/Plug-Ins/VST3/Glue-Forge.vst3
```

Bu sürüm Linux'ta VST3 olarak derlendi ve şunlar doğrulandı: tüm DSP testleri, gerçek host yüklemesi
(44.1/48/96 kHz, değişken blok boyutları), gecikme telafisi, düz frekans cevabı, durum kaydet/yükle, editör.
Ayrıca AddressSanitizer ile bellek hatası yok. AU ve AAX yalnız Mac'te derlenebildiği için orada `auval` ile kontrol edilmeli.

## Faz 2 – Vintage arayüz

Tasarımdaki panel birebir JUCE'ye taşındı (`Source/ui/GlueUI.*`):
- Gümüş, fırçalanmış ve zamanla aşınmış gövde: fırça izi, oksit lekeleri, tanecik, kenar kiri, çizikler, düğme çevresinde parmak kiri
- Tırtıllı, tornalanmış alüminyum düğmeler (ışık sabit, yalnız gösterge döner), panele düşen gölge
- Metal OPTO toggle (rondela, altıgen somun, dişli burç, krom kol + bilye), ışıklı COMP IN, kesme camlı POWER lambası
- Sararmış kadranlı VU: gerçek VU balistiği (~60 ms yükselme / ~250 ms dönüş), ibre gölgesi, cam yansıması
- Siyah eloksal isim plakası, Barlow Condensed + Cinzel yazı tipleri (OFL lisanslı, plugin içine gömülü)

Kullanım:
- Düğme: yukarı/aşağı sürükle, fare tekerleği, **çift tık = varsayılana dön**. Sürüklerken tam değer balonu görünür.
- Kademeli düğmelerde (Ratio, Attack, Release, Transformer, SC HPF) seçili kademe kırmızı yazılır.
- Pencere sağ alt köşeden **%60 – %150** arası ölçeklenir (oran korunur).

Performans: tüm statik çizim editör açılırken bir kez 2x çözünürlükte hazırlanır; sonra her karede yalnız
ibre ve değişen düğme çizilir. Önbellek son editör kapanınca serbest bırakılır (sızıntı yok, ASan + JUCE sızıntı dedektörü temiz).

Arayüz görüntüsü almak (geliştirme aracı):
```bash
cmake -B build-snap -DGF_BUILD_SNAPSHOT=ON && cmake --build build-snap --target GlueForgeSnapshot
./build-snap/GlueForgeSnapshot_artefacts/Release/GlueForgeSnapshot ~/Desktop/glueforge.png 1.0
```

## Faz 3 – Kontrol şeridi

Panelin üstündeki siyah şerit:

| Kontrol | Ne yapar |
|---|---|
| **PRESET ◀ ad ▶** | Ada tıkla → fabrika + kullanıcı listesi, "Save as…", "Show preset folder". Oklar sırayla gezer (başa/sona sarar). |
| **SAVE / DELETE** | Kullanıcı presetini kaydeder (aynı ad = üzerine yazar) / çöp kutusuna taşır (yalnız kullanıcı presetlerinde). |
| **A · B · COPY** | İki ayrı ayar seti. B ilk açılışta A'nın kopyasıyla başlar. COPY etkin seti diğerine kopyalar. Oturumla birlikte kaydedilir. |
| **UNDO / REDO** | Her düğme dokunuşu, tekerlek hareketi (600 ms içinde birleşir) ve preset yüklemesi bir adım. A/B geçişi geçmişi sıfırlar. |
| **MATCHED BYPASS** | İşlenmemiş sinyali işlenmişle **aynı algılanan ses yüksekliğinde** (K-ağırlıklı, ~3 s pencere) çalar. "Daha yüksek = daha iyi" yanılgısı olmadan karşılaştırma. Uygulanan kazanç butonda yazar. |
| **DELTA** | Yalnız devrenin değiştirdiği kısım: sıkıştırmanın aldığı + trafonun eklediği. Make-Up dahil değil. |
| **OVERSAMPLING** | 2x · LIVE ya da 4x · RENDER (otomatik). |

Modlar arası geçişler 20 ms çapraz geçişle, tıksız.

**Fabrika presetleri:** Default · Gentle Mastering Glue · Classic G-Bus Glue · Shadow Warmth · Transparent Control ·
Loud Master Glue · Steel Density (Parallel) · Parallel Punch. Eşikler tipik mastering seviyesine göre ayarlı (panel 0 = −10 dBFS RMS);
kaydın seviyesine göre Threshold'u ince ayarla.

**Kullanıcı presetleri:** `~/Library/Audio/Presets/Beatolog/Glue-Forge/*.gfpreset` (düz XML; başka Mac'e kopyalanabilir).

## Faz 4 – Profesyonel özellikler

**Ön panel (sinyal akışı soldan sağa):** INPUT · THRESHOLD · RATIO · ATTACK · RELEASE · MAKE-UP · MIX · OUTPUT

| Kontrol | Ne yapar |
|---|---|
| **INPUT** (−12…+12 dB) | Dedektörü ve trafoyu daha sert sürer. Steel ile +12'de harmonikler ~4 kat artar; OUTPUT ile seviyeyi geri al. |
| **OUTPUT** (−12…+12 dB) | Son çıkış seviyesi. |
| **M/S MODE** (ST / MID / SIDE) | MID: yalnız ortadaki sinyal (vokal, bas, kick) sıkıştırılır, genişlik bozulmaz. SIDE: yalnız yanlar. Make-Up yalnız işlenen bileşene uygulanır. |
| **METER** (GR / IN / OUT) | VU'nun dış ölçeği kazanç azaltımı, iç ölçeği VU seviyesi (IN / OUT modunda). |

**Servis sayfası** (şeritteki **SETUP**):

| Ayar | Ne yapar |
|---|---|
| **CHARACTER** | Diz: SSL sert (1 dB) ↔ Shadow yumuşak (12 dB). Varsayılan %18 ≈ 3 dB. |
| **STEREO LINK** | %100 tam bağlı (stereo görüntü korunur) … %0 L/R bağımsız. |
| **SC TILT** | Dedektör eğimi ±6 dB (1 kHz eksenli): + tizlere, − baslara daha duyarlı. |
| **LIVE OS / RENDER OS** | Canlı: Off / 2x / 4x / 8x. Render: canlıyla aynı / 4x / 8x. Bildirilen gecikme ikisinin büyüğüdür → render'a geçince kayma olmaz. |
| **METER CAL** | IN/OUT'ta 0 VU = −18 / −14 / −12 / −10 dBFS RMS. |
| **SC LISTEN** | Dedektörün duyduğunu dinlet (HPF + tilt sonrası; M/S'de yalnız işlenen bileşen). |
| **AUTO MAKE-UP** | Ortalama kazanç azaltımını (~2.5 s) otomatik geri verir. |
| **ANALOG VARIANCE** | Sağ kanalda küçük tolerans farkları: eşik +0.3 dB, zamanlar %5 yavaş, trafo %6 sıcak, seviye −0.04 dB. |

Metre ayarları ve oversampling **presetlere girmez** ve A/B geçişinde korunur (oturumla kaydedilir).
Fabrika presetleri yeni ses ayarlarını nötr değerlere çeker (Input/Output 0, Stereo, Character %18, Link %100, Tilt 0).

## Testler (geliştirme)
```bash
cmake -B build-dev -DGF_BUILD_HOST_TEST=ON -DGF_BUILD_SNAPSHOT=ON
cmake --build build-dev --target GlueCoreTests GlueForgeProcessorTest GlueForgeHostTest GlueForgeSnapshot
./build-dev/GlueCoreTests              # 52 DSP testi
./build-dev/GlueForgeProcessorTest_artefacts/Release/GlueForgeProcessorTest   # 39 test: presetler, A/B, undo, durum, oversampling, izleme
./build-dev/GlueForgeRobustness_artefacts/Release/GlueForgeRobustness         # örnek hızları, NaN/Inf, otomasyon, eşzamanlılık, editör
./build-dev/GlueForgeBench_artefacts/Release/GlueForgeBench                   # CPU ölçümü
```
