import React from 'react';
import type { CoreSample } from '../types/telemetry';

interface CpuOscilloscopeProps {
  brand: string;
  totalUsage: number;
  cores: CoreSample[];
}

export const CpuOscilloscope: React.FC<CpuOscilloscopeProps> = ({
  brand,
  totalUsage,
  cores,
}) => {
  const maxSamples = 60;
  const cols = cores.length <= 2 ? 2 : cores.length <= 4 ? 2 : 4;

  return (
    <section className="bg-[#181B20] border border-[#2C313A] flex flex-col">
      <div className="flex flex-wrap items-center justify-between gap-4 px-4 py-3 bg-[#1E2229] border-b border-[#D4AF37]/60">
        <div className="flex items-center gap-3 min-w-0">
          <h2 className="text-sm font-semibold tracking-wide text-[#D4AF37] whitespace-nowrap">
            Canlı Osiloskop CPU Dalga Formu
          </h2>
          <span className="text-xs text-[#9BA3AF] truncate">{brand}</span>
        </div>
        <div className="flex items-center gap-3 text-xs font-mono tabular-nums whitespace-nowrap">
          <span className="text-[#9BA3AF]">{cores.length} Çekirdek</span>
          <span aria-hidden="true" className="text-[#4B5563]">·</span>
          <span className={totalUsage >= 75 ? 'text-[#FFB000] font-semibold' : 'text-[#00FF88] font-semibold'}>
            Toplam {totalUsage.toFixed(1)}%
          </span>
        </div>
      </div>

      <div
        className="p-4 grid gap-3"
        style={{ gridTemplateColumns: `repeat(${cols}, minmax(0, 1fr))` }}
      >
        {cores.map((core) => {
          const isHigh = core.usagePercent >= 75;
          const strokeColor = isHigh ? '#FFB000' : '#00FF88';
          const fillColor = isHigh ? 'rgba(255, 176, 0, 0.14)' : 'rgba(0, 255, 136, 0.12)';
          const history = core.history;
          const w = 240;
          const h = 76;

          let linePoints = '';
          let areaPoints = '';
          if (history.length >= 2) {
            const stepX = w / (maxSamples - 1);
            const offset = maxSamples - history.length;
            const pts = history.map((val, idx) => {
              const x = (offset + idx) * stepX;
              const y = h - 4 - (Math.max(0, Math.min(100, val)) / 100) * (h - 10);
              return `${x.toFixed(1)},${y.toFixed(1)}`;
            });
            linePoints = pts.join(' ');
            const firstX = (offset * stepX).toFixed(1);
            const lastX = ((offset + history.length - 1) * stepX).toFixed(1);
            areaPoints = `${firstX},${h} ${linePoints} ${lastX},${h}`;
          }

          return (
            <div
              key={core.coreIndex}
              className="bg-[#121417] border border-[#2C313A] p-2.5 flex flex-col gap-1.5"
            >
              <div className="flex items-center justify-between text-xs font-mono tabular-nums">
                <span className="text-[#9BA3AF]">Core {core.coreIndex}</span>
                <span style={{ color: strokeColor }} className="font-semibold">
                  {core.usagePercent.toFixed(1)}%
                </span>
              </div>

              <svg
                viewBox={`0 0 ${w} ${h}`}
                className="w-full h-[76px] block overflow-visible"
                role="img"
                aria-label={`Çekirdek ${core.coreIndex} osiloskop grafiği ${core.usagePercent.toFixed(1)} yüzde`}
              >
                <line x1="0" y1={h * 0.25} x2={w} y2={h * 0.25} stroke="#20242B" strokeWidth="1" />
                <line x1="0" y1={h * 0.5} x2={w} y2={h * 0.5} stroke="#20242B" strokeWidth="1" />
                <line x1="0" y1={h * 0.75} x2={w} y2={h * 0.75} stroke="#20242B" strokeWidth="1" />
                <line x1={w * 0.5} y1="0" x2={w * 0.5} y2={h} stroke="#20242B" strokeWidth="1" />

                {areaPoints && <polygon points={areaPoints} fill={fillColor} />}
                {linePoints && (
                  <polyline
                    fill="none"
                    stroke={strokeColor}
                    strokeWidth="1.75"
                    strokeLinejoin="round"
                    points={linePoints}
                  />
                )}
              </svg>
            </div>
          );
        })}
      </div>
    </section>
  );
};
