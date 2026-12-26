#include <arpa/inet.h>
#include <unistd.h>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <queue>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

std::queue<int> requestQueue;          // waiting clients
std::mutex queueMutex;                 // protects the queue
std::condition_variable queueReady;    // wakes up sleeping workers

void handleClient(int client, int worker) {
    char buffer[4096] = {0};
    if (read(client, buffer, sizeof(buffer) - 1) <= 0) return;

    std::istringstream request(buffer);
    std::string method, path;
    request >> method >> path;
    if (path == "/") path = "/index.html";
    printf("Worker %d received: %s\n", worker, path.c_str());
    if (path == "/slow") sleep(5);             // demo: a long request

    std::string status = "200 OK", body;
    std::ifstream file("www" + path, std::ios::binary);

    if (path.find("..") == std::string::npos && file) {
        std::ostringstream content;
        content << file.rdbuf();
        body = content.str();
    } else {
        status = "404 Not Found";
        body = "<h1>404 - File Not Found</h1>";
    }

    std::string reply = "HTTP/1.1 " + status + "\r\nContent-Type: text/html\r\n"
                        "Content-Length: " + std::to_string(body.size()) +
                        "\r\nConnection: close\r\n\r\n" + body;
    send(client, reply.c_str(), reply.size(), MSG_NOSIGNAL);
    printf("Worker %d sent: %s\n", worker, status.c_str());
}

void workerLoop(int worker) {                  // consumer
    while (true) {
        int client;
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            queueReady.wait(lock, [] { return !requestQueue.empty(); });
            client = requestQueue.front();
            requestQueue.pop();
        }                                      // lock released here
        handleClient(client, worker);
        close(client);
    }
}

int main() {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    int server = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(8080);

    if (bind(server, (sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); return 1; }
    if (listen(server, 100) < 0) { perror("listen"); return 1; }
    puts("Server is running at http://localhost:8080");

    std::vector<std::thread> workers;          // thread pool
    for (int i = 1; i <= 4; i++) workers.emplace_back(workerLoop, i);

    while (true) {                             // producer
        int client = accept(server, nullptr, nullptr);
        if (client < 0) continue;
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            requestQueue.push(client);
        }
        queueReady.notify_one();
    }
}