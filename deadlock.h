#pragma once
#include <unistd.h>
#include <condition_variable>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <thread>
using namespace std;

// Two shared resources: 0 = File A, 1 = File B
mutex resourceMutex;
condition_variable resourceChanged;
int owner[2] = {0, 0};          // which worker holds each file (0 = free)
map<int, int> waitingFor;       // worker -> file it is waiting for
set<int> victims;               // workers told to give up

char fileName(int r) { return r == 0 ? 'A' : 'B'; }

// Returns false if the detector chose this worker as the victim
bool lockFile(int worker, int r) {
    unique_lock<mutex> lock(resourceMutex);
    if (owner[r] != 0) {
        printf("Worker %d is waiting for File %c\n", worker, fileName(r));
        waitingFor[worker] = r;
        resourceChanged.wait(lock, [&] { return owner[r] == 0 || victims.count(worker); });
        waitingFor.erase(worker);
    }
    if (victims.erase(worker)) return false;
    owner[r] = worker;
    printf("Worker %d locked File %c\n", worker, fileName(r));
    return true;
}

void unlockFile(int worker, int r) {
    lock_guard<mutex> lock(resourceMutex);
    owner[r] = 0;
    printf("Worker %d released File %c\n", worker, fileName(r));
    resourceChanged.notify_all();
}

// Follows the wait-for graph; a path back to the start is a deadlock
bool inCycle(int start) {
    int current = start;
    for (size_t step = 0; step < waitingFor.size(); step++) {
        auto it = waitingFor.find(current);
        if (it == waitingFor.end()) return false;
        current = owner[it->second];
        if (current == start) return true;
    }
    return false;
}

void detectorLoop() {
    while (true) {
        sleep(1);
        lock_guard<mutex> lock(resourceMutex);
        if (!victims.empty()) continue;            // recovery in progress
        for (auto& entry : waitingFor) {
            if (inCycle(entry.first)) {
                printf("DEADLOCK DETECTED! Victim: Worker %d\n", entry.first);
                victims.insert(entry.first);
                resourceChanged.notify_all();
                break;
            }
        }
    }
}

// Locks two files; the victim releases what it holds and retries
void useTwoFiles(int worker, int first, int second) {
    while (true) {
        lockFile(worker, first);
        sleep(2);                                  // gives the other worker time
        if (lockFile(worker, second)) break;
        unlockFile(worker, first);                 // recovery
        sleep(1);
        printf("Worker %d is retrying\n", worker);
    }
    unlockFile(worker, second);
    unlockFile(worker, first);
}