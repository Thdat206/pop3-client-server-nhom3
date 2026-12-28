#include "POP3Session.h"
#include "Base64Mime.h"
#include "protocol_defs.h"
#include <iostream>
#include <sstream>

POP3Session::POP3Session(TcpSocket* s, POP3ServerConfig* c)
    : slave(s), conf(c) {}

POP3Session::~POP3Session() {
    // Co che tu dong Rollback: neu phien ngat dot ngot ma chua QUIT, khong xoa thu & nha khoa hop thu
    if (info.is_locked && !info.current_user.empty() && conf) {
        conf->releaseLock(info.current_user);
        info.is_locked = false;
        std::cout << "[POP3][ROLLBACK] Da nha khoa hop thu '" << info.current_user
                  << "' (cac thu danh dau DELE duoc giu nguyen).\n";
    }
    if (slave) {
        slave->closeSocket();
        delete slave;
        slave = nullptr;
    }
}

std::string POP3Session::byteStuffing(const std::string& content) {
    return mailutil::byteStuffing(content);
}

std::string POP3Session::readCmd(const std::string& buf) {
    return mailutil::trim(buf);
}

void POP3Session::parseCmd(const std::string& raw, std::string& cmd, std::string& arg) {
    std::string trimmed = readCmd(raw);
    size_t sp = trimmed.find_first_of(" \t");
    if (sp == std::string::npos) {
        cmd = mailutil::toUpper(trimmed);
        arg.clear();
    } else {
        cmd = mailutil::toUpper(trimmed.substr(0, sp));
        arg = mailutil::trim(trimmed.substr(sp + 1));
    }
}

void POP3Session::startNewSession() {
    if (!slave || !slave->isValid()) return;
    slave->sendData(pop3::POP3_OK + " POP3 server ready" + pop3::CRLF);

    std::string raw_line;
    while (info.state != pop3::POP3State::DISCONNECTED && slave->recvLine(raw_line)) {
        std::string cmd, arg;
        parseCmd(raw_line, cmd, arg);
        if (cmd.empty()) continue;
        doCmd(cmd, arg);
    }
    info.state = pop3::POP3State::DISCONNECTED;
}

void POP3Session::doCmd(const std::string& cmd, const std::string& arg) {
    if (cmd == "USER") doUser(arg);
    else if (cmd == "PASS") doPass(arg);
    else if (cmd == "STAT") doStat();
    else if (cmd == "LIST") doList(arg);
    else if (cmd == "UIDL") doUidl(arg);
    else if (cmd == "RETR") doRetr(arg);
    else if (cmd == "TOP") doTop(arg);
    else if (cmd == "DELE") doDele(arg);
    else if (cmd == "RSET") doRset();
    else if (cmd == "NOOP") doNoop();
    else if (cmd == "QUIT") doQuit();
    else slave->sendData(pop3::POP3_ERR + " Unknown command" + pop3::CRLF);
}

void POP3Session::doUser(const std::string& arg) {
    if (info.state != pop3::POP3State::AUTHORIZATION) {
        slave->sendData(pop3::POP3_ERR + " Command not allowed in current state" + pop3::CRLF);
        return;
    }
    if (arg.empty()) {
        slave->sendData(pop3::POP3_ERR + " Syntax: USER <username>" + pop3::CRLF);
        return;
    }
    if (!conf->isValidUser(arg)) {
        info.pending_user.clear();
        slave->sendData(pop3::POP3_ERR + " User not found" + pop3::CRLF);
        return;
    }
    info.pending_user = arg;
    slave->sendData(pop3::POP3_OK + " User accepted" + pop3::CRLF);
}

void POP3Session::doPass(const std::string& arg) {
    if (info.state != pop3::POP3State::AUTHORIZATION) {
        slave->sendData(pop3::POP3_ERR + " Command not allowed in current state" + pop3::CRLF);
        return;
    }
    if (info.pending_user.empty()) {
        slave->sendData(pop3::POP3_ERR + " Send USER first" + pop3::CRLF);
        return;
    }
    if (!conf->authenticate(info.pending_user, arg)) {
        info.pending_user.clear();
        slave->sendData(pop3::POP3_ERR + " Invalid password" + pop3::CRLF);
        return;
    }
    if (!conf->acquireLock(info.pending_user)) {
        info.pending_user.clear();
        slave->sendData(pop3::POP3_ERR + " Mailbox locked by another session" + pop3::CRLF);
        return;
    }

    info.current_user = info.pending_user;
    info.pending_user.clear();
    info.is_locked = true;
    info.deleted_ids.clear();
    info.snapshot = conf->getMailSnapshot(info.current_user);
    info.state = pop3::POP3State::TRANSACTION;

    slave->sendData(pop3::POP3_OK + " Mailbox locked and ready (" +
                    mailutil::intToStr(static_cast<long long>(info.snapshot.size())) +
                    " messages)" + pop3::CRLF);
}

