#include "TcpServerSocket.h"
#include <cstring>

TcpServerSocket::TcpServerSocket() : listen_fd(INVALID_SOCKET), port(0) {
    ensureWinsockInit();
}

TcpServerSocket::~TcpServerSocket() {
    closeSocket();
}

bool TcpServerSocket::setListen(int listen_port) {
    closeSocket();
    ensureWinsockInit();

    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return false;
    }

    int opt = 1;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(static_cast<u_short>(listen_port));

    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        ::closesocket(s);
        return false;
    }

    if (::listen(s, SOMAXCONN) == SOCKET_ERROR) {
        ::closesocket(s);
        return false;
    }

    listen_fd = s;
    port = listen_port;
    return true;
}

TcpSocket* TcpServerSocket::acceptClient() {
    if (listen_fd == INVALID_SOCKET) return nullptr;

    sockaddr_in cli_addr;
    int cli_len = sizeof(cli_addr);
    std::memset(&cli_addr, 0, sizeof(cli_addr));

    SOCKET cli = ::accept(listen_fd, reinterpret_cast<sockaddr*>(&cli_addr), &cli_len);
    if (cli == INVALID_SOCKET) {
        return nullptr;
    }

    const char* ip_str = ::inet_ntoa(cli_addr.sin_addr);
    return new TcpSocket(cli, ip_str ? std::string(ip_str) : "");
}

void TcpServerSocket::closeSocket() {
    if (listen_fd != INVALID_SOCKET) {
        ::closesocket(listen_fd);
        listen_fd = INVALID_SOCKET;
    }
    port = 0;
}

bool TcpServerSocket::isListening() const {
    return listen_fd != INVALID_SOCKET;
}
