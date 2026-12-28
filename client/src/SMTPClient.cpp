#include "SMTPClient.h"
#include "Base64Mime.h"
#include <iostream>

bool SMTPClient::expectCode(TcpSocket& sock, const std::string& prefix, std::string& out_resp) {
    out_resp.clear();
    std::string line;
    while (sock.recvLine(line)) {
        out_resp = line;
        // Phan hoi da dong SMTP dang "250-..." cho den dong cuoi "250 ..."
        if (line.size() >= 4 && line[3] == '-') continue;
        break;
    }
    if (out_resp.empty()) return false;
    return out_resp.rfind(prefix, 0) == 0;
}

bool SMTPClient::sendMail(const std::string& host,
                          int port,
                          const std::string& from,
                          const std::string& to,
                          const std::string& subject,
                          const std::string& body,
                          const std::vector<std::string>& attachment_paths,
                          std::string& out_err) {
    std::string raw_eml;
    if (!mailutil::buildMimeEmail(from, to, subject, body, attachment_paths, raw_eml, out_err)) {
        return false;
    }

    TcpSocket sock;
    if (!sock.connectServer(host, port)) {
        out_err = "Khong ket noi duoc toi SMTP Server " + host + ":" + mailutil::intToStr(port);
        return false;
    }

    std::string resp;
    if (!expectCode(sock, "220", resp)) {
        out_err = "Greeting SMTP khong hop le: " + resp;
        return false;
    }

    sock.sendData("EHLO client.local\r\n");
    if (!expectCode(sock, "250", resp)) {
        out_err = "EHLO that bai: " + resp;
        return false;
    }

    sock.sendData("MAIL FROM:<" + mailutil::trim(from) + ">\r\n");
    if (!expectCode(sock, "250", resp)) {
        out_err = "MAIL FROM bi tu choi: " + resp;
        return false;
    }

    sock.sendData("RCPT TO:<" + mailutil::trim(to) + ">\r\n");
    if (!expectCode(sock, "250", resp)) {
        out_err = "RCPT TO bi tu choi: " + resp;
        return false;
    }

    sock.sendData("DATA\r\n");
    if (!expectCode(sock, "354", resp)) {
        out_err = "DATA bi tu choi: " + resp;
        return false;
    }

    std::string stuffed = mailutil::byteStuffing(raw_eml);
    if (sock.sendData(stuffed) < 0 || sock.sendData(".\r\n") < 0) {
        out_err = "Loi truyen du lieu email qua TCP.";
        return false;
    }

    if (!expectCode(sock, "250", resp)) {
        out_err = "Server khong chap nhan thu: " + resp;
        return false;
    }

    sock.sendData("QUIT\r\n");
    expectCode(sock, "221", resp);
    sock.closeSocket();

    std::cout << "[SMTP OK] Da gui email toi '" << to << "' (tong kich thuoc: "
              << mailutil::formatBytes(raw_eml.size()) << ", tep dinh kem: "
              << attachment_paths.size() << ").\n";
    return true;
}
