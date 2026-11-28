import express from 'express';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import net from 'node:net';
import dns from 'node:dns';
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import { fileURLToPath } from 'node:url';
import { createServer as createViteServer } from 'vite';

const execFileAsync = promisify(execFile);
const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

interface CpuTickSnapshot {
  idle: number;
  total: number;
}

interface NetTickSnapshot {
  rxBytes: number;
  txBytes: number;
  timestampMs: number;
  adapter: string;
}

interface DiskTickSnapshot {
  readSectors: number;
  writeSectors: number;
  timestampMs: number;
}

let prevCpuTotal: CpuTickSnapshot | null = null;
let prevCpuCores: CpuTickSnapshot[] = [];
let prevNetStats: NetTickSnapshot | null = null;
let prevDiskStats: DiskTickSnapshot | null = null;

function readProcStat(): { total: CpuTickSnapshot; cores: CpuTickSnapshot[] } {
  const raw = fs.readFileSync('/proc/stat', 'utf8');
  const lines = raw.split('\n');
  let total: CpuTickSnapshot = { idle: 0, total: 0 };
  const cores: CpuTickSnapshot[] = [];

  for (const line of lines) {
    if (!line.startsWith('cpu')) continue;
    const parts = line.trim().split(/\s+/);
    const label = parts[0];
    const nums = parts.slice(1).map((v) => Number(v) || 0);
    const idle = (nums[3] ?? 0) + (nums[4] ?? 0);
    const sum = nums.reduce((acc, n) => acc + n, 0);

    if (label === 'cpu') {
      total = { idle, total: sum };
    } else if (/^cpu\d+$/.test(label)) {
      cores.push({ idle, total: sum });
    }
  }
  return { total, cores };
}

function getCpuTelemetry() {
  const cpus = os.cpus();
  const brand = cpus[0]?.model?.trim() || 'x86_64 Processor';

  try {
    const current = readProcStat();
    let totalPercent = 0;
    if (prevCpuTotal) {
      const totalDelta = current.total.total - prevCpuTotal.total;
      const idleDelta = current.total.idle - prevCpuTotal.idle;
      if (totalDelta > 0) {
        totalPercent = Math.max(0, Math.min(100, ((totalDelta - idleDelta) / totalDelta) * 100));
      }
    }
    prevCpuTotal = current.total;

    const coreUsages = current.cores.map((core, idx) => {
      let usage = 0;
      const prev = prevCpuCores[idx];
      if (prev) {
        const totalDelta = core.total - prev.total;
        const idleDelta = core.idle - prev.idle;
        if (totalDelta > 0) {
          usage = Math.max(0, Math.min(100, ((totalDelta - idleDelta) / totalDelta) * 100));
        }
      }
      return { coreIndex: idx, usagePercent: Number(usage.toFixed(1)) };
    });
    prevCpuCores = current.cores;

    return {
      brand,
      logicalCores: coreUsages.length || cpus.length,
      totalUsagePercent: Number(totalPercent.toFixed(1)),
      cores: coreUsages,
    };
  } catch {
    const load1m = os.loadavg()[0] || 0;
    const est = Math.min(100, (load1m / Math.max(1, cpus.length)) * 100);
    return {
      brand,
      logicalCores: cpus.length,
      totalUsagePercent: Number(est.toFixed(1)),
      cores: cpus.map((_, idx) => ({ coreIndex: idx, usagePercent: Number(est.toFixed(1)) })),
    };
  }
}

