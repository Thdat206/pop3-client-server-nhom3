#include "POP3ServerConfig.h"
#include "Base64Mime.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <ctime>

POP3ServerConfig::POP3ServerConfig(const std::string& cfg_path, const std::string& mb_path)
    : config_path(cfg_path), root_mailbox_path(mb_path), mail_seq_counter(1) {
    ::InitializeCriticalSection(&mtx);
}

POP3ServerConfig::~POP3ServerConfig() {
    ::DeleteCriticalSection(&mtx);
}

void POP3ServerConfig::ensureDirectories(const std::string& dir_path) {
    mailutil::ensureDirRecursive(dir_path);
}

std::string POP3ServerConfig::trim(const std::string& s) {
    return mailutil::trim(s);
}

std::string POP3ServerConfig::getUserDir(const std::string& user) const {
    return root_mailbox_path + "/" + mailutil::sanitizeFilename(user);
}

void POP3ServerConfig::setPaths(const std::string& cfg_path, const std::string& mb_path) {
    ScopedLock lock(&mtx);
    config_path = cfg_path;
    root_mailbox_path = mb_path;
}

bool POP3ServerConfig::loadAccounts() {
    ScopedLock lock(&mtx);
    ensureDirectories(root_mailbox_path);
    std::ifstream ifs(config_path.c_str());
    if (!ifs.is_open()) {
        return false;
    }

    std::map<std::string, std::string> loaded;
    std::string line;
    while (std::getline(ifs, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t pos = line.find(':');
        if (pos == std::string::npos) continue;
        std::string u = trim(line.substr(0, pos));
        std::string p = trim(line.substr(pos + 1));
        if (!u.empty()) {
            loaded[u] = p;
            ensureDirectories(getUserDir(u));
        }
    }
    accounts = loaded;
    return true;
}

bool POP3ServerConfig::addAccount(const std::string& user, const std::string& pass, std::string& err_msg) {
    ScopedLock lock(&mtx);
    std::string u = trim(user);
    if (u.empty() || u.find(':') != std::string::npos || u.find(' ') != std::string::npos) {
        err_msg = "Ten tai khoan khong hop le.";
        return false;
    }
    if (accounts.count(u)) {
        err_msg = "Tai khoan da ton tai.";
        return false;
    }

    std::ofstream ofs(config_path.c_str(), std::ios::app);
    if (!ofs.is_open()) {
        err_msg = "Khong mo duoc tep cau hinh: " + config_path;
        return false;
    }
    ofs << "\n" << u << ":" << pass;
    ofs.close();

    accounts[u] = pass;
    ensureDirectories(getUserDir(u));
    return true;
}

std::vector<std::string> POP3ServerConfig::getUserList() const {
    ScopedLock lock(&mtx);
    std::vector<std::string> users;
    for (std::map<std::string, std::string>::const_iterator it = accounts.begin(); it != accounts.end(); ++it) {
        users.push_back(it->first);
    }
    return users;
}

bool POP3ServerConfig::isValidUser(const std::string& user) const {
    ScopedLock lock(&mtx);
    return accounts.count(user) > 0;
}

bool POP3ServerConfig::authenticate(const std::string& user, const std::string& pass) const {
    ScopedLock lock(&mtx);
    std::map<std::string, std::string>::const_iterator it = accounts.find(user);
    if (it == accounts.end()) return false;
    return it->second == pass;
}

bool POP3ServerConfig::acquireLock(const std::string& user) {
    ScopedLock lock(&mtx);
    if (locked_mailboxes[user]) {
        return false;
    }
    locked_mailboxes[user] = true;
    return true;
}

void POP3ServerConfig::releaseLock(const std::string& user) {
    ScopedLock lock(&mtx);
    locked_mailboxes[user] = false;
}

std::map<std::string, std::string> POP3ServerConfig::loadUidMapLocked(const std::string& user) const {
    std::map<std::string, std::string> umap;
    std::string path = getUserDir(user) + "/.uidl_map";
    std::ifstream ifs(path.c_str());
    if (!ifs.is_open()) return umap;
    std::string line;
    while (std::getline(ifs, line)) {
        line = trim(line);
        if (line.empty()) continue;
        size_t sep = line.find('\t');
        if (sep == std::string::npos) continue;
        std::string fname = line.substr(0, sep);
        std::string uid = line.substr(sep + 1);
        if (!fname.empty() && !uid.empty()) {
            umap[fname] = uid;
        }
    }
    return umap;
}

void POP3ServerConfig::saveUidMapLocked(const std::string& user,
                                        const std::map<std::string, std::string>& umap) const {
    std::string path = getUserDir(user) + "/.uidl_map";
    std::ofstream ofs(path.c_str(), std::ios::trunc);
    if (!ofs.is_open()) return;
    for (std::map<std::string, std::string>::const_iterator it = umap.begin(); it != umap.end(); ++it) {
        ofs << it->first << "\t" << it->second << "\n";
    }
}

std::string POP3ServerConfig::generateNextUidLocked() {
    std::ostringstream oss;
    oss << mailutil::formatTimestampCompact() << "_"
        << ::GetTickCount() << "_"
        << (mail_seq_counter++);
    return oss.str();
}

static bool endsWithEml(const std::string& name) {
    if (name.size() < 4) return false;
    return mailutil::toLower(name.substr(name.size() - 4)) == ".eml";
}

static bool numericFilenameLess(const std::pair<std::string, int>& a,
                                const std::pair<std::string, int>& b) {
    int na = 0, nb = 0;
    std::string sa = a.first.substr(0, a.first.size() - 4);
    std::string sb = b.first.substr(0, b.first.size() - 4);
    bool is_na = mailutil::parsePositiveInt(sa, na);
    bool is_nb = mailutil::parsePositiveInt(sb, nb);
    if (is_na && is_nb) return na < nb;
    if (is_na != is_nb) return is_na; // Tep so (1.eml, 2.eml) xep truoc tep SMTP
    return a.first < b.first;
}

std::vector<MailSnapshotEntry> POP3ServerConfig::getMailSnapshot(const std::string& user) {
    ScopedLock lock(&mtx);
    std::vector<MailSnapshotEntry> result;
    std::string dir = getUserDir(user);
    ensureDirectories(dir);

    std::string pattern = dir + "/*.eml";
    WIN32_FIND_DATAA fd;
    HANDLE hFind = ::FindFirstFileA(pattern.c_str(), &fd);
    std::vector<std::pair<std::string, int>> raw_files;
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                std::string fname = fd.cFileName;
                if (endsWithEml(fname)) {
                    // Kich thuoc file 32-bit du dung cho email den vai tram MB
                    int sz = static_cast<int>(fd.nFileSizeLow);
                    raw_files.push_back(std::make_pair(fname, sz));
                }
            }
        } while (::FindNextFileA(hFind, &fd));
        ::FindClose(hFind);
    }

    std::sort(raw_files.begin(), raw_files.end(), numericFilenameLess);

    std::map<std::string, std::string> umap = loadUidMapLocked(user);
    std::map<std::string, std::string> next_umap;
    bool changed = false;

    for (size_t i = 0; i < raw_files.size(); ++i) {
        const std::string& fname = raw_files[i].first;
        int sz = raw_files[i].second;
        std::string uid;
        if (umap.count(fname)) {
            uid = umap[fname];
        } else {
            uid = generateNextUidLocked();
            changed = true;
        }
        next_umap[fname] = uid;

        MailSnapshotEntry entry;
        entry.msg_id = static_cast<int>(i + 1); // So thu tu tam thoi 1..N theo RFC 1939
        entry.filename = fname;
        entry.uid = uid;
        entry.size = sz;
        result.push_back(entry);
    }

    if (changed || next_umap.size() != umap.size()) {
        saveUidMapLocked(user, next_umap);
    }
    return result;
}

