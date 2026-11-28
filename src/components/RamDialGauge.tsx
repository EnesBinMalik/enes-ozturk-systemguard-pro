import React from 'react';
import type { MemoryTelemetry } from '../types/telemetry';
import { formatBytes } from '../utils/formatters';

interface RamDialGaugeProps {
  memory: MemoryTelemetry;
}

export const RamDialGauge: React.FC<RamDialGaugeProps> = ({ memory }) => {
  const pct = Math.max(0, Math.min(100, memory.physicalUsagePercent));
  const cx = 120;
  const cy = 112;
  const radius = 82;
  const startDeg = 135;
  const sweepDeg = 270;
  const activeDeg = startDeg + (sweepDeg * pct) / 100;

  const degToRad = (deg: number) => (deg * Math.PI) / 180;
  const polar = (deg: number, r: number) => ({
    x: cx + Math.cos(degToRad(deg)) * r,
    y: cy + Math.sin(degToRad(deg)) * r,
  });

  const describeArc = (startAngle: number, endAngle: number, r: number) => {
    const start = polar(startAngle, r);
    const end = polar(endAngle, r);
    const largeArc = endAngle - startAngle <= 180 ? '0' : '1';
    return `M ${start.x.toFixed(2)} ${start.y.toFixed(2)} A ${r} ${r} 0 ${largeArc} 1 ${end.x.toFixed(2)} ${end.y.toFixed(2)}`;
  };

  const dialColor = pct >= 85 ? '#FF4D4F' : pct >= 70 ? '#FFB000' : '#00FF88';
  const needleTip = polar(activeDeg, radius - 22);

  const ticks = Array.from({ length: 28 }, (_, i) => {
    const deg = startDeg + (sweepDeg * i) / 27;
    const major = i % 3 === 0;
    const p1 = polar(deg, major ? radius - 11 : radius - 6);
    const p2 = polar(deg, radius);
    return { p1, p2, major, key: i };
  });

  return (
    <section className="bg-[#181B20] border border-[#2C313A] flex flex-col justify-between">
      <div className="flex items-center justify-between px-4 py-3 bg-[#1E2229] border-b border-[#D4AF37]/60">
        <h2 className="text-sm font-semibold tracking-wide text-[#D4AF37] whitespace-nowrap">
          Hibrit RAM ve Sanal Bellek Kadranı
        </h2>
        <span className="text-xs font-mono text-[#9BA3AF] whitespace-nowrap">
          {formatBytes(memory.totalPhysicalBytes)}
        </span>
      </div>

      <div className="p-4 flex flex-col items-center">
        <svg
          viewBox="0 0 240 198"
          className="w-full max-w-[240px] h-[196px]"
          role="img"
          aria-label={`Fiziksel RAM kullanımı yüzde ${pct.toFixed(1)}`}
        >
          {ticks.map((t) => (
            <line
              key={t.key}
              x1={t.p1.x}
              y1={t.p1.y}
              x2={t.p2.x}
              y2={t.p2.y}
              stroke={t.major ? '#D4AF37' : '#3A414D'}
              strokeWidth={t.major ? 1.8 : 1}
            />
          ))}

          <path
            d={describeArc(startDeg, startDeg + sweepDeg, radius - 18)}
            fill="none"
            stroke="#242830"
            strokeWidth="8"
            strokeLinecap="butt"
          />

          {pct > 0.5 && (
            <path
              d={describeArc(startDeg, activeDeg, radius - 18)}
              fill="none"
              stroke={dialColor}
              strokeWidth="8"
              strokeLinecap="butt"
            />
          )}

          <line
            x1={cx}
            y1={cy}
            x2={needleTip.x}
            y2={needleTip.y}
            stroke="#D4AF37"
            strokeWidth="2.4"
          />
          <circle cx={cx} cy={cy} r="5.5" fill="#D4AF37" />
          <circle cx={cx} cy={cy} r="2.2" fill="#121417" />

          <text
            x={cx}
            y={cy + 46}
            textAnchor="middle"
            fill={dialColor}
            className="font-mono font-bold"
            fontSize="24"
          >
            {pct.toFixed(1)}%
          </text>
          <text
            x={cx}
            y={cy + 64}
            textAnchor="middle"
            fill="#9BA3AF"
            className="font-mono"
            fontSize="10"
          >
            FİZİKSEL BELLEK YÜKÜ
          </text>
        </svg>

        <div className="w-full border-t border-[#2C313A] pt-3 mt-1 space-y-2 text-xs font-mono tabular-nums">
          <div className="flex items-center justify-between">
            <span className="text-[#9BA3AF]">Kullanılan RAM</span>
            <span className="text-[#E6E8EB]">
              {formatBytes(memory.usedPhysicalBytes)} / {formatBytes(memory.totalPhysicalBytes)}
            </span>
          </div>
          <div className="flex items-center justify-between">
            <span className="text-[#9BA3AF]">Boş / Kullanılabilir</span>
            <span className="text-[#00FF88]">{formatBytes(memory.availablePhysicalBytes)}</span>
          </div>
          <div className="flex items-center justify-between">
            <span className="text-[#9BA3AF]">Pagefile / Swap</span>
            <span className="text-[#FFB000]">
              {memory.totalPageFileBytes > 0
                ? `${formatBytes(memory.usedPageFileBytes)} / ${formatBytes(memory.totalPageFileBytes)}`
                : 'Devre Dışı'}
            </span>
          </div>
          <div className="flex items-center justify-between">
            <span className="text-[#9BA3AF]">Commit Charge</span>
            <span className="text-[#E6E8EB]">{formatBytes(memory.commitTotalBytes)}</span>
          </div>
        </div>
      </div>
    </section>
  );
};
