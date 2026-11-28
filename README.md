<div align="center">

<img src="docs/01-kapak.png" alt="ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 — Enes Öztürk imzalı kapak" width="100%">

# ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0

**Enes Öztürk imzalı; gerçek çekirdek telemetrisi, ağ gecikmesi analizi ve saf C++20 Windows Native kaynaklarıyla kişisel donanım komuta merkezi.**

[![Doğrulama](https://img.shields.io/badge/Do%C4%9Frulama-lint%20%2B%20build%20ge%C3%A7ti-2EA043?style=for-the-badge)](https://github.com/EnesBinMalik/enes-ozturk-systemguard-pro)
[![React](https://img.shields.io/badge/React-19-61DAFB?logo=react&logoColor=white&style=for-the-badge)](https://react.dev/)
[![TypeScript](https://img.shields.io/badge/TypeScript-3178C6-3178C6?logo=typescript&logoColor=white&style=for-the-badge)](https://www.typescriptlang.org/)
[![C++20](https://img.shields.io/badge/C%2B%2B20-Native-00599C?logo=cplusplus&logoColor=white&style=for-the-badge)](https://isocpp.org/)
[![Vite](https://img.shields.io/badge/Vite-8-646CFF?logo=vite&logoColor=white&style=for-the-badge)](https://vite.dev/)

[![Enes Öztürk](https://img.shields.io/badge/Enes%20%C3%96zt%C3%BCrk-imzal%C4%B1-EA4338?style=for-the-badge&logo=badge&logoColor=white)](https://github.com/EnesBinMalik)
[![Tür](https://img.shields.io/badge/T%C3%BCr-Yerel%20Uygulama-38BDF8?style=for-the-badge)](https://github.com/EnesBinMalik/enes-ozturk-systemguard-pro)
[![Durum](https://img.shields.io/badge/Durum-Tamamland%C4%B1-2EA043?style=for-the-badge)](https://github.com/EnesBinMalik/enes-ozturk-systemguard-pro)
[![Lisans](https://img.shields.io/badge/Lisans-T%C3%BCm%20Haklar%20Sakl%C4%B1%C4%9F%C4%B1-6E7681?style=for-the-badge)](https://github.com/EnesBinMalik/enes-ozturk-systemguard-pro)

<img src="docs/rozet-enes-ozturk.png" alt="Enes Öztürk özel imza rozeti" width="440">

</div>

---

## Hakkında

**SYSTEMGUARD PRO v1.0**, Enes Öztürk tarafından tasarlanan kişisel donanım ve sistem telemetri merkezidir. Windows üzerinde çalışan yerel servis, ham `GetSystemTimes`, `GlobalMemoryStatusEx`, `GetIfTable2` ve performans sayaçlarıyla gerçek verileri 1000 ms aralıklarla toplar; tarayıcı arayüzü bu akışı 16 çekirdekli osiloskop, RAM kadranı, ağ spektrumu ve disk I/O paneli olarak canlı gösterir.

Kokpitte **İlk 15 İşlem Yöneticisi**, seçili süreci sonlandırma, **RAM Temizle** (çalışma kümesi kırpma), Ping & DNS testi ve HTML/TXT rapor dışa aktarımı bulunur. Ağ testi `1.1.1.1`, `8.8.8.8`, `9.9.9.9` ve `cloudflare.com` hedeflerine gerçek gecikme ölçer; DNS çözümleme, kayıp ve zaman aşımı ayrı sütunlarda raporlanır. Kritik sistem işlemleri ve uygulamanın kendi sunucu PID'i koruma altındadır.

**C++20 Kod & Derleme** bölümü `SystemMonitor.cpp`, `SystemOptimizer.cpp` ve `main.cpp` kaynaklarını olduğu gibi sunar; Direct2D ile çizilen paneller, osiloskop, kadran ve düğme hit-test mantığı tek bir Win32 penceresinde toplanır. Hazır `CMakeLists.txt` ve MinGW betiğiyle Release modunda tek `.exe` üretilebilir.

> Bu proje **Enes Öztürk** tarafından tasarlanmış, geliştirilmiş ve imzalanmıştır.

---

## Öne çıkan özellikler

| Özellik | Açıklama |
| --- | --- |
| **Gerçek çekirdek verisi** | Simülasyon yok; CPU, RAM, disk ve ağ Windows API'den okunur. |
| **1000 ms örnekleme** | Canlı akış, düşük gecikmeli UI güncellemesi. |
| **16 çekirdek osiloskop** | Her çekirdek için ayrı dalga formu ve toplam kullanım. |
| **Hibrit bellek kadranı** | Fiziksel RAM, boş bellek, pagefile ve commit charge tek ekranda. |
| **Ağ trafiği spektrumu** | Adaptör bazlı indirme/yükleme hızı ve birikimsel toplam. |
| **Ping & DNS testi** | Dört genel hedef, DNS çözümleme ve Quad9 güvenlik kontrolü. |
| **Güvenli işlem yönetimi** | Kendi sunucu PID'i ve çekirdek işlemler korumalıdır. |
| **RAM optimizasyonu** | Working set trimming ile serbest bırakılan bellek raporlanır. |
| **HTML/TXT raporlar** | Tek tıkla indirilebilir, Enes Öztürk imzalı sistem özeti. |
| **Saf C++20 native** | Direct2D arayüz, ham Windows API ve tek .exe derleme. |

---

## Kokpit panelleri

| Panel | Ölçüm | Kaynak |
| --- | --- | --- |
| CPU Osiloskopu | 16 çekirdeğin ayrı ayrı ve toplam kullanım yüzdesi | GetSystemTimes / çekirdek tick farkı |
| RAM Kadranı | Fiziksel bellek yükü, kullanılabilir RAM, pagefile ve commit charge | GlobalMemoryStatusEx / MEMORYSTATUSEX |
| Ağ Spektrumu | Seçili adaptörde anlık RX/TX ve toplam trafik | GetIfTable2 / counter delta |
| Disk Sağlığı | Okuma/yazma hızı ve bağlı depolama birimleri | Win32 disk performans sayaçları |
| İşlem Yöneticisi | İlk 15 işlem, CPU %, working set RAM ve iş parçacığı | Toolhelp32Snapshot / Process32Next |
| Ping & DNS | 4 hedefe gecikme, çözülen IP, DNS süresi ve kayıp | ICMP / DnsGetHostByName |
| Raporlar | HTML ve TXT sistem özeti indirme | server.ts / formatters.ts |
| C++20 Stüdyo | Ham kaynaklar, kopyalama/indirme ve derleme talimatları | native_cpp/ klasörü |

---

## Telemetri güvenlik kuralları

| Alan | Açıklama |
| --- | --- |
| Kendi PID koruması | SystemGuard ana sunucu işlemi sonlandırılamaz. |
| Çekirdek işlem koruması | Kritik sistem süreçlerinde yükseltilmiş izin gerekir. |
| Onaylı sonlandırma | İşlem öldürme işlemi arayüzde onay gerektirir. |
| Yerel çalışma | Telemetri verisi dışarı gönderilmez; raporlar yerelde üretilir. |

---

## Görsel seti — dört ayrı tanıtım

Her kapak farklı bir modülü, farklı bir kompozisyonu ve farklı bir vurguyu temsil eder; aynı görsel tekrar kullanılmaz. Tüm görseller Enes Öztürk imzasını taşır.

### 1. Telemetri Kokpiti

`01-kapak.png` — Canlı osiloskop ve bellek kadranı odağı, editoryal düzen

<img src="docs/01-kapak.png" alt="ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 — Telemetri Kokpiti kapağı, Enes Öztürk imzalı" width="100%">

### 2. C++20 Kaynak Stüdyosu

`02-kapak.png` — Terminal dossier düzeni, native kaynak odağı

<img src="docs/02-kapak.png" alt="ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 — C++20 Kaynak Stüdyosu kapağı, Enes Öztürk imzalı" width="100%">

### 3. Ağ Gecikmesi

`03-kapak.png` — Teknik ızgara kompozisyonu, Ping & DNS odağı

<img src="docs/03-kapak.png" alt="ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 — Ağ Gecikmesi kapağı, Enes Öztürk imzalı" width="100%">

### 4. Mimar İmzası

`04-kapak.png` — Dergi tarzı düzen, güvenlik ilkeleri odağı

<img src="docs/04-kapak.png" alt="ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 — Mimar İmzası kapağı, Enes Öztürk imzalı" width="100%">

---

## Kurulum

**Gereksinimler:** Node.js 20+ ve modern bir tarayıcı. Masaüstü C++ kaynakları için Visual Studio 2022 veya MinGW-w64.

```bash
git clone https://github.com/EnesBinMalik/enes-ozturk-systemguard-pro.git
cd enes-ozturk-systemguard-pro
npm install
npm run dev
```

Uygulama varsayılan olarak `http://localhost:3000` adresinde açılır.

> `.env.example` yalnızca isteğe bağlı AI Studio dağıtım şablonudur; telemetri ve raporlar yerel servis üzerinden çalışır, depoda gerçek anahtar bulunmaz.

Diğer komutlar:

```bash
npm run build     # Üretim derlemesi (dist/)
npm run preview   # Derlemeyi yerelde önizle
npm run lint      # TypeScript tip kontrolü
```

---

## Teknik mimari

```text
Enes Öztürk / SYSTEMGUARD PRO
        │
        ▼
[ React 19 + TypeScript + Vite ] ──► Telemetri Kokpiti · C++20 Kaynak · Hakkında
        │
        ├──► server.ts ──► Windows API ──► CPU · RAM · Disk · Ağ · İşlemler
        │                 ├──► Ping & DNS testi (4 hedef)
        │                 ├──► Working set optimizasyonu
        │                 └──► HTML / TXT rapor üretimi
        └──► native_cpp/ ──► SystemMonitor + SystemOptimizer + Direct2D arayüz
```

### Kaynak dosya haritası

```text
src/App.tsx                       Telemetri akışı, sekmeler ve eylemler
src/components/EngineeringConsole.tsx  İşlem tablosu, ping/DNS ve rapor düğmeleri
src/components/CpuOscilloscope.tsx     Çok çekirdekli canlı osiloskop
src/components/RamDialGauge.tsx        SVG bellek kadranı
src/components/NetworkSpectrum.tsx     RX/TX spektrum grafiği
src/components/DiskHealthPanel.tsx     Disk I/O ve birim sağlığı
src/components/CppSourceStudio.tsx     C++20 kaynak görüntüleyici ve derleme rehberi
src/utils/formatters.ts                Bayt, hız ve süre biçimlendirme; rapor üretimi
server.ts                             Yerel telemetri, ağ testi ve Vite orta katmanı
native_cpp/                            Win32 + Direct2D masaüstü uygulaması
```

---

## Doğrulama

`npm run lint` ve `npm run build` komutları bu depoda başarıyla çalıştırıldı. Dört kapak görseli, gerçek çalışan uygulamadan alınan farklı modül ekranlarından üretilmiştir; metinler OCR ile kontrol edilmiştir.

---

## İmza

<div align="center">

[![Geliştirici](https://img.shields.io/badge/Geli%C5%9Ftirici-Enes%20%C3%96zt%C3%BCrk-EA4338?style=for-the-badge&logo=github&logoColor=white)](https://github.com/EnesBinMalik)
[![İmza](https://img.shields.io/badge/%C4%B0mza-Enes%20%C3%96zt%C3%BCrk-FFD700?style=for-the-badge&logo=verified&logoColor=white)](https://github.com/EnesBinMalik)

**Bu kod, tasarım, arayüz ve görseller Enes Öztürk'ün kişisel imzasını taşır.**

© 2026 Enes Öztürk — Tüm hakları saklıdır.

</div>
