#ifndef TCP_SERVER_SOCKET_H
#define TCP_SERVER_SOCKET_H

#include "TcpSocket.h"

class TcpServerSocket {
private:
    SOCKET listen_fd;
    int port;

public:
    TcpServerSocket();
    ~TcpServerSocket();

    bool setListen(int port);
    TcpSocket* acceptClient();
    void closeSocket();
    bool isListening() const;
};

#endif // TCP_SERVER_SOCKET_H
