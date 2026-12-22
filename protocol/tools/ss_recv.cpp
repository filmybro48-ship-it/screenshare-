// ss_recv: protocol-level receiver test tool. Validates the stream, measures arrival timing and clock offset,
// and writes the received access units to a file so they can be compared / decoded. It does NOT decode or render.
// (Decode + render lives in the Windows MediaCore, built in CI / on your PC.)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numeric>

#include "net.h"
#include "ss/protocol.h"

using Clock = std::chrono::steady_clock;
static uint64_t now_ns() { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count()); }

int main(int argc, char** argv) {
  std::string out, connect, codecs = "h264,hevc";
  int listenPort = 0, pingMs = 100;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto nx = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--out") out = nx();
    else if (a == "--listen") listenPort = std::stoi(nx());
    else if (a == "--connect") connect = nx();
    else if (a == "--codecs") codecs = nx();
    else if (a == "--ping-ms") pingMs = std::stoi(nx());
    else { std::cerr << "unknown arg " << a << "\n"; return 2; }
  }
  if (!listenPort && connect.empty()) { std::cerr << "usage: ss_recv (--listen PORT | --connect HOST:PORT) [--out FILE] [--codecs h264,hevc]\n"; return 2; }
  uint8_t mask = (codecs.find("h264") != std::string::npos ? 1 : 0) | (codecs.find("hevc") != std::string::npos ? 2 : 0);

  net_init();
  sock_t s;
  if (listenPort) s = net_listen_accept(uint16_t(listenPort));
  else { auto c = connect.find(':'); s = net_connect(connect.substr(0, c), uint16_t(std::stoi(connect.substr(c + 1)))); }
  if (s == kBad) { std::cerr << "connection failed\n"; return 1; }

  std::ofstream of; if (!out.empty()) of.open(out, std::ios::binary);
  ss::StreamParser parser;
  uint32_t pseq = 0, outSeq = 0;
  std::vector<uint64_t> recvT, sendT, keyframes;
  uint64_t bytes = 0, keys = 0;
  int64_t bestRtt = INT64_MAX, offset = 0;  // offset = sender_clock - receiver_clock
  uint64_t nextPing = now_ns();
  bool haveCfg = false, bye = false, protoErr = false;
  ss::VideoConfig cfg;
  uint8_t buf[65536];
  uint64_t lastRx = now_ns();

  auto sendMsg = [&](ss::Type t, const std::vector<uint8_t>& p) {
    uint32_t& q = (t == ss::Type::Ping) ? pseq : outSeq;  // separate counters per type is required by the parser; keep simple
    (void)q;
    static uint32_t seqs[256] = {};
    auto b = ss::encodeFrame(t, seqs[uint8_t(t)]++, 0, p.data(), p.size());
    return net_send_all(s, b.data(), b.size());
  };

  while (!bye && !protoErr) {
    int n = net_recv(s, buf, sizeof buf, 20);
    uint64_t t = now_ns();
    if (n == 0 || n == -1) break;
    if (n > 0) { parser.feed(buf, size_t(n)); lastRx = t; }
    else if (t - lastRx > 5000000000ull) { std::cerr << "timeout: no data for 5 s\n"; break; }
    ss::Frame fr;
    for (;;) {
      auto st = parser.next(fr);
      if (st == ss::StreamParser::Status::NeedMore) break;
      if (st == ss::StreamParser::Status::Error) { std::cerr << "protocol error: " << parser.error() << "\n"; protoErr = true; break; }
      uint64_t rt = now_ns();
      switch (fr.type) {
        case ss::Type::Hello: {
          auto h = ss::decodeHello(fr.payload);
          if (!h) { protoErr = true; std::cerr << "bad HELLO\n"; break; }
          uint8_t common = h->codecMask & mask;
          if (!common || h->protoMin > 1 || h->protoMax < 1) { sendMsg(ss::Type::Bye, ss::encode(ss::Bye{1, "no common codec/version"})); protoErr = true; break; }
          ss::HelloAck a; a.version = 1; a.codec = (common & 1) ? ss::Codec::H264 : ss::Codec::HEVC;
          a.width = h->maxW; a.height = h->maxH; a.fps = h->maxFps; a.bitrateKbps = 0;
          sendMsg(ss::Type::HelloAck, ss::encode(a));
          std::cerr << "HELLO from '" << h->name << "' codec=" << (a.codec == ss::Codec::H264 ? "h264" : "hevc") << "\n";
          break;
        }
        case ss::Type::VideoConfig: {
          auto c = ss::decodeVideoConfig(fr.payload);
          if (!c) { protoErr = true; std::cerr << "bad VIDEO_CONFIG\n"; break; }
          cfg = *c; haveCfg = true; break;
        }
        case ss::Type::VideoFrame: {
          auto v = ss::decodeVideoFrame(fr.payload);
          if (!v || !haveCfg) { protoErr = true; std::cerr << "bad or early VIDEO_FRAME\n"; break; }
          recvT.push_back(rt); sendT.push_back(v->sendTimeNs); bytes += v->data.size(); keys += v->keyframe;
          if (of) of.write(reinterpret_cast<const char*>(v->data.data()), std::streamsize(v->data.size()));
          break;
        }
        case ss::Type::Pong: {
          auto p = ss::decodePong(fr.payload);
          if (!p) break;
          int64_t rtt = int64_t(rt - p->t1) - int64_t(p->t3 - p->t2);
          if (rtt >= 0 && rtt < bestRtt) { bestRtt = rtt; offset = ((int64_t(p->t2) - int64_t(p->t1)) + (int64_t(p->t3) - int64_t(rt))) / 2; }
          break;
        }
        case ss::Type::Bye: bye = true; break;
        default: break;
      }
    }
    if (haveCfg && t >= nextPing) { sendMsg(ss::Type::Ping, ss::encode(ss::Ping{now_ns()})); nextPing = t + uint64_t(pingMs) * 1000000ull; }
  }
  net_close(s);
  of.close();

  size_t N = recvT.size();
  std::cout << "result_ok=" << ((!protoErr && bye && N > 0) ? 1 : 0) << "\n";
  std::cout << "frames=" << N << "\nkeyframes=" << keys << "\nbytes=" << bytes << "\n";
  if (haveCfg) std::cout << "config=" << int(cfg.codec) << ":" << cfg.width << "x" << cfg.height << "@" << int(cfg.fps) << "\n";
  if (N > 1) {
    double span = double(recvT.back() - recvT.front()) / 1e9;
    std::vector<double> ia; for (size_t i = 1; i < N; i++) ia.push_back(double(recvT[i] - recvT[i - 1]) / 1e6);
    double mean = std::accumulate(ia.begin(), ia.end(), 0.0) / double(ia.size()), var = 0;
    for (double x : ia) var += (x - mean) * (x - mean);
    var /= double(ia.size());
    std::sort(ia.begin(), ia.end());
    std::cout << "avg_fps=" << double(N - 1) / span << "\ninterarrival_ms_mean=" << mean << "\ninterarrival_ms_stddev=" << std::sqrt(var)
              << "\ninterarrival_ms_p99=" << ia[size_t(double(ia.size() - 1) * 0.99)] << "\ninterarrival_ms_max=" << ia.back() << "\n";
  }
  if (bestRtt != INT64_MAX && N) {
    std::vector<double> d;
    for (size_t i = 0; i < N; i++) d.push_back(double(int64_t(recvT[i]) + offset - int64_t(sendT[i])) / 1e6);
    std::sort(d.begin(), d.end());
    std::cout << "clock_offset_ms=" << double(offset) / 1e6 << "\nmin_rtt_ms=" << double(bestRtt) / 1e6
              << "\noneway_ms_p50=" << d[d.size() / 2] << "\noneway_ms_p95=" << d[size_t(double(d.size() - 1) * 0.95)] << "\n";
  } else std::cout << "clock_sync=none\n";
  return (!protoErr && bye && N > 0) ? 0 : 1;
}
