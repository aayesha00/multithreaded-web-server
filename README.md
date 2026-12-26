# Multithreaded Web Server with Deadlock Detection

An Operating Systems project written in C++ using POSIX sockets and threads.

## Features
- Thread pool (producer-consumer)
- FCFS, SJF and Priority scheduling with aging
- Mutex, condition variable and semaphore synchronization
- Deadlock detection (wait-for graph) and recovery
- Load testing with performance graphs

## How to Run
```
g++ server.cpp -o server -pthread
./server [fcfs|sjf|priority] [workers]
```
Open http://localhost:8080

## Deadlock Demo
```
curl http://127.0.0.1:8080/deadlock1 & curl http://127.0.0.1:8080/deadlock2 & wait
```

## Performance Test
```
sudo apt install -y python3-matplotlib
python3 load_test.py
```
A simulated disk delay (1 microsecond per byte) is used.

## Results
![Scheduling algorithms](graph_algorithms.png)
![Worker threads](graph_threads.png)