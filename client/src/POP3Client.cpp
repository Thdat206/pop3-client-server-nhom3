#include "POP3Client.h"
#include "Email.h"
#include "Base64Mime.h"
#include <iostream>
#include <sstream>
#include <fstream>
#include <algorithm>

POP3Client::POP3Client(const std::string& inbox_path)
    : is_connected(false), is_logged_in(false), inbox_dir(inbox_path) {
    mailutil::ensureDirRecursive(inbox_dir);
}

POP3Client::~POP3Client() {
    if (is_connected) {
        quit();
    }
}

void POP3Client::setInboxDir(const std::string& path) {
    inbox_dir = path;
    mailutil::ensureDirRecursive(inbox_dir);
}

std::string POP3Client::byteUnstuffing(const std::string& line) {
    return mailutil::byteUnstuffingLine(line);
}

void POP3Client::dropConnection() {
    std::cout << "[ERROR] Mat ket noi giua chung, du lieu chua nhan du nen bi huy.\n";
    sock.closeSocket();
    is_connected = false;
    is_logged_in = false;
}

std::string POP3Client::getUserInboxDir() const {
    std::string sub = current_user.empty() ? "default" : mailutil::sanitizeFilename(current_user);
    return inbox_dir + "/" + sub;
}

std::string POP3Client::getIndexFilePath() const {
    return getUserInboxDir() + "/.mail_index.tsv";
}

std::vector<LocalMailRecord> POP3Client::loadLocalIndex() const {
    std::vector<LocalMailRecord> list;
    std::ifstream ifs(getIndexFilePath().c_str());
    if (!ifs.is_open()) return list;
    std::string line;
    while (std::getline(ifs, line)) {
        line = mailutil::trim(line);
        if (line.empty()) continue;
        std::vector<std::string> cols;
        std::string cell;
        std::istringstream iss(line);
        while (std::getline(iss, cell, '\t')) {
            cols.push_back(cell);
        }
        if (cols.size() >= 7) {
            LocalMailRecord r;
            int lid = 0, sz = 0, ac = 0;
            mailutil::parsePositiveInt(cols[0], lid);
            if (cols[4] != "0") mailutil::parsePositiveInt(cols[4], sz);
            if (cols[6] != "0") mailutil::parsePositiveInt(cols[6], ac);
            r.local_id = lid;
            r.uid = cols[1];
            r.filename = cols[2];
            r.downloaded_at = cols[3];
            r.size_bytes = static_cast<size_t>(sz);
            r.subject = cols[5];
            r.attachment_count = static_cast<size_t>(ac);
            list.push_back(r);
        }
    }
    return list;
}

void POP3Client::appendLocalIndex(const LocalMailRecord& rec) const {
    std::string dir = getUserInboxDir();
    mailutil::ensureDirRecursive(dir);
    std::ofstream ofs(getIndexFilePath().c_str(), std::ios::app);
    if (!ofs.is_open()) return;
    std::string clean_subj = rec.subject;
    for (size_t i = 0; i < clean_subj.size(); ++i) {
        if (clean_subj[i] == '\t' || clean_subj[i] == '\r' || clean_subj[i] == '\n') {
            clean_subj[i] = ' ';
        }
    }
    ofs << rec.local_id << "\t"
        << rec.uid << "\t"
        << rec.filename << "\t"
        << rec.downloaded_at << "\t"
        << rec.size_bytes << "\t"
        << clean_subj << "\t"
        << rec.attachment_count << "\n";
}

std::string POP3Client::findLocalFileByUid(const std::string& uid) const {
    if (uid.empty()) return "";
    std::vector<LocalMailRecord> list = loadLocalIndex();
    std::string dir = getUserInboxDir();
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].uid == uid && mailutil::fileExists(dir + "/" + list[i].filename)) {
            return list[i].filename;
        }
    }
    return "";
}

std::string POP3Client::resolveLocalPath(const std::string& id_or_name) const {
    std::string dir = getUserInboxDir();
    int lid = 0;
    if (mailutil::parsePositiveInt(id_or_name, lid)) {
        std::vector<LocalMailRecord> list = loadLocalIndex();
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i].local_id == lid) {
                return dir + "/" + list[i].filename;
            }
        }
    }
    // Cho phep truyen truc tiep ten file hoac duong dan day du
    if (mailutil::fileExists(id_or_name)) return id_or_name;
    std::string candidate = dir + "/" + mailutil::sanitizeFilename(id_or_name);
    if (mailutil::fileExists(candidate)) return candidate;
    return "";
}

