#include "log.h"

#include "ctx.h"
#include "gx_fifo.h"
#include "guest_sched.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <deque>
#include <cstring>
#include <unordered_map>
#include <chrono>
#include <csignal>
#include <exception>
#include <string>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

static LogLevel g_level = LogLevel::Info;
static std::mutex g_logMutex;

void setLogLevel(LogLevel level) { g_level = level; }
bool logEnabled(LogLevel level) { return level >= g_level; }

void logf(LogLevel level, const char* fmt, ...) {
  if (level < g_level) return;
  static const char* names[] = {"debug", "info", "warn", "error", "FATAL"};
  static const auto start = std::chrono::steady_clock::now();
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
  char buf[2048];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  std::lock_guard lk(g_logMutex);
  fprintf(stderr, "[%7lld %s] %s\n", (long long)ms, names[(int)level], buf);
  fflush(stderr);
}

namespace guest {
thread_local TraceRing t_trace;
}

static std::mutex g_ringMutex;
static std::vector<std::pair<const char*, guest::TraceRing*>> g_rings;

// Generated code records into its own module's thread-local ring; the loader tells us how
// to reach it from each host thread.
static guest::TraceRing* (*g_ringSource)() = nullptr;
void setTraceRingSource(guest::TraceRing* (*source)()) { g_ringSource = source; }
static guest::TraceRing* threadRing() { return g_ringSource ? g_ringSource() : &guest::t_trace; }

#ifdef _WIN32
static void* g_mainThreadHandle = nullptr;  // native handle of the "main" guest thread (profiler)
void rememberMainThreadHandle();
#endif

void registerTraceRing(const char* name) {
#ifdef _WIN32
  if (!strcmp(name, "main")) rememberMainThreadHandle();
#endif
  std::lock_guard lk(g_ringMutex);
  g_rings.emplace_back(name, threadRing());
}

void unregisterTraceRing() {
  std::lock_guard lk(g_ringMutex);
  for (auto it = g_rings.begin(); it != g_rings.end(); ++it)
    if (it->second == threadRing()) {
      g_rings.erase(it);
      break;
    }
}

static void printRing(const char* name, const guest::TraceRing& r) {
  char line[64 * 10 + 64];
  int n = snprintf(line, sizeof(line), "trace %s (loop %08X; oldest first):", name, r.loop);
  uint32_t pos = r.pos;
  for (uint32_t k = pos > 64 ? pos - 64 : 0; k < pos && n < (int)sizeof(line) - 12; k++)
    n += snprintf(line + n, sizeof(line) - n, " %08X", r.addr[k & 63]);
  logf(LogLevel::Error, "%s", line);
}

void dumpCallTrace() { printRing("current", *threadRing()); }

uint32_t currentGuestFunction() {
  const guest::TraceRing& r = *threadRing();
  return r.addr[(r.pos - 1) & 63];
}

void dumpAllTraces() {
  std::lock_guard lk(g_ringMutex);
  for (auto& [name, ring] : g_rings) printRing(name, *ring);
}

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")

// Native call stack of the calling thread with symbols (RelWithDebInfo PDBs), for abort()/terminate.
static void dumpNativeStack() {
  HANDLE proc = GetCurrentProcess();
  static bool symInit = SymInitialize(proc, nullptr, TRUE);
  (void)symInit;
  void* frames[48];
  USHORT n = CaptureStackBackTrace(1, 48, frames, nullptr);
  alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
  auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
  for (USHORT i = 0; i < n; i++) {
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    DWORD64 disp = 0;
    IMAGEHLP_LINE64 line{};
    line.SizeOfStruct = sizeof(line);
    DWORD ldisp = 0;
    bool haveSym = SymFromAddr(proc, (DWORD64)frames[i], &disp, sym);
    bool haveLine = SymGetLineFromAddr64(proc, (DWORD64)frames[i], &ldisp, &line);
    logf(LogLevel::Error, "  #%u %p %s+%llX %s:%lu", i, frames[i], haveSym ? sym->Name : "?", (unsigned long long)disp,
         haveLine ? line.FileName : "", haveLine ? line.LineNumber : 0ul);
  }
}
void rememberMainThreadHandle() {
  HANDLE h = nullptr;
  DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS);
  g_mainThreadHandle = h;
}

