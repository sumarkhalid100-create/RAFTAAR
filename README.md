# RAFTAAR

A courier system for Karachi, written in C++17 with a browser dashboard. It books and tracks parcels, sends the nearest available rider, and finds a new route when a road closes. Built for our Data Structures and Algorithms course at SZABIST, Karachi.

![RAFTAAR dashboard](docs/dashboard.png)

## Data structures and algorithms

The project has its own version of each of these instead of the ready-made ones in the C++ library. `std::vector` is used only as a growable array.

| Structure or algorithm | Where RAFTAAR uses it | Time |
|---|---|---|
| Binary heap | Picks the most urgent parcel, and the next zone in Dijkstra | O(log n) insert and remove |
| Hash table, linear probing | Finds a parcel by its tracking ID | O(1) on average |
| Circular queue | Runs BFS | O(1) remove |
| Stack | Undoes the last operation | O(1) |
| Merge sort | Orders the shipment list | O(n log n) |
| Graph, adjacency list | Stores 24 zones and 46 roads | |
| Dijkstra | Finds the shortest or fastest route | O((V + E) log V) |
| BFS and Bellman-Ford | Compared with Dijkstra on the same route | O(V + E) and O(VE) |

From Clifton to Gulistan-e-Johar, BFS travels 30 km and Dijkstra 23 km. BFS finds the fewest roads, not the shortest distance.

## Run it

On Windows, with a C++17 MinGW compiler such as MSYS2:

1. Run `BUILD.cmd`. It compiles the program and runs the engine tests.
2. Run `START-RAFTAAR.cmd`. The dashboard opens at `http://127.0.0.1:8765`.

On Linux:

```bash
g++ -std=c++17 -O2 main.cpp -o raftaar_pro
./raftaar_pro
```

## Files

| File | What it holds |
|---|---|
| `dsa.hpp` | The heap, hash table, queue, stack and merge sort |
| `engine.hpp` | The graph, route search, booking, dispatch and simulation |
| `main.cpp` | The local web server, saving and undo |
| `index.html` | The dashboard |
| `tests.hpp` | Engine tests |
| `integration_test.py` | Server tests |

## Tests

```bash
./raftaar_pro --test          # 10,664 engine checks
python integration_test.py    # 65 server checks
```

## Limits

- Distances and traffic are sample values. There is no live map or GPS.
- Each rider carries one parcel at a time.
- Dispatch sends the nearest rider for each parcel in turn, which may not be the best plan for the whole fleet.

## Team

- **Syed Umar Khalid:** mainly the data structures in `dsa.hpp`
- **Muhammad Saad Amin:** routing, dispatch and the dashboard

Supervised by Sir Syed Hassan Ali (DSA Theory) and Miss Afifa Farooq (DSA Lab).

## Use of AI tools

ChatGPT helped write first versions of parts of `dsa.hpp` and `engine.hpp`, and explained the code and concepts to us. Claude added comments to the code and wrote this README.
