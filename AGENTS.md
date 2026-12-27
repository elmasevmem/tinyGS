# Proje notları (yapay zekâ asistanları için devir belgesi)

Bu belge, bu çatalda (fork) Claude Code ile yapılan çalışmanın özetidir. Başka bir asistan (ör. Antigravity) işi buradan sürdürebilsin diye yazıldı. Son güncelleme: 19 Aralık 2026.

## 1. Kullanıcı ve çalışma kuralları

- Kullanıcı Türkçe yazar. **Yanıtlar Türkçe, kısa ve net** olmalı.
- Amatör telsiz çağrı işareti TA8WTF. İstasyon adı `TA8WTF_HELTEC`.
- Kişisel veri (e-posta, konum, OTP kodları, şifreler) yanıtlarda, commit'lerde ya da herkese açık metinlerde tekrarlanmaz. Konsol çıktılarındaki `Generated OTP` kodları yazılmaz.
- **TinyGS sitesi ve API'si (app.tinygs.com, api.tinygs.com) kullanılmaz.** Site verisi gerekiyorsa kullanıcı CSV olarak indirip verir.
- Push **yalnız** `elmasevmem/tinyGS` çatalına yapılır.
- Upstream'e (`tinygs/tinyGS`) PR, issue veya Telegram gibi herkese açık paylaşımlar kullanıcının onayıyla ve kullanıcının kendisi tarafından yapılır. Asistan yalnız metni hazırlar. (Son seferde kullanıcı PR açmaktan vazgeçti; hazırlanan dal duruyor, bkz. §3.)
- **Derleme ve yayın yalnız Heltec kartı için** yapılır ("bundan sonra güncellemeleri sadece heltec için yap"). LightTracker dalı dondu.
- Commit mesajları İngilizce, sonunda yazar satırı (ör. `Co-Authored-By: ...`). Commit'lere model adı/kimliği yazılmaz.
- Kullanıcı "CRC not fixed" türü gereksiz günlük satırlarını istemedi; günlük satırları anlamlı ve az olsun.
- Kullanım koşulları konusunda kullanıcı "her şey olduğu gibi kalsın" dedi; konu tekrar açılmaz.

## 2. Donanım ve istasyon

- **Kart:** Heltec Wireless Stick V3. ESP32-S3, 8 MB flash, PSRAM yok, SX1262 (433 MHz sürümü), 64×32 OLED. Pinler Heltec LoRa32 V3 ile aynı; web panelinde "HELTEC LORA32 V3" şablonu kullanılır. Ayrıntı: `HELTEC_WIRELESS_STICK_V3.md`.
- Kart yerel ağda, web paneli tarayıcıdan açılıyor (IP kullanıcıda).
- **Anten:** Dışarıda, kuzeye bakan pencerenin önünde 0.5 m'lik kol üzerinde.
- **Güç:** Zayıf USB besleme + pil. Pil 3.7–3.85 V civarında dolaşıyor, tam dolmuyor.
  - Güncellemeden sonraki yeniden başlatmalarda `BROWNOUT` görülmesi beklenen bir durum.
  - Açılıştaki pil ölçümü, WiFi ve radyo başlarken yük altında alındığı için düşük çıkar.
  - Pil ölçüm çarpanı 5.091.
- **WiFi:** Normalde -62…-65 dBm. Cihaz koltuk altına konunca -78…-82 dBm'e düştü, kopma olmadı. Station options'da düşük WiFi gücü (11 dBm) açık; brownout'ları azalttı.
- **WiFi hızı (21 Aralık):** Keenetic Hero DSL, 2.4 GHz yalnız 802.11n, kanal 6, 20 MHz. Kart zamanla 11b / 1 Mbit'e düşüyor, indirme 3–11 KB/s idi. Modemde **TX Burst kapatılınca** GitHub indirmesi takılmadan **25–27 KB/s**'e çıktı (1.8 MB 66 sn). TX Burst kapalı kalmalı; 256-QAM'e dokunulmadı. VHT uyumluluk modu kartı etkilemez (kapalı). Kart yalnız Hero DSL düğümüne bağlanabiliyor (Buddy 5 / Omni kapalı). ab63f02'den sonra indirme başında en büyük boş blok 34.8 → 55.3 KB.
- **Gürültü tabanı:** Normalde yaklaşık -111 dBm. Ölçüm o an dinlenen kanalın bant genişliğine bağlı: 500 kHz LoRa, 125 kHz LoRa'dan yaklaşık 6 dB yüksek; FSK daha düşük. Son durum (19 Aralık akşamı): kart bir şarj aletine takıldı ve gürültü -103…-107 dBm'e çıkmış gibi görünüyor. Kullanıcıya şarj aletini çıkarıp/takıp karşılaştırma testi önerildi; sonuç henüz gelmedi.

