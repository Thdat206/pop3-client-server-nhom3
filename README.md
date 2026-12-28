# POP3 & SMTP Client-Server (C++ / Winsock2)

Đồ án môn **Lập trình hệ thống mạng** — Hệ thống **POP3 Server / Client** (chuẩn **RFC 1939**) tích hợp **SMTP Server / Client** (chuẩn **RFC 5321**), xây dựng bằng **C++11** và **Winsock2** trên Windows (MinGW).

Dự án đáp ứng đầy đủ các chức năng cốt lõi và các yêu cầu mở rộng/tối ưu khi demo:

* **Giấu mật khẩu bằng dấu `*`** khi nhập trên console (`PASS`, `LOGIN`, `FETCHALL`, `adduser`), kể cả khi gõ liền mật khẩu trên dòng lệnh.
* **Gửi/nhận email đính kèm tệp** theo chuẩn **MIME `multipart/mixed` + Base64** (ngắt dòng 76 ký tự).
* **Chống tràn màn hình console** khi xem email chứa tệp đính kèm hoặc nội dung dài.
* **Chống ghi đè và không làm mất thư cũ** qua nhiều đợt tải thư (`local_id` tăng dần, `CREATE_NEW`, đối chiếu `UIDL`).
* **Đa luồng an toàn**, khóa độc quyền hộp thư theo từng tài khoản, tự động **Rollback** khi rớt mạng đột ngột hoặc timeout.

---

## 1. Kiến trúc & Thiết kế tổng thể

Hệ thống hoạt động theo mô hình **Client–Server** với kiến trúc **Master–Slave đa luồng** phía Server:

```text
                       ┌─────────────────────────────────────────────┐
                       │           pop3_server.exe (Server)          │
                       │                                             │
  ┌──────────────┐     │  ┌─────────────────┐   ┌─────────────────┐  │
  │ pop3_client  │─────┼─►│ POP3Server      │   │ SMTPServer      │  │
  │  (Client 1)  │:110 │  │ (Accept Thread) │   │ (Accept Thread) │  │
  └──────────────┘     │  └────────┬────────┘   └────────┬────────┘  │
                       │           │ CreateThread        │           │
  ┌──────────────┐     │           ▼                     ▼           │
  │ pop3_client  │─────┼─►┌─────────────────┐   ┌─────────────────┐  │
  │  (Client 2)  │:25  │  │ POP3Session     │   │ SMTP Session    │  │
  └──────────────┘     │  │ (FSM 3 pha)     │   │ (EHLO/MAIL/DATA)│  │
                       │  └────────┬────────┘   └────────┬────────┘  │
                       │           │                     │           │
                       │           ▼                     ▼           │
                       │  ┌───────────────────────────────────────┐  │
                       │  │          POP3ServerConfig             │  │
                       │  │  • accounts (config.txt)              │  │
                       │  │  • locked_mailboxes (CRITICAL_SECTION)│  │
                       │  │  • .uidl_map (UID bền vững)           │  │
                       │  │  • mailboxes/<user>/*.eml             │  │
                       │  └───────────────────────────────────────┘  │
                       └─────────────────────────────────────────────┘
```

### Các cơ chế cốt lõi

1. **Máy trạng thái POP3 (FSM 3 pha — RFC 1939):**
   * `AUTHORIZATION`: Chỉ chấp nhận `USER`, `PASS`, `QUIT`. Các lệnh truy xuất hộp thư trả `-ERR`.
   * `TRANSACTION`: Sau khi xác thực và khóa hộp thư thành công, tạo **snapshot danh sách thư `1..N`** cố định cho phiên hiện tại. Hỗ trợ `STAT`, `LIST`, `UIDL`, `TOP`, `RETR`, `DELE`, `RSET`, `NOOP`, `QUIT`.
   * `UPDATE`: Chỉ kích hoạt khi Client gửi lệnh `QUIT` hợp lệ — thực hiện xóa vật lý các thư đã đánh dấu `DELE` và giải phóng khóa hộp thư.