double mainGuestThreadCpuMs() {
  HANDLE h = static_cast<HANDLE>(g_mainThreadHandle);
  FILETIME c, e, k, u;
  if (!h || !GetThreadTimes(h, &c, &e, &k, &u)) return 0;
  auto ms = [](FILETIME f) { return (double)(((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime) / 1e4; };
  return ms(k) + ms(u);
}

// Native instruction pointer of the main guest thread (suspended briefly), 0 if unavailable.
static uint64_t sampleMainThreadIp() {
  HANDLE h = static_cast<HANDLE>(g_mainThreadHandle);
  if (!h || SuspendThread(h) == (DWORD)-1) return 0;
  CONTEXT ctx{};
  ctx.ContextFlags = CONTEXT_CONTROL;
  uint64_t ip = GetThreadContext(h, &ctx) ? ctx.Rip : 0;
  ResumeThread(h);
  return ip;
}

// The main guest thread's IP and its callers (StackWalk64 on the suspended thread), n frames.
static void sampleMainThreadChainN(uint64_t* out, int n) {
  for (int i = 0; i < n; i++) out[i] = 0;
  HANDLE h = static_cast<HANDLE>(g_mainThreadHandle);
  if (!h || SuspendThread(h) == (DWORD)-1) return;
  CONTEXT ctx{};
  ctx.ContextFlags = CONTEXT_FULL;
  if (GetThreadContext(h, &ctx)) {
    STACKFRAME64 f{};
    f.AddrPC.Offset = ctx.Rip;
    f.AddrPC.Mode = AddrModeFlat;
    f.AddrStack.Offset = ctx.Rsp;
    f.AddrStack.Mode = AddrModeFlat;
    f.AddrFrame.Offset = ctx.Rbp;
    f.AddrFrame.Mode = AddrModeFlat;
    HANDLE proc = GetCurrentProcess();
    static bool symInit = SymInitialize(proc, nullptr, TRUE);
    (void)symInit;
    for (int i = 0; i < n; i++) {
      if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, h, &f, &ctx, nullptr, SymFunctionTableAccess64,
                       SymGetModuleBase64, nullptr))
        break;
      out[i] = f.AddrPC.Offset;
    }
  }
  ResumeThread(h);
}

static void sampleMainThreadChain(uint64_t out[3]) { sampleMainThreadChainN(out, 3); }

static void logNativeSymbol(uint64_t ip, double pct) {
  HANDLE proc = GetCurrentProcess();
  static bool symInit = SymInitialize(proc, nullptr, TRUE);
  (void)symInit;
  alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
  auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
  sym->SizeOfStruct = sizeof(SYMBOL_INFO);
  sym->MaxNameLen = 255;
  DWORD64 disp = 0;
  bool ok = SymFromAddr(proc, ip, &disp, sym);
  logf(LogLevel::Info, "profile native %5.1f%% %s", pct, ok ? sym->Name : "?");
}
#else
static void dumpNativeStack() {}
double mainGuestThreadCpuMs() { return 0; }
static uint64_t sampleMainThreadIp() { return 0; }
static void sampleMainThreadChain(uint64_t out[3]) { out[0] = out[1] = out[2] = 0; }
static void sampleMainThreadChainN(uint64_t* out, int n) { for (int i = 0; i < n; i++) out[i] = 0; }
static void logNativeSymbol(uint64_t, double) {}
#endif

#ifdef _WIN32

