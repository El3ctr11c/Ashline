#include "sim/game.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
static WSADATA dataWS;
static int initWS = WSAStartup(MAKEWORD(2, 2), &dataWS);
static bool retry() { return WSAGetLastError() == WSAEWOULDBLOCK; }
static void setup(intptr_t s) {
  u_long n = 1;
  ioctlsocket(s, FIONBIO, &n);
}
#define MSG_NOSIGNAL 0
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <unistd.h>
using namespace std;
static bool retry() {
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}
static void setup(intptr_t s) { fcntl(s, F_SETFL, O_NONBLOCK); }
#define closesocket close
#endif
static intptr_t openSocket(string ip, int port, bool host) {
  intptr_t s = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  int yes = 1;
  if (host)
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (char *)&yes, sizeof yes);
  if (s < 0 || port < 1 || port > 65535 ||
      inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1 ||
      (host ? (::bind(s, (sockaddr *)&a, sizeof a) || listen(s, 8))
            : connect(s, (sockaddr *)&a, sizeof a)))
    throw runtime_error("Check numeric IPv4 address, port and server");
  setup(s);
  return s;
}
intptr_t listenLocal(int port) { return openSocket("0.0.0.0", port, true); }
intptr_t dial(string host, int port) { return openSocket(host, port, false); }
intptr_t acceptPeer(intptr_t fd) {
  intptr_t s = accept(fd, nullptr, nullptr);
  if (s >= 0) {
    setup(s);
    int yes = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&yes, sizeof yes);
  }
  return s;
}
void Link::closeLink() {
  if (fd >= 0)
    closesocket(fd);
  fd = -1;
}
bool Link::pump() {
  char buf[32768];
  int n = recv(fd, buf, sizeof buf, 0);
  if (n == 0 || (n < 0 && !retry()))
    return false;
  if (n > 0)
    input.append(buf, n);
  if (!output.empty()) {
    n = send(fd, output.data(), min<size_t>(32768, output.size()),
             MSG_NOSIGNAL);
    if (n < 0 && !retry())
      return false;
    if (n > 0)
      output.erase(0, n);
  }
  return input.size() < 65536 && output.size() < 8000000;
}
bool Link::line(string &out) {
  auto n = input.find('\n');
  if (n == string::npos)
    return false;
  out = input.substr(0, n);
  input.erase(0, n + 1);
  return true;
}
