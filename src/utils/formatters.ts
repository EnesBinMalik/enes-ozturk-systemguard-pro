import type { PingResult, TelemetryPayload } from '../types/telemetry';

export function formatBytes(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) return '0 KB';
  const gb = 1024 ** 3;
  const mb = 1024 ** 2;
  if (bytes >= gb) return `${(bytes / gb).toFixed(2)} GB`;
  if (bytes >= mb) return `${(bytes / mb).toFixed(1)} MB`;
  return `${Math.round(bytes / 1024)} KB`;
}

export function formatSpeed(bytesPerSec: number): string {
  if (!Number.isFinite(bytesPerSec) || bytesPerSec <= 0) return '0.0 KB/s';
  const mb = 1024 ** 2;
  if (bytesPerSec >= mb) return `${(bytesPerSec / mb).toFixed(2)} MB/s`;
  return `${(bytesPerSec / 1024).toFixed(1)} KB/s`;
}

export function formatUptime(totalSeconds: number): string {
  const days = Math.floor(totalSeconds / 86400);
  const hours = Math.floor((totalSeconds % 86400) / 3600);
  const minutes = Math.floor((totalSeconds % 3600) / 60);
  const seconds = Math.floor(totalSeconds % 60);
  const pad = (n: number) => String(n).padStart(2, '0');
  if (days > 0) return `${days}g ${pad(hours)}:${pad(minutes)}:${pad(seconds)}`;
  return `${pad(hours)}:${pad(minutes)}:${pad(seconds)}`;
}

function escapeHtml(text: string): string {
  return text
    .replaceAll('&', '&amp;')
    .replaceAll('<', '&lt;')
    .replaceAll('>', '&gt;')
    .replaceAll('"', '&quot;')
    .replaceAll("'", '&#39;');
}

