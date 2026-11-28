import React from 'react';
import type { DiskTelemetry } from '../types/telemetry';
import { formatBytes, formatSpeed } from '../utils/formatters';

interface DiskHealthPanelProps {
  disk: DiskTelemetry;
}

export const DiskHealthPanel: React.FC<DiskHealthPanelProps> = ({ disk }) => {
  return (
    <section className="bg-[#181B20] border border-[#2C313A] flex flex-col">
      <div className="flex flex-wrap items-center justify-between gap-4 px-4 py-3 bg-[#1E2229] border-b border-[#D4AF37]/60">
        <h2 className="text-sm font-semibold tracking-wide text-[#D4AF37] whitespace-nowrap">
          Disk I/O ve Depolama Sağlığı
        </h2>
        <div className="flex items-center gap-3 text-xs font-mono tabular-nums whitespace-nowrap">
          <span className="text-[#00FF88]">Okuma: {formatSpeed(disk.readBytesPerSec)}</span>
          <span aria-hidden="true" className="text-[#4B5563]">·</span>
          <span className="text-[#FFB000]">Yazma: {formatSpeed(disk.writeBytesPerSec)}</span>
        </div>
      </div>

      <div className="p-4 flex flex-col gap-3.5">
        {disk.drives.length === 0 ? (
          <div className="text-xs font-mono text-[#9BA3AF] py-6 text-center">
            Bağlı depolama birimi taranıyor...
          </div>
        ) : (
          disk.drives.map((drive) => {
            const barColor =
              drive.usedPercent >= 88
                ? '#FF4D4F'
                : drive.usedPercent >= 75
                ? '#FFB000'
                : '#D4AF37';

            return (
              <div key={`${drive.rootPath}-${drive.volumeLabel}`} className="flex flex-col gap-1.5">
                <div className="flex items-center justify-between text-xs font-mono tabular-nums gap-2">
                  <div className="flex items-center gap-2 min-w-0">
                    <span className="text-[#E6E8EB] font-semibold truncate">{drive.rootPath}</span>
                    <span className="text-[#9BA3AF] truncate">
                      {drive.volumeLabel} / {drive.fileSystem}
                    </span>
                  </div>
                  <div className="text-[#E6E8EB] whitespace-nowrap">
                    {formatBytes(drive.usedBytes)} / {formatBytes(drive.totalBytes)}{' '}
                    <span style={{ color: barColor }} className="font-semibold">
                      ({drive.usedPercent.toFixed(1)}%)
                    </span>
                  </div>
                </div>

                <div className="w-full h-3 bg-[#121417] border border-[#2C313A] overflow-hidden">
                  <div
                    className="h-full transition-[width] duration-200"
                    style={{
                      width: `${Math.max(1, Math.min(100, drive.usedPercent))}%`,
                      backgroundColor: barColor,
                    }}
                  />
                </div>
              </div>
            );
          })
        )}
      </div>
    </section>
  );
};