bool POP3Client::open(const std::string& host, int port) {
    if (is_connected) quit();
    if (!sock.connectServer(host, port)) {
        std::cout << "[ERROR] Khong ket noi duoc toi " << host << ":" << port << "\n";
        return false;
    }
    std::string greeting;
    if (!sock.recvLine(greeting)) {
        sock.closeSocket();
        std::cout << "[ERROR] Khong nhan duoc greeting tu Server.\n";
        return false;
    }
    std::cout << "S: " << greeting << "\n";
    if (greeting.rfind("+OK", 0) != 0) {
        sock.closeSocket();
        return false;
    }
    is_connected = true;
    is_logged_in = false;
    pending_user.clear();
    current_user.clear();
    return true;
}

bool POP3Client::sendUser(const std::string& user) {
    if (!is_connected) {
        std::cout << "[ERROR] Chua ket noi Server. Dung: OPEN <ip> [port]\n";
        return false;
    }
    if (user.empty()) {
        std::cout << "[ERROR] Cu phap: USER <username>\n";
        return false;
    }
    sock.sendData("USER " + user + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false;
        is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    if (resp.rfind("+OK", 0) == 0) {
        pending_user = user;
        return true;
    }
    pending_user.clear();
    return false;
}

bool POP3Client::sendPass(const std::string& pass) {
    if (!is_connected) {
        std::cout << "[ERROR] Chua ket noi Server. Dung: OPEN <ip> [port]\n";
        return false;
    }
    // Khong in mat khau ra console!
    sock.sendData("PASS " + pass + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false;
        is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    if (resp.rfind("+OK", 0) == 0) {
        current_user = pending_user;
        pending_user.clear();
        is_logged_in = true;
        mailutil::ensureDirRecursive(getUserInboxDir());
        return true;
    }
    return false;
}

bool POP3Client::login(const std::string& user, const std::string& pass) {
    if (!sendUser(user)) return false;
    return sendPass(pass);
}

bool POP3Client::getStat(int& cnt, int& sz) {
    cnt = 0; sz = 0;
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }
    sock.sendData("STAT" + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    if (resp.rfind("+OK", 0) != 0) return false;
    std::istringstream iss(resp.substr(3));
    iss >> cnt >> sz;
    return true;
}

std::vector<int> POP3Client::getList() {
    std::vector<int> ids;
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return ids;
    }
    sock.sendData("LIST" + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return ids;
    }
    std::cout << "S: " << resp << "\n";
    if (resp.rfind("+OK", 0) != 0) return ids;

    std::string line;
    bool got_terminator = false;
    while (sock.recvLine(line)) {
        if (line == ".") {
            got_terminator = true;
            break;
        }
        std::cout << "   " << line << "\n";
        std::istringstream iss(line);
        int id = 0, sz = 0;
        if (iss >> id >> sz) {
            ids.push_back(id);
        }
    }
    if (!got_terminator) {
        dropConnection();
        ids.clear();
    }
    return ids;
}

bool POP3Client::getListSingle(int msg_id) {
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }
    sock.sendData("LIST " + mailutil::intToStr(msg_id) + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    return resp.rfind("+OK", 0) == 0;
}

std::map<int, std::string> POP3Client::getUidlMap(bool print_output) {
    std::map<int, std::string> umap;
    if (!is_logged_in) {
        if (print_output) std::cout << "[ERROR] Chua dang nhap.\n";
        return umap;
    }
    sock.sendData("UIDL" + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        if (print_output) std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return umap;
    }
    if (print_output) std::cout << "S: " << resp << "\n";
    if (resp.rfind("+OK", 0) != 0) return umap;

    std::string line;
    bool got_terminator = false;
    while (sock.recvLine(line)) {
        if (line == ".") {
            got_terminator = true;
            break;
        }
        if (print_output) std::cout << "   " << line << "\n";
        std::istringstream iss(line);
        int id = 0;
        std::string uid;
        if (iss >> id >> uid) {
            umap[id] = uid;
        }
    }
    if (!got_terminator) {
        dropConnection();
        umap.clear();
    }
    return umap;
}

bool POP3Client::getUidlSingle(int msg_id, std::string& out_uid, bool print_output) {
    out_uid.clear();
    if (!is_logged_in) {
        if (print_output) std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }
    sock.sendData("UIDL " + mailutil::intToStr(msg_id) + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        if (print_output) std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return false;
    }
    if (print_output) std::cout << "S: " << resp << "\n";
    if (resp.rfind("+OK", 0) != 0) return false;
    std::istringstream iss(resp.substr(3));
    int id = 0;
    iss >> id >> out_uid;
    return !out_uid.empty();
}

bool POP3Client::getTop(int msg_id, int num_lines) {
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }
    sock.sendData("TOP " + mailutil::intToStr(msg_id) + " " + mailutil::intToStr(num_lines) + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    if (resp.rfind("+OK", 0) != 0) return false;

    std::string raw;
    std::string line;
    bool got_terminator = false;
    while (sock.recvLine(line)) {
        if (line == ".") {
            got_terminator = true;
            break;
        }
        raw += byteUnstuffing(line) + "\r\n";
    }
    if (!got_terminator) {
        dropConnection();
        return false;
    }
    mailutil::printEmailSafe(raw, 1, pop3::SAFE_PREVIEW_MAX_LINES, false);
    return true;
}

bool POP3Client::downloadSingleMail(int msg_id, bool show_content, bool skip_if_uid_exists) {
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }

    // Lay UID ben vung tu Server (neu Server ho tro UIDL) de chong trung & ghi de
    std::string uid;
    getUidlSingle(msg_id, uid, false);
    if (skip_if_uid_exists && !uid.empty()) {
        std::string existing = findLocalFileByUid(uid);
        if (!existing.empty()) {
            std::cout << "[SKIP] Thu #" << msg_id << " (UID=" << uid
                      << ") da duoc tai truoc do -> " << existing << " (giu nguyen thu cu).\n";
            return true;
        }
    }

    sock.sendData("RETR " + mailutil::intToStr(msg_id) + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    if (resp.rfind("+OK", 0) != 0) return false;

    std::string content;
    std::string line;
    bool got_terminator = false; // Chi true khi nhan duoc dong ket thuc "."
    while (sock.recvLine(line)) {
        if (line == ".") {
            got_terminator = true;
            break;
        }
        content += byteUnstuffing(line) + "\r\n";
    }
    if (!got_terminator) {
        dropConnection(); // Khong luu thu bi cat cut
        return false;
    }

    Email mail(msg_id, content);
    std::string saved_name, full_path;
    if (!mail.saveUniqueToDir(getUserInboxDir(), uid, saved_name, full_path)) {
        std::cout << "[ERROR] Khong luu duoc tep email vao " << getUserInboxDir() << "\n";
        return false;
    }

    ParsedEmail parsed = mailutil::parseEmail(content);
    std::vector<LocalMailRecord> idx = loadLocalIndex();
    LocalMailRecord rec;
    rec.local_id = idx.empty() ? 1 : (idx.back().local_id + 1);
    rec.uid = uid.empty() ? ("local_" + saved_name) : uid;
    rec.filename = saved_name;
    rec.downloaded_at = mailutil::formatTimestampCompact();
    rec.size_bytes = content.size();
    rec.subject = parsed.headers.count("subject") ? parsed.headers["subject"] : "(Khong co tieu de)";
    rec.attachment_count = parsed.attachments.size();
    appendLocalIndex(rec);

    std::cout << "[SAVED] Thu cuc bo #" << rec.local_id
              << " (Server ID=" << msg_id << ") -> " << full_path
              << " (" << mailutil::formatBytes(content.size()) << ")\n";

    if (show_content) {
        mailutil::printEmailSafe(content, 1, pop3::SAFE_PREVIEW_MAX_LINES, false);
    }
    return true;
}

bool POP3Client::viewLocalMail(const std::string& id_or_name, int page_num, bool show_all) const {
    std::string path = resolveLocalPath(id_or_name);
    if (path.empty()) {
        std::cout << "[ERROR] Khong tim thay thu cuc bo '" << id_or_name << "'. Dung lenh 'LOCAL' de xem danh sach.\n";
        return false;
    }
    std::vector<unsigned char> bytes;
    if (!mailutil::readFileBinary(path, bytes)) {
        std::cout << "[ERROR] Khong doc duoc tep: " << path << "\n";
        return false;
    }
    std::string content(bytes.begin(), bytes.end());
    std::cout << "[FILE] " << path << "\n";
    mailutil::printEmailSafe(content, page_num, pop3::SAFE_PREVIEW_MAX_LINES, show_all);
    return true;
}

bool POP3Client::viewLocalMail(int local_id) const {
    return viewLocalMail(mailutil::intToStr(local_id), 1, false);
}

void POP3Client::listLocalMails() const {
    std::vector<LocalMailRecord> list = loadLocalIndex();
    std::cout << "=== HOP THU CUC BO (" << getUserInboxDir() << ") — " << list.size() << " thu ===\n";
    if (list.empty()) {
        std::cout << "  (Trong)\n";
        return;
    }
    for (size_t i = 0; i < list.size(); ++i) {
        const LocalMailRecord& r = list[i];
        std::cout << "  #" << r.local_id
                  << " | " << r.filename
                  << " | " << mailutil::formatBytes(r.size_bytes)
                  << " | Dinh kem: " << r.attachment_count
                  << " | Subject: " << r.subject << "\n";
    }
}

bool POP3Client::extractLocalAttachments(const std::string& id_or_name, const std::string& dest_dir) const {
    std::string path = resolveLocalPath(id_or_name);
    if (path.empty()) {
        std::cout << "[ERROR] Khong tim thay thu '" << id_or_name << "'.\n";
        return false;
    }
    std::vector<unsigned char> bytes;
    if (!mailutil::readFileBinary(path, bytes)) {
        std::cout << "[ERROR] Khong doc duoc tep: " << path << "\n";
        return false;
    }
    std::string content(bytes.begin(), bytes.end());
    std::vector<std::string> saved;
    int cnt = mailutil::extractAttachments(content, dest_dir, saved);
    if (cnt == 0) {
        std::cout << "[INFO] Thu nay khong co tep dinh kem nao.\n";
        return false;
    }
    std::cout << "[OK] Da giai ma & luu " << cnt << " tep dinh kem (khong ghi de tep cu):\n";
    for (size_t i = 0; i < saved.size(); ++i) {
        std::cout << "  -> " << saved[i] << "\n";
    }
    return true;
}

bool POP3Client::downloadEmails() {
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }
    std::vector<int> ids = getList();
    if (ids.empty()) {
        std::cout << "[INFO] Hop thu tren Server dang trong.\n";
        return true;
    }
    for (size_t i = 0; i < ids.size(); ++i) {
        downloadSingleMail(ids[i], false, true);
    }
    std::cout << "[OK] Da dong bo " << ids.size() << " thu (khong ghi de thu cu).\n";
    return true;
}

