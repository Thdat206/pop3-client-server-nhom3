#ifndef POP3_SESSION_H
#define POP3_SESSION_H

#include "TcpSocket.h"
#include "POP3SessionInfo.h"
#include "POP3ServerConfig.h"
#include <string>

class POP3Session {
private:
    TcpSocket* slave;
    POP3SessionInfo info;
    POP3ServerConfig* conf;

    // Thuat toan chong ngat du lieu som Byte-Stuffing (RFC 1939)
    std::string byteStuffing(const std::string& content);

public:
    POP3Session(TcpSocket* s, POP3ServerConfig* c);
    ~POP3Session();

    void startNewSession();
    std::string readCmd(const std::string& buf);
    void parseCmd(const std::string& raw, std::string& cmd, std::string& arg);
    void doCmd(const std::string& cmd, const std::string& arg);

    // Cac diem xu ly tap lenh giao thuc POP3 (RFC 1939)
    void doUser(const std::string& arg);
    void doPass(const std::string& arg);
    void doStat();
    void doList(const std::string& arg);
    void doUidl(const std::string& arg);
    void doRetr(const std::string& arg);
    void doTop(const std::string& arg);
    void doDele(const std::string& arg);
    void doRset();
    void doNoop();
    void doQuit();
};

#endif // POP3_SESSION_H