static LONG WINAPI crashFilter(EXCEPTION_POINTERS* ep) {
  static volatile LONG once = 0;
  if (InterlockedExchange(&once, 1)) return EXCEPTION_CONTINUE_SEARCH;
  const EXCEPTION_RECORD* er = ep->ExceptionRecord;
  HMODULE mod = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     static_cast<LPCSTR>(er->ExceptionAddress), &mod);
  char modName[MAX_PATH] = "?";
  if (mod) GetModuleFileNameA(mod, modName, sizeof(modName));
  logf(LogLevel::Fatal, "host exception %08lX at %p (%s+%llX)%s%llX", er->ExceptionCode, er->ExceptionAddress, modName,
       (unsigned long long)((const char*)er->ExceptionAddress - (const char*)mod),
       er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ? " accessing " : " info ",
       er->NumberParameters > 1 ? (unsigned long long)er->ExceptionInformation[1] : 0ull);
  dumpCallTrace();
  dumpAllTraces();
  sched::dumpGuestStacks();
  return EXCEPTION_CONTINUE_SEARCH;
}
#endif

// abort() and std::terminate() (an uncaught C++ exception) end the process with a fast-fail that the
// unhandled-exception filter never sees: log them with the guest traces first.
static void onTerminate() {
  const char* what = "no active exception";
  std::string buf;
  if (std::exception_ptr e = std::current_exception()) {
    try {
      std::rethrow_exception(e);
    } catch (const std::exception& x) {
      buf = std::string("std::exception: ") + x.what();
      what = buf.c_str();
    } catch (...) {
      what = "non-std exception";
    }
  }
  logf(LogLevel::Fatal, "std::terminate (%s)", what);
  dumpNativeStack();
  dumpCallTrace();
  dumpAllTraces();
  std::_Exit(3);
}

static void onAbort(int) {
  logf(LogLevel::Fatal, "abort()");
  dumpNativeStack();
  dumpCallTrace();
  dumpAllTraces();
  std::_Exit(3);
}

void installCrashHandler() {
  std::set_terminate(onTerminate);
  std::signal(SIGABRT, onAbort);
#ifdef _WIN32
  SetUnhandledExceptionFilter(crashFilter);
  // Leave room to report a stack overflow on the faulting thread.
  ULONG guarantee = 64 * 1024;
  SetThreadStackGuarantee(&guarantee);
#endif
}