## 3. Depo, dallar ve sürümler

- Çatal: https://github.com/elmasevmem/tinyGS (yerel remote adı küçük harfle `.../tinygs`; git'in "repository moved" uyarısı zararsız).
- Upstream: https://github.com/tinygs/tinyGS. Bizim `main`, `upstream/main`'in (0890fb1, 3 Ekim 2026) tamamını içerir. `upstream/beta` daha yeni; ondan seçilen parçalar alındı (bkz. §5).

| Dal | Amaç |
|---|---|
| `main` | Ana geliştirme dalı |
| `heltec-stick-v3` | `main`'in aynısı (push sırasında birlikte güncellenir) |
| `builds` | Hazır firmware dosyaları. Kartın "Update from GitHub" özelliği buradan indirir |
| `lighttracker-8mb` | 3c5adf3'te donduruldu, dokunulmaz |
| `fix/mqtt-buffer-long-fsk-upstream` | Upstream `beta`'ya önerilecek MQTT tampon düzeltmesi (9bd49d0). PR açılmadı; kullanıcı "kalsın, silme" dedi |

**Sürüm zinciri (bu oturumda):**
31c09c9 (Listen düğmesi) → 3d3a9b7 (kanal tutma) → a615503 (bellek + güncelleme yeniden deneme) → 3eaaf40 (koyu tema) → 86f81f2 (düşük WiFi gücü, saat düzeltmesi) → 4132477 (koyu temada logo) → 0942476 (AX.100 Mode 5 + MQTT 1280) → e353c75 (FSK tahmini SNR) → cbfa35e (MQTT kopma nedenleri, Antigravity) → 484d4c0 (pil geçmişi 30 dk, CCSDS tabloları const; ~10.5 KB statik RAM kazancı, 136 → 125.8 KB) → a764571 (MQTT keep-alive 60 sn, DNS hatası doğru yazılıyor) → **66fbf69 (hafif gösterge paneli: betikler app.js'te tarayıcıda saklanıyor, harita tarayıcıda çiziliyor, sayfa gizliyken istek yok; WiFi sinyal grafiği; gürültü+WiFi geçmişi 24 sa/5 dk + 7 gün/30 dk; konsol tamponu 8 KB; logo kaldırıldı; statik RAM 110.9 KB)** → **28985bd (dosya yükleme: tam ve doğrulanmış imaj olmadan yeniden başlatma yok, 20 sn takılma toleransı, GitHub güncellemesi sürerken reddedilir, başarısız yükleme günlüğe yazılır)** → **5d1b9ad (güncelleme ve dosya yüklemesi sırasında WiFi verici gücü 19.5 dBm, düşük güç seçeneği açık olsa bile; indirme hızı KB/s günlükte)** → **c46fd58 (WiFi kopmasında neden kodu 0 ise MQTT yeniden bağlanma satırı yazılmıyordu; düzeltildi)** → **ab63f02 (kısa FSK paket taşma korumaları; ArduinoOTA/mDNS ve logos.h kaldırıldı; CSV/konsol indirmede boost + radyo/MQTT işletme, indirme sırasında paket kayda eklenmez; 3 ardışık MQTT hatasında WiFi yenileme, 15 dk bekleme, her yeniden bağlanmada Options::apply(true); Keeping/reset günlük satırları seyreltildi; 7 günlük brownout sayacı NVS'de, saat ayarlanınca kaydedilir; ESP32-S3'te Vbat=0)** → **3485af0 (Sürüm 2, bellek: ConsoleLog flush 1 KB'lık parçalarla yığında, ikinci 6 KB kopya yok; writeText yığın tamponu; MQTT'de rejectedTle/selectionJson/atama hash'i tek `scratchBuf` paylaşıyor (selectionJson önce TLE'yi okuyor); RX kuyruğu 10 → 6; statik RAM 108.9 → 99.7 KB)** → **1373c4d (akıllı seçim: yeni geçiş, mevcut geçiş bitene kadar beklemekle kaybedilecek kısmıyla (switchGain = tüm puan − mevcut bitince kalan puan) karşılaştırılıyor; 1.5/1.2 kuralı buna uygulanıyor. Tepedeki uydu yeni doğan uydu için bırakılmıyordu düzeltmesi; minutesInView'a startMinute/endMinute eklendi)** → **aaf4d36 (retakeRejected: betterPass'i sağlayanlar içinden en büyük kazançlı aday alınır, panel kartı da aynı adayı işaretler; geçiş sonu = açık göğün (w ≥ 0.5) bittiği dakika, yoksa w > 0)** → **0e74e37 / 1fae906 (Sürüm 3; 1fae906 haritayı en fazla 640 px yapar ve yayımlanan odur: Power kartında boş bellek/en büyük blok/en düşük ve MQTT kopma sayısı + son neden (`disconnectFor` kapatmaları sayılmaz); CSV ve konsol için `?h=24` son 24 saat indirme; Station options JSON dışa/içe aktarma (`/options?export=1`, `import` alanı, 1 KB sınır, sınır kontrolleri); uydu başına gün özeti (yerel gün, tüm Tianqi tek satır, SNR yalnız doğru CRC'lerden, gün devri yalnız `clockSet()` iken; `/sumt.bin` bugün, `/sumy.bin` dün; panelde Today/Yesterday tabloları, gün devrinde konsola "Day summary"); restoreAssignment puanına Tianqi çarpanı. Statik RAM 100.2 KB)** → **01b2489 (gün özeti: filtrelenen CRC hataları da sayılır (`Stats::countFilteredCrcError`, yalnız özette), 32 satır, sıralama doğru CRC sayısına göre, "others" en altta. Statik RAM 100.7 KB)** → **611c69a / 0540c4e (gün özeti: Today/Yesterday düğmeleri, ilk 16 satır + More, 64 uydu (`SUM_LEN`), dün dosyadan satır satır okunuyor; filtrelenen CRC'si doğru paketler de (ör. Grifon 147 B) "Good CRC"de sayılıyor (`Stats::countFiltered`); tablo telefona sığıyor. Statik RAM 101.5 KB)** → **8315baa (1aff3ac: indirme CPU'yu 240'tan 160'a düşürmüyor, yalnız 80 ise 160'a çıkarıyor; 564f75b: Station options'ta CPU hızı 80/160/240 MHz seçimi (NVS `cpumhz`, eski `cpu80` bir kez okunur; dışa aktarmada MHz, eski 0/1 de okunur), seçim kartı altındaki uzun açıklama kaldırıldı; 8315baa: panel sırası harita → seçim → konsol → durum kartları → pil → istatistik; son paketler 8 satır + More; seçim tablosu 360 px'e sığıyor)** → **e7a4e3e (gökte hiçbir şeyi kalmamış aday için Keeping satırı yazılmıyor, yalnız sayılıyor)** → **11e3367 (Doppler yeniden ayarı (`setFrequency()` → `begin()`, alınan paketi keser) paket alınırken bekliyor: SX126x'te sync word/LoRa header IRQ bayrakları açık, `IRadioHal::rxInProgress()`; en fazla 3 sn. FSK geçiş sonunda konsola tek satır: yeniden ayar sayısı ve kaçı bekledi)** → **16d355d (o satır uydu değişince, yeni uydu LoRa olsa da hemen yazılıyor; kontrol `tle()` başında)** → **870d29e (bant genişliğine göre 24 saatlik gürültü tabanı özeti — RAM'de ~0.4 KB, panelde grafik altında; Tianqi dışı LoRa paketlerinden tahmini `foff` önerisi — uydu başına 1 oy, Station options'ta salt okunur ipucu, RAM'de ~0.3 KB; CSV/konsol indirmesinde bağlıyken `processRxQueue()`. Statik RAM 102,256 B)** → **ec9228d (Logger (UDP): Station options'ta IP:port; her paket CSV satırı (biçim `/packets.csv` ile ortak `rowHead`/`rowTail`), her konsol satırı (RAM stage'den, ek tampon yok) ve 60 sn'de bir heartbeat; boot kimliği + sıra numarası; CSV indirmesi sırasında da gönderilir. Statik RAM 102,720 B)** → **b823f15 (UDP'ye giden konsol satırları 1 KB'a kadar kesilmeden gidiyor; önce 256 B'ta kesiliyordu)** → **9dff02b (Station options'ta "Never switch to" listesi (NVS `skipsats`, 63 karakter, virgülle ayrılmış, büyük/küçük harf duyarsız): bu uydulara atama reddedilir ve saklanmaz, puanı 0, açılışta devam edilmez; Listen yine çalışır. SM-3.1_2TX için eklendi: 15–17 Aralık'tan beri susmuş, bizde 15 dinlemede 0 paket)** → **0455d4c (`Options::skipped()` yalnız akıllı seçim açıkken geçerli; açılışta radyo hazır değilken listedeki uydu alınır, puanı 0 olduğu için sonraki atamada bırakılır)** → **f3c4283 (web konsol tamponu `Log::log` için mutex: ana döngü ve async günlük görevi aynı anda yazınca satırlar karışıyordu; satır sona ekleniyor (kendine snprintf yok); web konsolu satırları `Log::copyLog` ile kilit altında kopyalıyor)** → **7c28a40 / 0630cf9 (akıllı seçimde FSK uyduları için ayrı en düşük yükseklik `fskMinEl`, NVS `fskminel`, 0–45; 0630cf9'da varsayılan 10° ve yayımlanan odur (7c28a40 15° idi, kurulmadı). 9–25 Aralık tüm paketler, Tianqi hariç: FSK 0–10° 41/13 doğru, 10–15° 138/49, 15°+ %59; LoRa %64, %69, %81. `minutesInView()` son parametre `fsk`; reddedilen atamalarda `fsk` bayrağı payload'dan okunuyor)** → **527942d (ET-001 paketleri Tianqi gibi uyduya göre adlandırılıyor: atama `Surv-ET-001`, 60 B çerçeve, başlık FE / from 1..26 / 00 → `ET-001` + harf (1 A, 2 B, 4 D; site adlarıyla 78/78 eşleşti, 3 = C henüz duyulmadı); yalnız doğru CRC'de; konsol, paket kaydı, UDP ve gün özeti bu adı kullanıyor)** → **1c5dd40 (Doppler yeniden ayarında (`setFrequency()` → `begin()`) "Starting to listen" satırı yazılmıyor (`dopplerRetuning` bayrağı); sayı geçiş sonundaki "Doppler retunes" satırında)** → **78cdb2a (Update from GitHub sayfasında kurulu sürüm yine "Installed" gösteriliyor: `git_version` `git describe` biçiminde (`2603242-217-g1c5dd40`), `isInstalled()` artık `-g<commit>` de eşleştiriyor)** → **26dfe16 (Station options'ta FSK alıcı bant genişliği: listedeki uydular (NVS `widesats`, varsayılan GeoScan-2, GeoScan-4, GeoScan-5) için en az `fskBw10`/10 kHz (NVS `fskbw`, 0/293/390/469, varsayılan 29.3 kHz; sunucunun değeri 23.4). Neden: GeoScan Data paketlerinde 5–12 dB SNR'de bile dağınık bit hataları, 23–27 Aralık 216 paketten 47'si doğru CRC; beacon ve görüntü paketleri daha iyi. Etkisi birkaç gün sonra karşılaştırılacak. Statik RAM 102,880 B)** → **a1ae757 (aynı listeye FSK frekans kaydırma `fskShiftHz` (NVS `fskshift`, ±5000, varsayılan +1500 Hz), yalnız `beginFSK()` frekansına eklenir (LoRa, foff ve tahmini etkilenmez; Doppler yeniden ayarı korur). Neden: GeoScan Data paketlerinde havadaki bitlerde 0→1 %2.22, 1→0 %0.17 (13×) — sinyal frekans kaymış (SX126x: 1 = +sapma). Ölçüm: 0→1 azalırsa yön doğru, 1→0 artarsa −1500 denenir; sonra 23.4 kHz ile de karşılaştırılacak. ERMIS'te hatalar dengeli, listeden çıkarılması önerildi. Statik RAM 102,880 B)**.

**GeoScan frekansı (27 Aralık, düzeltme):** +1500 yanlış yöndeydi. Telegram'da bir kullanıcı SatNOGS gözlemi 15715636'yı gösterdi: aynı 435.3385 MHz'de, Doppler düzeltilmiş şelalede GeoScan-4 sinyali yaklaşık **−4.5 kHz**'de (SatNOGS DB verici 435.3350). Demek ki bu kartta sinyal aşağıdayken havadaki 0'lar 1 okunuyor (ton yönü varsayımı tersti). Kullanıcı 19:20'de listeyi `GeoScan-4, GeoScan-5`, kaydırmayı **−4500 Hz**, bant genişliğini 29.3 kHz yaptı; ikinci bir SatNOGS gözlemi (15726885) −3.4 kHz gösterince **−4000 Hz** yaptı. Karşılaştırma için 23–27 Aralık: Data 47/216, beacon 40/62, görüntü 48/77 doğru CRC. Koddaki varsayılan (+1500) ve Options.h yorumu bir sonraki derlemede düzeltilmeli. Aynı kullanıcı: SX126x FSK'da uzunluk/senkron sorunları var, görüntü gibi toplu veri için SDR gerekir.

Sürüm 2 (3485af0) ve Sürüm 3 (0e74e37) yapıldı. Kalan büyük statik alan: `rejected[8]` × 1 KB (MQTT_Client.cpp), istenirse 6'ya indirilebilir. Kozmetik `restoreAssignment` notu Sürüm 3'te düzeltildi.

`builds` dalı a1ae757 sürümünü taşıyor. 0e74e37 hiç kurulmadı, yerine 1fae906 geçti. Eski sürümler `heltec-stick-v3/archive/fw-<hash>.bin` içinde; en yeni 7 eski sürüm `builds.json`'da da listeli, kart "Update from GitHub" sayfasından geri kurabiliyor (66fbf69'dan itibaren). 20 Aralık'ta MQTT kopmaları ve web yavaşlığı incelendi: panel açılınca ana döngü 10–23 sn duruyor ("loop paused"), MQTT keep-alive 15 sn olduğu için bağlantı kopuyor. Test için kart bir süre 4132477'ye döndürüldü; sonra 484d4c0 ve a764571 yayınlandı. İzlenmeye devam.

