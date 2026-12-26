import http.client
import subprocess
import time
from concurrent.futures import ThreadPoolExecutor

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

REQUESTS = 200      # requests per test
CLIENTS = 80        # requests sent at the same time

# one big file and one small file
with open("www/large.dat", "w") as f:
    f.write("A" * 50000)
with open("www/tiny.html", "w") as f:
    f.write("<h1>Tiny</h1>")


def get(path):
    start = time.time()
    conn = http.client.HTTPConnection("127.0.0.1", 8080, timeout=60)
    conn.request("GET", path)
    conn.getresponse().read()
    conn.close()
    return time.time() - start


def run_test(algorithm, workers):
    server = subprocess.Popen(["./server", algorithm, str(workers)],
                              stdout=subprocess.DEVNULL)
    try:
        time.sleep(0.5)
        if server.poll() is not None:
            raise SystemExit("Server did not start. Stop the old server first.")
        paths = ["/large.dat", "/tiny.html"] * (REQUESTS // 2)
        start = time.time()
        with ThreadPoolExecutor(CLIENTS) as pool:
            times = list(pool.map(get, paths))
        total = time.time() - start
    finally:
        server.terminate()
        server.wait()
    average = sum(times) / len(times) * 1000      # milliseconds
    throughput = REQUESTS / total                 # requests per second
    print(f"{algorithm:9} workers={workers}  avg={average:7.0f} ms  "
          f"throughput={throughput:6.1f} req/s")
    return average, throughput


def bar_chart(labels, values, title, ylabel, filename):
    plt.figure(figsize=(6, 4))
    bars = plt.bar(labels, values)
    plt.bar_label(bars, fmt="%.0f")
    plt.title(title)
    plt.ylabel(ylabel)
    plt.tight_layout()
    plt.savefig(filename, dpi=150)
    plt.close()


print("Comparing scheduling algorithms (1 worker)")
names = ["fcfs", "sjf", "priority"]
results = [run_test(name, 1) for name in names]
bar_chart(names, [r[0] for r in results],
          "Average response time by algorithm", "milliseconds",
          "graph_algorithms.png")

print("\nComparing number of threads (FCFS)")
counts = [1, 2, 4, 8]
results = [run_test("fcfs", n) for n in counts]
bar_chart([str(n) for n in counts], [r[1] for r in results],
          "Throughput by number of worker threads", "requests per second",
          "graph_threads.png")

print("\nGraphs saved: graph_algorithms.png and graph_threads.png")