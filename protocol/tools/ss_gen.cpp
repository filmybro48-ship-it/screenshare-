// ss_gen: synthetic stream generator ("fake phone"). Streams a pre-encoded Annex-B H.264/HEVC file
// over the real protocol at a real-time pace. It is a TEST SENDER, not an iPhone.
// Make a source with tools/make_test_streams.sh (ffmpeg testsrc2 with a burned-in frame counter).
#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <thread>

#include "net.h"
#include "ss/protocol.h"

using Clock = std::chrono::steady_clock;
static uint64_t now_ns() { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count()); }

struct AU { size_t off, len; bool key; };

static int nalType(bool hevc, uint8_t b) { return hevc ? (b >> 1) & 0x3F : b & 0x1F; }

// Split Annex-B into access units, delimited by AUD NALs (the encoder must be run with AUD enabled).
static bool splitAUs(const std::vector<uint8_t>& d, bool hevc, std::vector<AU>& aus, std::vector<uint8_t>& paramSets) {
  const int aud = hevc ? 35 : 9;
  std::vector<std::pair<size_t, int>> nals;  // start-code offset, nal type
  for (size_t i = 0; i + 3 < d.size(); i++) {
    if (d[i] == 0 && d[i + 1] == 0 && (d[i + 2] == 1 || (d[i + 2] == 0 && i + 4 < d.size() && d[i + 3] == 1))) {
      size_t sc = i, hdr = i + (d[i + 2] == 1 ? 3 : 4);
      if (hdr >= d.size()) break;
      // a 4-byte start code's leading zero belongs to this NAL; avoid double counting
      nals.push_back({sc, nalType(hevc, d[hdr])});
      i = hdr;
    }
  }
  if (nals.empty() || nals[0].second != aud) return false;
  bool gotPS = false;
  for (size_t n = 0; n < nals.size(); n++) {
    size_t end = n + 1 < nals.size() ? nals[n + 1].first : d.size();
    int t = nals[n].second;
    if (t == aud) aus.push_back({nals[n].first, 0, false});
    AU& a = aus.back();
    a.len = end - a.off;
    bool idr = hevc ? (t >= 16 && t <= 21) : t == 5;
    if (idr) a.key = true;
    bool ps = hevc ? (t == 32 || t == 33 || t == 34) : (t == 7 || t == 8);
    if (ps && !gotPS && aus.size() == 1) paramSets.insert(paramSets.end(), d.begin() + nals[n].first, d.begin() + end);
    if (!ps && aus.size() == 1 && t != aud) gotPS = true;
  }
  return !aus.empty();
}

struct Sender {
  sock_t s = kBad;
  std::mutex m;
  uint32_t seq[256] = {};
  bool send(ss::Type t, const std::vector<uint8_t>& p) {
    std::lock_guard<std::mutex> g(m);
    auto b = ss::encodeFrame(t, seq[uint8_t(t)]++, 0, p.data(), p.size());
    return net_send_all(s, b.data(), b.size());
  }
};

