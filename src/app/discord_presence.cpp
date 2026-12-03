#include "discord_presence.h"

#include "log.h"
#include "settings.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace discord {

namespace {

using clk = std::chrono::steady_clock;
using namespace std::chrono_literals;

// Wire format (Discord's local RPC): [u32 opcode LE][u32 length LE][length bytes of UTF-8 JSON].
enum Op : uint32_t { kHandshake = 0, kFrame = 1, kClose = 2, kPing = 3, kPong = 4 };
constexpr uint32_t kMaxFrame = 64 * 1024;  // the peer is untrusted: bounded reads

struct Activity {
  std::string details;
  long long start = 0;  // epoch seconds of the elapsed timer
  bool operator==(const Activity& o) const { return details == o.details && start == o.start; }
};

// Never destroyed: the process ends with std::_Exit while this thread may still run.
std::mutex& g_m = *new std::mutex;
Activity& g_want = *new Activity;
std::string& g_status = *new std::string("Off");
// The settings the thread acts on, copied by update() on the main thread (the menu edits the strings there).
bool g_enabled = false;
std::string& g_clientId = *new std::string;
std::atomic<bool> g_stop{false}, g_running{false};
long long g_sessionStart = 0, g_matchStart = 0;

void setStatus(const std::string& s) {
  std::lock_guard l(g_m);
  if (g_status != s) LOG_INFO("discord: %s", s.c_str());
  g_status = s;
}

struct Conn {
#ifdef _WIN32
  HANDLE h = INVALID_HANDLE_VALUE;
  bool open(const std::string& path) {
    h = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    return h != INVALID_HANDLE_VALUE;
  }
  bool isOpen() const { return h != INVALID_HANDLE_VALUE; }
  bool write(const void* d, size_t n) {
    DWORD w = 0;
    return WriteFile(h, d, (DWORD)n, &w, nullptr) && w == n;
  }
  // Bytes waiting; SIZE_MAX when the pipe is broken.
  size_t avail() {
    DWORD a = 0;
    return PeekNamedPipe(h, nullptr, 0, nullptr, &a, nullptr) ? a : SIZE_MAX;
  }
  bool read(void* d, size_t n) {
    for (size_t got = 0; got < n;) {
      DWORD r = 0;
      // A message-mode server may split a message across reads (ERROR_MORE_DATA): that is data.
      if (!ReadFile(h, (char*)d + got, (DWORD)(n - got), &r, nullptr) && GetLastError() != ERROR_MORE_DATA) return false;
      if (!r) return false;
      got += r;
    }
    return true;
  }
  void close() {
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    h = INVALID_HANDLE_VALUE;
  }
#else
  int fd = -1;
  bool open(const std::string& path) {
    sockaddr_un a{};
    if (path.size() >= sizeof(a.sun_path)) return false;
    fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    a.sun_family = AF_UNIX;
    memcpy(a.sun_path, path.c_str(), path.size() + 1);
    if (connect(fd, (sockaddr*)&a, sizeof(a)) != 0) {
      close();
      return false;
    }
    return true;
  }
  bool isOpen() const { return fd >= 0; }
  bool write(const void* d, size_t n) {
    for (size_t sent = 0; sent < n;) {
      ssize_t w = send(fd, (const char*)d + sent, n - sent, MSG_NOSIGNAL);
      if (w <= 0) return false;
      sent += (size_t)w;
    }
    return true;
  }
  size_t avail() {
    pollfd p{fd, POLLIN, 0};
    if (poll(&p, 1, 0) < 0) return SIZE_MAX;
    if (!(p.revents & (POLLIN | POLLHUP | POLLERR))) return 0;
    int n = 0;
    if (ioctl(fd, FIONREAD, &n) != 0 || n <= 0) return SIZE_MAX;  // readable with no data: closed
    return (size_t)n;
  }
  bool read(void* d, size_t n) {
    for (size_t got = 0; got < n;) {
      ssize_t r = recv(fd, (char*)d + got, n - got, 0);
      if (r <= 0) return false;
      got += (size_t)r;
    }
    return true;
  }
  void close() {
    if (fd >= 0) ::close(fd);
    fd = -1;
  }
#endif
};

bool sendFrame(Conn& c, uint32_t op, const std::string& json) {
  std::string buf(8 + json.size(), '\0');
  const uint32_t hdr[2] = {op, (uint32_t)json.size()};  // x86/ARM hosts: little-endian
  memcpy(buf.data(), hdr, 8);
  memcpy(buf.data() + 8, json.data(), json.size());
  return c.write(buf.data(), buf.size());  // one write per frame
}

bool readFrame(Conn& c, uint32_t& op, std::string& json) {
  uint32_t hdr[2];
  if (!c.read(hdr, 8) || hdr[1] > kMaxFrame) return false;
  op = hdr[0];
  json.resize(hdr[1]);
  return hdr[1] == 0 || c.read(json.data(), hdr[1]);
}

// Waits up to `timeout` for a whole frame without ever blocking in a read that has no data.
bool readFrameWithin(Conn& c, uint32_t& op, std::string& json, clk::duration timeout) {
  const auto until = clk::now() + timeout;
  while (clk::now() < until && !g_stop) {
    const size_t n = c.avail();
    if (n == SIZE_MAX) return false;
    if (n >= 8) return readFrame(c, op, json);
    std::this_thread::sleep_for(20ms);
  }
  return false;
}

bool validClientId(const std::string& s) {
  return s.size() >= 17 && s.size() <= 20 && std::all_of(s.begin(), s.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
}

long long processId() {
#ifdef _WIN32
  return (long long)GetCurrentProcessId();
#else
  return (long long)getpid();
#endif
}

std::vector<std::string> endpoints() {
  std::vector<std::string> out;
  if (const char* test = getenv("MGTT_DISCORD_IPC")) {  // tests: only this one
    out.push_back(test);
    return out;
  }
#ifdef _WIN32
  for (int i = 0; i < 10; i++) out.push_back("\\\\.\\pipe\\discord-ipc-" + std::to_string(i));
#else
  std::vector<std::string> bases;
  for (const char* v : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"})
    if (const char* b = getenv(v); b && *b) bases.push_back(b);
  bases.push_back("/tmp");
  for (const auto& b : bases)
    for (const char* sub : {"", "/app/com.discordapp.Discord", "/snap.discord"})
      for (int i = 0; i < 10; i++) out.push_back(b + sub + "/discord-ipc-" + std::to_string(i));
#endif
  return out;
}

std::string activityFrame(const Activity* a, unsigned nonce) {
  nlohmann::json act = nullptr;
  if (a) {
    act = nlohmann::json::object();
    act["details"] = a->details;
    if (a->start) act["timestamps"]["start"] = a->start;
  }
  nlohmann::json j = {{"cmd", "SET_ACTIVITY"},
                      {"nonce", std::to_string(nonce)},
                      {"args", {{"pid", processId()}, {"activity", act}}}};
  return j.dump();
}

// Handshake: true when the app answered READY. A CLOSE or an ERROR event fills `rejected`.
bool handshake(Conn& c, const std::string& id, std::string& rejected) {
  const nlohmann::json hs = {{"v", 1}, {"client_id", id}};
  if (!sendFrame(c, kHandshake, hs.dump())) return false;
  uint32_t op = 0;
  std::string js;
  if (!readFrameWithin(c, op, js, 3s)) return false;
  const nlohmann::json j = nlohmann::json::parse(js, nullptr, false);
  auto message = [&]() -> std::string {
    if (j.is_object()) {
      if (j.contains("message") && j["message"].is_string()) return j["message"].get<std::string>();
      if (j.contains("data") && j["data"].is_object() && j["data"].contains("message") && j["data"]["message"].is_string())
        return j["data"]["message"].get<std::string>();
    }
    return "unknown reason";
  };
  if (op == kClose) {
    rejected = message();
    return false;
  }
  if (op == kFrame && j.is_object() && j.value("evt", "") == "READY") return true;
  if (op == kFrame && j.is_object() && j.value("evt", "") == "ERROR") rejected = message();
  return false;
}

void run() {
  Conn c;
  bool up = false;
  Activity sent;
  bool sentValid = false;
  unsigned nonce = 0;
  auto lastSend = clk::now() - 60s, nextTry = clk::now();
  while (!g_stop) {
    bool enabled;
    std::string id;
    {
      std::lock_guard l(g_m);
      enabled = g_enabled;
      id = g_clientId;
    }
    const bool want = enabled && validClientId(id);
    if (!want) {
      if (up) {
        sendFrame(c, kFrame, activityFrame(nullptr, ++nonce));
        c.close();
        up = false;
        LOG_INFO("discord: presence off, disconnected");
      }
      setStatus(!enabled ? "Off" : id.empty() ? "Enter your application ID" : "The application ID must be 17-20 digits");
      nextTry = clk::now();
      std::this_thread::sleep_for(250ms);
      continue;
    }
    if (!up && clk::now() >= nextTry) {
      std::string rejected;
      for (const std::string& ep : endpoints()) {
        if (!c.open(ep)) continue;
        up = handshake(c, id, rejected);
        if (up) {
          LOG_INFO("discord: connected (%s)", ep.c_str());
          break;
        }
        c.close();
        if (!rejected.empty()) break;
      }
      sentValid = false;
      if (up) setStatus("Connected");
      else if (!rejected.empty()) {
        LOG_INFO("discord: rejected: %s", rejected.c_str());
        setStatus("Discord refused the application ID: " + rejected);
      } else setStatus("Looking for the Discord app");
      // Retry slowly: 15 s, or 60 s after a refusal.
      nextTry = clk::now() + (up ? 0s : !rejected.empty() ? 60s : 15s);
    }
    if (up) {
      // Answer pings, notice a close or a broken pipe; anything else is ignored.
      for (size_t n; up && (n = c.avail()) != 0;) {
        uint32_t op = 0;
        std::string js;
        // A partial header waits up to 1 s for the rest (never a blocking read without data).
        const bool ok = n != SIZE_MAX && (n >= 8 ? readFrame(c, op, js) : readFrameWithin(c, op, js, 1s));
        if (!ok || op == kClose) {
          c.close();
          up = false;
          nextTry = clk::now() + 5s;
          setStatus("Looking for the Discord app");
          LOG_INFO("discord: connection closed");
          break;
        }
        if (op == kPing) sendFrame(c, kPong, js);
      }
      Activity a;
      {
        std::lock_guard l(g_m);
        a = g_want;
      }
      // Discord accepts about 5 activity updates per 20 s: send only on change, at most every 4 s.
      if (up && (!sentValid || !(a == sent)) && clk::now() - lastSend >= 4s) {
        if (sendFrame(c, kFrame, activityFrame(&a, ++nonce))) {
          sent = a;
          sentValid = true;
          lastSend = clk::now();
        } else {
          c.close();
          up = false;
          nextTry = clk::now() + 5s;
          setStatus("Looking for the Discord app");
        }
      }
    }
    std::this_thread::sleep_for(250ms);
  }
  if (up) {
    sendFrame(c, kFrame, activityFrame(nullptr, ++nonce));
    c.close();
  }
  g_running = false;
}

}  // namespace

void start() {
  g_sessionStart = (long long)time(nullptr);
  {
    std::lock_guard l(g_m);
    g_want = {"In the menus", g_sessionStart};
  }
  g_running = true;
  std::thread(run).detach();
}

void update(bool inMatch) {
  static bool was = false;
  if (inMatch && !was) g_matchStart = (long long)time(nullptr);
  was = inMatch;
  Activity a = inMatch ? Activity{"On the course", g_matchStart} : Activity{"In the menus", g_sessionStart};
  const settings::Settings& st = settings::get();
  std::lock_guard l(g_m);
  g_want = a;
  g_enabled = st.discordPresence;
  if (g_clientId != st.discordClientId) g_clientId = st.discordClientId;
}

void shutdown() {
  g_stop = true;
  for (int i = 0; i < 40 && g_running; i++) std::this_thread::sleep_for(10ms);  // let it clear the presence
}

std::string status() {
  std::lock_guard l(g_m);
  return g_status;
}

}  // namespace discord
