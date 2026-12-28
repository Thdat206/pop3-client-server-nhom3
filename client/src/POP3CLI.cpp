#include "POP3CLI.h"
#include "Base64Mime.h"
#include "protocol_defs.h"
#include <iostream>
#include <sstream>
#include <vector>

POP3CLI::POP3CLI(const std::string& inbox_path)
    : client(inbox_path), is_running(false) {}

static std::vector<std::string> splitTokens(const std::string& line) {
    std::vector<std::string> toks;
    std::istringstream iss(line);
    std::string t;
    while (iss >> t) toks.push_back(t);
    return toks;
}

void POP3CLI::printHelp() const {
    std::cout << "=== LENH POP3 CHUAN (RFC 1939 - khong phan biet hoa/thuong) ===\n"
              << "  OPEN <ip> [port]                  : Mo ket noi TCP toi POP3 Server (mac dinh 110)\n"
              << "  USER <username>                   : Gui lenh xac thuc USER\n"
              << "  PASS                              : Nhap mat khau an duoi dang '*' va gui PASS\n"
              << "  STAT                              : Xem so thu & tong dung luong (bytes)\n"
              << "  LIST [msg_id]                     : Liet ke tat ca thu hoac 1 thu cu the\n"
              << "  UIDL [msg_id]                     : Lay ma UID duy nhat cua thu (chong ghi de)\n"
              << "  RETR <msg_id>                     : Tai thu (luu ten duy nhat, in xem truoc an toan)\n"
              << "  TOP <msg_id> <n>                  : Chi tai Header + n dong dau (chong tran man hinh)\n"
              << "  DELE <msg_id>                     : Danh dau xoa logic thu tren Server\n"
              << "  RSET                              : Huy toan bo co danh dau xoa tam thoi\n"
              << "  NOOP                              : Giu ket noi voi Server\n"
              << "  QUIT                              : Luu thay doi (pha UPDATE) & dong phien\n"
              << "\n=== TIEN ICH MO RONG (LOCAL / DONG BO / SMTP DINH KEM FILE) ===\n"
              << "  LOGIN <username>                  : Gui USER va nhap PASS an bang dau '*'\n"
              << "  FETCHALL <ip> <user> [port]       : Tu dong ket noi, tai thu moi (khong ghi de cu), hoi xoa, QUIT\n"
              << "  LOCAL                             : Liet ke toan bo thu da tai cuc bo (theo tung user)\n"
              << "  VIEW <id|file> [--page n | --all] : Xem noi dung thu an toan (an Base64, ho tro phan trang)\n"
              << "  EXTRACT <id|file> [dest_dir]      : Giai ma & luu tep dinh kem tu .eml (mac dinh client/Downloads)\n"
              << "  SEND [smtp_ip] [smtp_port]        : Gui email qua SMTP co tuy chon dinh kem nhieu tep\n"
              << "  SENDFILE <to> <file> [file2...]   : Gui nhanh email kem tep qua SMTP (127.0.0.1:25 hoac --host/--port)\n"
              << "  CLOSE / EXIT                      : Dong phien / Thoat chuong trinh\n";
}

