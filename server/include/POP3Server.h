#ifndef POP3_SERVER_H
#define POP3_SERVER_H

#include "TcpServerSocket.h"
#include "POP3ServerConfig.h"
#include "SMTPServer.h"
#include "protocol_defs.h"
#include <atomic>
#include <string>
#include <vector>

class POP3Server {
private:
    std::atomic<bool> running;
    std::atomic<int> active_sessions;
    int port;
    int smtp_port;
    HANDLE accept_thread; // Luong lang nghe, stop() cho luong nay ket thuc
    TcpServerSocket master;
    POP3ServerConfig conf;
    SMTPServer smtp_srv;

public:
    POP3Server(int pop3_p = pop3::DEFAULT_POP3_PORT,
               int smtp_p = pop3::DEFAULT_SMTP_PORT,
               const std::string& cfg_path = "server/data/config.txt",
               const std::string& mb_path = "server/data/mailboxes");
    ~POP3Server();

    void setDataPaths(const std::string& cfg_path, const std::string& mb_path);

    bool start();
    void stop();
    void restart();
    bool addUser(const std::string& user, const std::string& pass, std::string& err_msg);
    std::vector<std::string> listUsers();

    bool getStatus() const;
    int getPort() const;
    int getActiveSessions() const;
    bool getSmtpStatus() const;
    int getSmtpPort() const;
    int getSmtpActiveSessions() const;

    // Vong lap chay tren luong nen lang nghe ket noi POP3
    void run();
    // Khoi tao phien phuc vu Client tren luong doc lap
    void startNewSession(TcpSocket* slave);
};

#endif // POP3_SERVER_H
