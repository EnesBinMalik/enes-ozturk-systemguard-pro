export interface CoreSample {
  coreIndex: number;
  usagePercent: number;
  history: number[];
}

export interface MemoryTelemetry {
  totalPhysicalBytes: number;
  availablePhysicalBytes: number;
  usedPhysicalBytes: number;
  physicalUsagePercent: number;
  totalPageFileBytes: number;
  availablePageFileBytes: number;
  usedPageFileBytes: number;
  pageFileUsagePercent: number;
  commitTotalBytes: number;
  commitLimitBytes: number;
  cachedBytes: number;
}

export interface NetworkTelemetry {
  activeAdapterName: string;
  downloadBytesPerSec: number;
  uploadBytesPerSec: number;
  totalReceivedBytes: number;
  totalSentBytes: number;
}

export interface DriveInfo {
  rootPath: string;
  volumeLabel: string;
  fileSystem: string;
  totalBytes: number;
  freeBytes: number;
  usedBytes: number;
  usedPercent: number;
}

export interface DiskTelemetry {
  readBytesPerSec: number;
  writeBytesPerSec: number;
  drives: DriveInfo[];
}

export interface ProcessItem {
  pid: number;
  name: string;
  cpuPercent: number;
  workingSetBytes: number;
  threadCount: number;
}

export interface TelemetryPayload {
  computerName: string;
  osVersionString: string;
  uptimeSeconds: number;
  timestamp: string;
  cpu: {
    brand: string;
    logicalCores: number;
    totalUsagePercent: number;
    cores: Array<{ coreIndex: number; usagePercent: number }>;
  };
  memory: MemoryTelemetry;
  network: NetworkTelemetry;
  disk: DiskTelemetry;
  topProcesses: ProcessItem[];
}

export interface PingResult {
  label: string;
  host: string;
  resolvedIp: string;
  reachable: boolean;
  avgLatencyMs: number;
  minLatencyMs: number;
  maxLatencyMs: number;
  jitterMs: number;
  dnsLookupMs: number;
  packetLossPercent: number;
  stabilityRating: string;
}

export interface CppSourceFile {
  name: string;
  language: 'cpp' | 'cmake' | 'batch';
  content: string;
}
