#include <arpa/inet.h>
#include <semaphore.h>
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
#include "deadlock.h"
using namespace std;

using Clock = chrono::steady_clock;

struct Job {
    int client;
    string path;
    long size;                  // used by SJF
    int priority;               // 1 = highest
    Clock::time_point arrival;  // used for waiting time and aging
};

vector<Job> jobQueue;           // kept in arrival order
mutex queueMutex;
condition_variable queueReady;
string algorithm = "fcfs";
sem_t queueSlots;              // free places in the queue
const double AGING_LIMIT = 10.0;         // seconds

double waited(const Job& job) {
    return chrono::duration<double>(Clock::now() - job.arrival).count();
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

    istringstream request(buffer);
    string method, path;
    request >> method >> path;
    if (path == "/") path = "/index.html";

    ifstream file("www" + path, ios::binary | ios::ate);
    long size = file ? (long)file.tellg() : 0;

    int priority = 2;                                   // other files
    if (path.find(".html") != string::npos) priority = 1;
    if (path == "/slow") priority = 3;
    sem_wait(&queueSlots);     // wait if the queue is full
    {
        lock_guard<mutex> lock(queueMutex);
        jobQueue.push_back({client, path, size, priority, Clock::now()});
        printf("Queued: %s (size %ld, priority %d)\n", path.c_str(), size, priority);
    }
    queueReady.notify_one();
}

void handleJob(const Job& job, int worker) {
    printf("Worker %d started: %s (waited %.1f s)\n", worker, job.path.c_str(), waited(job));
    if (job.path == "/slow") sleep(5);                  // demo: a long request
    if (job.path == "/deadlock1") useTwoFiles(worker, 0, 1);  // A then B
    if (job.path == "/deadlock2") useTwoFiles(worker, 1, 0);  // B then A
    usleep(job.size);                                   // simulated disk delay: 1 us per byte
    string status = "200 OK", body;
    ifstream file("www" + job.path, ios::binary);

    if (job.path.find("..") == string::npos && file) {
        ostringstream content;
        content << file.rdbuf();
        body = content.str();
    } else {
        status = "404 Not Found";
        body = "<h1>404 - File Not Found</h1>";
    }

    string reply = "HTTP/1.1 " + status + "\r\nContent-Type: text/html\r\n"
                   "Content-Length: " + to_string(body.size()) +
                   "\r\nConnection: close\r\n\r\n" + body;
    send(job.client, reply.c_str(), reply.size(), MSG_NOSIGNAL);
    printf("Worker %d finished: %s\n", worker, job.path.c_str());
}

void workerLoop(int worker) {
    while (true) {
        Job job;
        {
            unique_lock<mutex> lock(queueMutex);
            queueReady.wait(lock, [] { return !jobQueue.empty(); });
            size_t i = pickJob();
            job = jobQueue[i];
            jobQueue.erase(jobQueue.begin() + i);
            sem_post(&queueSlots);     // one place is free again
        }
        handleJob(job, worker);
        close(job.client);
    }
}

// Usage: ./server [fcfs|sjf|priority] [number of workers]
int main(int argc, char* argv[]) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc > 1) algorithm = argv[1];
    int count = argc > 2 ? stoi(argv[2]) : 4;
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

    if (::bind(server, (sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); return 1; }
    if (listen(server, 100) < 0) { perror("listen"); return 1; }
    printf("Server is running at http://localhost:8080 (%s, %d workers)\n",
           algorithm.c_str(), count);
    sem_init(&queueSlots, 0, 100);     // queue holds up to 100 requests
    vector<thread> workers;
    for (int i = 1; i <= count; i++) workers.emplace_back(workerLoop, i);
    thread(detectorLoop).detach();

    while (true) {
        int client = accept(server, nullptr, nullptr);
        if (client >= 0) thread(readRequest, client).detach();
    }
}