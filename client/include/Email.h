#ifndef EMAIL_H
#define EMAIL_H

#include <string>

class Email {
private:
    int id;
    std::string raw_content;

public:
    Email(int id, const std::string& content);

    bool saveToFile(const std::string& filepath) const;
    // Luu tep vao thu muc dam bao KHONG trung ten va KHONG ghi de thu cu
    bool saveUniqueToDir(const std::string& dir_path,
                         const std::string& uid,
                         std::string& out_saved_name,
                         std::string& out_full_path) const;

    int getId() const;
    const std::string& getContent() const;
};

#endif // EMAIL_H
