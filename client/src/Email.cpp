#include "Email.h"
#include "Base64Mime.h"
#include <fstream>

Email::Email(int mail_id, const std::string& content)
    : id(mail_id), raw_content(content) {}

bool Email::saveToFile(const std::string& filepath) const {
    std::ofstream ofs(filepath.c_str(), std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    ofs.write(raw_content.data(), static_cast<std::streamsize>(raw_content.size()));
    return ofs.good();
}

bool Email::saveUniqueToDir(const std::string& dir_path,
                            const std::string& uid,
                            std::string& out_saved_name,
                            std::string& out_full_path) const {
    std::string clean_uid = uid.empty() ? "nouid" : mailutil::sanitizeFilename(uid);
    if (clean_uid.size() > 32) clean_uid = clean_uid.substr(0, 32);
    std::string stem = mailutil::formatTimestampCompact() + "_msg" +
                       mailutil::intToStr(id) + "_" + clean_uid;
    return mailutil::writeFileUnique(dir_path, stem, ".eml", raw_content,
                                     out_saved_name, out_full_path);
}

int Email::getId() const {
    return id;
}

const std::string& Email::getContent() const {
    return raw_content;
}
