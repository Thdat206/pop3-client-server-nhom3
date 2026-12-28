#ifndef PROTOCOL_DEFS_H
#define PROTOCOL_DEFS_H

#include <string>

namespace pop3 {

const int DEFAULT_POP3_PORT = 110;
const int DEFAULT_SMTP_PORT = 25;
const int BUFFER_SIZE = 4096;
const size_t MAX_ATTACHMENT_BYTES = 15 * 1024 * 1024; // 15 MB / tep
const size_t MAX_MESSAGE_BYTES = 25 * 1024 * 1024;    // 25 MB / email

const int SAFE_PREVIEW_MAX_LINES = 25;
const int SAFE_PREVIEW_MAX_LINE_WIDTH = 120;
const size_t SAFE_PREVIEW_MAX_CHARS = 2000;

const std::string POP3_OK = "+OK";
const std::string POP3_ERR = "-ERR";
const std::string CRLF = "\r\n";
const std::string TERMINATOR = ".\r\n";

enum class POP3State {
    AUTHORIZATION,
    TRANSACTION,
    UPDATE,
    DISCONNECTED
};

inline std::string stateToString(POP3State state) {
    switch (state) {
        case POP3State::AUTHORIZATION: return "AUTHORIZATION";
        case POP3State::TRANSACTION: return "TRANSACTION";
        case POP3State::UPDATE: return "UPDATE";
        case POP3State::DISCONNECTED: return "DISCONNECTED";
        default: return "UNKNOWN";
    }
}

} // namespace pop3

#endif // PROTOCOL_DEFS_H