void POP3CLI::handleFetchAll(const std::vector<std::string>& tokens) {
    if (tokens.size() < 3) {
        std::cout << "Cu phap: FETCHALL <ip> <user> [port]\n";
        return;
    }
    std::string host = tokens[1];
    std::string user = tokens[2];
    std::string pass;
    int port = pop3::DEFAULT_POP3_PORT;

    if (tokens.size() == 3) {
        pass = mailutil::readPasswordMasked("Password: ");
    } else if (tokens.size() == 4) {
        int maybe_port = 0;
        // Neu khong co so 0 o dau va nam trong 1..65535 -> coi la port, hoi mat khau an
        if (tokens[3][0] != '0' && mailutil::parsePositiveInt(tokens[3], maybe_port) && maybe_port <= 65535) {
            port = maybe_port;
            pass = mailutil::readPasswordMasked("Password: ");
        } else {
            pass = tokens[3];
        }
    } else {
        pass = tokens[3];
        int maybe_port = 0;
        if (mailutil::parsePositiveInt(tokens[4], maybe_port) && maybe_port <= 65535) {
            port = maybe_port;
        }
    }

    if (!client.open(host, port)) return;
    if (!client.login(user, pass)) {
        client.quit();
        return;
    }
    int cnt = 0, sz = 0;
    client.getStat(cnt, sz);
    std::vector<int> ids = client.getList();

    // Chi nhung thu chac chan da co tren may moi duoc phep xoa tren Server
    std::vector<int> ok_ids;
    for (size_t i = 0; i < ids.size() && client.isLoggedIn(); ++i) {
        if (client.downloadSingleMail(ids[i], false, true)) {
            ok_ids.push_back(ids[i]);
        }
    }
    if (ok_ids.size() < ids.size()) {
        std::cout << "[WARN] Chi tai duoc " << ok_ids.size() << "/" << ids.size()
                  << " thu. Chay lai FETCHALL de tai tiep.\n";
    }

    if (!ok_ids.empty() && client.isLoggedIn()) {
        std::cout << "Ban co muon danh dau xoa " << ok_ids.size()
                  << " email tren Server khong? (Y/N): " << std::flush;
        std::string ans;
        std::getline(std::cin, ans);
        ans = mailutil::toUpper(mailutil::trim(ans));
        if (ans == "Y" || ans == "YES") {
            for (size_t i = 0; i < ok_ids.size(); ++i) {
                client.deleteMail(ok_ids[i]);
            }
        }
    }
    client.quit();
}

void POP3CLI::handleSendWizard(const std::string& host, int port) {
    std::string from, to, subject;
    std::cout << "From (mac dinh: " << (client.getCurrentUser().empty() ? "sender@local" : client.getCurrentUser()) << "): " << std::flush;
    std::getline(std::cin, from);
    from = mailutil::trim(from);
    if (from.empty()) from = client.getCurrentUser().empty() ? "sender@local" : client.getCurrentUser();

    std::cout << "To (username tren Server): " << std::flush;
    std::getline(std::cin, to);
    to = mailutil::trim(to);
    if (to.empty()) {
        std::cout << "[ERROR] Dia chi nguoi nhan khong duoc de trong.\n";
        return;
    }

    std::cout << "Subject: " << std::flush;
    std::getline(std::cin, subject);

    std::cout << "Noi dung (nhap '.' tren mot dong rieng de ket thuc):\n";
    std::string body, line;
    while (std::getline(std::cin, line)) {
        if (line == ".") break;
        body += line + "\r\n";
    }

    std::cout << "Duong dan tep dinh kem (cach nhau boi dau ';', de trong neu khong co): " << std::flush;
    std::string att_line;
    std::getline(std::cin, att_line);
    std::vector<std::string> attachments;
    std::istringstream iss(att_line);
    std::string part;
    while (std::getline(iss, part, ';')) {
        part = mailutil::trim(part);
        if (!part.empty()) attachments.push_back(part);
    }

    std::string err;
    if (!smtp.sendMail(host, port, from, to, subject, body, attachments, err)) {
        std::cout << "[SMTP ERROR] " << err << "\n";
    }
}