## 4. Derleme ve yayın rutini (yalnız Heltec)

Her adım bir öncekinin başarısına bağlıdır; biri başarısız olursa durulur.

1. Değişikliği `main`'e commit et.
2. Derle:
   ```
   pio run -e heltec-stick-v3
   ```
   Derleme 30–100 s sürer. Yapay zekâ oturumunun ağında PlatformIO kayıt sunucusu kapalıysa `platformio.ini`'nin bir kopyasında `improv/Improv@^1.2.4` satırı `https://github.com/improv-wifi/sdk-cpp.git` ile değiştirilip `pio run -c <kopya> -e heltec-stick-v3` kullanılır. Bu değişiklik commit'lenmez.
3. Günlükte `[SUCCESS]` olduğunu kontrol et.
4. Firmware'in commit'i içerdiğini doğrula; şu komut `1` yazmalı:
   ```
   strings .pio/build/heltec-stick-v3/firmware.bin | grep -c <kısa-hash>
   ```
5. Push et:
   ```
   git push origin main main:heltec-stick-v3
   ```
6. `builds` dalını ayrı bir worktree'de güncelle:
   ```
   git worktree add ../wt-builds builds
   ```
   Sonra worktree içinde:
   - `.pio/build/heltec-stick-v3/` içinden `bootloader.bin`, `partitions.bin` ve `firmware.bin`'i `heltec-stick-v3/` klasörüne kopyala. `firmware.factory.bin`'i `heltec-stick-v3/factory.bin` adıyla kopyala.
   - Eski hash'i yenisiyle değiştir:
     ```
     sed -i s/<eski>/<yeni>/g heltec-stick-v3/README.md heltec-stick-v3/builds.json README.md
     ```
   - Tarihi güncelle (D = `git log -1 --format=%cs <yeni>`):
     ```
     sed -i "s/\"date\": \"[0-9-]*\"/\"date\": \"$D\"/" heltec-stick-v3/builds.json
     ```
   - Manifest'i üret (`heltec-stick-v3/manifest.json` yazılır):
     ```
     python3 tools/make_manifest.py heltec-stick-v3
     ```
   - En üstteki sürümün `notes` alanı yalnız o sürümdeki değişikliği anlatan kısa bir satır olur (tüm özellik listesi değil); eskiler "Older version: ..." ile başlar.
   - Sağlama dosyasını yenile:
     ```
     (cd heltec-stick-v3 && sha256sum *.bin > SHA256SUMS)
     ```
   - **Yedek:** Yeni sürümü koymadan önce eski `firmware.bin`'i `heltec-stick-v3/archive/fw-<eski>.bin` olarak kopyala. `builds.json`'a en başa yeni sürüm, ardından en yeni 7 eski sürüm (`"file": "archive/fw-<hash>.bin"`, kısa not) girsin; toplam en fazla 8 (kartta `MAX_BUILDS`). `archive/README.md` tablosuna satır ekle ve `(cd heltec-stick-v3/archive && sha256sum *.bin > SHA256SUMS)` çalıştır.
   - Commit edip gönder:
     ```
     git push origin HEAD:builds
     ```
