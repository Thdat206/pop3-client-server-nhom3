#include "Base64Mime.h"
#include "protocol_defs.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winerror.h>
#include <direct.h>
#include <conio.h>
#include <io.h>
#include <cstdio>
#include <ctime>
#include <cctype>
#include <sstream>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <algorithm>

namespace mailutil {

static const char B64_TABLE[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string toLower(const std::string& s) {
    std::string r = s;
    for (size_t i = 0; i < r.size(); ++i) {
        r[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(r[i])));
    }
    return r;
}

std::string toUpper(const std::string& s) {
    std::string r = s;
    for (size_t i = 0; i < r.size(); ++i) {
        r[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(r[i])));
    }
    return r;
}

std::string intToStr(long long val) {
    std::ostringstream oss;
    oss << val;
    return oss.str();
}

bool parsePositiveInt(const std::string& s, int& out_val) {
    std::string t = trim(s);
    if (t.empty()) return false;
    long long v = 0;
    for (size_t i = 0; i < t.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(t[i]))) return false;
        v = v * 10 + (t[i] - '0');
        if (v > 2147483647LL) return false;
    }
    if (v <= 0) return false;
    out_val = static_cast<int>(v);
    return true;
}

std::string formatBytes(size_t bytes) {
    std::ostringstream oss;
    oss << bytes << " B";
    if (bytes >= 1024 * 1024) {
        oss << " (" << std::fixed << std::setprecision(2)
            << (static_cast<double>(bytes) / (1024.0 * 1024.0)) << " MB)";
    } else if (bytes >= 1024) {
        oss << " (" << std::fixed << std::setprecision(1)
            << (static_cast<double>(bytes) / 1024.0) << " KB)";
    }
    return oss.str();
}

std::string formatTimestampCompact() {
    std::time_t now = std::time(nullptr);
    std::tm lt;
    std::tm* p = std::localtime(&now);
    if (!p) return "00000000_000000";
    lt = *p;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d_%02d%02d%02d",
                  lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
                  lt.tm_hour, lt.tm_min, lt.tm_sec);
    return std::string(buf);
}

std::string formatDateRFC2822() {
    static const char* days[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
    static const char* months[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    std::time_t now = std::time(nullptr);
    std::tm* p = std::localtime(&now);
    if (!p) return "Sat, 26 Dec 2026 00:00:00 +0700";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s, %02d %s %04d %02d:%02d:%02d +0700",
                  days[p->tm_wday % 7], p->tm_mday, months[p->tm_mon % 12],
                  p->tm_year + 1900, p->tm_hour, p->tm_min, p->tm_sec);
    return std::string(buf);
}

static bool isInputRedirected() {
    HANDLE h = ::GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    return h == INVALID_HANDLE_VALUE || ::GetConsoleMode(h, &mode) == 0;
}

std::string maskInlinePassword(const std::string& line) {
    std::string out = line;
    std::string cmd;
    int token = -1; // Chi so tu hien tai (0 = ten lenh)
    bool in_token = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == ' ' || line[i] == '\t') {
            in_token = false;
            continue;
        }
        if (!in_token) {
            in_token = true;
            ++token;
        }
        if (token == 0) {
            cmd.push_back(line[i]);
            continue;
        }
        std::string c = toUpper(cmd);
        // FETCHALL: tu thu tu co the la cong hoac mat khau, luon che cho an toan
        if ((c == "PASS" && token >= 1) ||
            ((c == "LOGIN" || c == "ADDUSER") && token >= 2) ||
            (c == "FETCHALL" && token == 3)) {
            out[i] = '*';
        }
    }
    return out;
}