void POP3CLI::handleSendFileQuick(const std::vector<std::string>& tokens) {
    if (tokens.size() < 3) {
        std::cout << "Cu phap: SENDFILE <to> <file1> [file2 ...] [--host ip] [--port p]\n";
        return;
    }
    std::string to = tokens[1];
    std::string host = "127.0.0.1";
    int port = pop3::DEFAULT_SMTP_PORT;
    std::vector<std::string> files;

    for (size_t i = 2; i < tokens.size(); ++i) {
        if (tokens[i] == "--host" && i + 1 < tokens.size()) {
            host = tokens[++i];
        } else if (tokens[i] == "--port" && i + 1 < tokens.size()) {
            int p = 0;
            if (mailutil::parsePositiveInt(tokens[++i], p) && p <= 65535) port = p;
        } else {
            files.push_back(tokens[i]);
        }
    }
    if (files.empty()) {
        std::cout << "[ERROR] Khong co tep dinh kem nao.\n";
        return;
    }
    std::string from = client.getCurrentUser().empty() ? "sender@local" : client.getCurrentUser();
    std::string subject = "Gui tep dinh kem: " + mailutil::getBaseName(files[0]);
    std::cout << "Subject (Enter de dung '" << subject << "'): " << std::flush;
    std::string s_in;
    std::getline(std::cin, s_in);
    s_in = mailutil::trim(s_in);
    if (!s_in.empty()) subject = s_in;

    std::cout << "Loi nhan ngan (Enter de bo qua): " << std::flush;
    std::string body;
    std::getline(std::cin, body);
    if (body.empty()) body = "Dinh kem " + mailutil::intToStr(static_cast<long long>(files.size())) + " tep tin.";

    std::string err;
    if (!smtp.sendMail(host, port, from, to, subject, body, files, err)) {
        std::cout << "[SMTP ERROR] " << err << "\n";
    }
}

void POP3CLI::run() {
    is_running = true;
    std::cout << "POP3/SMTP Client CLI (RFC 1939 + RFC 5321). Go 'HELP' de xem lenh.\n";
    std::string line;
    while (is_running) {
        // Doc tung phim de che mat khau go lien (login <user> <pass>)
        if (!mailutil::readCommandLine("POP3-Client> ", line)) break;
        handleCLI(line);
    }
}

