#ifndef POP3_SERVER_CONFIG_H
#define POP3_SERVER_CONFIG_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>

#include "POP3SessionInfo.h"
#include <string>
#include <map>
#include <vector>
#include <utility>

class POP3ServerConfig {
private:
    std::string config_path;
    std::string root_mailbox_path;
    std::map<std::string, std::string> accounts;
    std::map<std::string, bool> locked_mailboxes;
    unsigned long long mail_seq_counter;
    // Dung CRITICAL_SECTION cua Win32 API de tuong thich ca MinGW win32-thread lan MinGW-w64
    mutable CRITICAL_SECTION mtx;

    struct ScopedLock {
        CRITICAL_SECTION* cs;
        explicit ScopedLock(CRITICAL_SECTION* c) : cs(c) { ::EnterCriticalSection(cs); }
        ~ScopedLock() { ::LeaveCriticalSection(cs); }
    };

    static void ensureDirectories(const std::string& dir_path);
    static std::string trim(const std::string& s);

    std::string getUserDir(const std::string& user) const;
    std::map<std::string, std::string> loadUidMapLocked(const std::string& user) const;
    void saveUidMapLocked(const std::string& user, const std::map<std::string, std::string>& umap) const;
    std::string generateNextUidLocked();

public:
    POP3ServerConfig(const std::string& cfg_path = "server/data/config.txt",
                     const std::string& mb_path = "server/data/mailboxes");
    ~POP3ServerConfig();

    POP3ServerConfig(const POP3ServerConfig&) = delete;
    POP3ServerConfig& operator=(const POP3ServerConfig&) = delete;

    void setPaths(const std::string& cfg_path, const std::string& mb_path);

    bool loadAccounts();
    bool addAccount(const std::string& user, const std::string& pass, std::string& err_msg);
    std::vector<std::string> getUserList() const;
    bool isValidUser(const std::string& user) const;
    bool authenticate(const std::string& user, const std::string& pass) const;

    // Co che khoa doc quyen hop thu (Exclusive Mailbox Lock)
    bool acquireLock(const std::string& user);
    void releaseLock(const std::string& user);

    // Chup anh hop thu kem UID ben vung phuc vu phien POP3 (RFC 1939 + UIDL)
    std::vector<MailSnapshotEntry> getMailSnapshot(const std::string& user);
    std::string getEmailContentByFile(const std::string& user, const std::string& filename) const;
    bool deletePhysicalEmailByFile(const std::string& user, const std::string& filename);

    // Luu thu moi tu SMTP Server (dam bao ten tep duy nhat, khong bao gio ghi de thu cu)
    bool saveIncomingEmail(const std::string& recipient,
                           const std::string& raw_eml,
                           std::string& out_saved_name,
                           std::string& out_err);

    // Giao dien goc (giu tuong thich nguoc)
    std::vector<std::pair<int, int>> getMailList(const std::string& user) const;
    bool isValidMessage(const std::string& user, int id) const;
    std::string getEmailContent(const std::string& user, int id) const;
    bool deletePhysicalEmail(const std::string& user, int id);
};

#endif // POP3_SERVER_CONFIG_H