void POP3Session::doStat() {
    if (info.state != pop3::POP3State::TRANSACTION) {
        slave->sendData(pop3::POP3_ERR + " Not authenticated" + pop3::CRLF);
        return;
    }
    int count = 0;
    long long total_bytes = 0;
    for (size_t i = 0; i < info.snapshot.size(); ++i) {
        if (!info.isMarkedDeleted(info.snapshot[i].msg_id)) {
            ++count;
            total_bytes += info.snapshot[i].size;
        }
    }
    slave->sendData(pop3::POP3_OK + " " + mailutil::intToStr(count) + " " +
                    mailutil::intToStr(total_bytes) + pop3::CRLF);
}

void POP3Session::doList(const std::string& arg) {
    if (info.state != pop3::POP3State::TRANSACTION) {
        slave->sendData(pop3::POP3_ERR + " Not authenticated" + pop3::CRLF);
        return;
    }
    if (!arg.empty()) {
        int id = 0;
        if (!mailutil::parsePositiveInt(arg, id)) {
            slave->sendData(pop3::POP3_ERR + " Invalid message number" + pop3::CRLF);
            return;
        }
        const MailSnapshotEntry* e = info.findEntry(id);
        if (!e || info.isMarkedDeleted(id)) {
            slave->sendData(pop3::POP3_ERR + " No such message" + pop3::CRLF);
            return;
        }
        slave->sendData(pop3::POP3_OK + " " + mailutil::intToStr(e->msg_id) + " " +
                        mailutil::intToStr(e->size) + pop3::CRLF);
        return;
    }

    int count = 0;
    long long total_bytes = 0;
    std::ostringstream lines;
    for (size_t i = 0; i < info.snapshot.size(); ++i) {
        const MailSnapshotEntry& e = info.snapshot[i];
        if (!info.isMarkedDeleted(e.msg_id)) {
            ++count;
            total_bytes += e.size;
            lines << e.msg_id << " " << e.size << pop3::CRLF;
        }
    }
    std::string resp = pop3::POP3_OK + " " + mailutil::intToStr(count) + " messages (" +
                       mailutil::intToStr(total_bytes) + " octets)" + pop3::CRLF +
                       lines.str() + pop3::TERMINATOR;
    slave->sendData(resp);
}

void POP3Session::doUidl(const std::string& arg) {
    if (info.state != pop3::POP3State::TRANSACTION) {
        slave->sendData(pop3::POP3_ERR + " Not authenticated" + pop3::CRLF);
        return;
    }
    if (!arg.empty()) {
        int id = 0;
        if (!mailutil::parsePositiveInt(arg, id)) {
            slave->sendData(pop3::POP3_ERR + " Invalid message number" + pop3::CRLF);
            return;
        }
        const MailSnapshotEntry* e = info.findEntry(id);
        if (!e || info.isMarkedDeleted(id)) {
            slave->sendData(pop3::POP3_ERR + " No such message" + pop3::CRLF);
            return;
        }
        slave->sendData(pop3::POP3_OK + " " + mailutil::intToStr(e->msg_id) + " " +
                        e->uid + pop3::CRLF);
        return;
    }

    std::ostringstream lines;
    for (size_t i = 0; i < info.snapshot.size(); ++i) {
        const MailSnapshotEntry& e = info.snapshot[i];
        if (!info.isMarkedDeleted(e.msg_id)) {
            lines << e.msg_id << " " << e.uid << pop3::CRLF;
        }
    }
    slave->sendData(pop3::POP3_OK + pop3::CRLF + lines.str() + pop3::TERMINATOR);
}

void POP3Session::doRetr(const std::string& arg) {
    if (info.state != pop3::POP3State::TRANSACTION) {
        slave->sendData(pop3::POP3_ERR + " Not authenticated" + pop3::CRLF);
        return;
    }
    int id = 0;
    if (!mailutil::parsePositiveInt(arg, id)) {
        slave->sendData(pop3::POP3_ERR + " Syntax: RETR <msg_id>" + pop3::CRLF);
        return;
    }
    const MailSnapshotEntry* e = info.findEntry(id);
    if (!e || info.isMarkedDeleted(id)) {
        slave->sendData(pop3::POP3_ERR + " No such message" + pop3::CRLF);
        return;
    }
    std::string content = conf->getEmailContentByFile(info.current_user, e->filename);
    if (content.empty()) {
        slave->sendData(pop3::POP3_ERR + " Unable to read message" + pop3::CRLF);
        return;
    }
    std::string stuffed = byteStuffing(content);
    std::string header = pop3::POP3_OK + " " + mailutil::intToStr(e->size) + " octets" + pop3::CRLF;
    slave->sendData(header);
    slave->sendData(stuffed);
    slave->sendData(pop3::TERMINATOR);
}