bool readCommandLine(const std::string& prompt, std::string& out_line) {
    static std::vector<std::string> history;
    out_line.clear();
    std::cout << prompt << std::flush;
    if (isInputRedirected()) {
        return static_cast<bool>(std::getline(std::cin, out_line));
    }

    size_t pos = history.size();
    while (true) {
        int ch = ::_getch();
        if (ch == 0 || ch == 224) {
            int key = ::_getch();
            bool up = (key == 72), down = (key == 80);
            if ((up && pos > 0) || (down && pos < history.size())) {
                pos = up ? pos - 1 : pos + 1;
                for (size_t i = 0; i < out_line.size(); ++i) std::cout << "\b \b";
                out_line = (pos < history.size()) ? history[pos] : "";
                std::cout << out_line << std::flush;
            }
            continue;
        }
        if (ch == 3) {
            // Ctrl+C: tat ngang nhu mac dinh, khong gui QUIT de Server tu Rollback
            ::ExitProcess(1);
        }
        if (ch == 26 && out_line.empty()) { // Ctrl+Z
            std::cout << "\n" << std::flush;
            return false;
        }
        if (ch == '\r' || ch == '\n') {
            std::cout << "\n" << std::flush;
            // Khong luu vao lich su cac dong co chua mat khau
            if (!out_line.empty() && maskInlinePassword(out_line) == out_line &&
                (history.empty() || history.back() != out_line)) {
                history.push_back(out_line);
            }
            return true;
        }
        if (ch == '\b' || ch == 127) {
            if (!out_line.empty()) {
                out_line.erase(out_line.size() - 1);
                std::cout << "\b \b" << std::flush;
            }
            continue;
        }
        if (ch == '\t') ch = ' ';
        if (ch >= 32) {
            out_line.push_back(static_cast<char>(ch));
            std::string shown = maskInlinePassword(out_line);
            std::cout << shown[shown.size() - 1] << std::flush;
        }
    }
}

std::string readPasswordMasked(const std::string& prompt) {
    std::cout << prompt << std::flush;
    if (isInputRedirected()) {
        std::string line;
        std::getline(std::cin, line);
        return trim(line);
    }

    std::string pass;
    while (true) {
        int ch = ::_getch();
        if (ch == 0 || ch == 224) {
            // Bo qua phim dac biet (mui ten, F1-F12...)
            (void)::_getch();
            continue;
        }
        if (ch == '\r' || ch == '\n') {
            std::cout << "\n" << std::flush;
            break;
        }
        if (ch == 3) { // Ctrl+C
            std::cout << "^C\n" << std::flush;
            pass.clear();
            break;
        }
        if (ch == '\b' || ch == 127) { // Backspace
            if (!pass.empty()) {
                pass.erase(pass.size() - 1);
                std::cout << "\b \b" << std::flush;
            }
            continue;
        }
        if (ch >= 32 && ch <= 126) {
            pass.push_back(static_cast<char>(ch));
            std::cout << '*' << std::flush;
        }
    }
    return pass;
}

std::string getBaseName(const std::string& path) {
    size_t p1 = path.find_last_of("/\\");
    if (p1 == std::string::npos) return path;
    return path.substr(p1 + 1);
}

