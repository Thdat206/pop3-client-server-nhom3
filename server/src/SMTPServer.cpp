#include "SMTPServer.h"
#include "Base64Mime.h"
#include <iostream>
#include <vector>

struct SmtpAcceptCtx {
    SMTPServer* srv;
};

struct SmtpSessionCtx {
    SMTPServer* srv;
    TcpSocket* sock;
};

static DWORD WINAPI smtpAcceptThread(LPVOID param) {
    SmtpAcceptCtx* ctx = static_cast<SmtpAcceptCtx*>(param);
    ctx->srv->run();
    delete ctx;
    return 0;
}

static DWORD WINAPI smtpSessionThread(LPVOID param) {
    SmtpSessionCtx* ctx = static_cast<SmtpSessionCtx*>(param);
    ctx->srv->handleSession(ctx->sock);
    delete ctx;
    return 0;
}

static std::string extractEmailUser(const std::string& raw_addr) {
    std::string s = mailutil::trim(raw_addr);
    size_t lt = s.find('<');
    size_t gt = s.find('>');
    if (lt != std::string::npos && gt != std::string::npos && gt > lt) {
        s = s.substr(lt + 1, gt - lt - 1);
    }
    s = mailutil::trim(s);
    size_t at = s.find('@');
    if (at != std::string::npos) {
        s = s.substr(0, at);
    }
    return mailutil::trim(s);
}

SMTPServer::SMTPServer(int smtp_port, POP3ServerConfig* cfg)
    : running(false), active_sessions(0), port(smtp_port), accept_thread(nullptr), conf(cfg) {}

SMTPServer::~SMTPServer() {
    stop();
}

bool SMTPServer::start() {
    if (running.load()) return true;
    if (!master.setListen(port)) {
        return false;
    }
    running.store(true);
    SmtpAcceptCtx* ctx = new SmtpAcceptCtx{this};
    accept_thread = ::CreateThread(nullptr, 0, smtpAcceptThread, ctx, 0, nullptr);
    if (!accept_thread) {
        delete ctx;
        running.store(false);
        master.closeSocket();
        return false;
    }
    return true;
}

void SMTPServer::stop() {
    if (!running.load()) {
        master.closeSocket();
        return;
    }
    running.store(false);
    master.closeSocket();
    // Cho luong lang nghe thoat han, tranh dung doi tuong da bi huy khi exit
    ::WaitForSingleObject(accept_thread, INFINITE);
    ::CloseHandle(accept_thread);
    accept_thread = nullptr;
}

bool SMTPServer::getStatus() const {
    return running.load();
}

int SMTPServer::getPort() const {
    return port;
}

int SMTPServer::getActiveSessions() const {
    return active_sessions.load();
}

void SMTPServer::run() {
    while (running.load()) {
        TcpSocket* slave = master.acceptClient();
        if (!slave) {
            if (!running.load()) break;
            ::Sleep(20);
            continue;
        }
        active_sessions.fetch_add(1);
        SmtpSessionCtx* ctx = new SmtpSessionCtx{this, slave};
        HANDLE h = ::CreateThread(nullptr, 0, smtpSessionThread, ctx, 0, nullptr);
        if (!h) {
            active_sessions.fetch_sub(1);
            delete slave;
            delete ctx;
            continue;
        }
        ::CloseHandle(h);
    }
}

void SMTPServer::handleSession(TcpSocket* slave) {
    if (!slave) {
        active_sessions.fetch_sub(1);
        return;
    }
    slave->sendData("220 POP3-SMTP Local Server ready\r\n");

    std::string mail_from;
    std::vector<std::string> rcpt_users;
    std::string line;

    while (slave->recvLine(line)) {
        std::string trimmed = mailutil::trim(line);
        if (trimmed.empty()) continue;
        std::string upper = mailutil::toUpper(trimmed);

        if (upper.rfind("EHLO", 0) == 0 || upper.rfind("HELO", 0) == 0) {
            slave->sendData("250-POP3-SMTP Local Server\r\n250-8BITMIME\r\n250 SIZE " +
                            mailutil::intToStr(static_cast<long long>(pop3::MAX_MESSAGE_BYTES)) + "\r\n");
        } else if (upper.rfind("MAIL FROM:", 0) == 0) {
            mail_from = trimmed.substr(10);
            rcpt_users.clear();
            slave->sendData("250 2.1.0 OK\r\n");
        } else if (upper.rfind("RCPT TO:", 0) == 0) {
            std::string user = extractEmailUser(trimmed.substr(8));
            if (user.empty() || !conf->isValidUser(user)) {
                slave->sendData("550 5.1.1 No such user here\r\n");
            } else {
                rcpt_users.push_back(user);
                slave->sendData("250 2.1.5 OK\r\n");
            }
        } else if (upper == "DATA") {
            if (rcpt_users.empty()) {
                slave->sendData("503 5.5.1 Need RCPT command\r\n");
                continue;
            }
            slave->sendData("354 Start mail input; end with <CRLF>.<CRLF>\r\n");
            std::string data_buf;
            bool too_big = false;
            bool got_terminator = false; // Chi true khi nhan duoc dong ket thuc "."
            std::string dline;
            while (slave->recvLine(dline)) {
                if (dline == ".") {
                    got_terminator = true;
                    break;
                }
                if (!too_big) {
                    std::string unstuffed = mailutil::byteUnstuffingLine(dline);
                    if (data_buf.size() + unstuffed.size() + 2 > pop3::MAX_MESSAGE_BYTES) {
                        too_big = true;
                        data_buf.clear();
                    } else {
                        data_buf += unstuffed + "\r\n";
                    }
                }
            }
            if (!got_terminator) {
                std::cout << "[SMTP] Mat ket noi giua chung khi nhan DATA, huy thu (khong luu).\n";
                break;
            }
            if (too_big) {
                slave->sendData("552 5.3.4 Message size exceeds fixed limit\r\n");
                continue;
            }

            int delivered = 0;
            std::string last_saved, last_err;
            for (size_t i = 0; i < rcpt_users.size(); ++i) {
                std::string saved_name, err;
                if (conf->saveIncomingEmail(rcpt_users[i], data_buf, saved_name, err)) {
                    ++delivered;
                    last_saved = saved_name;
                    std::cout << "[SMTP] Da luu thu cho '" << rcpt_users[i]
                              << "' -> " << saved_name
                              << " (" << mailutil::formatBytes(data_buf.size()) << ")\n";
                } else {
                    last_err = err;
                }
            }
            rcpt_users.clear();
            mail_from.clear();
            if (delivered > 0) {
                slave->sendData("250 2.0.0 OK: queued as " + last_saved + "\r\n");
            } else {
                slave->sendData("451 4.3.0 Delivery error: " + last_err + "\r\n");
            }
        } else if (upper == "RSET") {
            mail_from.clear();
            rcpt_users.clear();
            slave->sendData("250 2.0.0 Reset OK\r\n");
        } else if (upper == "NOOP") {
            slave->sendData("250 2.0.0 OK\r\n");
        } else if (upper == "QUIT") {
            slave->sendData("221 2.0.0 Bye\r\n");
            break;
        } else {
            slave->sendData("500 5.5.1 Unrecognized command\r\n");
        }
    }

    slave->closeSocket();
    delete slave;
    active_sessions.fetch_sub(1);
}