7. Kullanıcı kartı web panelindeki "Update from GitHub" ile günceller.

**Bellek uyarısı:** Statik bellek kritik. 31c09c9'da eklenen ~2 KB statik tampon, MQTT TLS açıkken GitHub listesinin okunmasını bozdu ("connection refused"). a615503'te ortak tampon (`replayBuf`) ile düzeltildi. Yeni statik tampon eklerken dikkatli olunmalı.

## 5. Çatalın upstream'e göre eklediği başlıca özellikler

Ayrıntı için `git log upstream/main..main`. Özet:

- **Akıllı uydu seçimi:** Yön ağırlıkları (gök haritası), geçiş puanı, reddedilen atamaları saklayıp geçiş bitince geri alma, Tianqi puan çarpanı.
  - Gösterge panelinde seçim kartı ve gök grafiği var.
  - **Listen** düğmesi bir uyduyu puandan bağımsız, geçişi bitene kadar (en fazla 30 dk) dinler. **Auto** düğmesi akıllı seçime geri döner.
- **Kanal tutma:** Aynı adlı uydu (ör. Tianqi) için son 60 s içinde CRC'si doğru paket alınan kanal korunur; başka kanala geçilmez.
- **Station options sayfası:** Yerel frekans sapması (sunucununki yok sayılıyor), sunucunun reset komutlarını yok sayma, pil koruması, CPU 80 MHz, WiFi güç tasarrufu, düşük WiFi gücü (11 dBm), 1 bit CRC düzeltme, uzun FSK paketlerini CRC hata işaretsiz gönderme, FSK ince Doppler takibi, paket gelince LED, pil kalibrasyonu.
- **Paket kaydı:** Flash'ta en fazla 1024 KB; CRC hatalı ve filtrelenmiş paketler dahil; CSV olarak indirilebilir.
- **Konsol:** Renkli web konsolu, flash'ta günlük, paket gelince bip sesi.
- **İstatistikler:** Gürültü tabanı ve pil geçmişi (7 gün), günlük paket sayıları, sıradaki geçişler.
- **Update from GitHub:** `builds` dalından OTA güncelleme. İndirme sırasında MQTT kapatılır; 4 deneme yapılır.
- **Yeniden başlatma:** Sebebi kaydedilir (NVS). Açılışta son uyduya devam edilir (saat ayarlanana kadar beklenir).
- **Koyu tema:** Sağ üstteki düğme Otomatik / Koyu / Açık arasında geçiş yapar.
- **Heltec Wireless Stick V3 desteği:** 64×32 OLED sayfaları; ekran 60 s sonra kapanır, PRG düğmesi uyandırır; pil okuma.
- **Upstream `beta`'dan alınanlar (0942476):** AX.100 Mode 5 çözücü (`tinyGS/src/BitCode/ax100_mode5.*`, `decode_rs*`, `golay24*`, `randomizer*`, `ccsds_tables.cpp`, `fixed.h`), CRC-32C kontrolü, harita betiğindeki `wmx.status` düzeltmesi, radyo hazır değilken `!p` koruması, `getTZ()` sınır kontrolü. Upstream'in `set_password` MQTT komutu, RadioLib 7.8.1 ve LR2021/EoRa-PI desteği bilerek **alınmadı**.
- **MQTT tamponu 1280 bayt:** FSK rx mesajı paketi iki kez taşır (`data` + `data_raw`, base64). 255 baytlık paket yaklaşık 1070 baytlık MQTT mesajı demek. Upstream'deki 1000/1024 baytlık tamponda bu paketler sessizce gönderilmiyordu. Başarısız gönderim artık günlüğe yazılıyor.
- **FSK tahmini SNR (e353c75):** SX126x FSK'da SNR vermez; RadioLib `RADIOLIB_ERR_WRONG_MODEM` (-20) döndürür ve bu değer SNR diye gidiyordu.
  - Paket yokken her 2 s'de anlık RSSI okunup ortalanır; bu gürültü seviyesidir.
  - SNR ≈ paket RSSI − gürültü, 0.25 dB adımlarla. Siteye de gönderiliyor (kullanıcı onayladı).
  - Çift kesme kontrolü artık radyonun kendi değerini karşılaştırıyor.
  - Bu değer LoRa SNR'siyle karşılaştırılamaz: LoRa gürültü altından alabilir (SF10 yaklaşık -15 dB'ye kadar), FSK tahmini neredeyse hep ≥0 çıkar.

