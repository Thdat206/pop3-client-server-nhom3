#ifndef POP3_CLI_H
#define POP3_CLI_H

#include "POP3Client.h"
#include "SMTPClient.h"
#include <string>

class POP3CLI {
private:
    POP3Client client;
    SMTPClient smtp;
    bool is_running;

    void printHelp() const;
    void handleSendWizard(const std::string& host, int port);
    void handleSendFileQuick(const std::vector<std::string>& tokens);
    void handleFetchAll(const std::vector<std::string>& tokens);

public:
    explicit POP3CLI(const std::string& inbox_path = "client/Inbox");
    void run();
    void handleCLI(const std::string& cmd_line);
};

#endif // POP3_CLI_H