void POP3CLI::handleCLI(const std::string& cmd_line) {
    std::string trimmed = mailutil::trim(cmd_line);
    if (trimmed.empty()) return;

    std::vector<std::string> tokens = splitTokens(trimmed);
    std::string cmd = mailutil::toUpper(tokens[0]);

    if (cmd == "OPEN") {
        if (tokens.size() < 2) {
            std::cout << "Cu phap: OPEN <ip> [port]\n";
            return;
        }
        int port = pop3::DEFAULT_POP3_PORT;
        if (tokens.size() >= 3) {
            int p = 0;
            if (!mailutil::parsePositiveInt(tokens[2], p) || p > 65535) {
                std::cout << "[ERROR] Port khong hop le.\n";
                return;
            }
            port = p;
        }
        client.open(tokens[1], port);
    } else if (cmd == "USER") {
        if (tokens.size() < 2) {
            std::cout << "Cu phap: USER <username>\n";
            return;
        }
        client.sendUser(tokens[1]);
    } else if (cmd == "PASS") {
        std::string pass;
        if (tokens.size() < 2) {
            pass = mailutil::readPasswordMasked("Password: ");
        } else {
            pass = trimmed.substr(trimmed.find_first_of(" \t") + 1);
            pass = mailutil::trim(pass);
        }
        client.sendPass(pass);
    } else if (cmd == "LOGIN") {
        if (tokens.size() < 2) {
            std::cout << "Cu phap: LOGIN <username>\n";
            return;
        }
        std::string pass;
        if (tokens.size() == 2) {
            pass = mailutil::readPasswordMasked("Password: ");
        } else {
            pass = tokens[2];
        }
        client.login(tokens[1], pass);
    } else if (cmd == "STAT") {
        int cnt = 0, sz = 0;
        client.getStat(cnt, sz);
    } else if (cmd == "LIST") {
        if (tokens.size() >= 2) {
            int id = 0;
            if (!mailutil::parsePositiveInt(tokens[1], id)) {
                std::cout << "[ERROR] msg_id khong hop le.\n";
                return;
            }
            client.getListSingle(id);
        } else {
            client.getList();
        }
    } else if (cmd == "UIDL") {
        if (tokens.size() >= 2) {
            int id = 0;
            if (!mailutil::parsePositiveInt(tokens[1], id)) {
                std::cout << "[ERROR] msg_id khong hop le.\n";
                return;
            }
            std::string uid;
            client.getUidlSingle(id, uid, true);
        } else {
            client.getUidlMap(true);
        }
    } else if (cmd == "RETR") {
        if (tokens.size() < 2) {
            std::cout << "Cu phap: RETR <msg_id>\n";
            return;
        }
        int id = 0;
        if (!mailutil::parsePositiveInt(tokens[1], id)) {
            std::cout << "[ERROR] msg_id khong hop le.\n";
            return;
        }
        client.downloadSingleMail(id, true, false);
    } else if (cmd == "TOP") {
        if (tokens.size() < 3) {
            std::cout << "Cu phap: TOP <msg_id> <n>\n";
            return;
        }
        int id = 0, n = 0;
        if (!mailutil::parsePositiveInt(tokens[1], id)) {
            std::cout << "[ERROR] msg_id khong hop le.\n";
            return;
        }
        if (tokens[2] == "0") n = 0;
        else if (!mailutil::parsePositiveInt(tokens[2], n)) {
            std::cout << "[ERROR] So dong khong hop le.\n";
            return;
        }
        client.getTop(id, n);
    } else if (cmd == "DELE") {
        if (tokens.size() < 2) {
            std::cout << "Cu phap: DELE <msg_id>\n";
            return;
        }
        int id = 0;
        if (!mailutil::parsePositiveInt(tokens[1], id)) {
            std::cout << "[ERROR] msg_id khong hop le.\n";
            return;
        }
        client.deleteMail(id);
    } else if (cmd == "RSET") {
        client.resetDeleted();
    } else if (cmd == "NOOP") {
        client.sendNoop();
    } else if (cmd == "QUIT" || cmd == "CLOSE") {
        if (client.isConnected()) client.quit();
        else std::cout << "[INFO] Chua co phien ket noi nao.\n";
    } else if (cmd == "FETCHALL") {
        handleFetchAll(tokens);
    } else if (cmd == "LOCAL") {
        client.listLocalMails();
    } else if (cmd == "VIEW") {
        if (tokens.size() < 2) {
            std::cout << "Cu phap: VIEW <local_id|ten_file> [--page n | --all]\n";
            return;
        }
        int page = 1;
        bool show_all = false;
        for (size_t i = 2; i < tokens.size(); ++i) {
            if (tokens[i] == "--all") show_all = true;
            else if (tokens[i] == "--page" && i + 1 < tokens.size()) {
                int p = 1;
                if (mailutil::parsePositiveInt(tokens[++i], p)) page = p;
            }
        }
        client.viewLocalMail(tokens[1], page, show_all);
    } else if (cmd == "EXTRACT") {
        if (tokens.size() < 2) {
            std::cout << "Cu phap: EXTRACT <local_id|ten_file> [thu_muc_dich]\n";
            return;
        }
        std::string dest = (tokens.size() >= 3) ? tokens[2] : "client/Downloads";
        client.extractLocalAttachments(tokens[1], dest);
    } else if (cmd == "SEND") {
        std::string host = "127.0.0.1";
        int port = pop3::DEFAULT_SMTP_PORT;
        if (tokens.size() >= 2) host = tokens[1];
        if (tokens.size() >= 3) {
            int p = 0;
            if (mailutil::parsePositiveInt(tokens[2], p) && p <= 65535) port = p;
        }
        handleSendWizard(host, port);
    } else if (cmd == "SENDFILE") {
        handleSendFileQuick(tokens);
    } else if (cmd == "HELP") {
        printHelp();
    } else if (cmd == "EXIT") {
        if (client.isConnected()) client.quit();
        is_running = false;
    } else {
        std::cout << "[ERROR] Khong ro lenh '" << cmd << "'. Go 'HELP' de xem huong dan.\n";
    }
}
