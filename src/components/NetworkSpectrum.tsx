import React from 'react';
import type { NetworkTelemetry } from '../types/telemetry';
import { formatBytes, formatSpeed } from '../utils/formatters';

interface NetworkSpectrumProps {
  network: NetworkTelemetry;
  rxHistory: number[];
  txHistory: number[];
}

export const NetworkSpectrum: React.FC<NetworkSpectrumProps> = ({
  network,
  rxHistory,
  txHistory,
}) => {
  const maxSamples = 60;
  const w = 520;
  const h = 138;
  const peakBps = Math.max(64 * 1024, ...rxHistory, ...txHistory, 1024 * 1024);

  const barStep = w / maxSamples;
  const rxOffset = maxSamples - rxHistory.length;

  const txOffset = maxSamples - txHistory.length;
  const txPoints =
    txHistory.length >= 2
      ? txHistory
          .map((val, idx) => {
            const x = (txOffset + idx) * barStep + barStep / 2;
            const y = h - 4 - (Math.min(val, peakBps) / peakBps) * (h - 14);
            return `${x.toFixed(1)},${y.toFixed(1)}`;
          })
          .join(' ')
      : '';

  return (
    <section className="bg-[#181B20] border border-[#2C313A] flex flex-col">
      <div className="flex items-center justify-between gap-4 px-4 py-3 bg-[#1E2229] border-b border-[#D4AF37]/60">
        <h2 className="text-sm font-semibold tracking-wide text-[#D4AF37] whitespace-nowrap">
          Ağ Trafiği Spektrum Analizörü
        </h2>
        <span className="text-xs font-mono text-[#9BA3AF] truncate">
          Adaptör: {network.activeAdapterName}
        </span>
      </div>

      <div className="p-4 flex flex-col gap-3">
        <div className="flex flex-wrap items-center justify-between gap-4 text-xs font-mono tabular-nums">
          <div className="flex items-center gap-4">
            <span className="text-[#00FF88] font-semibold">
              İndirme (RX): {formatSpeed(network.downloadBytesPerSec)}
            </span>
            <span className="text-[#FFB000] font-semibold">
              Yükleme (TX): {formatSpeed(network.uploadBytesPerSec)}
            </span>
          </div>
          <div className="text-[#9BA3AF]">
            Toplam: {formatBytes(network.totalReceivedBytes)} ↓ · {formatBytes(network.totalSentBytes)} ↑
          </div>
        </div>

        <div className="bg-[#121417] border border-[#2C313A] p-2">
          <svg
            viewBox={`0 0 ${w} ${h}`}
            className="w-full h-[138px] block"
            role="img"
            aria-label="Ağ trafiği indirme ve yükleme spektrum grafiği"
          >
            <line x1="0" y1={h * 0.25} x2={w} y2={h * 0.25} stroke="#20242B" strokeWidth="1" />
            <line x1="0" y1={h * 0.5} x2={w} y2={h * 0.5} stroke="#20242B" strokeWidth="1" />
            <line x1="0" y1={h * 0.75} x2={w} y2={h * 0.75} stroke="#20242B" strokeWidth="1" />

            {rxHistory.map((val, idx) => {
              const norm = Math.min(1, val / peakBps);
              const barH = Math.max(2, norm * (h - 14));
              const x = (rxOffset + idx) * barStep + 1;
              return (
                <rect
                  key={idx}
                  x={x.toFixed(1)}
                  y={(h - 2 - barH).toFixed(1)}
                  width={Math.max(2, barStep - 2).toFixed(1)}
                  height={barH.toFixed(1)}
                  fill="#00FF88"
                  fillOpacity="0.72"
                />
              );
            })}

            {txPoints && (
              <polyline
                fill="none"
                stroke="#FFB000"
                strokeWidth="2"
                strokeLinejoin="round"
                points={txPoints}
              />
            )}
          </svg>
        </div>
      </div>
    </section>
  );
};
