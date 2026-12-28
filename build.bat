@echo off
setlocal
if not exist bin mkdir bin

echo [BUILD] Compiling POP3 + SMTP Server...
g++ -std=c++11 -O2 -Wall -Wextra -Icommon/include -Iserver/include ^
    common/src/TcpSocket.cpp ^
    common/src/TcpServerSocket.cpp ^
    common/src/Base64Mime.cpp ^
    server/src/POP3SessionInfo.cpp ^
    server/src/POP3ServerConfig.cpp ^
    server/src/POP3Session.cpp ^
    server/src/SMTPServer.cpp ^
    server/src/POP3Server.cpp ^
    server/src/POP3ServerCLI.cpp ^
    server/src/main.cpp ^
    -o bin/pop3_server.exe -lws2_32
if errorlevel 1 (
    echo [ERROR] Server build failed!
    exit /b 1
)

echo [BUILD] Compiling POP3 + SMTP Client...
g++ -std=c++11 -O2 -Wall -Wextra -Icommon/include -Iclient/include ^
    common/src/TcpSocket.cpp ^
    common/src/Base64Mime.cpp ^
    client/src/Email.cpp ^
    client/src/POP3Client.cpp ^
    client/src/SMTPClient.cpp ^
    client/src/POP3CLI.cpp ^
    client/src/main.cpp ^
    -o bin/pop3_client.exe -lws2_32
if errorlevel 1 (
    echo [ERROR] Client build failed!
    exit /b 1
)

echo [SUCCESS] Build completed! Output: bin\pop3_server.exe, bin\pop3_client.exe
endlocal