// MGTT_PROFILE=<delay s>[,<duration s>]: sample the main guest thread's ring (last entered function and
// last loop back-edge) every ~1 ms and log the hottest addresses (where guest time goes).
static void startProfiler() {
  const char* s = getenv("MGTT_PROFILE");
  if (!s) return;
  int delay = atoi(s);
  const char* comma = strchr(s, ',');
  int duration = comma ? atoi(comma + 1) : 10;
  std::thread([delay, duration] {
    std::this_thread::sleep_for(std::chrono::seconds(delay));
    guest::TraceRing* main = nullptr;
    {
      std::lock_guard lk(g_ringMutex);
      for (auto& [name, ring] : g_rings)
        if (!strcmp(name, "main")) main = ring;
    }
    if (!main) return;
    std::unordered_map<uint32_t, uint32_t> fn, loop;
    std::unordered_map<uint64_t, uint32_t> native;
    static const bool chains = getenv("MGTT_PROFILE_CHAIN") != nullptr;  // + callers (slower sampling)
    std::vector<std::array<uint64_t, 3>> chainSamples;
    uint32_t samples = 0;
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(duration);
    while (std::chrono::steady_clock::now() < end) {
      uint32_t pos = main->pos;
      fn[main->addr[(pos - 1) & 63]]++;
      loop[main->loop]++;
      if (chains) {
        uint64_t c3[3];
        sampleMainThreadChain(c3);
        chainSamples.push_back({c3[0], c3[1], c3[2]});
      } else if (uint64_t ip = sampleMainThreadIp()) {
        native[ip]++;
      }
      samples++;
      std::this_thread::sleep_for(std::chrono::microseconds(900));
    }
    auto top = [&](std::unordered_map<uint32_t, uint32_t>& m, const char* what) {
      std::vector<std::pair<uint32_t, uint32_t>> v(m.begin(), m.end());
      std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
      for (size_t i = 0; i < v.size() && i < 25; i++)
        logf(LogLevel::Info, "profile %s %08X %5.1f%%", what, v[i].first, 100.0 * v[i].second / samples);
    };
    logf(LogLevel::Info, "profile: %u samples", samples);
    top(fn, "fn");
    top(loop, "loop");
#ifdef _WIN32
    // Native: aggregate by symbol (function) name.
    std::unordered_map<std::string, uint32_t> byName;
    {
      HANDLE proc = GetCurrentProcess();
      static bool symInit = SymInitialize(proc, nullptr, TRUE);
      (void)symInit;
      alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
      auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
      for (auto& [ip, n] : native) {
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 disp = 0;
        byName[SymFromAddr(proc, ip, &disp, sym) ? std::string(sym->Name) : std::string("?")] += n;
      }
      // MGTT_PROFILE_LINES=<substring>: also source lines of the functions whose name contains it.
      if (const char* want = getenv("MGTT_PROFILE_LINES")) {
        SymSetOptions(SymGetOptions() | SYMOPT_LOAD_LINES);
        std::unordered_map<std::string, uint32_t> lines;
        for (auto& [ip, n] : native) {
          sym->SizeOfStruct = sizeof(SYMBOL_INFO);
          sym->MaxNameLen = 255;
          DWORD64 disp = 0;
          if (!SymFromAddr(proc, ip, &disp, sym) || !strstr(sym->Name, want)) continue;
          IMAGEHLP_LINE64 ln{};
          ln.SizeOfStruct = sizeof(ln);
          DWORD d2 = 0;
          char key[300];
          if (SymGetLineFromAddr64(proc, ip, &d2, &ln)) {
            const char* f = strrchr(ln.FileName, '\\');
            snprintf(key, sizeof key, "%s:%lu", f ? f + 1 : ln.FileName, ln.LineNumber);
          } else {
            snprintf(key, sizeof key, "%s+?", sym->Name);
          }
          lines[key] += n;
        }
        std::vector<std::pair<std::string, uint32_t>> lv(lines.begin(), lines.end());
        std::sort(lv.begin(), lv.end(), [](auto& a, auto& b) { return a.second > b.second; });
        for (size_t i = 0; i < lv.size() && i < 40; i++)
          logf(LogLevel::Info, "profile line %5.2f%% %s", 100.0 * lv[i].second / samples, lv[i].first.c_str());
      }
    }
    if (chains) {
      HANDLE proc = GetCurrentProcess();
      alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
      auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
      auto name = [&](uint64_t ip) {
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 disp = 0;
        return ip && SymFromAddr(proc, ip, &disp, sym) ? std::string(sym->Name) : std::string("?");
      };
      for (auto& c : chainSamples) byName[name(c[0]) + " <- " + name(c[1]) + " <- " + name(c[2])]++;
    }
    std::vector<std::pair<std::string, uint32_t>> nv(byName.begin(), byName.end());
    std::sort(nv.begin(), nv.end(), [](auto& a, auto& b) { return a.second > b.second; });
    for (size_t i = 0; i < nv.size() && i < 40; i++)
      logf(LogLevel::Info, "profile native %5.1f%% %s", 100.0 * nv[i].second / samples, nv[i].first.c_str());
#endif
  }).detach();
}

// MGTT_SPIKES=<ms> (default 25): samples the main guest thread all the time (last entered guest function and
// the native IP, every ~0.5 ms) and, for each guest frame that took longer than <ms> from the previous
// handoff (noteGuestFrame), logs where that frame's time went. All in one thread (DbgHelp is not
// thread-safe): the guest thread only stores a timestamp.
static std::atomic<uint64_t> g_frameNs{0};
static std::atomic<uint32_t> g_frameSeq{0};
void noteGuestFrame() {
  g_frameNs.store((uint64_t)std::chrono::steady_clock::now().time_since_epoch().count(), std::memory_order_relaxed);
  g_frameSeq.fetch_add(1, std::memory_order_release);
}