std::string POP3ServerConfig::getEmailContentByFile(const std::string& user, const std::string& filename) const {
    ScopedLock lock(&mtx);
    std::string path = getUserDir(user) + "/" + mailutil::sanitizeFilename(filename);
    std::vector<unsigned char> bytes;
    if (!mailutil::readFileBinary(path, bytes)) return "";
    return std::string(bytes.begin(), bytes.end());
}

bool POP3ServerConfig::deletePhysicalEmailByFile(const std::string& user, const std::string& filename) {
    ScopedLock lock(&mtx);
    std::string safe = mailutil::sanitizeFilename(filename);
    std::string path = getUserDir(user) + "/" + safe;
    BOOL ok = ::DeleteFileA(path.c_str());
    if (ok) {
        std::map<std::string, std::string> umap = loadUidMapLocked(user);
        if (umap.erase(safe) > 0) {
            saveUidMapLocked(user, umap);
        }
        return true;
    }
    return false;
}

bool POP3ServerConfig::saveIncomingEmail(const std::string& recipient,
                                         const std::string& raw_eml,
                                         std::string& out_saved_name,
                                         std::string& out_err) {
    ScopedLock lock(&mtx);
    std::string u = trim(recipient);
    if (!accounts.count(u)) {
        out_err = "Nguoi nhan khong ton tai: " + u;
        return false;
    }
    std::string dir = getUserDir(u);
    std::string stem = "mail_" + mailutil::formatTimestampCompact() + "_" +
                       mailutil::intToStr(static_cast<long long>(mail_seq_counter++));
    std::string full_path;
    if (!mailutil::writeFileUnique(dir, stem, ".eml", raw_eml, out_saved_name, full_path)) {
        out_err = "Khong luu duoc tep email tren o dia.";
        return false;
    }

    // Gan ngay UID duy nhat ben vung cho thu moi den
    std::map<std::string, std::string> umap = loadUidMapLocked(u);
    umap[out_saved_name] = generateNextUidLocked();
    saveUidMapLocked(u, umap);
    return true;
}

std::vector<std::pair<int, int>> POP3ServerConfig::getMailList(const std::string& user) const {
    POP3ServerConfig* self = const_cast<POP3ServerConfig*>(this);
    std::vector<MailSnapshotEntry> snap = self->getMailSnapshot(user);
    std::vector<std::pair<int, int>> out;
    for (size_t i = 0; i < snap.size(); ++i) {
        out.push_back(std::make_pair(snap[i].msg_id, snap[i].size));
    }
    return out;
}

bool POP3ServerConfig::isValidMessage(const std::string& user, int id) const {
    std::vector<std::pair<int, int>> lst = getMailList(user);
    for (size_t i = 0; i < lst.size(); ++i) {
        if (lst[i].first == id) return true;
    }
    return false;
}

std::string POP3ServerConfig::getEmailContent(const std::string& user, int id) const {
    POP3ServerConfig* self = const_cast<POP3ServerConfig*>(this);
    std::vector<MailSnapshotEntry> snap = self->getMailSnapshot(user);
    for (size_t i = 0; i < snap.size(); ++i) {
        if (snap[i].msg_id == id) {
            return getEmailContentByFile(user, snap[i].filename);
        }
    }
    return "";
}

bool POP3ServerConfig::deletePhysicalEmail(const std::string& user, int id) {
    std::vector<MailSnapshotEntry> snap = getMailSnapshot(user);
    for (size_t i = 0; i < snap.size(); ++i) {
        if (snap[i].msg_id == id) {
            return deletePhysicalEmailByFile(user, snap[i].filename);
        }
    }
    return false;
}
