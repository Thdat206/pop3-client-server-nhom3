#include "POP3Server.h"
#include "POP3Session.h"
#include <iostream>

struct Pop3AcceptCtx {
    POP3Server* srv;
};

struct Pop3SessionCtx {
    POP3Server* srv;
    TcpSocket* sock;
};

static DWORD WINAPI pop3AcceptThread(LPVOID param) {
    Pop3AcceptCtx* ctx = static_cast<Pop3AcceptCtx*>(param);
    ctx->srv->run();
    delete ctx;
    return 0;
}

static DWORD WINAPI pop3SessionThread(LPVOID param) {
    Pop3SessionCtx* ctx = static_cast<Pop3SessionCtx*>(param);
    ctx->srv->startNewSession(ctx->sock);
    delete ctx;
    return 0;
}

POP3Server::POP3Server(int pop3_p, int smtp_p,
                       const std::string& cfg_path, const std::string& mb_path)
    : running(false), active_sessions(0), port(pop3_p), smtp_port(smtp_p),
      accept_thread(nullptr),
      conf(cfg_path, mb_path), smtp_srv(smtp_p, &conf) {}

POP3Server::~POP3Server() {
    stop();
}

void POP3Server::setDataPaths(const std::string& cfg_path, const std::string& mb_path) {
    conf.setPaths(cfg_path, mb_path);
}

bool POP3Server::start() {
    if (running.load()) {
        std::cout << "[INFO] POP3 Server dang chay roi.\n";
        return true;
    }

    if (!conf.loadAccounts()) {
        std::cout << "[WARN] Could not open config.txt (server/data/config.txt). "
                     "Hay chay tu thu muc goc pop3_project/.\n";
    }

    if (!master.setListen(port)) {
        std::cout << "[ERROR] Failed to bind/listen POP3 on port " << port << ".\n";
        return false;
    }

    running.store(true);
    Pop3AcceptCtx* ctx = new Pop3AcceptCtx{this};
    accept_thread = ::CreateThread(nullptr, 0, pop3AcceptThread, ctx, 0, nullptr);
    if (!accept_thread) {
        delete ctx;
        running.store(false);
        master.closeSocket();
        return false;
    }
    std::cout << "[OK] POP3 Server started on port " << port << ".\n";

    if (smtp_srv.start()) {
        std::cout << "[OK] SMTP Server started on port " << smtp_port << " (ho tro gui tep MIME Base64).\n";
    } else {
        std::cout << "[WARN] Khong mo duoc cong SMTP " << smtp_port
                  << " (co the bi chiem/thieu quyen). POP3 van hoat dong binh thuong.\n";
    }
    return true;
}

void POP3Server::stop() {
    smtp_srv.stop();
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
    std::cout << "[OK] POP3/SMTP Server stopped.\n";
}

void POP3Server::restart() {
    stop();
    ::Sleep(150);
    start();
}

bool POP3Server::addUser(const std::string& user, const std::string& pass, std::string& err_msg) {
    return conf.addAccount(user, pass, err_msg);
}

std::vector<std::string> POP3Server::listUsers() {
    return conf.getUserList();
}

bool POP3Server::getStatus() const { return running.load(); }
int POP3Server::getPort() const { return port; }
int POP3Server::getActiveSessions() const { return active_sessions.load(); }
bool POP3Server::getSmtpStatus() const { return smtp_srv.getStatus(); }
int POP3Server::getSmtpPort() const { return smtp_srv.getPort(); }
int POP3Server::getSmtpActiveSessions() const { return smtp_srv.getActiveSessions(); }

void POP3Server::run() {
    while (running.load()) {
        TcpSocket* slave = master.acceptClient();
        if (!slave) {
            if (!running.load()) break;
            ::Sleep(20);
            continue;
        }
        active_sessions.fetch_add(1);
        Pop3SessionCtx* ctx = new Pop3SessionCtx{this, slave};
        HANDLE h = ::CreateThread(nullptr, 0, pop3SessionThread, ctx, 0, nullptr);
        if (!h) {
            active_sessions.fetch_sub(1);
            delete slave;
            delete ctx;
            continue;
        }
        ::CloseHandle(h);
    }
}

void POP3Server::startNewSession(TcpSocket* slave) {
    if (slave) {
        POP3Session session(slave, &conf);
        session.startNewSession();
    }
    active_sessions.fetch_sub(1);
}
