import { useCallback, useEffect, useState } from 'react';
import { ShieldCheck } from 'lucide-react';
import { CpuOscilloscope } from './components/CpuOscilloscope';
import { CppSourceStudio } from './components/CppSourceStudio';
import { DiskHealthPanel } from './components/DiskHealthPanel';
import { EngineeringConsole } from './components/EngineeringConsole';
import { NetworkSpectrum } from './components/NetworkSpectrum';
import { RamDialGauge } from './components/RamDialGauge';
import type {
  CoreSample,
  CppSourceFile,
  PingResult,
  TelemetryPayload,
} from './types/telemetry';
import { downloadTelemetryReport, formatUptime } from './utils/formatters';

type ViewMode = 'cockpit' | 'cpp' | 'about';

export default function App() {
  const [view, setView] = useState<ViewMode>('cockpit');
  const [telemetry, setTelemetry] = useState<TelemetryPayload | null>(null);
  const [coreHistory, setCoreHistory] = useState<Record<number, number[]>>({});
  const [rxHistory, setRxHistory] = useState<number[]>([]);
  const [txHistory, setTxHistory] = useState<number[]>([]);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  const [pingResults, setPingResults] = useState<PingResult[]>([]);
  const [pingLoading, setPingLoading] = useState(false);
  const [ramCleaning, setRamCleaning] = useState(false);

  const [statusNotice, setStatusNotice] = useState<{
    text: string;
    tone: 'ok' | 'warn';
  } | null>(null);

  const [cppFiles, setCppFiles] = useState<CppSourceFile[]>([]);
  const [cppLoading, setCppLoading] = useState(false);

  const fetchTelemetry = useCallback(async () => {
    try {
      const res = await fetch('/api/telemetry');
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const data: TelemetryPayload = await res.json();
      setTelemetry(data);
      setErrorMsg(null);

      setCoreHistory((prev) => {
        const next: Record<number, number[]> = { ...prev };
        for (const core of data.cpu.cores) {
          const arr = next[core.coreIndex] ? [...next[core.coreIndex]] : [];
          arr.push(core.usagePercent);
          if (arr.length > 60) arr.shift();
          next[core.coreIndex] = arr;
        }
        return next;
      });

      setRxHistory((prev) => {
        const arr = [...prev, data.network.downloadBytesPerSec];
        if (arr.length > 60) arr.shift();
        return arr;
      });

      setTxHistory((prev) => {
        const arr = [...prev, data.network.uploadBytesPerSec];
        if (arr.length > 60) arr.shift();
        return arr;
      });
    } catch (err) {
      setErrorMsg(`Telemetri bağlantısı kurulamadı: ${String(err)}`);
    }
  }, []);

  useEffect(() => {
    fetchTelemetry();
    const timer = setInterval(fetchTelemetry, 1000);
    return () => clearInterval(timer);
  }, [fetchTelemetry]);

  useEffect(() => {
    if (view === 'cpp' && cppFiles.length === 0 && !cppLoading) {
      setCppLoading(true);
      fetch('/api/cpp-sources')
        .then((r) => r.json())
        .then((d) => {
          if (Array.isArray(d.files)) setCppFiles(d.files);
        })
        .catch(() => {
          setStatusNotice({
            text: 'C++20 kaynak dosyaları sunucudan okunamadı.',
            tone: 'warn',
          });
        })
        .finally(() => setCppLoading(false));
    }
  }, [view, cppFiles.length, cppLoading]);

  const handleOptimizeRam = async () => {
    setRamCleaning(true);
    try {
      const res = await fetch('/api/optimize-ram', { method: 'POST' });
      const data = await res.json();
      setStatusNotice({
        text: data.summaryMessage || 'RAM optimizasyonu tamamlandı.',
        tone: data.success ? 'ok' : 'warn',
      });
      await fetchTelemetry();
    } catch {
      setStatusNotice({
        text: 'RAM optimizasyonu sırasında hata oluştu.',
        tone: 'warn',
      });
    } finally {
      setRamCleaning(false);
    }
  };

  const handleRunPing = async () => {
    setPingLoading(true);
    setStatusNotice({
      text: '1.1.1.1, 8.8.8.8, 9.9.9.9 ve cloudflare.com hedeflerine gerçek gecikme testi yapılıyor...',
      tone: 'ok',
    });
    try {
      const res = await fetch('/api/ping', { method: 'POST' });
      const data = await res.json();
      if (Array.isArray(data.results)) {
        setPingResults(data.results);
        setStatusNotice({
          text: 'Ağ gecikmesi (Ping & DNS) ölçümü tamamlandı.',
          tone: 'ok',
        });
      }
    } catch {
      setStatusNotice({
        text: 'Ping testi çalıştırılamadı.',
        tone: 'warn',
      });
    } finally {
      setPingLoading(false);
    }
  };

  const handleTerminateProcess = async (pid: number, name: string) => {
    try {
      const res = await fetch('/api/processes/terminate', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ pid, name }),
      });
      const data = await res.json();
      setStatusNotice({
        text: data.message || 'İşlem komutu işlendi.',
        tone: data.success ? 'ok' : 'warn',
      });
      await fetchTelemetry();
    } catch {
      setStatusNotice({
        text: 'İşlem sonlandırma isteği gönderilemedi.',
        tone: 'warn',
      });
    }
  };

  const handleExportReport = (format: 'html' | 'txt') => {
    if (!telemetry) return;
    const filename = downloadTelemetryReport(telemetry, pingResults, format);
    setStatusNotice({
      text: `Enes Öztürk Sistem Raporu indirildi: ${filename}`,
      tone: 'ok',
    });
  };

  const coresWithHistory: CoreSample[] =
    telemetry?.cpu.cores.map((c) => ({
      coreIndex: c.coreIndex,
      usagePercent: c.usagePercent,
      history: coreHistory[c.coreIndex] ?? [c.usagePercent],
    })) ?? [];

  return (
    <div className="min-h-screen bg-[#121417] text-[#E6E8EB] flex flex-col">
      {/* Strict 3-Zone Top Bar */}
      <header className="bg-[#181B20] border-b border-[#D4AF37]/70 px-6 py-3.5 flex items-center justify-between gap-8">
        <a
          href="#top"
          onClick={(e) => {
            e.preventDefault();
            setView('cockpit');
          }}
          className="font-display text-base md:text-lg font-bold tracking-wider text-[#D4AF37] whitespace-nowrap shrink-0"
        >
          ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0
        </a>

        <nav className="flex items-center gap-6 text-sm font-medium">
          <button
            type="button"
            onClick={() => setView('cockpit')}
            className={`whitespace-nowrap shrink-0 pb-0.5 border-b-2 transition-colors ${
              view === 'cockpit'
                ? 'border-[#D4AF37] text-[#D4AF37]'
                : 'border-transparent text-[#9BA3AF] hover:text-[#E6E8EB]'
            }`}
          >
            Telemetri Kokpiti
          </button>
          <button
            type="button"
            onClick={() => setView('cpp')}
            className={`whitespace-nowrap shrink-0 pb-0.5 border-b-2 transition-colors ${
              view === 'cpp'
                ? 'border-[#D4AF37] text-[#D4AF37]'
                : 'border-transparent text-[#9BA3AF] hover:text-[#E6E8EB]'
            }`}
          >
            C++20 Kod &amp; Derleme
          </button>
          <button
            type="button"
            onClick={() => setView('about')}
            className={`whitespace-nowrap shrink-0 pb-0.5 border-b-2 transition-colors ${
              view === 'about'
                ? 'border-[#D4AF37] text-[#D4AF37]'
                : 'border-transparent text-[#9BA3AF] hover:text-[#E6E8EB]'
            }`}
          >
            Hakkında
          </button>
        </nav>

        <div className="shrink-0">
          <button
            type="button"
            disabled={ramCleaning}
            onClick={handleOptimizeRam}
            className="px-4 py-2 text-xs font-semibold border border-[#D4AF37] bg-[#D4AF37]/15 text-[#D4AF37] hover:bg-[#D4AF37] hover:text-[#121417] transition-colors whitespace-nowrap shrink-0"
          >
            {ramCleaning ? 'Temizleniyor...' : 'RAM Temizle'}
          </button>
        </div>
      </header>

      {/* Main Content */}
      <main className="flex-1 w-full max-w-[1440px] mx-auto px-6 py-6 flex flex-col gap-5">
        {telemetry && (
          <div className="flex flex-wrap items-center justify-between gap-4 pb-3 border-b border-[#2C313A] text-xs font-mono text-[#9BA3AF]">
            <div className="flex flex-wrap items-center gap-3">
              <span className="text-[#E6E8EB] font-semibold">{telemetry.computerName}</span>
              <span aria-hidden="true">·</span>
              <span>{telemetry.osVersionString}</span>
              <span aria-hidden="true">·</span>
              <span>Çalışma Süresi: {formatUptime(telemetry.uptimeSeconds)}</span>
            </div>
            <div className="flex items-center gap-3">
              <span className="text-[#00FF88]">Çekirdek Akışı Aktif</span>
              <span aria-hidden="true">·</span>
              <span>Örnekleme: 1000 ms</span>
            </div>
          </div>
        )}

        {statusNotice && (
          <div
            className={`px-4 py-2.5 border text-xs font-mono flex items-center justify-between gap-4 ${
              statusNotice.tone === 'ok'
                ? 'bg-[#181B20] border-[#00FF88]/70 text-[#00FF88]'
                : 'bg-[#181B20] border-[#FFB000]/70 text-[#FFB000]'
            }`}
          >
            <span>{statusNotice.text}</span>
            <button
              type="button"
              onClick={() => setStatusNotice(null)}
              className="text-[#9BA3AF] hover:text-[#E6E8EB] whitespace-nowrap"
            >
              Kapat
            </button>
          </div>
        )}

        {errorMsg && (
          <div className="px-4 py-3 bg-[#181B20] border border-[#FF4D4F] text-xs font-mono text-[#FF4D4F]">
            {errorMsg}
          </div>
        )}

        {view === 'cockpit' && (
          <>
            {!telemetry ? (
              <div className="grid grid-cols-1 lg:grid-cols-3 gap-5">
                <div className="lg:col-span-2 h-80 bg-[#181B20] border border-[#2C313A] flex items-center justify-center text-xs font-mono text-[#9BA3AF]">
                  Çekirdek telemetri sayaçları başlatılıyor...
                </div>
                <div className="h-80 bg-[#181B20] border border-[#2C313A] flex items-center justify-center text-xs font-mono text-[#9BA3AF]">
                  Bellek kadranı kalibre ediliyor...
                </div>
              </div>
            ) : (
              <>
                <div className="grid grid-cols-1 lg:grid-cols-3 gap-5 items-stretch">
                  <div className="lg:col-span-2 flex flex-col">
                    <CpuOscilloscope
                      brand={telemetry.cpu.brand}
                      totalUsage={telemetry.cpu.totalUsagePercent}
                      cores={coresWithHistory}
                    />
                  </div>
                  <div className="flex flex-col">
                    <RamDialGauge memory={telemetry.memory} />
                  </div>
                </div>

                <div className="grid grid-cols-1 lg:grid-cols-2 gap-5 items-stretch">
                  <NetworkSpectrum
                    network={telemetry.network}
                    rxHistory={rxHistory}
                    txHistory={txHistory}
                  />
                  <DiskHealthPanel disk={telemetry.disk} />
                </div>

                <EngineeringConsole
                  processes={telemetry.topProcesses}
                  pingResults={pingResults}
                  pingLoading={pingLoading}
                  onRunPing={handleRunPing}
                  onTerminateProcess={handleTerminateProcess}
                  onExportReport={handleExportReport}
                />
              </>
            )}
          </>
        )}

        {view === 'cpp' && <CppSourceStudio files={cppFiles} loading={cppLoading} />}

        {view === 'about' && (
          <section className="bg-[#181B20] border border-[#D4AF37] p-8 max-w-3xl mx-auto w-full flex flex-col gap-5">
            <div className="flex items-center gap-3 border-b border-[#2C313A] pb-4">
              <ShieldCheck className="w-6 h-6 text-[#D4AF37]" />
              <div>
                <h1 className="text-xl font-bold tracking-wide text-[#D4AF37]">
                  ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0
                </h1>
                <p className="text-xs text-[#9BA3AF] mt-0.5">
                  Kişisel Donanım ve Sistem Telemetri Merkezi
                </p>
              </div>
            </div>

            <div className="grid grid-cols-1 sm:grid-cols-2 gap-4 text-sm">
              <div className="bg-[#121417] border border-[#2C313A] p-4">
                <div className="text-xs text-[#9BA3AF]">Yapımcı, Baş Mimar &amp; Tek Sahibi</div>
                <div className="text-base font-semibold text-[#E6E8EB] mt-1">Enes Öztürk</div>
              </div>
              <div className="bg-[#121417] border border-[#2C313A] p-4">
                <div className="text-xs text-[#9BA3AF]">Masaüstü Hedef Platformu</div>
                <div className="text-base font-semibold text-[#E6E8EB] mt-1">
                  Windows 10 / 11 (x64 Native · C++20)
                </div>
              </div>
            </div>

            <div className="text-sm text-[#E6E8EB] leading-relaxed space-y-3">
              <p>
                Bu uygulama sıfır dış bağımlılık ve sıfır sahte veri ilkesiyle geliştirilmiştir. Masaüstü
                sürümü saf C++20, Direct2D ve DirectWrite donanım hızlandırmalı vektörel arayüz ile tek
                bir yürütülebilir dosya (.exe) olarak derlenir.
              </p>
              <p className="text-[#9BA3AF] font-mono text-xs">
                Windows API Modülleri: GetSystemTimes · NtQuerySystemInformation · GlobalMemoryStatusEx ·
                GetIfTable2 · PDH PhysicalDisk · EmptyWorkingSet · SetSystemFileCacheSize ·
                IcmpSendEcho · SHGetKnownFolderPath
              </p>
            </div>

            <div className="pt-2 flex items-center gap-3">
              <button
                type="button"
                onClick={() => setView('cpp')}
                className="px-4 py-2 text-xs font-semibold border border-[#D4AF37] bg-[#D4AF37]/15 text-[#D4AF37] hover:bg-[#D4AF37] hover:text-[#121417] transition-colors"
              >
                C++20 Kaynak Kodlarını Aç
              </button>
              <button
                type="button"
                onClick={() => setView('cockpit')}
                className="px-4 py-2 text-xs font-semibold border border-[#2C313A] bg-[#121417] text-[#E6E8EB] hover:border-[#9BA3AF] transition-colors"
              >
                Kokpite Dön
              </button>
            </div>
          </section>
        )}
      </main>

      {/* Pinned Signature Footer */}
      <footer className="bg-[#181B20] border-t border-[#2C313A] px-6 py-3 text-xs text-[#9BA3AF] flex flex-wrap items-center justify-between gap-4">
        <span className="font-semibold text-[#D4AF37]">
          ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0
        </span>
        <span>
          Yapımcı, Baş Mimar &amp; Tek Sahibi: Enes Öztürk · Gerçek Çekirdek Telemetrisi
        </span>
      </footer>
    </div>
  );
}