void POP3Session::doTop(const std::string& arg) {
    if (info.state != pop3::POP3State::TRANSACTION) {
        slave->sendData(pop3::POP3_ERR + " Not authenticated" + pop3::CRLF);
        return;
    }
    std::istringstream iss(arg);
    std::string s_id, s_lines;
    iss >> s_id >> s_lines;
    int id = 0, max_lines = 0;
    if (!mailutil::parsePositiveInt(s_id, id) || s_lines.empty()) {
        slave->sendData(pop3::POP3_ERR + " Syntax: TOP <msg_id> <n>" + pop3::CRLF);
        return;
    }
    // Cho phep n = 0 (chi lay Header)
    if (s_lines == "0") {
        max_lines = 0;
    } else if (!mailutil::parsePositiveInt(s_lines, max_lines)) {
        slave->sendData(pop3::POP3_ERR + " Invalid line count" + pop3::CRLF);
        return;
    }
    const MailSnapshotEntry* e = info.findEntry(id);
    if (!e || info.isMarkedDeleted(id)) {
        slave->sendData(pop3::POP3_ERR + " No such message" + pop3::CRLF);
        return;
    }
    std::string content = conf->getEmailContentByFile(info.current_user, e->filename);
    if (content.empty()) {
        slave->sendData(pop3::POP3_ERR + " Unable to read message" + pop3::CRLF);
        return;
    }

    // Tach header va n dong dau cua body
    std::ostringstream out;
    std::istringstream cis(content);
    std::string line;
    bool in_body = false;
    int body_cnt = 0;
    while (std::getline(cis, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        if (!in_body) {
            out << line << "\r\n";
            if (line.empty()) in_body = true;
        } else {
            if (body_cnt >= max_lines) break;
            out << line << "\r\n";
            ++body_cnt;
        }
    }

    std::string stuffed = byteStuffing(out.str());
    slave->sendData(pop3::POP3_OK + pop3::CRLF);
    slave->sendData(stuffed);
    slave->sendData(pop3::TERMINATOR);
}

void POP3Session::doDele(const std::string& arg) {
    if (info.state != pop3::POP3State::TRANSACTION) {
        slave->sendData(pop3::POP3_ERR + " Not authenticated" + pop3::CRLF);
        return;
    }
    int id = 0;
    if (!mailutil::parsePositiveInt(arg, id)) {
        slave->sendData(pop3::POP3_ERR + " Syntax: DELE <msg_id>" + pop3::CRLF);
        return;
    }
    if (!info.findEntry(id)) {
        slave->sendData(pop3::POP3_ERR + " No such message" + pop3::CRLF);
        return;
    }
    if (info.isMarkedDeleted(id)) {
        slave->sendData(pop3::POP3_ERR + " Message already deleted" + pop3::CRLF);
        return;
    }
    info.markDeleted(id);
    slave->sendData(pop3::POP3_OK + " Message " + mailutil::intToStr(id) + " marked for deletion" + pop3::CRLF);
}

void POP3Session::doRset() {
    if (info.state != pop3::POP3State::TRANSACTION) {
        slave->sendData(pop3::POP3_ERR + " Not authenticated" + pop3::CRLF);
        return;
    }
    info.reset();
    slave->sendData(pop3::POP3_OK + " Reset complete (" +
                    mailutil::intToStr(static_cast<long long>(info.snapshot.size())) +
                    " messages)" + pop3::CRLF);
}

void POP3Session::doNoop() {
    if (info.state != pop3::POP3State::TRANSACTION) {
        slave->sendData(pop3::POP3_ERR + " Not authenticated" + pop3::CRLF);
        return;
    }
    slave->sendData(pop3::POP3_OK + pop3::CRLF);
}

void POP3Session::doQuit() {
    if (info.state == pop3::POP3State::TRANSACTION) {
        info.state = pop3::POP3State::UPDATE;
        int deleted_ok = 0;
        for (size_t i = 0; i < info.deleted_ids.size(); ++i) {
            const MailSnapshotEntry* e = info.findEntry(info.deleted_ids[i]);
            if (e && conf->deletePhysicalEmailByFile(info.current_user, e->filename)) {
                ++deleted_ok;
            }
        }
        if (info.is_locked) {
            conf->releaseLock(info.current_user);
            info.is_locked = false;
        }
        slave->sendData(pop3::POP3_OK + " POP3 server signing off (" +
                        mailutil::intToStr(deleted_ok) + " message(s) deleted)" + pop3::CRLF);
    } else {
        slave->sendData(pop3::POP3_OK + " POP3 server signing off" + pop3::CRLF);
    }
    info.state = pop3::POP3State::DISCONNECTED;
}
