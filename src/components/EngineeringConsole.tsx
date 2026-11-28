import React, { useState } from 'react';
import { Activity, Download, Radio, Trash2 } from 'lucide-react';
import type { PingResult, ProcessItem } from '../types/telemetry';
import { formatBytes } from '../utils/formatters';

interface EngineeringConsoleProps {
  processes: ProcessItem[];
  pingResults: PingResult[];
  pingLoading: boolean;
  onRunPing: () => void;
  onTerminateProcess: (pid: number, name: string) => Promise<void>;
  onExportReport: (format: 'html' | 'txt') => void;
}

export const EngineeringConsole: React.FC<EngineeringConsoleProps> = ({
  processes,
  pingResults,
  pingLoading,
  onRunPing,
  onTerminateProcess,
  onExportReport,
}) => {
  const [activeTab, setActiveTab] = useState<'processes' | 'ping'>('processes');
  const [selectedProcess, setSelectedProcess] = useState<ProcessItem | null>(null);
  const [confirmOpen, setConfirmOpen] = useState(false);
  const [terminating, setTerminating] = useState(false);

  const handleConfirmTerminate = async () => {
    if (!selectedProcess) return;
    setTerminating(true);
    try {
      await onTerminateProcess(selectedProcess.pid, selectedProcess.name);
      setConfirmOpen(false);
      setSelectedProcess(null);
    } finally {
      setTerminating(false);
    }
  };

  return (
    <section className="bg-[#181B20] border border-[#2C313A] flex flex-col">
      <div className="flex flex-wrap items-center justify-between gap-3 px-4 py-3 bg-[#1E2229] border-b border-[#D4AF37]/60">
        <div className="flex items-center gap-2">
          <button
            type="button"
            onClick={() => setActiveTab('processes')}
            className={`px-3 py-1.5 text-xs font-semibold border transition-colors whitespace-nowrap shrink-0 flex items-center gap-1.5 ${
              activeTab === 'processes'
                ? 'bg-[#D4AF37]/15 border-[#D4AF37] text-[#D4AF37]'
                : 'bg-[#121417] border-[#2C313A] text-[#9BA3AF] hover:text-[#E6E8EB]'
            }`}
          >
            <Activity className="w-3.5 h-3.5" />
            İlk 15 İşlem Yöneticisi
          </button>
          <button
            type="button"
            onClick={() => setActiveTab('ping')}
            className={`px-3 py-1.5 text-xs font-semibold border transition-colors whitespace-nowrap shrink-0 flex items-center gap-1.5 ${
              activeTab === 'ping'
                ? 'bg-[#D4AF37]/15 border-[#D4AF37] text-[#D4AF37]'
                : 'bg-[#121417] border-[#2C313A] text-[#9BA3AF] hover:text-[#E6E8EB]'
            }`}
          >
            <Radio className="w-3.5 h-3.5" />
            Ağ Gecikmesi (Ping & DNS)
          </button>
        </div>

        <div className="flex flex-wrap items-center gap-2">
          {activeTab === 'processes' ? (
            <button
              type="button"
              disabled={!selectedProcess}
              onClick={() => setConfirmOpen(true)}
              className={`px-3 py-1.5 text-xs font-semibold border transition-colors whitespace-nowrap shrink-0 flex items-center gap-1.5 ${
                selectedProcess
                  ? 'bg-[#FF4D4F]/15 border-[#FF4D4F] text-[#FF4D4F] hover:bg-[#FF4D4F] hover:text-[#121417]'
                  : 'bg-[#121417] border-[#2C313A] text-[#6B7280] cursor-not-allowed'
              }`}
            >
              <Trash2 className="w-3.5 h-3.5" />
              Seçili İşlemi Sonlandır
            </button>
          ) : (
            <button
              type="button"
              disabled={pingLoading}
              onClick={onRunPing}
              className="px-3 py-1.5 text-xs font-semibold border border-[#00FF88] bg-[#00FF88]/10 text-[#00FF88] hover:bg-[#00FF88] hover:text-[#121417] transition-colors whitespace-nowrap shrink-0 flex items-center gap-1.5"
            >
              <Radio className="w-3.5 h-3.5" />
              {pingLoading ? 'Ölçülüyor...' : 'Ping & DNS Testini Başlat'}
            </button>
          )}

          <button
            type="button"
            onClick={() => onExportReport('html')}
            className="px-3 py-1.5 text-xs font-semibold border border-[#2C313A] bg-[#121417] text-[#E6E8EB] hover:border-[#D4AF37] hover:text-[#D4AF37] transition-colors whitespace-nowrap shrink-0 flex items-center gap-1.5"
          >
            <Download className="w-3.5 h-3.5" />
            HTML Rapor
          </button>
          <button
            type="button"
            onClick={() => onExportReport('txt')}
            className="px-3 py-1.5 text-xs font-semibold border border-[#2C313A] bg-[#121417] text-[#E6E8EB] hover:border-[#D4AF37] hover:text-[#D4AF37] transition-colors whitespace-nowrap shrink-0 flex items-center gap-1.5"
          >
            <Download className="w-3.5 h-3.5" />
            TXT Rapor
          </button>
        </div>
      </div>

      {activeTab === 'processes' ? (
        <div className="overflow-x-auto">
          <table className="w-full text-left border-collapse text-xs font-mono tabular-nums">
            <thead>
              <tr className="bg-[#121417] text-[#D4AF37] border-b border-[#2C313A]">
                <th className="py-2.5 px-4 font-semibold">PID</th>
                <th className="py-2.5 px-4 font-semibold">Uygulama / İşlem Adı</th>
                <th className="py-2.5 px-4 font-semibold text-right">CPU %</th>
                <th className="py-2.5 px-4 font-semibold text-right">Working Set RAM</th>
                <th className="py-2.5 px-4 font-semibold text-right">İş Parçacığı</th>
              </tr>
            </thead>
            <tbody>
              {processes.map((proc) => {
                const isSelected = selectedProcess?.pid === proc.pid;
                return (
                  <tr
                    key={proc.pid}
                    onClick={() => setSelectedProcess(isSelected ? null : proc)}
                    className={`cursor-pointer border-b border-[#242830] transition-colors ${
                      isSelected
                        ? 'bg-[#D4AF37]/15 text-[#D4AF37]'
                        : 'hover:bg-[#20242B] text-[#E6E8EB]'
                    }`}
                  >
                    <td className="py-2 px-4">{proc.pid}</td>
                    <td className="py-2 px-4 font-medium">{proc.name}</td>
                    <td
                      className={`py-2 px-4 text-right ${
                        proc.cpuPercent >= 15 ? 'text-[#FFB000]' : 'text-[#00FF88]'
                      }`}
                    >
                      {proc.cpuPercent.toFixed(1)}%
                    </td>
                    <td className="py-2 px-4 text-right">{formatBytes(proc.workingSetBytes)}</td>
                    <td className="py-2 px-4 text-right text-[#9BA3AF]">{proc.threadCount}</td>
                  </tr>
                );
              })}
            </tbody>
          </table>
        </div>
      ) : (
        <div className="p-4">
          {pingResults.length === 0 && !pingLoading ? (
            <div className="py-8 text-center text-xs text-[#9BA3AF]">
              1.1.1.1, 8.8.8.8, 9.9.9.9 ve cloudflare.com hedeflerine gerçek gecikme testi başlatmak için{' '}
              <button
                type="button"
                onClick={onRunPing}
                className="text-[#D4AF37] underline underline-offset-4 hover:text-[#E6E8EB]"
              >
                Ping & DNS Testini Başlat
              </button>{' '}
              butonuna tıklayın.
            </div>
          ) : (
            <div className="overflow-x-auto">
              <table className="w-full text-left border-collapse text-xs font-mono tabular-nums">
                <thead>
                  <tr className="bg-[#121417] text-[#D4AF37] border-b border-[#2C313A]">
                    <th className="py-2.5 px-4 font-semibold">Hedef Sunucu</th>
                    <th className="py-2.5 px-4 font-semibold">Çözümlenen IP</th>
                    <th className="py-2.5 px-4 font-semibold text-right">Ort. Ping</th>
                    <th className="py-2.5 px-4 font-semibold text-right">Jitter</th>
                    <th className="py-2.5 px-4 font-semibold text-right">DNS Süresi</th>
                    <th className="py-2.5 px-4 font-semibold text-right">Kayıp</th>
                    <th className="py-2.5 px-4 font-semibold">Kararlılık</th>
                  </tr>
                </thead>
                <tbody>
                  {pingResults.map((item) => (
                    <tr key={item.host} className="border-b border-[#242830] text-[#E6E8EB]">
                      <td className="py-2.5 px-4">
                        {item.label}{' '}
                        <span className="text-[#9BA3AF]">({item.host})</span>
                      </td>
                      <td className="py-2.5 px-4 text-[#9BA3AF]">{item.resolvedIp}</td>
                      <td
                        className={`py-2.5 px-4 text-right font-semibold ${
                          item.reachable ? 'text-[#00FF88]' : 'text-[#FF4D4F]'
                        }`}
                      >
                        {item.reachable ? `${item.avgLatencyMs} ms` : '--'}
                      </td>
                      <td className="py-2.5 px-4 text-right">
                        {item.reachable ? `${item.jitterMs} ms` : '--'}
                      </td>
                      <td className="py-2.5 px-4 text-right">{item.dnsLookupMs} ms</td>
                      <td className="py-2.5 px-4 text-right">{item.packetLossPercent}%</td>
                      <td
                        className={`py-2.5 px-4 font-semibold ${
                          item.reachable ? 'text-[#00FF88]' : 'text-[#FFB000]'
                        }`}
                      >
                        {item.stabilityRating}
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          )}
        </div>
      )}

      {confirmOpen && selectedProcess && (
        <div
          className="fixed inset-0 z-50 bg-black/75 flex items-center justify-center p-4"
          role="dialog"
          aria-modal="true"
          aria-labelledby="terminate-modal-title"
        >
          <div className="w-full max-w-md bg-[#181B20] border border-[#FF4D4F] p-6 flex flex-col gap-4">
            <h3 id="terminate-modal-title" className="text-base font-bold text-[#FF4D4F]">
              İşlem Sonlandırma Onayı
            </h3>
            <p className="text-sm text-[#E6E8EB] leading-relaxed">
              Seçili işlem:{' '}
              <span className="font-mono text-[#D4AF37]">
                {selectedProcess.name} (PID {selectedProcess.pid})
              </span>
              . Bu işlemi sonlandırmak istediğinize emin misiniz?
            </p>
            <div className="flex items-center justify-end gap-3 pt-2">
              <button
                type="button"
                onClick={() => setConfirmOpen(false)}
                className="px-4 py-2 text-xs font-semibold border border-[#2C313A] bg-[#121417] text-[#E6E8EB] hover:border-[#9BA3AF]"
              >
                İptal
              </button>
              <button
                type="button"
                disabled={terminating}
                onClick={handleConfirmTerminate}
                className="px-4 py-2 text-xs font-semibold border border-[#FF4D4F] bg-[#FF4D4F] text-[#121417] hover:bg-[#FF4D4F]/90"
              >
                {terminating ? 'Sonlandırılıyor...' : 'Onayla ve Sonlandır'}
              </button>
            </div>
          </div>
        </div>
      )}
    </section>
  );
};