2. **Đa luồng & Khóa độc quyền hộp thư:**
   * Mỗi kết nối đến được phục vụ trên một luồng riêng (`CreateThread`).
   * Sử dụng `CRITICAL_SECTION` bọc khóa vùng găng khi truy cập `locked_mailboxes` và tệp ánh xạ `.uidl_map`.
   * Nếu 2 Client cùng đăng nhập 1 tài khoản, Client thứ 2 nhận `-ERR Mailbox locked by another session` và có thể đăng nhập tài khoản khác bình thường.
3. **Rollback an toàn khi mất kết nối / Timeout:**
   * Mọi lệnh `DELE` chỉ đánh dấu xóa logic trên bộ nhớ phiên.
   * Nếu Client đóng nóng cửa sổ (`Ctrl + C` hoặc tắt terminal), hoặc đứt mạng, destructor của phiên tự động **hủy các đánh dấu xóa (Rollback)** và nhả khóa hộp thư.
4. **Byte-Stuffing & Unstuffing (RFC 1939 / RFC 5321):**
   * Mọi dòng dữ liệu bắt đầu bằng dấu chấm `.` trong thân email được chèn thêm một dấu `.` (`..`) khi gửi và loại bỏ khi nhận để không bị nhầm với dòng kết thúc `.\r\n`.
5. **Chống lưu email cắt cụt:**
   * Cả `SMTPServer` (lúc nhận `DATA`) và `POP3Client` (lúc nhận `RETR`/`TOP`/`LIST`/`UIDL`) đều kiểm tra cờ kết thúc **`got_terminator`** (phải nhận đúng dòng `"."`). Nếu kết nối đứt giữa chừng, hệ thống hủy bỏ ngay, không ghi tệp `.eml` lỗi và không ghi chỉ mục.
6. **Chống tràn màn hình console (`mailutil::printEmailSafe`):**
   * Ẩn toàn bộ dữ liệu Base64 thô, chỉ hiển thị bảng metadata tệp đính kèm (tên tệp, MIME type, kích thước gốc, kích thước Base64 và gợi ý lệnh `EXTRACT`).
   * Lọc bỏ ký tự điều khiển (`< 32` và `127`), giới hạn độ rộng tối đa **120 ký tự/dòng**, phân trang **25 dòng/trang**, và hỗ trợ `TOP <msg_id> <n>`.
7. **Chống ghi đè & lưu trữ cục bộ an toàn:**
   * **Server:** Tách snapshot `1..N` theo phiên, lưu thư SMTP mới bằng `mail_<timestamp>_<seq>.eml` với `CreateFileA(..., CREATE_NEW, ...)`.
   * **Client:** Tách thư mục theo người dùng `client/Inbox/<user>/`, lưu tệp dạng `<timestamp>_msg<id>_<uid>.eml` qua `CREATE_NEW`, đánh chỉ mục `local_id` tăng dần trong `.mail_index.tsv`. Khi chạy `FETCHALL`, hệ thống đối chiếu **UIDL** để bỏ qua thư đã tải (`[SKIP]`).

---

## 2. Cấu trúc mã nguồn

