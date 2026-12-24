# TinyGS istasyon günlükleyici (Proxmox VE / LXC)

İstasyonun paket kaydını ve konsolunu bir sunucuda, eksiksiz tutar.

- **Anlık:** İstasyon her paketi ve konsol satırını UDP ile gönderir (firmware'e sonra eklenecek).
- **Eksiksiz:** UDP bir satırı kaybedebilir. Her kaydın sıra numarası var; boşluk görülünce, açılışta ve saatte bir
  istasyonun kendi flash kaydından (`/packets.csv?h=N`) eksikler alınır. Her paket bir kez yazılır
  (anahtar: `time_utc` + `raw_hex`).
- **Firmware'de UDP yokken de çalışır:** Saatlik çekme tek başına paket dosyalarını eksiksiz tutar.

- **Web sayfası:** `http://<LXC IP>:8080/`, sayfa açıkken 5 sn'de bir kendini yeniler (sekme arka plandayken durur). Bugün/dün uydu başına özet, son paketler, son konsol satırları ve
  indirme: paketler, konsol ya da ikisi birlikte (zip); son 1 sa, son 8 sa, bugün, dün, son 7 gün, son 30 gün, tümü.
  Zip'i doğrudan Claude'a verebilirsin.
- **Görüntüleme:** İndirme tablosundaki "View" satırı. Paketler: uyduya, duruma (doğru / CRC / filtrelenmiş),
  moda göre süzme, adda ve hex'te arama, her sütuna tıklayarak sıralama (ikinci tıklama ters), satıra tıklayınca
  ham ve çözülmüş baytlar; "CSV of this view" ekrandaki süzme ve sıralamayla indirir. Konsol: arama ve satır türü
  (paketler, hatalar, uydu seçimi, MQTT/WiFi). Özet tablosundaki uydu adları o uydunun paketlerini açar.

Dosyalar (`/var/lib/tinygs-logger`):

| Dosya | İçerik |
|---|---|
| `packets-YYYY-MM-DD.csv` | O günün (UTC) paketleri, zamana göre sıralı, istasyonun CSV'siyle aynı sütunlar |
| `console-YYYY-MM-DD.txt` | O günün konsol satırları |
| `state.json` | Sayaçlar: UDP ile gelen, sonradan tamamlanan, kayıp boşluk, son duyulma |

Yük: istasyona saatte bir küçük bir indirme (son 2 saat, birkaç KB–birkaç yüz KB). İlk açılışta tüm kayıt
(en fazla ~1 MB) bir kez indirilir.

## Kurulum

### 1. LXC oluştur (Proxmox web arayüzü)

- Şablon: **Debian 12** (local → CT Templates → Templates → debian-12-standard).
- 1 çekirdek, 256 MB bellek, 4 GB disk yeter.
- Ağ: istasyonla aynı yerel ağ (vmbr0). **Sabit IP** ver (ör. 192.168.1.60/24), çünkü istasyon bu adrese gönderecek.
- Unprivileged container: evet.

### 2. Container içinde (Console)

```bash
apt update && apt install -y python3 curl
```

Saat dilimi (bugün/dün sınırları ve konsol saatleri için):

```bash
timedatectl set-timezone Europe/Istanbul
```

```bash
useradd --system --no-create-home --shell /usr/sbin/nologin tinygs
```

```bash
mkdir -p /opt/tinygs-logger && cd /opt/tinygs-logger
```

```bash
curl -fsSLO https://raw.githubusercontent.com/elmasevmem/tinyGS/main/tools/pve-logger/tinygs_logger.py
```

```bash
curl -fsSL https://raw.githubusercontent.com/elmasevmem/tinyGS/main/tools/pve-logger/tinygs-logger.service -o /etc/systemd/system/tinygs-logger.service
```

```bash
curl -fsSL https://raw.githubusercontent.com/elmasevmem/tinyGS/main/tools/pve-logger/tinygs-logger.conf.example -o /etc/tinygs-logger.conf
```

### 3. Ayarlar

```bash
nano /etc/tinygs-logger.conf
```

- `BOARD_URL=http://<istasyonun IP'si>`
- `BOARD_PASSWORD=` istasyonun web paneli şifresi (kullanıcı adı `admin`).
- `ALLOW_FROM=<istasyonun IP'si>` (önerilir).
- `WEB_PORT=8080` web sayfasının portu. `WEB_PASSWORD=` doldurulursa sayfa şifre ister (kullanıcı adı `tinygs`).

```bash
chown root:tinygs /etc/tinygs-logger.conf && chmod 640 /etc/tinygs-logger.conf
```

### 4. Başlat

```bash
systemctl daemon-reload && systemctl enable --now tinygs-logger
```

### 5. Kontrol

```bash
journalctl -u tinygs-logger -f
```

İlk 15 saniyede "packets filled in from the station: N" satırı görünmeli (tüm kayıt alındı).

Tarayıcıda `http://<LXC IP>:8080/` aç.

## Uptime Kuma (isteğe bağlı)

- **İstasyon ayakta mı:** Kuma'da "HTTP(s)" monitörü, adres `http://<istasyon IP>/`, aralık 60 sn.
- **İstasyon UDP gönderiyor mu** (firmware'e UDP eklendikten sonra): Kuma'da "Push" monitörü oluştur, verdiği
  adresi `KUMA_PUSH_URL=` satırına yaz. İstasyon 60 sn'de bir sinyal gönderir; kesilirse Kuma uyarır.

## Güncelleme

Otomatik: saatte bir GitHub'daki `tinygs_logger.py` ile karşılaştırılır; değişmişse indirilir, derlenip denenir,
servis yeniden başlatılır. Bir dakika içinde servis ayağa kalkmaz ya da sayfaları (özet, görüntüleme, indirme) 200 dönmezse eski sürüm geri konur. Sayfadaki
"Logger script" satırı çalışan sürümü ve kurulma saatini gösterir.

Bir kez kurulum (container içinde):

```bash
curl -fsSL https://raw.githubusercontent.com/elmasevmem/tinyGS/main/tools/pve-logger/tinygs-logger-update.sh -o /opt/tinygs-logger/update.sh
```

```bash
curl -fsSL https://raw.githubusercontent.com/elmasevmem/tinyGS/main/tools/pve-logger/tinygs-logger-update.service -o /etc/systemd/system/tinygs-logger-update.service
```

```bash
curl -fsSL https://raw.githubusercontent.com/elmasevmem/tinyGS/main/tools/pve-logger/tinygs-logger-update.timer -o /etc/systemd/system/tinygs-logger-update.timer
```

```bash
systemctl daemon-reload && systemctl enable --now tinygs-logger-update.timer
```

Hemen güncellemek için: `systemctl start tinygs-logger-update`. GitHub önbelleğini beklemez: dosya en son commit'in adresinden indirilir. Günlüğü: `journalctl -u tinygs-logger-update`.

## UDP biçimi (firmware için)

Her datagram tek kayıt, UTF-8. `tinygs: ` öncesi syslog başlığıdır ve yok sayılır:

```
<14>TA8WTF_HELTEC tinygs: P <boot> <seq> <packets.csv satırı>
<14>TA8WTF_HELTEC tinygs: C <boot> <seq> <console.txt satırı>
<14>TA8WTF_HELTEC tinygs: H <boot> <seq> p=<son paket seq> c=<son konsol seq>
```

`<boot>` her açılışta değişen onaltılık kimlik, `<seq>` her tür için açılışta 1'den sayar. `H` 60 sn'de bir gider;
son paket datagramı kaybolsa da boşluk görülür.
