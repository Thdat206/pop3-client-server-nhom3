#ifndef POP3_CLIENT_H
#define POP3_CLIENT_H

#include "TcpSocket.h"
#include "protocol_defs.h"
#include <string>
#include <vector>
#include <map>

struct LocalMailRecord {
    int local_id;
    std::string uid;
    std::string filename;
    std::string downloaded_at;
    size_t size_bytes;
    std::string subject;
    size_t attachment_count;
};

class POP3Client {
private:
    TcpSocket sock;
    bool is_connected;
    bool is_logged_in;
    std::string current_user;
    std::string pending_user;
    std::string inbox_dir;

    // Khoi phuc du lieu Byte-Unstuffing (cat bo dau cham '.' du o dau dong)
    std::string byteUnstuffing(const std::string& line);

    // Dong phien khi mat ket noi truoc dong ket thuc "."
    void dropConnection();

    std::string getUserInboxDir() const;
    std::string getIndexFilePath() const;
    std::vector<LocalMailRecord> loadLocalIndex() const;
    void appendLocalIndex(const LocalMailRecord& rec) const;
    std::string findLocalFileByUid(const std::string& uid) const;
    std::string resolveLocalPath(const std::string& id_or_name) const;

public:
    explicit POP3Client(const std::string& inbox_path = "client/Inbox");
    ~POP3Client();

    void setInboxDir(const std::string& path);

    bool open(const std::string& host, int port = pop3::DEFAULT_POP3_PORT);
    // Chuan RFC 1939: USER va PASS tach biet
    bool sendUser(const std::string& user);
    bool sendPass(const std::string& pass);
    bool login(const std::string& user, const std::string& pass);

    bool getStat(int& cnt, int& sz);
    std::vector<int> getList();
    bool getListSingle(int msg_id);
    std::map<int, std::string> getUidlMap(bool print_output = false);
    bool getUidlSingle(int msg_id, std::string& out_uid, bool print_output = false);
    bool getTop(int msg_id, int num_lines);

    bool downloadSingleMail(int msg_id, bool show_content = true, bool skip_if_uid_exists = false);
    bool viewLocalMail(const std::string& id_or_name, int page_num = 1, bool show_all = false) const;
    bool viewLocalMail(int local_id) const;
    void listLocalMails() const;
    bool extractLocalAttachments(const std::string& id_or_name, const std::string& dest_dir) const;

    bool downloadEmails();
    bool deleteMail(int msg_id);
    bool resetDeleted();
    bool sendNoop();
    void quit();

    bool isConnected() const;
    bool isLoggedIn() const;
    std::string getCurrentUser() const;
};

#endif // POP3_CLIENT_H