```text
pop3_project/
├── .vscode/
│   └── tasks.json                  # Cấu hình build nhanh trên VS Code (Ctrl + Shift + B)
├── common/
│   ├── include/
│   │   ├── protocol_defs.h         # Hằng số giao thức POP3/SMTP, giới hạn kích thước
│   │   ├── TcpSocket.h             # Wrapper TCP Client Socket (Winsock2)
│   │   ├── TcpServerSocket.h       # Wrapper TCP Server Socket (bind/listen/accept)
│   │   └── Base64Mime.h            # Khai báo tiện ích mailutil::*
│   └── src/
│       ├── TcpSocket.cpp           # ensureWinsockInit(), sendData(), recvLine(), timeout
│       ├── TcpServerSocket.cpp     # Khởi tạo socket lắng nghe đa kết nối
│       └── Base64Mime.cpp          # Base64, MIME parser/builder, ẩn mật khẩu, in an toàn
├── server/
│   ├── include/
│   │   ├── POP3SessionInfo.h       # Cấu trúc snapshot thư, trạng thái phiên
│   │   ├── POP3ServerConfig.h      # Quản lý tài khoản, khóa hộp thư, .uidl_map
│   │   ├── POP3Session.h           # Xử lý giao thức POP3 cho từng Client
│   │   ├── SMTPServer.h            # Tiếp nhận kết nối & xử lý giao thức SMTP
│   │   ├── POP3Server.h            # Quản lý vòng đời POP3 + SMTP Server
│   │   └── POP3ServerCLI.h         # Giao diện dòng lệnh quản trị Server
│   ├── src/
│   │   ├── POP3SessionInfo.cpp
│   │   ├── POP3ServerConfig.cpp
│   │   ├── POP3Session.cpp
│   │   ├── SMTPServer.cpp
│   │   ├── POP3Server.cpp
│   │   ├── POP3ServerCLI.cpp
│   │   └── main.cpp
│   └── data/
│       ├── config.txt              # Danh sách tài khoản (user:password)
│       └── mailboxes/              # Thư mục hộp thư từng user (.eml & .uidl_map)
│           ├── nguyenvana/
│           │   ├── 1.eml           # Thư mẫu kiểm thử Byte-Stuffing RFC 1939
│           │   └── 2.eml           # Thư mẫu văn bản
│           ├── lethanhdat/
│           │   └── 1.eml
│           ├── admin/
│           ├── truongducmanh/
│           └── nguyenduyhung/
├── client/
│   ├── include/
│   │   ├── Email.h                 # Mô hình dữ liệu Email cục bộ
│   │   ├── POP3Client.h            # Client POP3, quản lý Inbox & .mail_index.tsv
│   │   ├── SMTPClient.h            # Client SMTP, đóng gói & gửi MIME Base64
│   │   └── POP3CLI.h               # Giao diện dòng lệnh phía Client
│   ├── src/
│   │   ├── Email.cpp
│   │   ├── POP3Client.cpp
│   │   ├── SMTPClient.cpp
│   │   ├── POP3CLI.cpp
│   │   └── main.cpp
│   ├── Inbox/                      # Tự động tạo thư mục con theo từng username
│   └── Downloads/                  # Nơi lưu tệp đính kèm sau lệnh EXTRACT
├── sample_files/
│   └── demo_attachment.txt         # Tệp mẫu để kiểm thử SENDFILE & EXTRACT
├── build.bat                       # Script biên dịch nhanh bằng g++ (MinGW)
├── Makefile                        # Makefile hỗ trợ make / make clean
└── README.md                       # Tài liệu hướng dẫn này
```

---

## 3. Yêu cầu môi trường & Hướng dẫn biên dịch

### Yêu cầu

* **Hệ điều hành:** Windows 10 / 11.
* **Đường dẫn dự án:** Đặt ở đường dẫn **không chứa dấu tiếng Việt** (ví dụ `C:\pop3_project` hoặc `D:\pop3-client-server-nhom3`) vì Win32 ANSI API (`CreateFileA`, `FindFirstFileA`) có thể lỗi với ký tự Unicode.
* **Trình biên dịch:** MinGW / MinGW-w64 (`g++` hỗ trợ **C++11** trở lên, đã thêm thư mục `bin` của MinGW vào biến môi trường `PATH`).

### Cách biên dịch

Mở **PowerShell** (hoặc Command Prompt) tại thư mục gốc `pop3_project/` và chạy:

```powershell
.\build.bat
```

Hoặc các cách tương đương:

* Trong **VS Code:** nhấn **`Ctrl + Shift + B`** (chạy task trong `.vscode/tasks.json`).
* Dùng **Make:** chạy `make` (dọn tệp `.exe` bằng `make clean`).