int main(int argc, char** argv) {
  std::string file, codec = "h264", connect, name = "ss_gen test sender";
  int listenPort = 0, w = 1280, h = 720, fps = 60, loops = 1, rot = 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto nx = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--file") file = nx();
    else if (a == "--codec") codec = nx();
    else if (a == "--width") w = std::stoi(nx());
    else if (a == "--height") h = std::stoi(nx());
    else if (a == "--fps") fps = std::stoi(nx());
    else if (a == "--loops") loops = std::stoi(nx());
    else if (a == "--rotation") rot = std::stoi(nx());
    else if (a == "--listen") listenPort = std::stoi(nx());
    else if (a == "--connect") connect = nx();
    else { std::cerr << "unknown arg " << a << "\n"; return 2; }
  }
  if (file.empty() || (!listenPort && connect.empty()) || (codec != "h264" && codec != "hevc") || fps < 1 || fps > 255) {
    std::cerr << "usage: ss_gen --file X.h264|X.hevc --codec h264|hevc --width W --height H --fps N "
                 "(--listen PORT | --connect HOST:PORT) [--loops N] [--rotation 0-3]\n";
    return 2;
  }
  const bool hevc = codec == "hevc";
  std::ifstream f(file, std::ios::binary);
  std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), {});
  std::vector<AU> aus; std::vector<uint8_t> ps;
  if (!splitAUs(data, hevc, aus, ps)) { std::cerr << "cannot split access units: file must be Annex B with AUD NALs\n"; return 1; }
  std::cerr << "source: " << aus.size() << " access units, " << data.size() << " bytes, param sets " << ps.size() << " bytes\n";

  net_init();
  Sender snd;
  if (listenPort) snd.s = net_listen_accept(uint16_t(listenPort));
  else {
    auto c = connect.find(':');
    snd.s = net_connect(connect.substr(0, c), uint16_t(std::stoi(connect.substr(c + 1))));
  }
  if (snd.s == kBad) { std::cerr << "connection failed\n"; return 1; }

  std::atomic<bool> gotAck{false}, stop{false};
  std::atomic<int> keyReqs{0}, pongs{0};
  std::thread rd([&] {
    ss::StreamParser p; uint8_t buf[4096];
    while (!stop) {
      int n = net_recv(snd.s, buf, sizeof buf, 100);
      if (n == -2) continue;
      if (n <= 0) break;
      p.feed(buf, size_t(n));
      ss::Frame fr;
      for (;;) {
        auto st = p.next(fr);
        if (st == ss::StreamParser::Status::NeedMore) break;
        if (st == ss::StreamParser::Status::Error) { std::cerr << "peer protocol error: " << p.error() << "\n"; stop = true; return; }
        uint64_t t2 = now_ns();
        if (fr.type == ss::Type::HelloAck) { if (ss::decodeHelloAck(fr.payload)) gotAck = true; }
        else if (fr.type == ss::Type::Ping) {
          if (auto pg = ss::decodePing(fr.payload)) { snd.send(ss::Type::Pong, ss::encode(ss::Pong{pg->t1, t2, now_ns()})); pongs++; }
        } else if (fr.type == ss::Type::RequestKeyframe) keyReqs++;  // file source cannot honour this
        else if (fr.type == ss::Type::Bye) { stop = true; return; }
      }
    }
  });

  ss::Hello hello; hello.role = 0; hello.codecMask = hevc ? 2 : 1; hello.maxW = uint16_t(w); hello.maxH = uint16_t(h);
  hello.maxFps = uint8_t(fps); hello.name = name;
  snd.send(ss::Type::Hello, ss::encode(hello));
  for (int i = 0; i < 100 && !gotAck && !stop; i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  if (!gotAck) { std::cerr << "no HELLO_ACK\n"; stop = true; rd.join(); return 1; }

  ss::VideoConfig cfg; cfg.codec = hevc ? ss::Codec::HEVC : ss::Codec::H264;
  cfg.width = uint16_t(w); cfg.height = uint16_t(h); cfg.fps = uint8_t(fps); cfg.rotation = uint8_t(rot); cfg.paramSets = ps;
  snd.send(ss::Type::VideoConfig, ss::encode(cfg));

  const auto start = Clock::now();
  const uint64_t base = now_ns();
  uint64_t sent = 0;
  for (int l = 0; l < loops && !stop; l++)
    for (size_t i = 0; i < aus.size() && !stop; i++, sent++) {
      std::this_thread::sleep_until(start + std::chrono::nanoseconds(sent * 1000000000ull / uint64_t(fps)));
      ss::VideoFrame vf;
      vf.capturePtsNs = now_ns() - base;  // sender monotonic, stream-relative
      vf.keyframe = aus[i].key;
      vf.data.assign(data.begin() + aus[i].off, data.begin() + aus[i].off + aus[i].len);
      vf.sendTimeNs = now_ns();
      if (!snd.send(ss::Type::VideoFrame, ss::encode(vf))) { stop = true; break; }
    }
  snd.send(ss::Type::Bye, ss::encode(ss::Bye{0, "done"}));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  stop = true;
  net_close(snd.s);
  rd.join();
  double secs = std::chrono::duration<double>(Clock::now() - start).count();
  std::cerr << "sent " << sent << " frames in " << secs << " s (" << sent / secs << " fps); pings answered " << pongs
            << "; keyframe requests ignored " << keyReqs << "\n";
  return 0;
}
