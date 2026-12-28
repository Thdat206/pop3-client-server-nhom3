#ifndef POP3_SESSION_INFO_H
#define POP3_SESSION_INFO_H

#include "protocol_defs.h"
#include <string>
#include <vector>

struct MailSnapshotEntry {
    int msg_id;           // Thu tu tam thoi trong phien (1..N theo RFC 1939)
    std::string filename; // Ten tep vat ly (.eml) tren o dia
    std::string uid;      // Dinh danh duy nhat ben vung (cho lenh UIDL)
    int size;             // Kich thuoc theo byte (octet)
};

class POP3SessionInfo {
public:
    pop3::POP3State state;
    std::string pending_user;
    std::string current_user;
    std::vector<int> deleted_ids;
    std::vector<MailSnapshotEntry> snapshot;
    bool is_locked;

    POP3SessionInfo();

    // Lenh RSET: Xoa danh sach co danh dau xoa tam thoi
    void reset();

    // Danh dau xoa logic mot email trong phien hien tai
    void markDeleted(int id);

    // Kiem tra email co dang bi danh dau xoa trong phien khong
    bool isMarkedDeleted(int id) const;

    // Tim entry theo msg_id trong snapshot phien hien tai
    const MailSnapshotEntry* findEntry(int id) const;
};

#endif // POP3_SESSION_INFO_H
