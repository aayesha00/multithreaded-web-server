#include <arpa/inet.h>
#include <unistd.h>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;

struct Job {
    int client;
    std::string path;
    long size;                  // used by SJF
    int priority;               // 1 = highest
    Clock::time_point arrival;  // used for waiting time and aging
};

std::vector<Job> jobQueue;               // kept in arrival order
std::mutex queueMutex;
std::condition_variable queueReady;
std::string algorithm = "fcfs";
const double AGING_LIMIT = 10.0;         // seconds

double waited(const Job& job) {
    return std::chrono::duration<double>(Clock::now() - job.arrival).count();
}

// Scheduler: returns the index of the next job (call with the lock held)
size_t pickJob() {
    if (algorithm == "fcfs") return 0;
    if (waited(jobQueue[0]) > AGING_LIMIT) return 0;   // aging: no starvation

    size_t best = 0;
    for (size_t i = 1; i < jobQueue.size(); i++) {
        if (algorithm == "sjf" && jobQueue[i].size < jobQueue[best].size) best = i;
        if (algorithm == "priority" && jobQueue[i].priority < jobQueue[best].priority) best = i;
    }
    return best;
}

// Reads one request and puts it in the queue
void readRequest(int client) {
    char buffer[4096] = {0};
    if (read(client, buffer, sizeof(buffer) - 1) <= 0) { close(client); return; }

    std::istringstream request(buffer);
    std::string method, path;
    request >> method >> path;
    if (path == "/") path = "/index.html";

    std::ifstream file("www" + path, std::ios::binary | std::ios::ate);
    long size = file ? (long)file.tellg() : 0;

    int priority = 2;                                   // other files
    if (path.find(".html") != std::string::npos) priority = 1;
    if (path == "/slow") priority = 3;

    {
        std::lock_guard<std::mutex> lock(queueMutex);
        jobQueue.push_back({client, path, size, priority, Clock::now()});
        printf("Queued: %s (size %ld, priority %d)\n", path.c_str(), size, priority);
    }
    queueReady.notify_one();
}

void handleJob(const Job& job, int worker) {
    printf("Worker %d started: %s (waited %.1f s)\n", worker, job.path.c_str(), waited(job));
    if (job.path == "/slow") sleep(5);                  // demo: a long request

    std::string status = "200 OK", body;
    std::ifstream file("www" + job.path, std::ios::binary);

    if (job.path.find("..") == std::string::npos && file) {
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
    send(job.client, reply.c_str(), reply.size(), MSG_NOSIGNAL);
    printf("Worker %d finished: %s\n", worker, job.path.c_str());
}

void workerLoop(int worker) {
    while (true) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            queueReady.wait(lock, [] { return !jobQueue.empty(); });
            size_t i = pickJob();
            job = jobQueue[i];
            jobQueue.erase(jobQueue.begin() + i);
        }
        handleJob(job, worker);
        close(job.client);
    }
}

// Usage: ./server [fcfs|sjf|priority] [number of workers]
int main(int argc, char* argv[]) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc > 1) algorithm = argv[1];
    int count = argc > 2 ? std::stoi(argv[2]) : 4;
    if ((algorithm != "fcfs" && algorithm != "sjf" && algorithm != "priority") || count < 1) {
        puts("Usage: ./server [fcfs|sjf|priority] [workers]");
        return 1;
    }

    int server = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(8080);

    if (bind(server, (sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); return 1; }
    if (listen(server, 100) < 0) { perror("listen"); return 1; }
    printf("Server is running at http://localhost:8080 (%s, %d workers)\n",
           algorithm.c_str(), count);

    std::vector<std::thread> workers;
    for (int i = 1; i <= count; i++) workers.emplace_back(workerLoop, i);

    while (true) {
        int client = accept(server, nullptr, nullptr);
        if (client >= 0) std::thread(readRequest, client).detach();
    }
}