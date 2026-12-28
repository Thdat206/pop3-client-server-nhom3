#ifndef POP3_SERVER_CLI_H
#define POP3_SERVER_CLI_H

#include "POP3Server.h"
#include <string>

class POP3ServerCLI {
private:
    POP3Server* server_ptr;
    bool cli_running;

    void printHelp() const;

public:
    explicit POP3ServerCLI(POP3Server* srv);
    void run();
    void handleCommand(const std::string& cmd);
};

#endif // POP3_SERVER_CLI_H