std::string sanitizeFilename(const std::string& name) {
    std::string base = getBaseName(trim(name));
    std::string out;
    for (size_t i = 0; i < base.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(base[i]);
        if (c < 32 || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            out.push_back('_');
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    // Chan ".." hoac ten rong
    while (out.find("..") != std::string::npos) {
        size_t p = out.find("..");
        out.replace(p, 2, "__");
    }
    if (out.empty() || out == ".") out = "file";
    return out;
}

bool fileExists(const std::string& path) {
    DWORD attr = ::GetFileAttributesA(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

void ensureDirRecursive(const std::string& dir_path) {
    if (dir_path.empty()) return;
    std::string current;
    for (size_t i = 0; i < dir_path.size(); ++i) {
        char c = dir_path[i];
        current.push_back(c);
        if (c == '/' || c == '\\') {
            if (current.size() > 1 && current[current.size() - 2] != ':') {
                ::_mkdir(current.c_str());
            }
        }
    }
    ::_mkdir(current.c_str());
}

bool readFileBinary(const std::string& path, std::vector<unsigned char>& out_bytes) {
    out_bytes.clear();
    std::ifstream ifs(path.c_str(), std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) return false;
    std::streamsize sz = ifs.tellg();
    if (sz < 0) return false;
    ifs.seekg(0, std::ios::beg);
    out_bytes.resize(static_cast<size_t>(sz));
    if (sz > 0) {
        if (!ifs.read(reinterpret_cast<char*>(&out_bytes[0]), sz)) {
            out_bytes.clear();
            return false;
        }
    }
    return true;
}

bool writeFileBinary(const std::string& path, const std::vector<unsigned char>& bytes) {
    std::ofstream ofs(path.c_str(), std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    if (!bytes.empty()) {
        ofs.write(reinterpret_cast<const char*>(&bytes[0]), static_cast<std::streamsize>(bytes.size()));
    }
    return ofs.good();
}

bool writeFileUnique(const std::string& dir_path,
                     const std::string& stem,
                     const std::string& ext,
                     const std::string& content,
                     std::string& out_saved_name,
                     std::string& out_full_path) {
    ensureDirRecursive(dir_path);
    std::string clean_stem = sanitizeFilename(stem);
    std::string clean_ext = ext;
    if (!clean_ext.empty() && clean_ext[0] != '.') clean_ext = "." + clean_ext;

    for (int attempt = 0; attempt < 10000; ++attempt) {
        std::string name = (attempt == 0)
            ? (clean_stem + clean_ext)
            : (clean_stem + "_" + intToStr(attempt) + clean_ext);
        std::string full = dir_path;
        if (!full.empty() && full[full.size() - 1] != '/' && full[full.size() - 1] != '\\') {
            full.push_back('/');
        }
        full += name;

        // CREATE_NEW bao dam nguyen tu: that bai neu file da ton tai -> khong bao gio ghi de
        HANDLE h = ::CreateFileA(full.c_str(), GENERIC_WRITE, 0, nullptr,
                                 CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            DWORD err = ::GetLastError();
            if (err == ERROR_FILE_EXISTS || err == ERROR_ALREADY_EXISTS) {
                continue;
            }
            return false;
        }

        size_t total = 0;
        bool ok = true;
        while (total < content.size()) {
            size_t rem = content.size() - total;
            DWORD chunk = (rem > 65536) ? 65536 : static_cast<DWORD>(rem);
            DWORD written = 0;
            if (!::WriteFile(h, content.data() + total, chunk, &written, nullptr) || written == 0) {
                ok = false;
                break;
            }
            total += written;
        }
        ::CloseHandle(h);
        if (!ok) {
            ::DeleteFileA(full.c_str());
            return false;
        }
        out_saved_name = name;
        out_full_path = full;
        return true;
    }
    return false;
}

std::string base64Encode(const std::vector<unsigned char>& data, bool wrap_76) {
    if (data.empty()) return "";
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4 + (wrap_76 ? (data.size() / 57) * 2 + 4 : 0));

    int line_len = 0;
    for (size_t idx = 0; idx < data.size(); idx += 3) {
        size_t rem = data.size() - idx;
        unsigned int triple = static_cast<unsigned int>(data[idx]) << 16;
        if (rem > 1) triple |= static_cast<unsigned int>(data[idx + 1]) << 8;
        if (rem > 2) triple |= static_cast<unsigned int>(data[idx + 2]);

        char enc[4];
        enc[0] = B64_TABLE[(triple >> 18) & 0x3F];
        enc[1] = B64_TABLE[(triple >> 12) & 0x3F];
        enc[2] = (rem > 1) ? B64_TABLE[(triple >> 6) & 0x3F] : '=';
        enc[3] = (rem > 2) ? B64_TABLE[triple & 0x3F] : '=';

        for (int k = 0; k < 4; ++k) {
            out.push_back(enc[k]);
            if (wrap_76) {
                ++line_len;
                if (line_len == 76 && (idx + 3 < data.size() || k < 3)) {
                    out += "\r\n";
                    line_len = 0;
                }
            }
        }
    }
    return out;
}

static int b64CharVal(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

bool base64Decode(const std::string& encoded, std::vector<unsigned char>& out_data) {
    out_data.clear();
    out_data.reserve((encoded.size() / 4) * 3);
    int val = 0;
    int valb = -8;
    for (size_t i = 0; i < encoded.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(encoded[i]);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == '=') break;
        int d = b64CharVal(c);
        if (d < 0) return false;
        val = (val << 6) + d;
        valb += 6;
        if (valb >= 0) {
            out_data.push_back(static_cast<unsigned char>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return true;
}

std::string detectMimeType(const std::string& filename) {
    size_t dot = filename.find_last_of('.');
    if (dot == std::string::npos) return "application/octet-stream";
    std::string ext = toLower(filename.substr(dot));
    if (ext == ".txt" || ext == ".log" || ext == ".md" || ext == ".cpp" ||
        ext == ".c" || ext == ".h" || ext == ".hpp" || ext == ".py" || ext == ".java")
        return "text/plain";
    if (ext == ".csv") return "text/csv";
    if (ext == ".html" || ext == ".htm") return "text/html";
    if (ext == ".json") return "application/json";
    if (ext == ".xml") return "application/xml";
    if (ext == ".pdf") return "application/pdf";
    if (ext == ".zip") return "application/zip";
    if (ext == ".rar") return "application/x-rar-compressed";
    if (ext == ".doc") return "application/msword";
    if (ext == ".docx") return "application/vnd.openxmlformats-officedocument.wordprocessingml.document";
    if (ext == ".xls") return "application/vnd.ms-excel";
    if (ext == ".xlsx") return "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    return "application/octet-stream";
}

static std::string normalizeToCrlf(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 32);
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r') {
            if (i + 1 < s.size() && s[i + 1] == '\n') ++i;
            out += "\r\n";
        } else if (s[i] == '\n') {
            out += "\r\n";
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

bool buildMimeEmail(const std::string& from,
                    const std::string& to,
                    const std::string& subject,
                    const std::string& body,
                    const std::vector<std::string>& attachment_paths,
                    std::string& out_raw_eml,
                    std::string& out_err) {
    std::ostringstream oss;
    oss << "From: " << from << "\r\n";
    oss << "To: " << to << "\r\n";
    oss << "Subject: " << subject << "\r\n";
    oss << "Date: " << formatDateRFC2822() << "\r\n";
    oss << "MIME-Version: 1.0\r\n";

    std::string norm_body = normalizeToCrlf(body);

    if (attachment_paths.empty()) {
        oss << "Content-Type: text/plain; charset=\"utf-8\"\r\n";
        oss << "Content-Transfer-Encoding: 8bit\r\n\r\n";
        oss << norm_body;
        if (norm_body.size() < 2 || norm_body.substr(norm_body.size() - 2) != "\r\n") {
            oss << "\r\n";
        }
        out_raw_eml = oss.str();
        return true;
    }

    std::string boundary = "----=_POP3SMTP_" + formatTimestampCompact() + "_" +
                           intToStr(static_cast<long long>(::GetTickCount()));
    oss << "Content-Type: multipart/mixed; boundary=\"" << boundary << "\"\r\n\r\n";
    oss << "This is a multi-part message in MIME format.\r\n\r\n";

    // Phan van ban chinh
    oss << "--" << boundary << "\r\n";
    oss << "Content-Type: text/plain; charset=\"utf-8\"\r\n";
    oss << "Content-Transfer-Encoding: 8bit\r\n\r\n";
    oss << norm_body << "\r\n\r\n";

    size_t total_raw = 0;
    for (size_t i = 0; i < attachment_paths.size(); ++i) {
        const std::string& path = attachment_paths[i];
        std::vector<unsigned char> raw_bytes;
        if (!readFileBinary(path, raw_bytes)) {
            out_err = "Khong doc duoc tep dinh kem: " + path;
            return false;
        }
        if (raw_bytes.size() > pop3::MAX_ATTACHMENT_BYTES) {
            out_err = "Tep dinh kem vuot qua gioi han 15 MB: " + path;
            return false;
        }
        total_raw += raw_bytes.size();
        if (total_raw > pop3::MAX_ATTACHMENT_BYTES) {
            out_err = "Tong dung luong tep dinh kem vuot qua 15 MB.";
            return false;
        }

        std::string safe_name = sanitizeFilename(path);
        std::string mime = detectMimeType(safe_name);
        std::string b64 = base64Encode(raw_bytes, true);

        oss << "--" << boundary << "\r\n";
        oss << "Content-Type: " << mime << "; name=\"" << safe_name << "\"\r\n";
        oss << "Content-Transfer-Encoding: base64\r\n";
        oss << "Content-Disposition: attachment; filename=\"" << safe_name << "\"\r\n\r\n";
        oss << b64 << "\r\n\r\n";
    }

    oss << "--" << boundary << "--\r\n";
    out_raw_eml = oss.str();
    return true;
}

static std::string extractHeaderParam(const std::string& header_val, const std::string& param_name) {
    std::string lower_val = toLower(header_val);
    std::string key = toLower(param_name) + "=";
    size_t pos = lower_val.find(key);
    if (pos == std::string::npos) return "";
    pos += key.size();
    while (pos < header_val.size() && (header_val[pos] == ' ' || header_val[pos] == '\t')) ++pos;
    if (pos >= header_val.size()) return "";
    if (header_val[pos] == '"') {
        ++pos;
        size_t end = header_val.find('"', pos);
        if (end == std::string::npos) return header_val.substr(pos);
        return header_val.substr(pos, end - pos);
    }
    size_t end = header_val.find_first_of("; \r\n", pos);
    if (end == std::string::npos) return header_val.substr(pos);
    return header_val.substr(pos, end - pos);
}

static void parseHeaderBlock(const std::string& block, std::map<std::string, std::string>& out_headers) {
    std::istringstream iss(block);
    std::string line;
    std::string last_key;
    while (std::getline(iss, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        if (line.empty()) continue;
        if ((line[0] == ' ' || line[0] == '\t') && !last_key.empty()) {
            out_headers[last_key] += " " + trim(line);
            continue;
        }
        size_t colon = line.find(':');
        if (colon != std::string::npos) {
            std::string k = toLower(trim(line.substr(0, colon)));
            std::string v = trim(line.substr(colon + 1));
            out_headers[k] = v;
            last_key = k;
        }
    }
}

ParsedEmail parseEmail(const std::string& raw_eml) {
    ParsedEmail res;
    std::string norm = normalizeToCrlf(raw_eml);

    size_t sep = norm.find("\r\n\r\n");
    std::string hdr_block = (sep == std::string::npos) ? norm : norm.substr(0, sep);
    std::string body_block = (sep == std::string::npos) ? "" : norm.substr(sep + 4);

    parseHeaderBlock(hdr_block, res.headers);

    std::string ct = res.headers.count("content-type") ? res.headers["content-type"] : "";
    std::string boundary = extractHeaderParam(ct, "boundary");
    if (boundary.empty() || toLower(ct).find("multipart/") == std::string::npos) {
        res.text_body = body_block;
        return res;
    }

    res.is_multipart = true;
    std::string delim = "--" + boundary;
    std::string end_delim = "--" + boundary + "--";

    size_t pos = body_block.find(delim);
    while (pos != std::string::npos) {
        if (body_block.compare(pos, end_delim.size(), end_delim) == 0) break;
        pos += delim.size();
        if (pos + 2 <= body_block.size() && body_block.substr(pos, 2) == "\r\n") pos += 2;

        size_t next = body_block.find("\r\n" + delim, pos);
        if (next == std::string::npos) next = body_block.find(delim, pos);
        if (next == std::string::npos) break;

        std::string part = body_block.substr(pos, next - pos);
        size_t psep = part.find("\r\n\r\n");
        if (psep != std::string::npos) {
            std::map<std::string, std::string> ph;
            parseHeaderBlock(part.substr(0, psep), ph);
            std::string pbody = part.substr(psep + 4);

            std::string p_ct = ph.count("content-type") ? ph["content-type"] : "text/plain";
            std::string p_cd = ph.count("content-disposition") ? ph["content-disposition"] : "";
            std::string p_te = ph.count("content-transfer-encoding") ? toLower(ph["content-transfer-encoding"]) : "";
            std::string fname = extractHeaderParam(p_cd, "filename");
            if (fname.empty()) fname = extractHeaderParam(p_ct, "name");

            if (!fname.empty() || toLower(p_cd).find("attachment") != std::string::npos) {
                AttachmentPart att;
                att.filename = fname.empty() ? ("attachment_" + intToStr(static_cast<long long>(res.attachments.size() + 1))) : fname;
                size_t semi = p_ct.find(';');
                att.content_type = trim(semi == std::string::npos ? p_ct : p_ct.substr(0, semi));
                att.base64_data = pbody;
                std::vector<unsigned char> decoded;
                if (p_te.find("base64") != std::string::npos && base64Decode(pbody, decoded)) {
                    att.decoded_size = decoded.size();
                } else {
                    att.decoded_size = pbody.size();
                }
                res.attachments.push_back(att);
            } else if (toLower(p_ct).find("text/plain") != std::string::npos && res.text_body.empty()) {
                res.text_body = pbody;
            }
        }
        pos = body_block.find(delim, next);
    }
    return res;
}

int extractAttachments(const std::string& raw_eml,
                       const std::string& dest_dir,
                       std::vector<std::string>& out_saved_paths) {
    out_saved_paths.clear();
    ParsedEmail em = parseEmail(raw_eml);
    if (em.attachments.empty()) return 0;

    ensureDirRecursive(dest_dir);
    int saved = 0;
    for (size_t i = 0; i < em.attachments.size(); ++i) {
        const AttachmentPart& att = em.attachments[i];
        std::vector<unsigned char> bytes;
        if (!base64Decode(att.base64_data, bytes)) {
            // Neu khong phai base64, luu raw bytes
            bytes.assign(att.base64_data.begin(), att.base64_data.end());
        }
        std::string safe = sanitizeFilename(att.filename);
        size_t dot = safe.find_last_of('.');
        std::string stem = (dot == std::string::npos) ? safe : safe.substr(0, dot);
        std::string ext = (dot == std::string::npos) ? "" : safe.substr(dot);

        std::string saved_name, full_path;
        std::string raw_str(bytes.begin(), bytes.end());
        if (writeFileUnique(dest_dir, stem, ext, raw_str, saved_name, full_path)) {
            out_saved_paths.push_back(full_path);
            ++saved;
        }
    }
    return saved;
}

static std::string sanitizeConsoleLine(const std::string& line, int max_width, bool& was_truncated) {
    std::string clean;
    clean.reserve(line.size());
    for (size_t i = 0; i < line.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(line[i]);
        if (c == '\t') {
            clean += "    ";
        } else if (c < 32 || c == 127) {
            clean.push_back('.'); // Chan ky tu dieu khien/chuong/escape lam vo man hinh
        } else {
            clean.push_back(static_cast<char>(c));
        }
    }
    if (max_width > 0 && static_cast<int>(clean.size()) > max_width) {
        was_truncated = true;
        return clean.substr(0, static_cast<size_t>(max_width)) + "... [da cat ngang]";
    }
    return clean;
}

void printEmailSafe(const std::string& raw_eml, int page_num, int lines_per_page, bool show_all) {
    ParsedEmail em = parseEmail(raw_eml);
    if (page_num < 1) page_num = 1;
    if (lines_per_page < 5) lines_per_page = 25;

    std::cout << "====================================================================\n";
    if (em.headers.count("from"))    std::cout << "From    : " << em.headers["from"] << "\n";
    if (em.headers.count("to"))      std::cout << "To      : " << em.headers["to"] << "\n";
    if (em.headers.count("subject")) std::cout << "Subject : " << em.headers["subject"] << "\n";
    if (em.headers.count("date"))    std::cout << "Date    : " << em.headers["date"] << "\n";
    std::cout << "Tong kt : " << formatBytes(raw_eml.size()) << "\n";
    std::cout << "--------------------------------------------------------------------\n";

    // Tach dong van ban
    std::vector<std::string> lines;
    std::istringstream iss(em.text_body);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        lines.push_back(line);
    }

    int total_lines = static_cast<int>(lines.size());
    int start_idx = show_all ? 0 : (page_num - 1) * lines_per_page;
    int end_idx = show_all ? total_lines : (std::min)(total_lines, start_idx + lines_per_page);
    int total_pages = (total_lines == 0) ? 1 : ((total_lines + lines_per_page - 1) / lines_per_page);

    bool any_trunc = false;
    size_t printed_chars = 0;
    for (int i = start_idx; i < end_idx; ++i) {
        std::string safe = sanitizeConsoleLine(lines[i], pop3::SAFE_PREVIEW_MAX_LINE_WIDTH, any_trunc);
        if (!show_all && printed_chars + safe.size() > pop3::SAFE_PREVIEW_MAX_CHARS) {
            std::cout << "\n[... Noi dung vuot gioi han hien thi " << pop3::SAFE_PREVIEW_MAX_CHARS
                      << " ky tu — da dung in de tranh tran man hinh ...]\n";
            any_trunc = true;
            break;
        }
        std::cout << safe << "\n";
        printed_chars += safe.size();
    }

    if (!show_all && (end_idx < total_lines || total_pages > 1)) {
        std::cout << "\n[Trang " << page_num << "/" << total_pages
                  << " | Tong " << total_lines << " dong van ban"
                  << " | Dung: VIEW <id> --page " << (page_num < total_pages ? page_num + 1 : 1)
                  << " hoac VIEW <id> --all]\n";
    } else if (any_trunc) {
        std::cout << "[Luu y: Mot so dong dai da duoc rut gon de tranh tran man hinh.]\n";
    }

    if (!em.attachments.empty()) {
        std::cout << "--------------------------------------------------------------------\n";
        std::cout << "[TEP DINH KEM / ATTACHMENTS] (" << em.attachments.size() << " tep - DA AN noi dung Base64):\n";
        for (size_t i = 0; i < em.attachments.size(); ++i) {
            const AttachmentPart& att = em.attachments[i];
            std::cout << "  " << (i + 1) << ". " << att.filename
                      << " | Loai: " << att.content_type
                      << " | Kich thuoc goc: " << formatBytes(att.decoded_size)
                      << " | Base64: " << formatBytes(att.base64_data.size()) << "\n";
        }
        std::cout << "  -> Dung lenh 'EXTRACT <id_hoac_ten_file> [thu_muc_dich]' de luu tep an toan.\n";
    }
    std::cout << "====================================================================\n";
}

std::string byteStuffing(const std::string& content) {
    std::string out;
    out.reserve(content.size() + 64);
    bool at_line_start = true;
    for (size_t i = 0; i < content.size(); ++i) {
        char c = content[i];
        if (at_line_start && c == '.') {
            out.push_back('.');
        }
        if (c == '\r') {
            if (i + 1 < content.size() && content[i + 1] == '\n') {
                ++i;
            }
            out += "\r\n";
            at_line_start = true;
        } else if (c == '\n') {
            out += "\r\n";
            at_line_start = true;
        } else {
            out.push_back(c);
            at_line_start = false;
        }
    }
    if (!out.empty() && (out.size() < 2 || out.substr(out.size() - 2) != "\r\n")) {
        out += "\r\n";
    }
    return out;
}

std::string byteUnstuffingLine(const std::string& line) {
    if (line.size() >= 1 && line[0] == '.') {
        return line.substr(1);
    }
    return line;
}

} // namespace mailutil
