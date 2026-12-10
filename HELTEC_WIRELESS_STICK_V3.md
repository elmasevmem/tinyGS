# Heltec Wireless Stick V3: kurulum ve LightTracker'dan taşınan ayarlar

Heltec Wireless Stick V3 desteği `main`'e alındı; `heltec-stick-v3` dalı onunla aynıdır. Derleme ortamı
`heltec-stick-v3`, güncellemeler builds dalının `heltec-stick-v3` klasöründen gelir.

## Kart

| | |
|---|---|
| İşlemci | ESP32-S3FN8, 8 MB flash |
| Radyo | SX1262 (150–960 MHz; anten eşleşmesi kartın 433 ya da 868/915 sürümüne göre) |
| USB | CP2102 seri çip (sürücü gerekebilir) |
| Ekran | 0.49" OLED, 64×32 |
| Anten | IPEX (u.FL) soketi |
| tinyGS kart şablonu | **433MHz HELTEC Wireless Stick V3 SX1262 (64x32 OLED)** (yalnız bu dalın derlemesinde; pinler LoRa32 V3 ile aynı, ekran 64×32) |

Pinler: LoRa NSS 8, SCK 9, MOSI 10, MISO 11, RST 12, BUSY 13, DIO1 14; OLED SDA 17, SCL 18, RST 21; OLED güç (Vext) 36;
LED 35; düğme 0. Resmi sürümde bu kart yok: orada **150–960Mhz - HELTEC LORA32 V3 SX1262** seçilir, radyo çalışır ama
ekran 128×64 sanılıp kesik görünür. Bu dalın derlemesinde Wireless Stick şablonu seçilince ekran 64×32'ye göre çizilir.

## İlk kurulum (bir kez USB ile)

Dosyalar `builds` dalında `heltec-stick-v3/` klasöründe. Yeni kartta flash'ı silip `factory.bin`'i 0x0'a yaz:

```bash
esptool.py --chip esp32s3 --port /dev/ttyUSB0 erase_flash
```

```bash
esptool.py --chip esp32s3 --port /dev/ttyUSB0 --baud 921600 write_flash 0x0 factory.bin
```

