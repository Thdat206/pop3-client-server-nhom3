#include "POP3ServerCLI.h"
#include "Base64Mime.h"
#include <iostream>
#include <sstream>

POP3ServerCLI::POP3ServerCLI(POP3Server* srv)
    : server_ptr(srv), cli_running(false) {}

void POP3ServerCLI::printHelp() const {
    std::cout << "=== LENH QUAN TRI POP3/SMTP SERVER ===\n"
              << "  start                : Nap config.txt va bat POP3 + SMTP server\n"
              << "  stop                 : Dong cong lang nghe POP3 & SMTP\n"
              << "  restart              : Khoi dong lai & nap lai config.txt\n"
              << "  status               : Xem trang thai, cong & so phien hoat dong\n"
              << "  adduser <username>   : Them tai khoan moi (mat khau an bang dau '*')\n"
              << "  users                : Liet ke danh sach tai khoan\n"
              << "  help                 : Hien thi huong dan\n"
              << "  exit                 : Dung server an toan va thoat\n";
}

void POP3ServerCLI::run() {
    cli_running = true;
    std::cout << "POP3/SMTP Server Admin Console. Go 'help' de xem danh sach lenh.\n";
    std::string line;
    while (cli_running) {
        if (!mailutil::readCommandLine("POP3-Server> ", line)) break;
        handleCommand(line);
    }
}

void POP3ServerCLI::handleCommand(const std::string& cmd_line) {
    std::string trimmed = mailutil::trim(cmd_line);
    if (trimmed.empty()) return;

    std::istringstream iss(trimmed);
    std::string cmd, arg1;
    iss >> cmd >> arg1;
    cmd = mailutil::toLower(cmd);

    if (cmd == "start") {
        server_ptr->start();
    } else if (cmd == "stop") {
        server_ptr->stop();
    } else if (cmd == "restart") {
        server_ptr->restart();
    } else if (cmd == "status") {
        std::cout << "POP3 Server : " << (server_ptr->getStatus() ? "RUNNING" : "STOPPED")
                  << " | Port: " << server_ptr->getPort()
                  << " | Active Sessions: " << server_ptr->getActiveSessions() << "\n";
        std::cout << "SMTP Server : " << (server_ptr->getSmtpStatus() ? "RUNNING" : "STOPPED")
                  << " | Port: " << server_ptr->getSmtpPort()
                  << " | Active Sessions: " << server_ptr->getSmtpActiveSessions() << "\n";
    } else if (cmd == "adduser") {
        if (arg1.empty()) {
            std::cout << "Cu phap: adduser <username>\n";
            return;
        }
        std::string pass = mailutil::readPasswordMasked("Nhap mat khau cho '" + arg1 + "': ");
        std::string err;
        if (server_ptr->addUser(arg1, pass, err)) {
            std::cout << "[OK] Da them tai khoan '" << arg1 << "'.\n";
        } else {
            std::cout << "[ERROR] " << err << "\n";
        }
    } else if (cmd == "users") {
        std::vector<std::string> users = server_ptr->listUsers();
        std::cout << "Danh sach tai khoan (" << users.size() << "):\n";
        for (size_t i = 0; i < users.size(); ++i) {
            std::cout << "  - " << users[i] << "\n";
        }
    } else if (cmd == "help") {
        printHelp();
    } else if (cmd == "exit" || cmd == "quit") {
        server_ptr->stop();
        cli_running = false;
    } else {
        std::cout << "[ERROR] Khong ro lenh '" << cmd << "'. Go 'help' de xem.\n";
    }
}
