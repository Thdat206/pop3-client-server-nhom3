#include "POP3CLI.h"
#include <iostream>

int main() {
    std::cout << "========================================================\n"
              << "  POP3 / SMTP CLIENT (C++11 / Winsock2 - RFC 1939/5321)\n"
              << "  - Mat khau an bang dau '*'\n"
              << "  - Gui tep dinh kem MIME Base64 & in xem truoc chong tran\n"
              << "  - Luu thu cuc bo theo UIDL + ten file duy nhat (0 ghi de)\n"
              << "========================================================\n";
    POP3CLI cli("client/Inbox");
    cli.run();
    return 0;
}
