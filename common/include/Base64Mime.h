#ifndef BASE64_MIME_H
#define BASE64_MIME_H

#include <string>
#include <vector>
#include <map>

struct AttachmentPart {
    std::string filename;
    std::string content_type;
    std::string base64_data;
    size_t decoded_size;
};

struct ParsedEmail {
    std::map<std::string, std::string> headers; // khoa chu thuong (from, to, subject, date, content-type...)
    std::string text_body;
    std::vector<AttachmentPart> attachments;
    bool is_multipart;

    ParsedEmail() : is_multipart(false) {}
};

namespace mailutil {

// Tien ich chuoi & so (tuong thich MinGW 32-bit GCC 6.3.0)
std::string trim(const std::string& s);
std::string toLower(const std::string& s);
std::string toUpper(const std::string& s);
std::string intToStr(long long val);
bool parsePositiveInt(const std::string& s, int& out_val);
std::string formatBytes(size_t bytes);
std::string formatTimestampCompact();
std::string formatDateRFC2822();

// Nhap mat khau an duoi dang dau '*' (Windows console _getch, fallback getline khi redirect)
std::string readPasswordMasked(const std::string& prompt);

// Thay mat khau go lien trong dong lenh (LOGIN, PASS, FETCHALL, ADDUSER) bang dau '*'
std::string maskInlinePassword(const std::string& line);
// Doc mot dong lenh tung phim, che mat khau go lien; phim len/xuong de goi lai lenh cu.
// Tra ve false khi het dau vao (Ctrl+Z hoac EOF)
bool readCommandLine(const std::string& prompt, std::string& out_line);

// Tien ich tep & thu muc (tuong thich Win32 / C++11 khong can std::filesystem)
std::string getBaseName(const std::string& path);
std::string sanitizeFilename(const std::string& name);
bool fileExists(const std::string& path);
void ensureDirRecursive(const std::string& dir_path);
bool readFileBinary(const std::string& path, std::vector<unsigned char>& out_bytes);
bool writeFileBinary(const std::string& path, const std::vector<unsigned char>& bytes);

// Ghi tep bao dam KHONG TRUNG TEN / KHONG GHI DE (dung CreateFileA CREATE_NEW)
bool writeFileUnique(const std::string& dir_path,
                     const std::string& stem,
                     const std::string& ext,
                     const std::string& content,
                     std::string& out_saved_name,
                     std::string& out_full_path);

// Ma hoa / giai ma Base64 & MIME
std::string base64Encode(const std::vector<unsigned char>& data, bool wrap_76 = true);
bool base64Decode(const std::string& encoded, std::vector<unsigned char>& out_data);
std::string detectMimeType(const std::string& filename);

// Xay dung email RFC 5322 / MIME multipart/mixed co ho tro dinh kem tep bat ky
bool buildMimeEmail(const std::string& from,
                    const std::string& to,
                    const std::string& subject,
                    const std::string& body,
                    const std::vector<std::string>& attachment_paths,
                    std::string& out_raw_eml,
                    std::string& out_err);

// Tach header, body van ban va danh sach tep dinh kem
ParsedEmail parseEmail(const std::string& raw_eml);

// Giai ma & luu tat ca tep dinh kem ra thu muc dich (khong ghi de tep cu)
int extractAttachments(const std::string& raw_eml,
                       const std::string& dest_dir,
                       std::vector<std::string>& out_saved_paths);

// Hien thi noi dung email an toan (chong tran man hinh, an Base64, ho tro phan trang)
void printEmailSafe(const std::string& raw_eml,
                    int page_num = 1,
                    int lines_per_page = 25,
                    bool show_all = false);

// Byte-stuffing / unstuffing (RFC 1939 & RFC 5321)
std::string byteStuffing(const std::string& content);
std::string byteUnstuffingLine(const std::string& line);

} // namespace mailutil

#endif // BASE64_MIME_H