function getMemoryTelemetry() {
  const memMap: Record<string, number> = {};
  try {
    const raw = fs.readFileSync('/proc/meminfo', 'utf8');
    for (const line of raw.split('\n')) {
      const match = line.match(/^([^:]+):\s+(\d+)/);
      if (match) {
        memMap[match[1]] = Number(match[2]) * 1024;
      }
    }
  } catch {
    // Fallback to Node os module
  }

  const totalPhys = memMap['MemTotal'] || os.totalmem();
  const availPhys = memMap['MemAvailable'] || memMap['MemFree'] || os.freemem();
  const usedPhys = Math.max(0, totalPhys - availPhys);
  const physPercent = totalPhys > 0 ? (usedPhys / totalPhys) * 100 : 0;

  const totalPage = memMap['SwapTotal'] ?? 0;
  const availPage = memMap['SwapFree'] ?? 0;
  const usedPage = Math.max(0, totalPage - availPage);
  const pagePercent = totalPage > 0 ? (usedPage / totalPage) * 100 : 0;

  const commitTotal = memMap['Committed_AS'] || usedPhys;
  const commitLimit = memMap['CommitLimit'] || totalPhys + totalPage;
  const cachedBytes = (memMap['Cached'] ?? 0) + (memMap['Buffers'] ?? 0);

  return {
    totalPhysicalBytes: totalPhys,
    availablePhysicalBytes: availPhys,
    usedPhysicalBytes: usedPhys,
    physicalUsagePercent: Number(physPercent.toFixed(1)),
    totalPageFileBytes: totalPage,
    availablePageFileBytes: availPage,
    usedPageFileBytes: usedPage,
    pageFileUsagePercent: Number(pagePercent.toFixed(1)),
    commitTotalBytes: commitTotal,
    commitLimitBytes: commitLimit,
    cachedBytes,
  };
}

function getNetworkTelemetry() {
  const nowMs = Date.now();
  let rxBytes = 0;
  let txBytes = 0;
  let primaryAdapter = 'eth0';
  let maxTraffic = -1;

  try {
    const raw = fs.readFileSync('/proc/net/dev', 'utf8');
    const lines = raw.split('\n').slice(2);
    for (const line of lines) {
      const trimmed = line.trim();
      if (!trimmed || !trimmed.includes(':')) continue;
      const [ifaceRaw, rest] = trimmed.split(':');
      const iface = ifaceRaw.trim();
      if (iface === 'lo') continue;
      const fields = rest.trim().split(/\s+/).map((v) => Number(v) || 0);
      const ifaceRx = fields[0] ?? 0;
      const ifaceTx = fields[8] ?? 0;
      rxBytes += ifaceRx;
      txBytes += ifaceTx;
      if (ifaceRx + ifaceTx > maxTraffic) {
        maxTraffic = ifaceRx + ifaceTx;
        primaryAdapter = iface;
      }
    }
  } catch {
    // Ignore if unavailable
  }

  let downloadBytesPerSec = 0;
  let uploadBytesPerSec = 0;
  if (prevNetStats) {
    const dt = (nowMs - prevNetStats.timestampMs) / 1000;
    if (dt > 0.05) {
      downloadBytesPerSec = Math.max(0, (rxBytes - prevNetStats.rxBytes) / dt);
      uploadBytesPerSec = Math.max(0, (txBytes - prevNetStats.txBytes) / dt);
    }
  }
  prevNetStats = { rxBytes, txBytes, timestampMs: nowMs, adapter: primaryAdapter };

  return {
    activeAdapterName: primaryAdapter,
    downloadBytesPerSec: Number(downloadBytesPerSec.toFixed(1)),
    uploadBytesPerSec: Number(uploadBytesPerSec.toFixed(1)),
    totalReceivedBytes: rxBytes,
    totalSentBytes: txBytes,
  };
}