static void startSpikeProfiler() {
  const char* s = getenv("MGTT_SPIKES");
  if (!s) return;
  const double limitMs = atof(s) > 0 ? atof(s) : 25.0;
  std::thread([limitMs] {
    guest::TraceRing* main = nullptr;
    while (!main) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      std::lock_guard lk(g_ringMutex);
      for (auto& [name, ring] : g_rings)
        if (!strcmp(name, "main")) main = ring;
    }
    struct Sample {
      uint64_t ns;
      uint32_t fn;
      uint64_t ip;
      uint32_t other;  // the other guest threads' last functions (one per sample, round robin)
      std::array<uint64_t, 24> chain;  // MGTT_SPIKES_DEEP=1: native stack (inclusive time per function)
    };
    static const bool deep = getenv("MGTT_SPIKES_DEEP") != nullptr;
    std::vector<guest::TraceRing*> others;
    uint64_t othersAt = 0;
    uint32_t rr = 0;
    std::deque<Sample> samples;
    uint32_t seq = g_frameSeq.load();
    uint64_t prevFrame = g_frameNs.load();
    int reports = 0;
    while (reports < 200) {
      const uint64_t now = (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count();
      if (now - othersAt > 1'000'000'000ull) {
        othersAt = now;
        others.clear();
        std::lock_guard lk(g_ringMutex);
        for (auto& [name, ring] : g_rings)
          if (ring != main) others.push_back(ring);
      }
      uint32_t other = 0;
      if (!others.empty()) {
        guest::TraceRing* r = others[rr++ % others.size()];
        other = r->addr[(r->pos - 1) & 63];
      }
      Sample smp{now, main->addr[(main->pos - 1) & 63], 0, other, {}};
      if (deep) {
        sampleMainThreadChainN(smp.chain.data(), (int)smp.chain.size());
        smp.ip = smp.chain[0];
      } else {
        smp.ip = sampleMainThreadIp();
      }
      samples.push_back(smp);
      while (!samples.empty() && now - samples.front().ns > 2'000'000'000ull) samples.pop_front();
      // A frame overdue by 80 ms: where every guest thread is (once per stall).
      static uint32_t dumpedFor = ~0u;
      if (prevFrame && dumpedFor != seq && now - prevFrame > 80'000'000ull && now - prevFrame < 1'000'000'000ull) {
        dumpedFor = seq;
        logf(LogLevel::Info, "spike: no frame for 80 ms, guest threads:");
        sched::dumpGuestStacks();
      }
      if (const uint32_t q = g_frameSeq.load(std::memory_order_acquire); q != seq) {
        seq = q;
        const uint64_t at = g_frameNs.load(std::memory_order_relaxed);
        const double ms = prevFrame ? (at - prevFrame) / 1e6 : 0;
        if (ms > limitMs) {
          std::unordered_map<uint32_t, uint32_t> fn, oth;
          std::unordered_map<std::string, uint32_t> native, incl;
          uint32_t n = 0;
#ifdef _WIN32
          HANDLE proc = GetCurrentProcess();
          static bool symInit = SymInitialize(proc, nullptr, TRUE);
          (void)symInit;
          alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
          auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
#endif
          for (const Sample& x : samples) {
            if (x.ns < prevFrame || x.ns > at) continue;
            n++;
            fn[x.fn]++;
            if (x.other) oth[x.other]++;
#ifdef _WIN32
            sym->SizeOfStruct = sizeof(SYMBOL_INFO);
            sym->MaxNameLen = 255;
            DWORD64 disp = 0;
            native[x.ip && SymFromAddr(proc, x.ip, &disp, sym) ? std::string(sym->Name) : std::string("?")]++;
            if (deep) {
              std::vector<std::string> seen;
              for (uint64_t ip : x.chain) {
                if (!ip) break;
                sym->SizeOfStruct = sizeof(SYMBOL_INFO);
                sym->MaxNameLen = 255;
                std::string nm = SymFromAddr(proc, ip, &disp, sym) ? std::string(sym->Name) : std::string("?");
                if (std::find(seen.begin(), seen.end(), nm) == seen.end()) seen.push_back(nm), incl[nm]++;
              }
            }
#endif
          }
          auto top = [&](auto& m) {
            std::vector<std::pair<typename std::decay_t<decltype(m)>::key_type, uint32_t>> v(m.begin(), m.end());
            std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
            if (v.size() > 8) v.resize(8);
            return v;
          };
          std::string line;
          char part[96];
          for (auto& [a, c] : top(fn)) {
            snprintf(part, sizeof part, " %08X %.0f%%", a, 100.0 * c / (n ? n : 1u));
            line += part;
          }
          logf(LogLevel::Info, "spike %.1f ms (%u samples): guest%s", ms, n, line.c_str());
          line.clear();
          for (auto& [name, c] : top(native)) {
            snprintf(part, sizeof part, " %.60s %.0f%%;", name.c_str(), 100.0 * c / (n ? n : 1u));
            line += part;
          }
          logf(LogLevel::Info, "spike native:%s", line.c_str());
          line.clear();
          for (auto& [a, c] : top(oth)) {
            snprintf(part, sizeof part, " %08X %.0f%%", a, 100.0 * c / (n ? n : 1u));
            line += part;
          }
          if (!line.empty()) logf(LogLevel::Info, "spike other threads:%s", line.c_str());
          if (deep) {
            std::vector<std::pair<std::string, uint32_t>> v(incl.begin(), incl.end());
            std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
            line.clear();
            for (size_t k = 0; k < v.size() && k < 24; k++) {
              snprintf(part, sizeof part, " %.40s %.0f%%;", v[k].first.c_str(), 100.0 * v[k].second / (n ? n : 1u));
              line += part;
            }
            logf(LogLevel::Info, "spike inclusive:%s", line.c_str());
          }
          reports++;
        }
        prevFrame = at;
      }
      std::this_thread::sleep_for(std::chrono::microseconds(400));
    }
  }).detach();
}

void startWatchdog() {
  startProfiler();
  startSpikeProfiler();
  const char* s = getenv("MGTT_WATCHDOG");
  if (!s) return;
  int secs = atoi(s);
  if (secs <= 0) secs = 3;
  std::thread([secs] {
    for (;;) {
      std::this_thread::sleep_for(std::chrono::seconds(secs));
      dumpAllTraces();
      sched::dumpGuestStacks();
      if (const char* peek = getenv("MGTT_PEEK")) {
        // MGTT_PEEK=addr[,addr...]: 32-bit guest words to print with each dump.
        char line[1024];
        int n = snprintf(line, sizeof(line), "peek:");
        for (const char* p = peek; *p && n < (int)sizeof(line) - 24;) {
          uint32_t a = (uint32_t)strtoul(p, const_cast<char**>(&p), 16);
          n += snprintf(line + n, sizeof(line) - n, " %08X=%08X", a, guest::rd32(a));
          while (*p == ',' || *p == ' ') p++;
        }
        logf(LogLevel::Error, "%s", line);
      }
      auto st = gxfifo::stats();
      logf(LogLevel::Error, "gx: %llu bytes, %llu cmds, %llu draws, %llu BP, %llu XF, %llu CP, %llu DLs, %llu display copies",
           (unsigned long long)st.bytes, (unsigned long long)st.commands, (unsigned long long)st.draws,
           (unsigned long long)st.bpWrites, (unsigned long long)st.xfWrites, (unsigned long long)st.cpWrites,
           (unsigned long long)st.displayLists, (unsigned long long)st.displayCopies);
    }
  }).detach();
}
