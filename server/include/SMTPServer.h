#ifndef SMTP_SERVER_H
#define SMTP_SERVER_H

#include "TcpServerSocket.h"
#include "POP3ServerConfig.h"
#include "protocol_defs.h"
#include <atomic>
#include <string>

class SMTPServer {
private:
    std::atomic<bool> running;
    std::atomic<int> active_sessions;
    int port;
    HANDLE accept_thread; // Luong lang nghe, stop() cho luong nay ket thuc
    TcpServerSocket master;
    POP3ServerConfig* conf;

public:
    SMTPServer(int smtp_port, POP3ServerConfig* cfg);
    ~SMTPServer();

    bool start();
    void stop();
    bool getStatus() const;
    int getPort() const;
    int getActiveSessions() const;

    void run();
    void handleSession(TcpSocket* slave);
};

#endif // SMTP_SERVER_H