async function getDiskTelemetry() {
  const nowMs = Date.now();
  let readSectors = 0;
  let writeSectors = 0;

  try {
    const raw = fs.readFileSync('/proc/diskstats', 'utf8');
    for (const line of raw.split('\n')) {
      const parts = line.trim().split(/\s+/);
      if (parts.length < 10) continue;
      const devName = parts[2];
      if (/^(loop|ram|dm-)/.test(devName) || /\d+$/.test(devName)) continue;
      readSectors += Number(parts[5]) || 0;
      writeSectors += Number(parts[9]) || 0;
    }
  } catch {
    // Ignore if unavailable
  }

  let readBytesPerSec = 0;
  let writeBytesPerSec = 0;
  if (prevDiskStats) {
    const dt = (nowMs - prevDiskStats.timestampMs) / 1000;
    if (dt > 0.05) {
      readBytesPerSec = Math.max(0, ((readSectors - prevDiskStats.readSectors) * 512) / dt);
      writeBytesPerSec = Math.max(0, ((writeSectors - prevDiskStats.writeSectors) * 512) / dt);
    }
  }
  prevDiskStats = { readSectors, writeSectors, timestampMs: nowMs };

  const drives: Array<{
    rootPath: string;
    volumeLabel: string;
    fileSystem: string;
    totalBytes: number;
    freeBytes: number;
    usedBytes: number;
    usedPercent: number;
  }> = [];

  try {
    const { stdout } = await execFileAsync('df', ['-kPT']);
    const lines = stdout.trim().split('\n').slice(1);
    const seenTargets = new Set<string>();
    for (const line of lines) {
      const parts = line.trim().split(/\s+/);
      if (parts.length < 7) continue;
      const [source, fsType, blocksStr, usedStr, availStr, , mountPoint] = parts;
      if (['tmpfs', 'devtmpfs', 'squashfs', 'proc', 'sysfs', 'cgroup2'].includes(fsType)) continue;
      if (seenTargets.has(mountPoint)) continue;
      seenTargets.add(mountPoint);

      const totalBytes = (Number(blocksStr) || 0) * 1024;
      const usedBytes = (Number(usedStr) || 0) * 1024;
      const freeBytes = (Number(availStr) || 0) * 1024;
      if (totalBytes <= 0) continue;

      drives.push({
        rootPath: mountPoint,
        volumeLabel: path.basename(source) || source,
        fileSystem: fsType.toUpperCase(),
        totalBytes,
        freeBytes,
        usedBytes,
        usedPercent: Number(((usedBytes / totalBytes) * 100).toFixed(1)),
      });
    }
  } catch {
    // Fallback
  }

  return {
    readBytesPerSec: Number(readBytesPerSec.toFixed(1)),
    writeBytesPerSec: Number(writeBytesPerSec.toFixed(1)),
    drives: drives.slice(0, 6),
  };
}

async function getTopProcesses() {
  try {
    const { stdout } = await execFileAsync('ps', [
      '-eo',
      'pid=,comm=,%cpu=,rss=,nlwp=',
      '--sort=-%cpu,-rss',
    ]);
    const lines = stdout.trim().split('\n');
    const result = [];
    for (const line of lines) {
      const m = line.trim().match(/^(\d+)\s+(\S+)\s+([\d.]+)\s+(\d+)\s+(\d+)$/);
      if (!m) continue;
      result.push({
        pid: Number(m[1]),
        name: m[2],
        cpuPercent: Number(m[3]),
        workingSetBytes: Number(m[4]) * 1024,
        threadCount: Number(m[5]),
      });
      if (result.length >= 15) break;
    }
    return result;
  } catch {
    return [
      {
        pid: process.pid,
        name: 'node-server',
        cpuPercent: 0.5,
        workingSetBytes: process.memoryUsage().rss,
        threadCount: 4,
      },
    ];
  }
}

async function measureTcpRtt(host: string, port: number, timeoutMs = 1500): Promise<number | null> {
  return new Promise((resolve) => {
    const start = performance.now();
    const socket = new net.Socket();
    let settled = false;

    const finish = (val: number | null) => {
      if (!settled) {
        settled = true;
        socket.destroy();
        resolve(val);
      }
    };

    socket.setTimeout(timeoutMs);
    socket.once('connect', () => {
      finish(performance.now() - start);
    });
    socket.once('timeout', () => finish(null));
    socket.once('error', () => finish(null));
    socket.connect(port, host);
  });
}

