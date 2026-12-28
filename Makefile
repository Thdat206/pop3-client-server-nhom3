CXX = g++
CXXFLAGS = -std=c++11 -O2 -Wall -Wextra
LDFLAGS = -lws2_32

COMMON_INC = -Icommon/include
SERVER_INC = -Iserver/include
CLIENT_INC = -Iclient/include

COMMON_SRC = common/src/TcpSocket.cpp common/src/Base64Mime.cpp
SERVER_SRC = $(COMMON_SRC) common/src/TcpServerSocket.cpp \
             server/src/POP3SessionInfo.cpp server/src/POP3ServerConfig.cpp \
             server/src/POP3Session.cpp server/src/SMTPServer.cpp \
             server/src/POP3Server.cpp server/src/POP3ServerCLI.cpp server/src/main.cpp
CLIENT_SRC = $(COMMON_SRC) client/src/Email.cpp client/src/POP3Client.cpp \
             client/src/SMTPClient.cpp client/src/POP3CLI.cpp client/src/main.cpp

all: bin/pop3_server.exe bin/pop3_client.exe

bin/pop3_server.exe: $(SERVER_SRC)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(COMMON_INC) $(SERVER_INC) $(SERVER_SRC) -o $@ $(LDFLAGS)

bin/pop3_client.exe: $(CLIENT_SRC)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(COMMON_INC) $(CLIENT_INC) $(CLIENT_SRC) -o $@ $(LDFLAGS)

clean:
	rm -rf bin/*.exe