(Windows'ta port `COM5` gibi olur.) Sonra:

1. Kart "My TinyGS" adında bir WiFi erişim noktası açar; bağlanıp yapılandırma sayfasına gir.
2. İstasyon adı ve şifre, WiFi, MQTT kullanıcı/şifre (tinyGS Telegram botundan), enlem/boylam/yükseklik gir.
3. Kart olarak **433MHz HELTEC Wireless Stick V3 SX1262 (64x32 OLED)** seç (resmi sürümü denerken: HELTEC LORA32 V3).
4. Kaydet, kart yeniden başlar ve sunucuya bağlanır.

Bundan sonraki güncellemeler web arayüzünden: **Update from GitHub** (bu kartın kendi klasöründen indirir).

## Ekran (64×32)

Ekran 3 satır gösterir ve her 4 saniyede bir sonraki sayfaya geçer; PRG düğmesine kısa basınca hemen geçer
(ekran uyuyorsa ilk basış yalnız uyandırır):

1. Dinlenen uydu, `L`/`F` (LoRa/FSK) ve frekans, uydunun yükseklik ve azimutu
2. Son paketin saati, RSSI, CRC durumu
3. Saat (büyük yazı) ve MQTT bağlantısı
4. Web panel IP adresi (iki satıra bölünmüş)
5. Son yeniden başlamanın nedeni (Power on, Software, CRASH, CRASH wdt, Brownout, Deep sleep…) ve çalışma süresi
6. Pil (yalnız pil okuması olan kartlarda)

Yeniden başlama nedeni konsola da yazılır (`Last restart: …`) ve web panelinin Power kutusunda gösterilir; çökme
ve brownout kırmızıdır.

Yeniden başladıktan sonra istasyon, en son dinlediği uydunun görevini RTC belleğinden geri alır (flash'a yazılmaz;
çökme, watchdog, yazılımla yeniden başlatma ve derin uykudan sonra kalır, elektrik kesilince silinir). Saat ayarlanınca,
uydunun bu geçişinden geriye bir şey kaldıysa onunla devam eder (`Going on with … after the restart`); sunucudan
gelen ilk görev de akıllı seçimle bu uyduyla karşılaştırılır.

Açılışta, AP kipinde ve bağlanırken kısaltılmış ekranlar çıkar. Gündüz/gece ters çevirme ayarı burada da geçerli.

## LightTracker'dan geçerken dikkat

- **Aynı istasyon adını kullanacaksan** LightTracker'ı önce kapat; aynı MQTT kullanıcısıyla iki kart aynı anda bağlanamaz.
- **Frekans kayması:** Açılışta görünen `Set Frequency OffSet to -620.000 Hz` TinyGS sunucusundan geliyor (MQTT `foff`);
  sitede değiştirilemiyor. LightTracker'da 5 LoRa paketini diğer istasyonlarla karşılaştırınca doğru değer yaklaşık 0 Hz
  çıktı. Heltec'te Station options'ta **Local frequency offset** açık, değer **0** ile başla; birkaç çok istasyonlu
  LoRa paketiyle (frekans hatası + Doppler, diğer istasyonlarla) kontrol ederiz.
- **Station options** NVS'te tutuluyor, yeni karta taşınmaz; aşağıdaki değerleri yeniden gir.
- **Anten:** Kartta IPEX (u.FL) soket var; mevcut anteni kullanmak için IPEX–SMA ara kablo gerekir.

## Station options (LightTracker'daki değerler)

| Ayar | Değer | Not |
|---|---|---|
| Low battery protection | açık | 3.30 V altında uyur, 3.60 V'ta (şarjda) devam eder |
| Battery calibration | multimetre değeri | Pil takılıyken multimetreyle ölçülen voltajı yaz, çarpan hesaplanır (varsayılan ×4.9) |
| CPU 80 MHz | açık | |
| WiFi power saving max | açık | |
| Long FSK packets without CRC error mark | açık | SX1262 de 65 bayt üstü paketlerde CRC kontrol ediyor; bu ayar burada da geçerli |
| Fine Doppler tracking for FSK | açık | |
| Local frequency offset | açık, 0 Hz | sunucunun −620 Hz değeri yerine; Heltec'in kendi değeri ölçülünce düzeltilir |
| Correct a single wrong bit | açık | CRC tutmayan ≤128 baytlık paketlerde tek bit hatayı düzeltir |
| Smart satellite selection | açık | eski "Horizon mask"ın yerine geçti |
| Yön katsayıları (%) | **K 85, KD 50, D 35, GD 10, G 5, GB 5, B 10, KB 100** | 10 günlük paketlerden ölçüldü (kuzeye bakan pencere); firmware'in varsayılanı, girmen gerekmez |
| Her yön tam sayılır | **90°** (kapalı) | Tepede de bina var; varsayılan |
| Hiç sayılmaz | **3°** altı | |

Anten yeri değişirse maskeyi de yeniden düşünmek gerekir.

## Hangi özellik Heltec'te çalışır

| Özellik | Heltec Wireless Stick V3 |
|---|---|
| Akıllı uydu seçimi (yön katsayıları, yükseklik puanı, reddedilenleri geri alma) | Evet |
| Hassas FSK Doppler takibi, uydu değişiminde Doppler sıfırlama | Evet |
| Uzun FSK paketlerinde CRC işareti yok; eksik CRC ayarında kontrolü atlama; tek bit CRC düzeltme | Evet |
| Paket arşivi (CSV), konsol logu (flash'ta), istasyon performansı, gürültü geçmişi, geçişler | Evet (8 MB düzen: 1.9 MB veri alanı) |
| Uydu uzaklığı, yörüngeden Doppler ve CSV sütunları | Evet |
| Update from GitHub | Evet, kendi klasörü `heltec-stick-v3/` |
| TinyGS sunucusundan otomatik güncelleme | **Kapalı** (resmi firmware bu özellikleri silerdi) |
| 410–493 MHz sınırı | **Yok**: SX1262 400–410 MHz'i de ayarlayabiliyor; o uydular da gelir (433 sürümünün anten eşleşmesine bağlı olarak) |
| Radyo beslemesi GPIO21 | Yok (LightTracker'a özgü; Heltec'te GPIO21 OLED reset) |
| Pil gerilimi, pil geçmişi, düşük pil koruması | Var: pil GPIO1'deki 390k/100k bölücüden (×4.9) okunuyor, bölücü GPIO37 ile açılıyor; GPIO37'nin LOW mu HIGH mı olacağı ilk ölçümde iki seviye denenerek bulunuyor (log'da yazar). Çarpan Station options'tan multimetre değeriyle ayarlanır. 64×32 ekranda 6. sayfa pil |
| OLED | Çalışır ama tinyGS 128×64 için çiziyor; 64×32 ekranda kırpılmış görünür. Kartı görünce uyarlanacak |

## Derleme

```bash
pio run -e heltec-stick-v3
```

`platformio.ini`'deki `heltec-stick-v3` ortamı: UART üzerinden seri port (USB CDC yok), 8 MB bölüm tablosu,
`GITHUB_BUILD_DIR="heltec-stick-v3"`, `FORK_NO_SERVER_OTA`.