Khi thành công, hai tệp thực thi sẽ xuất hiện trong thư mục `bin\`:

* `bin\pop3_server.exe`
* `bin\pop3_client.exe`

### Xử lý nhanh các lỗi biên dịch thường gặp trên MinGW

* **Lỗi `'::_fileno' has not been declared` trong `Base64Mime.cpp`:** Do chế độ `-std=c++11` bật `__STRICT_ANSI__`. Khắc phục bằng cách thay `if (!::_isatty(::_fileno(stdin)))` bằng kiểm tra Win32 `GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &m)` hoặc đổi cờ `-std=c++11` thành `-std=gnu++11` trong `build.bat`.
* **Lỗi `ERROR_FILE_EXISTS` / `ERROR_ALREADY_EXISTS` was not declared:** Thêm `#ifndef NOMINMAX`, `#define NOMINMAX`, `#include <windows.h>` và `#include <winerror.h>` ngay sau `#include <winsock2.h>`.
* **Báo đỏ `#include "Base64Mime.h"` trong tab PROBLEMS của VS Code:** Do extension kiểm tra từng file riêng lẻ mà không truyền cờ `-Icommon/include`. Miễn là `.\build.bat` trong tab **TERMINAL** biên dịch thành công thì có thể bỏ qua cảnh báo này (hoặc thêm `${workspaceFolder}/**` vào `includePath` trong `C/C++: Edit Configurations (JSON)`).

---

## 4. Tài khoản mẫu (`server/data/config.txt`)

| Tên đăng nhập | Mật khẩu | Dữ liệu hộp thư ban đầu |
| :--- | :--- | :--- |
| `nguyenvana` | `123456` | `1.eml` (chứa dòng bắt đầu bằng `.` để test Byte-Stuffing), `2.eml` (thông báo nhóm) |
| `lethanhdat` | `0386969` | `1.eml` (thư chào mừng) |
| `admin` | `admin123` | Trống |
| `truongducmanh` | `1111` | Trống |
| `nguyenduyhung` | `9999` | Trống |

*(Lưu ý: khi chỉnh sửa `config.txt` bằng tay trên Windows, nên lưu ở định dạng UTF-8 không BOM.)*

---

## 5. Hướng dẫn sử dụng chi tiết

### 5.1. Phía Server (`pop3_server.exe`)

Khuyến nghị dùng cổng **1100** (POP3) và **2525** (SMTP) để tránh xung đột quyền/ứng dụng chiếm cổng 110 và 25:

```powershell
.\bin\pop3_server.exe 1100 2525
```

| Lệnh Server | Chức năng |
| :--- | :--- |
| `start` | Khởi động đồng thời POP3 Server và SMTP Server. |
| `stop` | Dừng lắng nghe và ngắt các phiên đang mở an toàn. |
| `restart` | Khởi động lại dịch vụ. |
| `status` | Hiển thị trạng thái (`RUNNING`/`STOPPED`), cổng và số phiên hoạt động. |
| `listusers` | Liệt kê tất cả tài khoản đang có trong hệ thống. |
| `adduser <username>` | Thêm tài khoản mới (mật khẩu nhập ẩn bằng dấu `*`). |
| `exit` | Dừng Server (nếu đang chạy) và thoát chương trình. |

### 5.2. Phía Client (`pop3_client.exe`)

```powershell
.\bin\pop3_client.exe
```