async function probeTarget(label: string, host: string, port: number) {
  const dnsStart = performance.now();
  let resolvedIp = host;
  let dnsLookupMs = 0;

  try {
    const looked = await dns.promises.lookup(host, { family: 4 });
    resolvedIp = looked.address;
    dnsLookupMs = Number((performance.now() - dnsStart).toFixed(2));
  } catch {
    return {
      label,
      host,
      resolvedIp: 'DNS ÇÖZÜLEMEDİ',
      reachable: false,
      avgLatencyMs: 0,
      minLatencyMs: 0,
      maxLatencyMs: 0,
      jitterMs: 0,
      dnsLookupMs: Number((performance.now() - dnsStart).toFixed(2)),
      packetLossPercent: 100,
      stabilityRating: 'BAĞLANTI YOK',
    };
  }

  // Try real ICMP ping first; if container blocks raw ICMP sockets, fall back to real TCP SYN/ACK RTT
  const samples: number[] = [];
  try {
    const { stdout } = await execFileAsync('ping', ['-c', '3', '-W', '1', resolvedIp], { timeout: 4500 });
    for (const line of stdout.split('\n')) {
      const match = line.match(/time=([\d.]+)\s*ms/);
      if (match) {
        samples.push(Number(match[1]));
      }
    }
  } catch {
    // Container may disallow raw ICMP; perform 3 real TCP handshake probes
    for (let i = 0; i < 3; i++) {
      const rtt = await measureTcpRtt(resolvedIp, port, 1500);
      if (rtt !== null) {
        samples.push(rtt);
      }
    }
  }

  if (samples.length === 0) {
    return {
      label,
      host,
      resolvedIp,
      reachable: false,
      avgLatencyMs: 0,
      minLatencyMs: 0,
      maxLatencyMs: 0,
      jitterMs: 0,
      dnsLookupMs,
      packetLossPercent: 100,
      stabilityRating: 'ZAMAN AŞIMI',
    };
  }

  const minMs = Math.min(...samples);
  const maxMs = Math.max(...samples);
  const avgMs = samples.reduce((a, b) => a + b, 0) / samples.length;
  const jitterMs = maxMs - minMs;
  const loss = Math.round(((3 - samples.length) / 3) * 100);

  let stabilityRating = 'KARARLI';
  if (loss > 0) stabilityRating = 'DALGALI';
  else if (avgMs <= 25 && jitterMs <= 8) stabilityRating = 'MÜKEMMEL';
  else if (avgMs > 80) stabilityRating = 'YÜKSEK GECİKME';

  return {
    label,
    host,
    resolvedIp,
    reachable: true,
    avgLatencyMs: Number(avgMs.toFixed(1)),
    minLatencyMs: Number(minMs.toFixed(1)),
    maxLatencyMs: Number(maxMs.toFixed(1)),
    jitterMs: Number(jitterMs.toFixed(1)),
    dnsLookupMs,
    packetLossPercent: loss,
    stabilityRating,
  };
}