## 6. Radyo ve uydu bilgileri (gözlemler)

- **Tianqi:**
  - 100 baytlık paketler; 8. bayt uydu numarası.
  - İki kanal: SF9 500 kHz @ 400.45 MHz ve SF10 125 kHz @ 400.265 MHz.
  - Paketlerin yaklaşık yarısı veri taşır (yer cihazlarından gelen IoT mesajları; içerik çözülmez), yarısı sıfırla doludur.
  - 2. bayt F0–F5 arası değişir.
  - Kısa çerçeveler (8 ve 16 bayt) uydu kimliği taşımaz, site bunları "Unrecognized" gösterir.
- **AX.100 Mode 5 (framing 10) kullanan uydular:** SNIPE B/D, BEE-1012, SD-1_SAT, ERMIS-1/2/3, UEL-Y-SYS. Sunucu bu uydular için framing 10 gönderiyor.
  - Kayıtlı paketlerle çevrimdışı test sonuçları: SNIPE D 60/66, BEE-1012 6/37, SD-1 4/9, ERMIS 20/52 paket CRC-32C doğru çözüldü.
  - 19 Aralık'ta kartta 5 BEE-1012 paketi çözülüp siteye doğru olarak gitti (site CSP başlığını okuyabiliyor).
  - Çözülme SNR'ye bağlı: yaklaşık 8 dB üstü çözülür, 5 dB altı genelde çözülmez.
  - Hatalar paket boyunca dağınık ve çoğu yan yana iki bayt halinde, yani gürültü kaynaklı; bit kayması değil.
  - Reed-Solomon en fazla 16 bayt düzeltir (eksik bayt varsa daha az).
  - Başlığı (Golay) okunamayan paketlerde tüm uzunluklar denendi, hiçbiri kurtarılamadı.
  - Çerçeve kısa olsa da radyo sabit 255 bayt alır; çerçeve sonrası gürültüdür.