export function downloadTelemetryReport(
  telemetry: TelemetryPayload,
  pings: PingResult[],
  format: 'html' | 'txt'
): string {
  const now = new Date();
  const stamp = now.toISOString().replace(/[:.]/g, '-').slice(0, 19);
  const humanTime = now.toLocaleString('tr-TR');

  if (format === 'txt') {
    const lines = [
      '====================================================================',
      '  ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 | SİSTEM TELEMETRİ RAPORU',
      '  Yapımcı & Baş Mimar: Enes Öztürk',
      `  Rapor Tarihi: ${humanTime}`,
      '====================================================================',
      '',
      `Bilgisayar     : ${telemetry.computerName}`,
      `İşletim Sistemi: ${telemetry.osVersionString}`,
      `İşlemci        : ${telemetry.cpu.brand} (${telemetry.cpu.logicalCores} Çekirdek)`,
      `Toplam CPU     : ${telemetry.cpu.totalUsagePercent.toFixed(1)} %`,
      `Fiziksel RAM   : ${formatBytes(telemetry.memory.usedPhysicalBytes)} / ${formatBytes(telemetry.memory.totalPhysicalBytes)} (${telemetry.memory.physicalUsagePercent.toFixed(1)}%)`,
      `Sayfa Dosyası  : ${formatBytes(telemetry.memory.usedPageFileBytes)} / ${formatBytes(telemetry.memory.totalPageFileBytes)}`,
      `Ağ Trafiği     : ${formatSpeed(telemetry.network.downloadBytesPerSec)} IN / ${formatSpeed(telemetry.network.uploadBytesPerSec)} OUT`,
      `Disk I/O       : ${formatSpeed(telemetry.disk.readBytesPerSec)} READ / ${formatSpeed(telemetry.disk.writeBytesPerSec)} WRITE`,
      '',
      '--- DEPOLAMA SÜRÜCÜLERİ ---',
      ...telemetry.disk.drives.map(
        (d) => `${d.rootPath} (${d.fileSystem}) : ${formatBytes(d.usedBytes)} / ${formatBytes(d.totalBytes)} (${d.usedPercent}%)`
      ),
      '',
      '--- EN ÇOK KAYNAK TÜKETEN İLK 15 İŞLEM ---',
      ...telemetry.topProcesses.map(
        (p) => `PID ${String(p.pid).padEnd(6)} | ${p.name.padEnd(24)} | CPU: ${p.cpuPercent.toFixed(1)}% | RAM: ${formatBytes(p.workingSetBytes)}`
      ),
      '',
      ...(pings.length > 0
        ? [
            '--- AĞ GECİKMESİ (PING & DNS) ---',
            ...pings.map(
              (p) =>
                `${p.label} (${p.host} -> ${p.resolvedIp}) | Ort: ${p.avgLatencyMs} ms | Jitter: ${p.jitterMs} ms | DNS: ${p.dnsLookupMs} ms | ${p.stabilityRating}`
            ),
            '',
          ]
        : []),
      '====================================================================',
      '  Mühür: ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0',
      '====================================================================',
    ];

    const filename = `Enes_SystemGuard_Pro_Rapor_${stamp}.txt`;
    const blob = new Blob([lines.join('\r\n')], { type: 'text/plain;charset=utf-8' });
    triggerDownload(blob, filename);
    return filename;
  }

  const html = `<!DOCTYPE html>
<html lang="tr">
<head>
<meta charset="UTF-8" />
<title>ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 Sistem Raporu</title>
<style>
  body { background:#121417; color:#E6E8EB; font-family: system-ui, -apple-system, sans-serif; margin:0; padding:32px; }
  .wrap { max-width:960px; margin:0 auto; border:1px solid #D4AF37; background:#181B20; padding:28px; }
  .seal { border-bottom:2px solid #D4AF37; padding-bottom:16px; margin-bottom:24px; display:flex; justify-content:space-between; align-items:flex-end; }
  .brand { color:#D4AF37; font-size:20px; font-weight:700; letter-spacing:0.8px; }
  .meta { color:#9BA3AF; font-size:13px; margin-top:4px; }
  h2 { color:#D4AF37; font-size:14px; border-bottom:1px solid #2C313A; padding-bottom:6px; margin-top:26px; letter-spacing:0.6px; }
  table { width:100%; border-collapse:collapse; margin-top:10px; font-size:13px; }
  th, td { padding:8px 10px; border-bottom:1px solid #242830; text-align:left; }
  th { color:#D4AF37; font-weight:600; }
  .ok { color:#00FF88; font-weight:600; }
  .warn { color:#FFB000; font-weight:600; }
  .footer { margin-top:28px; padding-top:14px; border-top:1px solid #D4AF37; font-size:12px; color:#9BA3AF; text-align:center; }
</style>
</head>
<body>
  <div class="wrap">
    <div class="seal">
      <div>
        <div class="brand">ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0</div>
        <div class="meta">Resmi Donanım ve Sistem Telemetri Raporu · Yapımcı &amp; Baş Mimar: Enes Öztürk</div>
      </div>
      <div class="meta">Tarih: ${escapeHtml(humanTime)}</div>
    </div>
    <h2>1. Sistem Özeti</h2>
    <table>
      <tr><th>Bilgisayar Adı</th><td>${escapeHtml(telemetry.computerName)}</td><th>İşletim Sistemi</th><td>${escapeHtml(telemetry.osVersionString)}</td></tr>
      <tr><th>İşlemci</th><td>${escapeHtml(telemetry.cpu.brand)} (${telemetry.cpu.logicalCores} Çekirdek)</td><th>Toplam CPU Yükü</th><td class="ok">${telemetry.cpu.totalUsagePercent.toFixed(1)} %</td></tr>
      <tr><th>Fiziksel RAM</th><td>${escapeHtml(formatBytes(telemetry.memory.usedPhysicalBytes))} / ${escapeHtml(formatBytes(telemetry.memory.totalPhysicalBytes))} (${telemetry.memory.physicalUsagePercent.toFixed(1)}%)</td><th>Sayfa Dosyası / Swap</th><td>${escapeHtml(formatBytes(telemetry.memory.usedPageFileBytes))} / ${escapeHtml(formatBytes(telemetry.memory.totalPageFileBytes))}</td></tr>
      <tr><th>Ağ İndirme / Yükleme</th><td class="ok">${escapeHtml(formatSpeed(telemetry.network.downloadBytesPerSec))} ↓ / ${escapeHtml(formatSpeed(telemetry.network.uploadBytesPerSec))} ↑</td><th>Disk Okuma / Yazma</th><td class="warn">${escapeHtml(formatSpeed(telemetry.disk.readBytesPerSec))} R / ${escapeHtml(formatSpeed(telemetry.disk.writeBytesPerSec))} W</td></tr>
    </table>
    <h2>2. Depolama Sürücüleri</h2>
    <table>
      <tr><th>Sürücü</th><th>Birim</th><th>Dosya Sistemi</th><th>Kullanılan</th><th>Boş</th><th>Toplam</th><th>Doluluk</th></tr>
      ${telemetry.disk.drives
        .map(
          (d) =>
            `<tr><td>${escapeHtml(d.rootPath)}</td><td>${escapeHtml(d.volumeLabel)}</td><td>${escapeHtml(d.fileSystem)}</td><td>${escapeHtml(formatBytes(d.usedBytes))}</td><td>${escapeHtml(formatBytes(d.freeBytes))}</td><td>${escapeHtml(formatBytes(d.totalBytes))}</td><td>${d.usedPercent.toFixed(1)}%</td></tr>`
        )
        .join('')}
    </table>
    <h2>3. En Çok Kaynak Tüketen İlk 15 İşlem</h2>
    <table>
      <tr><th>PID</th><th>Uygulama</th><th>CPU %</th><th>Working Set RAM</th><th>İş Parçacığı</th></tr>
      ${telemetry.topProcesses
        .map(
          (p) =>
            `<tr><td>${p.pid}</td><td>${escapeHtml(p.name)}</td><td>${p.cpuPercent.toFixed(1)}%</td><td>${escapeHtml(formatBytes(p.workingSetBytes))}</td><td>${p.threadCount}</td></tr>`
        )
        .join('')}
    </table>
    ${
      pings.length > 0
        ? `<h2>4. Ağ Gecikmesi (Ping &amp; DNS) Sonuçları</h2>
    <table>
      <tr><th>Hedef</th><th>IP</th><th>Ort. Ping</th><th>Jitter</th><th>DNS</th><th>Kayıp</th><th>Kararlılık</th></tr>
      ${pings
        .map(
          (p) =>
            `<tr><td>${escapeHtml(p.label)} (${escapeHtml(p.host)})</td><td>${escapeHtml(p.resolvedIp)}</td><td>${p.avgLatencyMs} ms</td><td>${p.jitterMs} ms</td><td>${p.dnsLookupMs} ms</td><td>${p.packetLossPercent}%</td><td class="${p.reachable ? 'ok' : 'warn'}">${escapeHtml(p.stabilityRating)}</td></tr>`
        )
        .join('')}
    </table>`
        : ''
    }
    <div class="footer">ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 · Kişisel Donanım ve Sistem Telemetri Merkezi · Gerçek Çekirdek Verileriyle Üretilmiştir.</div>
  </div>
</body>
</html>`;

  const filename = `Enes_SystemGuard_Pro_Rapor_${stamp}.html`;
  const blob = new Blob([html], { type: 'text/html;charset=utf-8' });
  triggerDownload(blob, filename);
  return filename;
}

function triggerDownload(blob: Blob, filename: string) {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  document.body.removeChild(a);
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