| Nhóm | Lệnh Client | Mô tả |
| :--- | :--- | :--- |
| **Kết nối & Xác thực** | `OPEN <ip> <port>` | Mở kết nối TCP tới POP3 Server. |
|  | `USER <username>` | Gửi tên đăng nhập. |
|  | `PASS` | Nhập mật khẩu ẩn (hiện dấu `*`) và xác thực. |
|  | `LOGIN <username>` | Kết hợp `USER` + nhập mật khẩu ẩn `PASS`. |
|  | `QUIT` | Gửi lệnh `QUIT`, xác nhận xóa thư `DELE` (pha `UPDATE`) và đóng kết nối. |
| **Thao tác POP3** | `STAT` | Xem tổng số thư và tổng dung lượng (byte) trong hộp thư. |
|  | `LIST [msg_id]` | Liệt kê mã số và dung lượng từng thư. |
|  | `UIDL [msg_id]` | Liệt kê mã định danh duy nhất (UID) của từng thư. |
|  | `TOP <msg_id> <n>` | Xem phần header và `n` dòng đầu nội dung thư. |
|  | `RETR <msg_id>` | Tải 1 thư về `client/Inbox/<user>/` và hiển thị tóm tắt an toàn. |
|  | `DELE <msg_id>` | Đánh dấu xóa logic thư (chỉ xóa thật khi `QUIT`). |
|  | `RSET` | Khôi phục toàn bộ thư đã đánh dấu `DELE` trong phiên. |
|  | `NOOP` | Kiểm tra kết nối còn sống. |
| **Quản lý thư cục bộ** | `FETCHALL <ip> <user> <port>` | Đăng nhập ẩn mật khẩu, tải toàn bộ thư mới (bỏ qua UIDL trùng) và hỏi xóa trên Server. |
|  | `LOCAL` | Xem danh sách thư đã tải về của user hiện tại (`local_id`, tiêu đề, tệp đính kèm). |
|  | `VIEW <local_id> [--page <n>]` | Xem an toàn nội dung thư cục bộ theo từng trang (25 dòng/trang, ẩn Base64). |
|  | `EXTRACT <local_id>` | Giải mã và trích xuất tệp đính kèm ra `client/Downloads/`. |
| **Gửi thư SMTP** | `SEND` | Trình hướng dẫn gửi email tương tác (hỗ trợ đính kèm nhiều tệp ngăn cách bởi `;`). |
|  | `SENDFILE <to_user> <file> --host <ip> --port <smtp_port>` | Gửi nhanh 1 tệp đính kèm qua SMTP. |

---

## 6. Cấu hình mạng LAN & Wireshark (Demo 2 máy)

1. Trên **máy Server**, chạy `ipconfig` để lấy địa chỉ **IPv4** (ví dụ `192.168.1.10`).
2. Mở cổng **TCP 1100** và **TCP 2525** trên Windows Defender Firewall (PowerShell quyền Administrator):

   ```powershell
   New-NetFirewallRule -DisplayName "POP3 Demo" -Direction Inbound -Protocol TCP -LocalPort 1100,2525 -Action Allow
   ```
3. Khởi động Server bằng `.\bin\pop3_server.exe 1100 2525` rồi gõ `start`.
4. Trên **máy Client**, kết nối bằng địa chỉ IPv4 của máy Server (`OPEN 192.168.1.10 1100` và `--host 192.168.1.10 --port 2525`).
5. Mở **Wireshark** (nếu demo loopback chọn *Adapter for loopback traffic capture*, nếu LAN chọn card Wi-Fi/Ethernet) và lọc gói tin:

   ```text
   tcp.port == 1100 || tcp.port == 2525
   ```

---

## 7. Ma trận Kịch bản Demo & Kiểm thử (TC01–TC09)