- **Grifon:** 0. bayt uzunluk alanı. 0x8E (143 B) kabul edilir; 0x92 (147 B) filtrelenir (başka mesaj tipi).
- **2026-257 ve 2025-313 grubu nesneler:** Bob N6RFM ile yazışıldı. İlk bayt birim kimliği: 2026-257 için 49–4D, 2025-313 için 40–47. ANSAT-1 (ilk bayt 45) = 2025-313Q, NORAD 67262.
- **PROVES (Electra/Taygeta/Maia):** 437.4 MHz, SF8. Sunucu tarafı Python çözücüsü var; karta bir şey eklemez. Bizde yalnız bir CRC hatalı Taygeta paketi var.
- **SX1262 ve bu kart:** 150–960 MHz ayarlanabilir, ama 433 MHz eşleştirme devresi yüzünden 868 ve 137 MHz pratik değil. WREN-1 OWL (137.925 MHz LoRa) için SX1278'li bir kart ve 137 MHz anten gerekir.

## 7. Yön ağırlıkları (Station options)

Site CSV'lerinde aynı yükseklikte (15–35°) LoRa paketlerinin ortalama SNR'si karşılaştırıldı:
- KB, K ve KD en iyi yönler (-6 … -7 dB).
- D orta (-10 dB).
- B ve güney yönleri zayıf (-12 … -14 dB).