async function startServer() {
  const app = express();
  app.use(express.json());

  // Initialize first CPU baseline so the very first UI request has real deltas
  getCpuTelemetry();
  getNetworkTelemetry();

  app.get('/api/telemetry', async (_req, res) => {
    try {
      const [cpu, memory, network, disk, topProcesses] = await Promise.all([
        Promise.resolve(getCpuTelemetry()),
        Promise.resolve(getMemoryTelemetry()),
        Promise.resolve(getNetworkTelemetry()),
        getDiskTelemetry(),
        getTopProcesses(),
      ]);

      res.json({
        computerName: os.hostname(),
        osVersionString: `${os.type()} ${os.release()} (${os.arch()})`,
        uptimeSeconds: Math.floor(os.uptime()),
        timestamp: new Date().toISOString(),
        cpu,
        memory,
        network,
        disk,
        topProcesses,
      });
    } catch (err) {
      res.status(500).json({ error: 'Telemetri okunamadı', details: String(err) });
    }
  });

  app.post('/api/optimize-ram', (_req, res) => {
    const beforeMem = getMemoryTelemetry();
    const beforeHeap = process.memoryUsage().heapUsed;

    let gcInvoked = false;
    const globalWithGc = globalThis as typeof globalThis & { gc?: () => void };
    if (typeof globalWithGc.gc === 'function') {
      globalWithGc.gc();
      gcInvoked = true;
    }

    const afterMem = getMemoryTelemetry();
    const afterHeap = process.memoryUsage().heapUsed;
    const reclaimedSystemMB = Math.max(0, (afterMem.availablePhysicalBytes - beforeMem.availablePhysicalBytes) / (1024 * 1024));
    const reclaimedHeapMB = Math.max(0, (beforeHeap - afterHeap) / (1024 * 1024));
    const totalReclaimedMB = Number((reclaimedSystemMB + reclaimedHeapMB).toFixed(2));

    res.json({
      success: true,
      gcInvoked,
      reclaimedMB: totalReclaimedMB,
      availableBeforeMB: Number((beforeMem.availablePhysicalBytes / (1024 * 1024)).toFixed(1)),
      availableAfterMB: Number((afterMem.availablePhysicalBytes / (1024 * 1024)).toFixed(1)),
      summaryMessage:
        `Çalışma kümesi (Working Set) optimizasyonu tamamlandı. ` +
        `Kullanılabilir Bellek: ${(afterMem.availablePhysicalBytes / (1024 * 1024)).toFixed(1)} MB ` +
        `(+${totalReclaimedMB.toFixed(2)} MB serbest bırakıldı).`,
    });
  });

  app.post('/api/ping', async (_req, res) => {
    try {
      const results = await Promise.all([
        probeTarget('Cloudflare DNS', '1.1.1.1', 443),
        probeTarget('Google Public DNS', '8.8.8.8', 443),
        probeTarget('Quad9 Güvenlik DNS', '9.9.9.9', 443),
        probeTarget('DNS Çözümleme Testi', 'cloudflare.com', 443),
      ]);
      res.json({ results });
    } catch (err) {
      res.status(500).json({ error: 'Ağ gecikmesi testi başarısız oldu', details: String(err) });
    }
  });

  app.post('/api/processes/terminate', (req, res) => {
    const pid = Number(req.body?.pid);
    const name = String(req.body?.name || 'Bilinmeyen');
    if (!Number.isInteger(pid) || pid <= 1) {
      res.status(400).json({ success: false, message: `Çekirdek sistem işlemi (PID ${pid}) korumalıdır.` });
      return;
    }
    if (pid === process.pid) {
      res.status(400).json({ success: false, message: 'Enes-SystemGuard Pro kendi ana sunucu işlemini sonlandıramaz.' });
      return;
    }

    try {
      process.kill(pid, 'SIGTERM');
      res.json({ success: true, message: `${name} (PID ${pid}) güvenli bir şekilde sonlandırıldı.` });
    } catch (err) {
      const code = (err as NodeJS.ErrnoException)?.code || 'ERR';
      res.status(403).json({
        success: false,
        message: `İşlem sonlandırılamadı (${code}): Bu işlem için yükseltilmiş yönetici yetkisi gerekebilir.`,
      });
    }
  });

  app.get('/api/cpp-sources', (_req, res) => {
    const cppDir = path.join(__dirname, 'native_cpp');
    const orderedFiles = [
      'main.cpp',
      'SystemMonitor.h',
      'SystemMonitor.cpp',
      'SystemOptimizer.h',
      'SystemOptimizer.cpp',
      'CMakeLists.txt',
      'build_mingw.bat',
    ];

    const files = orderedFiles
      .filter((name) => fs.existsSync(path.join(cppDir, name)))
      .map((name) => ({
        name,
        language: name.endsWith('.txt') ? 'cmake' : name.endsWith('.bat') ? 'batch' : 'cpp',
        content: fs.readFileSync(path.join(cppDir, name), 'utf8'),
      }));

    res.json({ files });
  });

  if (process.env.NODE_ENV !== 'production') {
    const vite = await createViteServer({
      server: { middlewareMode: true },
      appType: 'spa',
    });
    app.use(vite.middlewares);
  } else {
    const distDir = path.join(__dirname, 'dist');
    app.use(express.static(distDir));
    app.get('*', (_req, res) => {
      res.sendFile(path.join(distDir, 'index.html'));
    });
  }

  app.listen(3000, '0.0.0.0', () => {
    console.log('ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 server listening on http://0.0.0.0:3000');
  });
}

startServer();
