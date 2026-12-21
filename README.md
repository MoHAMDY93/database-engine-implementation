# Database Engine Implementation

An educational database engine built from the ground up to explore storage, indexing, and database architecture. The project is based on concepts from *Learning Database Internals*, with mentorship from Prof. Amr El-7elw and implementation guidance from Nader Elfeel's tutorial.

The implementation is currently in C++ under `cpp-version`.

## Project Plan

The engine is being built in milestones, starting with the storage foundation and growing toward table access, indexing, and metadata management.

### Architecture at a glance

```mermaid
flowchart LR
    Field --> Tuple --> Page
    Page --> BufferPool["Buffer Pool Manager"]
    BufferPool <--> DiskManager["Disk Manager"]
    BufferPool --> Frames["In-memory page frames"]
    DiskManager --> File["Database file"]
```

Fields make up tuples, and tuples are stored in pages. The buffer pool manages pages in memory while the disk manager reads and writes pages in the database file. The later milestones build table-level access, indexes, and catalog metadata on top of this foundation.

### Progress

| Overall progress | Part 1: Storage Layer | Next milestone |
| --- | --- | --- |
| **7 of 14 complete** | **7 of 8 complete** | **8. LRU Eviction Policy** |

Part 1 is nearly complete. Implementing LRU is its final milestone and completes the storage-layer foundation.

## Implementation Roadmap

### Part 1 — Storage Layer

| # | Milestone | Status | Goal |
| --- | --- | --- | --- |
| 1 | Project Overview | Complete | Define the purpose and direction of the database engine. |
| 2 | Storage Layout Overview | Complete | Establish how the storage components fit together. |
| 3 | Field | Complete | Represent an individual typed value. |
| 4 | Tuple | Complete | Group fields into a record. |
| 5 | Page | Complete | Store and manage tuples in a fixed-size page. |
| 6 | Disk Manager | Complete | Persist pages in a database file and manage page locations. |
| 7 | Buffer Pool Manager | Complete | Cache pages in memory and provide page fetch, creation, and eviction operations. |
| 8 | LRU Eviction Policy | **Next** | Replace the current placeholder victim selection with a Least Recently Used policy. |

### After Part 1 — Tables, Indexing, and Catalog

| # | Milestone | Goal |
| --- | --- | --- |
| 9 | Column | Describe a column in a table's schema. |
| 10 | RID | Identify a record by its page and slot location. |
| 11 | TableHeap | Manage a table's records across its pages. |
| 12 | TableIterator | Traverse the records in a table. |
| 13 | B+ Tree Index | Support ordered key lookup and traversal. |
| 14 | Catalog | Manage database metadata such as tables, schemas, and indexes. |

## Current C++ Checks

From the repository root, build and run the current disk-manager and buffer-pool checks with a C++17 compiler:

```powershell
g++ -std=c++17 -I cpp-version/include cpp-version/src/Buffer/buffer_pool_manager.cpp cpp-version/src/Storage/Disk/disk_manager.cpp cpp-version/src/Storage/Page/page.cpp cpp-version/src/Storage/Page/field.cpp cpp-version/src/Storage/Page/tuple.cpp -o db_engine.exe
.\db_engine.exe
```

The checks cover disk metadata persistence, fetching and reusing cached pages, creating and reopening pages, and explicit page eviction. They create `disk_manager_test.bin` in the current working directory. Automatic full-pool replacement is still a placeholder; implementing LRU is the next milestone.
