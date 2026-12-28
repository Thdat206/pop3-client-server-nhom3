#include "POP3SessionInfo.h"
#include <algorithm>

POP3SessionInfo::POP3SessionInfo()
    : state(pop3::POP3State::AUTHORIZATION), is_locked(false) {}

void POP3SessionInfo::reset() {
    deleted_ids.clear();
}

void POP3SessionInfo::markDeleted(int id) {
    if (!isMarkedDeleted(id)) {
        deleted_ids.push_back(id);
    }
}

bool POP3SessionInfo::isMarkedDeleted(int id) const {
    return std::find(deleted_ids.begin(), deleted_ids.end(), id) != deleted_ids.end();
}

const MailSnapshotEntry* POP3SessionInfo::findEntry(int id) const {
    for (size_t i = 0; i < snapshot.size(); ++i) {
        if (snapshot[i].msg_id == id) return &snapshot[i];
    }
    return nullptr;
}