Kullanıcı 19 Aralık 01:43'te ağırlıkları şöyle ayarladı: **K 85, KD 80, D 40, GD 15, G 10, GB 20, B 40, KB 100**; 90°'den itibaren tam ağırlık, 3° altı hiç. Tianqi puan çarpanı ×0.50'de kalıyor.

Sonraki adım: 2–3 gün sonraki bir site CSV'siyle etkiye bakılacak. Tianqi payı %80'i geçerse çarpan 0.40'a indirilebilir.

## 8. Veri analizi notları

- **Yerel CSV** (`tinygs-packets-*.csv`, kartın paket kaydı). Sütunlar: `time_utc, satellite, mode, frequency_mhz, doppler_hz, rssi_dbm, snr_db, frequency_error_hz, crc_error, filtered, sent_to_tinygs, raw_bytes, data_bytes, raw_hex, data_hex, elevation_deg, azimuth_deg, distance_km, doppler_now_hz, doppler_rate_hz_s, freq_offset_hz, crc_fixed_1bit`.
  - Tianqi paketlerinde konum, atanmış uydunun konumudur. Gerçek uyduyu site bilir; bu yüzden yön analizinde site verisi kullanıldı.
- **Site CSV'si** (`TA8WTF_HELTEC_packets_*.csv`, kullanıcı siteden indirip verir; en fazla 2000 paket). Sütunlar: `serverTimeISO, satellite, mode, elevation, azimuth, rssi, snr, crc_error, parsed, raw_hex, ...`.
- **Konsol günlüğü:** `tinygs-console-*.txt`.
- 19 Aralık'tan önceki FSK SNR değerleri -20 sabittir; analize katılmamalı.

## 9. Açık konular

- **PVE günlükleyici (`tools/pve-logger`, 1e0c64a):** PVE/LXC tarafı hazır; UDP kaydı + istasyonun `/packets.csv?h=N` kaydından boşluk tamamlama (anahtar `time_utc`+`raw_hex`). Firmware tarafı ec9228d'de. LXC: 192.168.1.24, UDP 5514, web 8080; istasyon 192.168.1.109.
- Şarj aletinin gürültüyü artırıp artırmadığı (takılı/çıkarılmış karşılaştırma testi bekleniyor). Yeni bir adaptörse pilin dolup dolmadığına da bakılmalı.
- Yeni yön ağırlıklarının etkisi (2–3 gün sonraki site CSV'si).
- AX.100 uydularından siteye ulaşan paketlerin izlenmesi (SNIPE D, SD-1, ERMIS).
- İsteğe bağlı, istenmedi: ikinci MQTT sunucusu (yellowcooln çatalında var, bellek riski nedeniyle önerilmedi); TTGO/SX1278 kartı için derleme.
- Diğer çatallar tarandı (110 upstream PR'ı ve bilinen geliştiricilerin çatalları). Eklenecek başka bir özellik bulunmadı.
