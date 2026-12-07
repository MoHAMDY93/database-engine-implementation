<p align="center">
  <img src="assets/dbms-icon-vector.jpg" width="300">
</p>

# Database Engine Implementation

An educational database engine project exploring storage engines, indexing, query processing, and database architecture. The project is based on concepts from *Learning Database Internals*, with mentorship from Prof. Amr El-7elw and implementation guidance from Nader Elfeel's tutorial.

## C++ Version

The `cpp-version` directory contains the C++ implementation.

### Disk Manager

The disk manager in `cpp-version/src/Storage/Disk` stores fixed-size pages in a binary database file. Each page is `PAGE_SIZE` bytes (4096 bytes), and the logical page ID is mapped to a physical file offset.

Current functionality includes:

- Create a database file with an initial capacity of 100 pages, or open an existing file.
- Read and write pages by logical page ID.
- Grow the file when its page capacity is reached.
- Soft-delete pages and reuse their physical offsets for future allocations.
- Save and reload capacity, the page directory, and deleted-page offsets in the metadata page at file offset 0.
- Print metadata, including active page IDs, offsets, physical slots, and deleted offsets.

Metadata changes made by page writes and deletions are not automatically persisted. Call `save_dm()` when you want to save the current metadata. The metadata is stored in one page, so its serialized contents must fit within `PAGE_SIZE`.

### Build and Run the Disk Manager Test

From the repository root, compile the disk manager and its page dependencies with a C++17 compiler:

```powershell
g++ -std=c++17 -I cpp-version/include cpp-version/src/Storage/Disk/disk_manager.cpp cpp-version/src/Storage/Page/page.cpp cpp-version/src/Storage/Page/field.cpp cpp-version/src/Storage/Page/tuple.cpp -o dm.exe
.\dm.exe
```

The test writes two pages, saves and reloads the metadata, verifies that the page contents were preserved, then deletes a page and prints the metadata. It creates `disk_manager_test.bin` in the current working directory.
