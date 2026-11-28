import React, { useState } from 'react';
import { Check, Copy, Download, Terminal } from 'lucide-react';
import type { CppSourceFile } from '../types/telemetry';

interface CppSourceStudioProps {
  files: CppSourceFile[];
  loading: boolean;
}

export const CppSourceStudio: React.FC<CppSourceStudioProps> = ({ files, loading }) => {
  const [selectedName, setSelectedName] = useState<string>('main.cpp');
  const [copiedName, setCopiedName] = useState<string | null>(null);

  const activeFile = files.find((f) => f.name === selectedName) ?? files[0];

  const handleCopy = async () => {
    if (!activeFile) return;
    await navigator.clipboard.writeText(activeFile.content);
    setCopiedName(activeFile.name);
    setTimeout(() => setCopiedName(null), 1800);
  };

  const handleDownloadFile = (file: CppSourceFile) => {
    const blob = new Blob([file.content], { type: 'text/plain;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = file.name;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  };

  return (
    <div className="flex flex-col gap-6">
      <section className="bg-[#181B20] border border-[#2C313A]">
        <div className="flex flex-wrap items-center justify-between gap-4 px-4 py-3 bg-[#1E2229] border-b border-[#D4AF37]/60">
          <div>
            <h2 className="text-sm font-semibold tracking-wide text-[#D4AF37]">
              Saf C++20 Windows x64 Kaynak Kodları (Sıfır Dış Bağımlılık · Direct2D + Win32 API)
            </h2>
            <p className="text-xs text-[#9BA3AF] mt-0.5">
              Tek bir EnesSystemGuardPro.exe dosyası olarak derlenir · RAII bellek yönetimi · Gerçek PDH &amp; Çekirdek API
            </p>
          </div>
          {activeFile && (
            <div className="flex items-center gap-2">
              <button
                type="button"
                onClick={handleCopy}
                className="px-3 py-1.5 text-xs font-semibold border border-[#2C313A] bg-[#121417] text-[#E6E8EB] hover:border-[#D4AF37] hover:text-[#D4AF37] transition-colors flex items-center gap-1.5 whitespace-nowrap"
              >
                {copiedName === activeFile.name ? (
                  <>
                    <Check className="w-3.5 h-3.5 text-[#00FF88]" />
                    Kopyalandı
                  </>
                ) : (
                  <>
                    <Copy className="w-3.5 h-3.5" />
                    Kodu Kopyala
                  </>
                )}
              </button>
              <button
                type="button"
                onClick={() => handleDownloadFile(activeFile)}
                className="px-3 py-1.5 text-xs font-semibold border border-[#D4AF37] bg-[#D4AF37]/15 text-[#D4AF37] hover:bg-[#D4AF37] hover:text-[#121417] transition-colors flex items-center gap-1.5 whitespace-nowrap"
              >
                <Download className="w-3.5 h-3.5" />
                {activeFile.name} İndir
              </button>
            </div>
          )}
        </div>

        <div className="flex flex-wrap items-center gap-1 px-4 py-2.5 bg-[#121417] border-b border-[#2C313A]">
          {files.map((file) => (
            <button
              key={file.name}
              type="button"
              onClick={() => setSelectedName(file.name)}
              className={`px-3 py-1.5 text-xs font-mono border transition-colors whitespace-nowrap ${
                activeFile?.name === file.name
                  ? 'bg-[#181B20] border-[#D4AF37] text-[#D4AF37]'
                  : 'bg-transparent border-transparent text-[#9BA3AF] hover:text-[#E6E8EB]'
              }`}
            >
              {file.name}
            </button>
          ))}
        </div>

        {loading ? (
          <div className="p-8 text-xs font-mono text-[#9BA3AF]">C++20 kaynak dosyaları yükleniyor...</div>
        ) : activeFile ? (
          <div className="max-h-[540px] overflow-auto bg-[#121417] p-4">
            <pre className="text-xs font-mono leading-relaxed text-[#E6E8EB] whitespace-pre">
              {activeFile.content}
            </pre>
          </div>
        ) : null}
      </section>

      <section className="bg-[#181B20] border border-[#2C313A]">
        <div className="flex items-center gap-2 px-4 py-3 bg-[#1E2229] border-b border-[#D4AF37]/60">
          <Terminal className="w-4 h-4 text-[#D4AF37]" />
          <h2 className="text-sm font-semibold tracking-wide text-[#D4AF37]">
            Adım Adım Windows 10 / 11 (x64) Derleme Talimatları (.exe Oluşturma)
          </h2>
        </div>

        <div className="p-5 grid grid-cols-1 lg:grid-cols-3 gap-5 text-xs">
          <div className="bg-[#121417] border border-[#2C313A] p-4 flex flex-col gap-2.5">
            <h3 className="text-sm font-semibold text-[#D4AF37]">1. Visual Studio 2022 (MSVC x64)</h3>
            <p className="text-[#9BA3AF] leading-relaxed">
              &ldquo;x64 Native Tools Command Prompt for VS 2022&rdquo; terminalini tüm dosyaların bulunduğu klasörde açıp aşağıdaki tek komutu çalıştırın:
            </p>
            <pre className="bg-[#181B20] border border-[#2C313A] p-3 font-mono text-[#00FF88] overflow-x-auto leading-relaxed">
{`cl /std:c++20 /O2 /EHsc /W4 /utf-8 /MT ^
  /DUNICODE /D_UNICODE ^
  main.cpp SystemMonitor.cpp SystemOptimizer.cpp ^
  /Fe:EnesSystemGuardPro.exe ^
  /link /SUBSYSTEM:WINDOWS ^
  d2d1.lib dwrite.lib pdh.lib iphlpapi.lib ^
  psapi.lib ws2_32.lib shell32.lib ole32.lib ^
  user32.lib gdi32.lib advapi32.lib`}
            </pre>
          </div>

          <div className="bg-[#121417] border border-[#2C313A] p-4 flex flex-col gap-2.5">
            <h3 className="text-sm font-semibold text-[#D4AF37]">2. CMake (MSVC veya Ninja)</h3>
            <p className="text-[#9BA3AF] leading-relaxed">
              Hazır CMakeLists.txt dosyası ile Release modunda tek .exe derlemek için:
            </p>
            <pre className="bg-[#181B20] border border-[#2C313A] p-3 font-mono text-[#00FF88] overflow-x-auto leading-relaxed">
{`cmake -S . -B build -A x64
cmake --build build --config Release
.\\build\\Release\\EnesSystemGuardPro.exe`}
            </pre>
          </div>

          <div className="bg-[#121417] border border-[#2C313A] p-4 flex flex-col gap-2.5">
            <h3 className="text-sm font-semibold text-[#D4AF37]">3. MinGW-w64 (GCC x64)</h3>
            <p className="text-[#9BA3AF] leading-relaxed">
              MSYS2 / MinGW-w64 (UCRT64) ortamında statik bağımlılıksız tek .exe üretmek için (veya build_mingw.bat çalıştırın):
            </p>
            <pre className="bg-[#181B20] border border-[#2C313A] p-3 font-mono text-[#00FF88] overflow-x-auto leading-relaxed">
{`g++ -std=c++20 -O2 -Wall -Wextra ^
  -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 ^
  -municode -mwindows -static ^
  -static-libgcc -static-libstdc++ ^
  main.cpp SystemMonitor.cpp SystemOptimizer.cpp ^
  -o EnesSystemGuardPro.exe ^
  -ld2d1 -ldwrite -lpdh -liphlpapi -lpsapi ^
  -lws2_32 -lshell32 -lole32 -luser32 -lgdi32 -ladvapi32`}
            </pre>
          </div>
        </div>
      </section>
    </div>
  );
};
