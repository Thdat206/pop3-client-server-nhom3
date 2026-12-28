#include "POP3Server.h"
#include "POP3ServerCLI.h"
#include "Base64Mime.h"
#include "protocol_defs.h"
#include <iostream>

int main(int argc, char* argv[]) {
    int pop3_port = pop3::DEFAULT_POP3_PORT;
    int smtp_port = pop3::DEFAULT_SMTP_PORT;

    if (argc >= 2) {
        int p = 0;
        if (mailutil::parsePositiveInt(argv[1], p) && p <= 65535) {
            pop3_port = p;
        }
    }
    if (argc >= 3) {
        int p = 0;
        if (mailutil::parsePositiveInt(argv[2], p) && p <= 65535) {
            smtp_port = p;
        }
    }

    std::cout << "========================================================\n"
              << "  POP3 / SMTP SERVER (C++11 / Winsock2 - RFC 1939/5321)\n"
              << "  Cong mac dinh -> POP3: " << pop3_port << " | SMTP: " << smtp_port << "\n"
              << "========================================================\n";

    POP3Server server(pop3_port, smtp_port, "server/data/config.txt", "server/data/mailboxes");
    POP3ServerCLI cli(&server);
    cli.run();
    return 0;
}
