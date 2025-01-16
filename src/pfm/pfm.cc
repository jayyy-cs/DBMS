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
        unsigned counters[3];
        std::memcpy(counters, buffer, sizeof(counters));

        // Initialize the FileHandle with the counters from the file
        fileHandle.readPageCounter = counters[0];
        fileHandle.writePageCounter = counters[1];
        fileHandle.appendPageCounter = counters[2];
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
        unsigned counters[3] = {fileHandle.readPageCounter, fileHandle.writePageCounter, fileHandle.appendPageCounter};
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

        return 0;
    }

    FileHandle::FileHandle() {
        readPageCounter = 0;
        writePageCounter = 0;
        appendPageCounter = 0;
        isOccupied = false;
        fileName = "";
    }

    FileHandle::~FileHandle() = default;

    RC FileHandle::readPage(PageNum pageNum, void *data) {
        return -1;
    }

    RC FileHandle::writePage(PageNum pageNum, const void *data) {
        return -1;
    }

    RC FileHandle::appendPage(const void *data) {
        return -1;
    }

    unsigned FileHandle::getNumberOfPages() {
        return -1;
    }

    RC FileHandle::collectCounterValues(unsigned &readPageCount, unsigned &writePageCount, unsigned &appendPageCount) {
        return -1;
    }

} // namespace PeterDB