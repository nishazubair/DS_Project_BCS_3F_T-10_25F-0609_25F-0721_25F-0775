# MayDay-404 - Real-Time Console ATC Simulator
CL2001 Data Structures, BCS-3F, Fall 2026

A console air-traffic-control game. You are the Chief Routing Officer (CRO) of
BlackBox Airline during an island-wide air emergency. Each turn is 30 simulated
seconds and you get 2 actions. Land flights, intercept hijacks and war aircraft,
counter cyber attacks and find missing flights within 30 ticks. All data
structures are hand-made (no STL containers).

## Team
| Member | Role | Modules |
|--------|------|---------|
| Nisha  | Person 1 - Foundation (linear structures) | 1, 2, 3 |
| Zaima  | Person 2 - Search & Routing (trees and graphs) | 4, 5, 6, 7, 8 |
| Fatima | Person 3 - Integration & Game | 9, 10, 11 |

## Modules
| # | Module (class) | Data structure / algorithm | Purpose in the game | Owner |
|---|----------------|----------------------------|---------------------|-------|
| 1 | Aircraft and Crew Registry (`Registration`) | Singly linked list, hash table with linear probing | Store all active flights and crew; instant lookup by callsign | Nisha |
| 2 | Landing & Emergency Dispatch (`EmergencyLanding`) | Queue, min-heap (priority + arrival tick) | Normal landing line and emergency dispatch order | Nisha |
| 3 | Command History & Undo (`CommandHistory`) | Doubly linked list, stacks | Command log, undo and redo | Nisha |
| 4 | Flight Manifest (`BSTflight`) | Binary search tree | Flights listed alphabetically by callsign | Zaima |
| 5 | Balanced Flight Index (`AVLflight`) | AVL tree with rotations | Search stays fast whatever the insert order | Zaima |
| 6 | Airspace Network (`SpaceGraph`) | Adjacency list and adjacency matrix | Sectors, corridors and travel times | Zaima |
| 7 | Radar Sweep (`RadarSweep`) | BFS (queue), DFS (stack) | Reachability, radar sweep, missing-flight search | Zaima |
| 8 | Fastest Intercept Route (`RouteFinder`) | Dijkstra with min-heap, parent tracing | Fastest route from a sector to a runway | Zaima |
| 9 | Minimum Radar Coverage (`RadarMST`) | Kruskal MST, union-find | Cheapest set of corridors that covers every sector | Fatima |
| 10 | Game Loop & UI (`GameEngine`) | Game state, menu, tick simulation | Ties all modules into the playable game | Fatima |
| 11 | File Persistence (`LeaderBoard`) | File I/O, string parsing | Load data files, save and rank results | Fatima |

## Data files
Read at startup: `flights.txt`, `crew.txt`, `airspace.txt`, `scenario.txt`,
`rules.txt`, `about.txt`, `gamemenu.txt`. Appended at game end: `leaderboard.txt`.
Spaces inside names are written as `_` in the files.

## Build / Run
Keep `main.cpp` and all `.txt` files in the same folder and run from that folder.

Visual Studio: create an empty C++ console project, add `main.cpp`, build (Ctrl+Shift+B) and run.

Main menu: 1 New Game, 2 Leaderboard, 3 About, 4 Rules, 5 Exit.
In a game, option 23 ends the turn and 24 exits (counts as a LOSE).
