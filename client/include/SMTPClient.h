#ifndef SMTP_CLIENT_H
#define SMTP_CLIENT_H

#include "TcpSocket.h"
#include "protocol_defs.h"
#include <string>
#include <vector>

class SMTPClient {
private:
    bool expectCode(TcpSocket& sock, const std::string& prefix, std::string& out_resp);

public:
    bool sendMail(const std::string& host,
                  int port,
                  const std::string& from,
                  const std::string& to,
                  const std::string& subject,
                  const std::string& body,
                  const std::vector<std::string>& attachment_paths,
                  std::string& out_err);
};

#endif // SMTP_CLIENT_H
