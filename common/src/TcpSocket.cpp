#include "TcpSocket.h"
#include "protocol_defs.h"
#include <cstring>

static bool g_wsa_initialized = false;
static CRITICAL_SECTION g_wsa_cs;
static bool g_wsa_cs_ready = false;

namespace {
struct WsaCsInit {
    WsaCsInit() {
        ::InitializeCriticalSection(&g_wsa_cs);
        g_wsa_cs_ready = true;
    }
    ~WsaCsInit() {
        if (g_wsa_initialized) {
            ::WSACleanup();
            g_wsa_initialized = false;
        }
        if (g_wsa_cs_ready) {
            ::DeleteCriticalSection(&g_wsa_cs);
            g_wsa_cs_ready = false;
        }
    }
};
static WsaCsInit g_wsa_guard;
} // namespace

void ensureWinsockInit() {
    if (!g_wsa_cs_ready) {
        ::InitializeCriticalSection(&g_wsa_cs);
        g_wsa_cs_ready = true;
    }
    ::EnterCriticalSection(&g_wsa_cs);
    if (!g_wsa_initialized) {
        WSADATA wsa;
        if (::WSAStartup(MAKEWORD(2, 2), &wsa) == 0) {
            g_wsa_initialized = true;
        }
    }
    ::LeaveCriticalSection(&g_wsa_cs);
}

TcpSocket::TcpSocket() : sock(INVALID_SOCKET) {
    ensureWinsockInit();
}

TcpSocket::TcpSocket(SOCKET s, const std::string& ip) : sock(s), peer_ip(ip) {
    ensureWinsockInit();
}

TcpSocket::~TcpSocket() {
    closeSocket();
}

bool TcpSocket::connectServer(const std::string& host, int port) {
    closeSocket();
    ensureWinsockInit();

    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return false;
    }

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port));

    unsigned long ip_val = ::inet_addr(host.c_str());
    if (ip_val != INADDR_NONE) {
        addr.sin_addr.s_addr = ip_val;
    } else {
        hostent* he = ::gethostbyname(host.c_str());
        if (!he || !he->h_addr_list || !he->h_addr_list[0]) {
            ::closesocket(s);
            return false;
        }
        std::memcpy(&addr.sin_addr, he->h_addr_list[0], sizeof(in_addr));
    }

    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        ::closesocket(s);
        return false;
    }

    sock = s;
    peer_ip = ::inet_ntoa(addr.sin_addr);
    recv_buffer.clear();
    return true;
}

int TcpSocket::sendData(const std::string& data) {
    if (sock == INVALID_SOCKET) return -1;
    size_t total = 0;
    const size_t len = data.size();
    while (total < len) {
        size_t remain = len - total;
        int chunk = (remain > 65536) ? 65536 : static_cast<int>(remain);
        int sent = ::send(sock, data.data() + total, chunk, 0);
        if (sent == SOCKET_ERROR || sent == 0) {
            return -1;
        }
        total += static_cast<size_t>(sent);
    }
    return static_cast<int>(total);
}

bool TcpSocket::recvLine(std::string& out_line) {
    out_line.clear();
    if (sock == INVALID_SOCKET) return false;

    char buf[pop3::BUFFER_SIZE];
    while (true) {
        size_t pos = recv_buffer.find('\n');
        if (pos != std::string::npos) {
            out_line = recv_buffer.substr(0, pos);
            recv_buffer.erase(0, pos + 1);
            if (!out_line.empty() && out_line[out_line.size() - 1] == '\r') {
                out_line.erase(out_line.size() - 1);
            }
            return true;
        }
        int n = ::recv(sock, buf, sizeof(buf), 0);
        if (n <= 0) {
            // Mat ket noi khi dong chua co '\n': dong chua nhan du nen bo di,
            // tranh hieu nham mot dau "." do dang la dong ket thuc thu
            recv_buffer.clear();
            return false;
        }
        recv_buffer.append(buf, n);
    }
}

std::string TcpSocket::recvLine() {
    std::string line;
    if (!recvLine(line)) return "";
    return line;
}

void TcpSocket::closeSocket() {
    if (sock != INVALID_SOCKET) {
        ::shutdown(sock, SD_BOTH);
        ::closesocket(sock);
        sock = INVALID_SOCKET;
    }
    recv_buffer.clear();
}

bool TcpSocket::isValid() const {
    return sock != INVALID_SOCKET;
}

std::string TcpSocket::getPeerIp() const {
    return peer_ip;
}