| Mã TC | Nhóm kiểm thử | Đầu vào / Thao tác | Kỳ vọng |
| :--- | :--- | :--- | :--- |
| **TC01** | Chức năng cốt lõi (RFC 1939) | `OPEN 127.0.0.1 1100` → `USER nguyenvana` → `PASS` (ẩn `*`) → `STAT` → `LIST` → `UIDL` → `TOP 1 2` → `RETR 1` → `DELE 2` → `RSET` → `NOOP` → `QUIT` | Mật khẩu hiện `*`; `RETR 1` giữ nguyên dòng `.Day la dong...` và `..` (Byte-Stuffing); `RSET` khôi phục lại thư #2. |
| **TC02** | Sai cú pháp & FSM | Trước login gõ `STAT`, `FOOBAR`; sau login gõ `TOP 1 -5`, `DELE 1` hai lần | Server trả `-ERR` đúng trạng thái, không crash, phiên tiếp tục bình thường. |
| **TC03** | MIME Base64 & chống tràn console | `SENDFILE nguyenvana sample_files/demo_attachment.txt --host 127.0.0.1 --port 2525` → login → `RETR <id>` → `VIEW <local_id>` → `EXTRACT <local_id>` | Console không đổ chuỗi Base64, chỉ hiện metadata tệp; tệp trích xuất ở `client/Downloads/` trùng mã băm SHA-256 (`Get-FileHash -Algorithm SHA256`). |
| **TC04** | Chống ghi đè qua nhiều đợt lấy thư | Đợt 1: `FETCHALL` chọn `Y` xóa trên Server. Gửi thêm thư mới. Đợt 2: `FETCHALL` chọn `N`. Gõ `LOCAL` | Thư đợt 1 và đợt 2 đều tồn tại đủ với `local_id` tăng dần (`#1, #2, #3...`), không ghi đè hay mất thư cũ; chạy lại đợt 3 hiện `[SKIP]`. |
| **TC05** | Đa luồng & khóa hộp thư | Client 1 login `nguyenvana` (giữ phiên). Client 2 login `nguyenvana`, sau đó đổi sang `admin` | Client 2 bị từ chối `-ERR Mailbox locked by another session` với `nguyenvana` nhưng đăng nhập `admin` thành công. |
| **TC06** | Rớt mạng đột ngột (Rollback) | Client 1 login `nguyenvana` → `DELE 1` → tắt nóng cửa sổ (không `QUIT`). Client 2 login lại → `STAT` | Server tự nhả khóa và rollback; số thư giữ nguyên, thư #1 vẫn còn. |
| **TC07** | Idle Timeout | Client login và giữ im lặng quá thời gian chờ | Server tự ngắt kết nối, rollback các `DELE` chưa commit và nhả khóa hộp thư. |
| **TC08** | Hiệu năng tệp lớn | Tạo tệp 5 MB: `fsutil file createnew test_5mb.bin 5242880`. Gửi bằng `SENDFILE`, tải bằng `FETCHALL`/`RETR`, `EXTRACT` và so SHA-256 | Ghi nhận dung lượng gốc/Base64, thời gian truyền SMTP/POP3 và xác nhận toàn vẹn SHA-256. |
| **TC09** | Ngắt giữa chừng `SMTP DATA` | Mở socket Python gửi `EHLO` → `MAIL FROM` → `RCPT TO` → `DATA` → gửi nửa thân thư rồi `sock.close()` (không gửi `.\r\n`) | Số lượng thư trong hộp thư người nhận không tăng (không lưu thư cắt cụt). |

**Kiểm thử tự động:** bấm đúp `chay_kiem_thu.bat` (cần Python 3). Script biên dịch lại, chạy các ca kiểm thử trên bản sao dữ liệu và ghi chi tiết ra `ket_qua_kiem_thu.txt`. Kiểm thử client với máy chủ có sẵn: `python kiem_thu.py --ngoai <ip> <cổng> <user> <mật khẩu>`.

*(Có thể kiểm thử chéo thêm với công cụ chuẩn như **Telnet**: `telnet 127.0.0.1 1100` và gõ trực tiếp `USER`, `PASS`, `STAT`, `LIST`, `RETR`, `QUIT`.)*

---

## 8. Giới hạn kỹ thuật & Lưu ý khi trình bày báo cáo

* **Truyền thông văn bản thuần (plaintext):** Dự án triển khai POP3 (cổng 110/1100) và SMTP (cổng 25/2525) nguyên bản theo RFC 1939/5321, chưa bọc TLS/SSL (STARTTLS / POP3S).
* **Phụ thuộc nền tảng Windows:** Sử dụng Win32 API (`winsock2.h`, `windows.h`, `conio.h`, `CreateThread`, `CRITICAL_SECTION`), không biên dịch trực tiếp trên Linux nếu không chuyển đổi sang POSIX sockets/pthreads.
* **Định dạng đường dẫn:** Cần đặt thư mục dự án ở đường dẫn không dấu tiếng Việt.
* **Đối chiếu Rubric báo cáo:**
  * *Thiết kế & mã nguồn:* Có đầy đủ sơ đồ kiến trúc, máy trạng thái FSM, bảng module và cơ chế đa luồng/MIME.
  * *Kiểm thử môi trường mạng:* Đủ 3 phần (cấu hình môi trường, ma trận TC01–TC09 gồm luồng chuẩn + biên/lỗi + tệp lớn, và phân tích lỗi & khắc phục).
  * *Phụ lục nhóm:* Bổ sung bảng phân công nhiệm vụ từng thành viên, tiến độ và kết quả chung của nhóm khi nộp báo cáo chính thức.