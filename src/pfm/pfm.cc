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
            std::cout << "File already exists" << std::endl;
            existingFile.close();
            return -1; // File already exists
        }

        // Create a new empty file
        std::ofstream newFile(fileName, std::ios::binary);
        if (!newFile.is_open()) {
            return -1; // Failed to create file
        }

        // Initialize the hidden metadata page
        char *buffer = (char *)malloc(PAGE_SIZE);
        if (buffer == nullptr) {
            newFile.close();
            return -1; // Memory allocation failed
        }
        std::memset(buffer, 0, PAGE_SIZE); // Initialize the buffer to zero
        unsigned counters[4] = {0, 0, 0, 1}; // Initialize counters (read, write, append, totalPages = 1)
        std::memcpy(buffer, counters, sizeof(counters));

        // Write the hidden metadata page to the file
        newFile.write(buffer, PAGE_SIZE);
        if (!newFile.good()) {
            free(buffer);
            newFile.close();
            return -1; // Failed to write the hidden page
        }

        free(buffer);
        newFile.close();
        return 0; // Success
    }

    RC PagedFileManager::destroyFile(const std::string &fileName) {
        // Check if the file exists
        std::ifstream existingFile(fileName, std::ios::binary);
        if (!existingFile.is_open()) {
            return -1; // File does not exist
        }
        existingFile.close();

        // Remove the file
        if (std::remove(fileName.c_str()) != 0) {
            return -1; // Failed to delete file
        }

        return 0; // Success
    }

    RC PagedFileManager::openFile(const std::string &fileName, FileHandle &fileHandle) {
        // Check if the FileHandle is already occupied
        if (fileHandle.isOccupied) {
            std::cout << "[openFile ERROR] File already open" << std::endl;
            return -1;
        }

        /// Check if the file exists
        std::ifstream file(fileName, std::ios::binary);
        if (!file.is_open()) {
            std::cout << "[openFile ERROR] File is not exist" << std::endl;
            return -1;
        }

        // Prepare metadata to write to the hidden page (page 0)
        char *buffer = (char *)malloc(PAGE_SIZE);
        if (buffer == nullptr) {
            file.close();
            std::cout << "[openFile ERROR] Fail to prepare the hidden page" << std::endl;
            return -1; // Memory allocation failed
        }

        // Read the hidden metadata page (page 0)
        std::memset(buffer, 0, PAGE_SIZE); // Initialize buffer
        file.read(buffer, PAGE_SIZE);
        if (!file.good()) {
            std::cout << "[openFile ERROR] Failed to read from hidden page" << std::endl;
            free(buffer);
            file.close();
            return -1;
        }

        unsigned counters[4];
        std::memcpy(counters, buffer, sizeof(counters));

        fileHandle.readPageCounter = counters[0];
        fileHandle.writePageCounter = counters[1];
        fileHandle.appendPageCounter = counters[2];
        fileHandle.totalPages = counters[3];
        fileHandle.isOccupied = true;
        fileHandle.fileName = fileName;

        free(buffer);
        file.close();
        return 0;
    }

    RC PagedFileManager::closeFile(FileHandle &fileHandle) {
        // Check if the FileHandle is associated with an open file
        if (!fileHandle.isOccupied) {
            return -1;
        }

        // Open the file in binary mode to write metadata
        std::fstream file(fileHandle.fileName, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            return -1;
        }

        // Prepare metadata to write back to the file
        char *buffer = (char *)malloc(PAGE_SIZE);
        if (buffer == nullptr) {
            file.close();
            return -1; // Memory allocation failed
        }

        // Initialize the buffer and prepare metadata to write back to the file
        std::memset(buffer, 0, PAGE_SIZE);
        unsigned counters[4] = {
            fileHandle.readPageCounter,
            fileHandle.writePageCounter,
            fileHandle.appendPageCounter,
            fileHandle.totalPages
        };
        std::memcpy(buffer, counters, sizeof(counters));

        file.seekp(0, std::ios::beg);
        file.write(buffer, PAGE_SIZE);
        if (!file.good()) {
            free(buffer);
            file.close();
            return -1;
        }

        free(buffer);
        file.close();
        fileHandle.isOccupied = false;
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

    void FileHandle::updateMetadata() {
        std::fstream file(fileName, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            return; // Failed to open the file
        }

        // Prepare metadata to write back to the hidden page
        char *buffer = (char *)malloc(PAGE_SIZE);
        if (buffer == nullptr) {
            file.close();
            return; // Memory allocation failed
        }

        // Initialize the buffer and prepare metadata to write back to the hidden page
        std::memset(buffer, 0, PAGE_SIZE);
        unsigned counters[4] = {readPageCounter, writePageCounter, appendPageCounter, totalPages};
        std::memcpy(buffer, counters, sizeof(counters));

        // Write the metadata to the hidden page (page 0)
        file.seekp(0, std::ios::beg);
        file.write(buffer, PAGE_SIZE);
        if (!file.good()) {
            free(buffer);
            file.close();
            return;
        }

        free(buffer);
        file.close();
    }

    RC FileHandle::readPage(PageNum pageNum, void *data) {
        // Validate the associated file and pageNum
        if (fileName.empty()) {
            std::cerr << "[readPage ERROR] File name is empty" << std::endl;
            return -1;
        }

        if (pageNum >= totalPages) {
            std::cerr << "[readPage ERROR] pageNum not exist" << std::endl;
            return -1;
        }

        PageNum actualPageNum = pageNum + 1; // Skip the hidden metadata page

        // Open the file in binary read mode
        std::ifstream file(fileName, std::ios::binary);
        if (!file.is_open()) {
            std::cerr << "[readPage ERROR] file already opened." << std::endl;
            return -1; // Failed to open the file
        }

        // Seek to the start of the requested page
        file.seekg(actualPageNum * PAGE_SIZE, std::ios::beg);
        if (!file.good()) {
            std::cerr << "[readPage ERROR] Failed seek to start of page" << std::endl;
            file.close();
            return -1; // Failed to seek to the page
        }

        // Read the page into the provided memory block
        file.read(static_cast<char *>(data), PAGE_SIZE);
        if (!file.good()) {
            file.close();
            std::cerr << "[readPage ERROR] Failed to read the page into buffer." << std::endl;
            return -1; // Failed to read the page
        }

        file.close();
        readPageCounter++;
        updateMetadata();
        return 0;
    }

    RC FileHandle::writePage(PageNum pageNum, const void *data) {
        // Validate the associated file and pageNum
        if (fileName.empty() || pageNum >= totalPages) {
            return -1; // Invalid file or page number
        }

        PageNum actualPageNum = pageNum + 1; // Skip the hidden metadata page

        // Open the file in binary read/write mode
        std::fstream file(fileName, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            return -1; // Failed to open the file
        }

        // Seek to the start of the specified page
        file.seekp(actualPageNum * PAGE_SIZE, std::ios::beg);
        if (!file.good()) {
            file.close();
            return -1; // Failed to seek to the page
        }

        // Write the data to the specified page
        file.write(static_cast<const char *>(data), PAGE_SIZE);
        if (!file.good()) {
            file.close();
            return -1; // Failed to write the page
        }

        file.close();
        writePageCounter++;
        updateMetadata();
        return 0; // Success
    }

    RC FileHandle::appendPage(const void *data) {
        // Validate the associated file
        if (fileName.empty()) {
            return -1; // File is not associated
        }

        // Open the file in binary mode for appending
        std::fstream file(fileName, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            return -1; // Failed to open the file
        }

        // Seek to the end of the file (where the new page will be appended)
        file.seekp(totalPages * PAGE_SIZE, std::ios::beg);
        file.write(static_cast<const char *>(data), PAGE_SIZE);
        if (!file.good()) {
            file.close();
            return -1; // Failed to write the page
        }

        totalPages++; // Increment the total page count
        appendPageCounter++; // Increment the append page counter

        updateMetadata();

        file.close();
        return 0; // Success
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