bool POP3Client::deleteMail(int msg_id) {
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }
    sock.sendData("DELE " + mailutil::intToStr(msg_id) + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    return resp.rfind("+OK", 0) == 0;
}

bool POP3Client::resetDeleted() {
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }
    sock.sendData("RSET" + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    return resp.rfind("+OK", 0) == 0;
}

bool POP3Client::sendNoop() {
    if (!is_logged_in) {
        std::cout << "[ERROR] Chua dang nhap.\n";
        return false;
    }
    sock.sendData("NOOP" + pop3::CRLF);
    std::string resp;
    if (!sock.recvLine(resp)) {
        std::cout << "[ERROR] Mat ket noi voi Server.\n";
        is_connected = false; is_logged_in = false;
        return false;
    }
    std::cout << "S: " << resp << "\n";
    return resp.rfind("+OK", 0) == 0;
}

void POP3Client::quit() {
    if (!is_connected) return;
    sock.sendData("QUIT" + pop3::CRLF);
    std::string resp;
    if (sock.recvLine(resp)) {
        std::cout << "S: " << resp << "\n";
    }
    sock.closeSocket();
    is_connected = false;
    is_logged_in = false;
    pending_user.clear();
}

bool POP3Client::isConnected() const { return is_connected; }
bool POP3Client::isLoggedIn() const { return is_logged_in; }
std::string POP3Client::getCurrentUser() const { return current_user; }
