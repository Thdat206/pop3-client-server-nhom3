#ifndef TCP_SOCKET_H
#define TCP_SOCKET_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>

// Khoi tao / giai phong Winsock2 an toan theo bo dem tham chieu
void ensureWinsockInit();

class TcpSocket {
private:
    SOCKET sock;
    std::string peer_ip;
    std::string recv_buffer;

public:
    TcpSocket();
    explicit TcpSocket(SOCKET s, const std::string& ip = "");
    ~TcpSocket();

    // Khong cho phep copy truc tiep de tranh double-close SOCKET
    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;

    bool connectServer(const std::string& host, int port);
    int sendData(const std::string& data);

    // Doc 1 dong ket thuc boi '\n' (da loai bo '\r\n')
    std::string recvLine();
    // Phien ban tra ve bool de phan biet dong trong "\r\n" voi ngat ket noi
    bool recvLine(std::string& out_line);

    void closeSocket();
    bool isValid() const;
    std::string getPeerIp() const;
};

#endif // TCP_SOCKET_H
