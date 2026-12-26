#include <arpa/inet.h>
#include <unistd.h>
#include <cstdio>
#include <string>

int main() {
    int server = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(8080);

    if (bind(server, (sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); return 1; }
    if (listen(server, 100) < 0) { perror("listen"); return 1; }
    puts("Server chal raha hai: http://localhost:8080");

    while (true) {
        int client = accept(server, nullptr, nullptr);
        if (client < 0) continue;

        char buffer[4096];
        read(client, buffer, sizeof(buffer));

        std::string body = "<h1>Hello from my server</h1>";
        std::string reply = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n"
                            "Content-Length: " + std::to_string(body.size()) +
                            "\r\nConnection: close\r\n\r\n" + body;

        send(client, reply.c_str(), reply.size(), MSG_NOSIGNAL);
        close(client);
    }
}