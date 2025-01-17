#include "src/include/pfm.h"
#include <iostream>
#include <cstring>
#include <fstream>

namespace PeterDB {
    PagedFileManager &PagedFileManager::instance() {
        static PagedFileManager _pf_manager = PagedFileManager();
        return _pf_manager;
    }

    PagedFileManager::PagedFileManager() = default;

    PagedFileManager::~PagedFileManager() = default;

    PagedFileManager::PagedFileManager(const PagedFileManager &) = default;

    PagedFileManager &PagedFileManager::operator=(const PagedFileManager &) = default;

    RC PagedFileManager::createFile(const std::string &fileName) {
        // Check if the file already exists
        std::ifstream existingFile(fileName, std::ios::binary);
        if (existingFile.is_open()) {
            existingFile.close();
            return -1;
        }

        // Create a new empty file
        std::ofstream newFile(fileName, std::ios::binary);
        if (!newFile.is_open()) {
            return -1;
        }

        // Initialize metadata page (hidden page 0)
        char buffer[PAGE_SIZE] = {0};
        unsigned counters[4] = {0, 0, 0, 1};
        std::memcpy(buffer, counters, sizeof(counters));

        // Write metadata to the first page (page 0)
        newFile.write(buffer, PAGE_SIZE);
        if (!newFile.good()) {
            newFile.close();
            return -1;
        }

        newFile.close();
        return 0;
    }

    RC PagedFileManager::destroyFile(const std::string &fileName) {
        // Check if the file exists
        std::ifstream existingFile(fileName, std::ios::binary);
        if (!existingFile.is_open()) {
            return -1;
        }
        existingFile.close();

        // Remove the file
        if (std::remove(fileName.c_str()) != 0) {
            return -1;
        }

        return 0;
    }

    RC PagedFileManager::openFile(const std::string &fileName, FileHandle &fileHandle) {
        // Check if the FileHandle is already occupied
        if (fileHandle.isOccupied) {
            return -1;
        }

        // Check if the file exists
        std::ifstream file(fileName, std::ios::binary);
        if (!file.is_open()) {
            return -1;
        }
        file.close();

        // Open the file in binary mode for reading and writing
        std::fstream fileStream(fileName, std::ios::in | std::ios::out | std::ios::binary);
        if (!fileStream.is_open()) {
            return -1;
        }

        // Read metadata (first page) from the file
        char buffer[PAGE_SIZE] = {0};
        fileStream.seekg(0, std::ios::beg);
        fileStream.read(buffer, PAGE_SIZE);

        // Extract counters from the metadata
        unsigned counters[4];
        std::memcpy(counters, buffer, sizeof(counters));

        // Initialize the FileHandle with the counters from the file
        fileHandle.readPageCounter = counters[0];
        fileHandle.writePageCounter = counters[1];
        fileHandle.appendPageCounter = counters[2];
        fileHandle.totalPages = counters[3];
        fileHandle.isOccupied = true; // Mark the FileHandle as occupied
        fileHandle.fileName = fileName;


        fileStream.close();
        return 0; // Success
    }

    RC PagedFileManager::closeFile(FileHandle &fileHandle) {
        // Check if the FileHandle is already occupied
        if (!fileHandle.isOccupied) {
            return -1;
        }
        // Open the file in binary mode for writing metadata
        std::fstream file(fileHandle.fileName, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            return -1;
        }

        // Prepare metadata to write back to the file
        char buffer[PAGE_SIZE] = {0};
        unsigned counters[4] = {fileHandle.readPageCounter, fileHandle.writePageCounter, fileHandle.appendPageCounter, fileHandle.totalPages};
        std::memcpy(buffer, counters, sizeof(counters));

        // Write metadata to the first page
        file.seekp(0, std::ios::beg);
        file.write(buffer, PAGE_SIZE);

        if (!file.good()) {
            file.close();
            return -1; // Error: Failed to write metadata
        }

        file.close();

        // Reset the FileHandle
        fileHandle.readPageCounter = 0;
        fileHandle.writePageCounter = 0;
        fileHandle.appendPageCounter = 0;
        fileHandle.isOccupied = false;
        fileHandle.fileName = "";
        fileHandle.totalPages = 1;

        return 0;
    }

    FileHandle::FileHandle() {
        readPageCounter = 0;
        writePageCounter = 0;
        appendPageCounter = 0;
        isOccupied = false;
        fileName = "";
        totalPages = 1;
    }

    FileHandle::~FileHandle() = default;

    RC FileHandle::readPage(PageNum pageNum, void *data) {
        // Validate the associated file or pagNum
        if (fileName.empty() || pageNum >= totalPages - 1) {
            return -1;
        }

        PageNum actualPageNum = pageNum + 1;

        // Open the file in binary read mode
        std::ifstream file(fileName, std::ios::binary);
        if (!file.is_open()) {
            return -1;
        }

        // Seek to the start of the requested page
        file.seekg(actualPageNum * PAGE_SIZE, std::ios::beg);
        if (!file.good()) {
            file.close();
            return -1;
        }

        // Read the page into the provided memory block
        file.read(static_cast<char *>(data), PAGE_SIZE);
        if (!file.good()) {
            file.close();
            return -1; // Failed to read the page
        }

        file.close();
        readPageCounter++;
        return 0;
    }

    RC FileHandle::writePage(PageNum pageNum, const void *data) {
        // Validate the associated file and pageNum
        if (fileName.empty() || pageNum >= totalPages - 1) {
            return -1;
        }
        PageNum actualPageNum = pageNum + 1;

        // Open the file in binary read/write mode
        std::fstream file(fileName, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            return -1;
        }

        // Seek to the start of the specified page
        file.seekp(actualPageNum * PAGE_SIZE, std::ios::beg);
        if (!file.good()) {
            file.close();
            return -1;
        }

        // Write the data to the specified page
        file.write(static_cast<const char *>(data), PAGE_SIZE);
        if (!file.good()) {
            file.close();
            return -1;
        }

        file.close();
        writePageCounter++;
        return 0;
    }

    RC FileHandle::appendPage(const void *data) {
        // Validate the associated file
        if (fileName.empty()) {
            return -1;
        }

        // Open the file in binary write mode and move to the end
        std::fstream file(fileName, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            return -1;
        }

        // Write the data to the end of the file (append a new page)
        file.seekp(totalPages * PAGE_SIZE, std::ios::beg); // Calculate offset for the new page
        file.write(static_cast<const char *>(data), PAGE_SIZE);
        if (!file.good()) {
            file.close();
            return -1;
        }
        totalPages++;
        appendPageCounter++;

        // Update metadata page
        char buffer[PAGE_SIZE] = {0};
        unsigned counters[4] = {readPageCounter, writePageCounter, appendPageCounter, totalPages};
        std::memcpy(buffer, counters, sizeof(counters));
        file.seekp(0, std::ios::beg); // Write metadata to page 0
        file.write(buffer, PAGE_SIZE);
        if (!file.good()) {
            file.close();
            return -1; // Failed to update metadata
        }

        file.close();
        return 0;
    }

    unsigned FileHandle::getNumberOfPages() {
        return totalPages - 1;
    }

    RC FileHandle::collectCounterValues(unsigned &readPageCount, unsigned &writePageCount, unsigned &appendPageCount) {
        readPageCount = readPageCounter;
        writePageCount = writePageCounter;
        appendPageCount = appendPageCounter;

        return 0;
    }

} // namespace PeterDB