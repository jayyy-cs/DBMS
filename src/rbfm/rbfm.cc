#include "src/include/rbfm.h"
#include <cstring>
#include <cmath>
#include <iostream>


namespace PeterDB {
    RecordBasedFileManager &RecordBasedFileManager::instance() {
        static RecordBasedFileManager _rbf_manager = RecordBasedFileManager();
        return _rbf_manager;
    }

    RecordBasedFileManager::RecordBasedFileManager() = default;

    RecordBasedFileManager::~RecordBasedFileManager() = default;

    RecordBasedFileManager::RecordBasedFileManager(const RecordBasedFileManager &) = default;

    RecordBasedFileManager &RecordBasedFileManager::operator=(const RecordBasedFileManager &) = default;

    RC RecordBasedFileManager::createFile(const std::string &fileName) {
        return PagedFileManager::instance().createFile(fileName);
    }

    RC RecordBasedFileManager::destroyFile(const std::string &fileName) {
        return PagedFileManager::instance().destroyFile(fileName);
    }

    RC RecordBasedFileManager::openFile(const std::string &fileName, FileHandle &fileHandle) {
        return PagedFileManager::instance().openFile(fileName, fileHandle);
    }

    RC RecordBasedFileManager::closeFile(FileHandle &fileHandle) {
        return PagedFileManager::instance().closeFile(fileHandle);
    }

    unsigned RecordBasedFileManager::serializeRecord(const std::vector<Attribute> &recordDescriptor, const void *data, char *serializedRecord) {
        unsigned offset = 0;

        // Number of fields and null-indicator size
        unsigned numFields = recordDescriptor.size();
        unsigned nullIndicatorSize = std::ceil((double)numFields / 8);

        // Copy the null-indicator
        const char *nullIndicator = static_cast<const char *>(data);
        std::memcpy(serializedRecord, nullIndicator, nullIndicatorSize);
        offset += nullIndicatorSize;

        const char *fieldData = static_cast<const char *>(data) + nullIndicatorSize;

        // Iterate through each field and serialize
        for (unsigned i = 0; i < numFields; ++i) {
            const bool isNull = nullIndicator[i / 8] & (1 << (7 - (i % 8)));

            if (!isNull) {
                // Serialize the field based on its type
                if (recordDescriptor[i].type == TypeInt) {
                    std::memcpy(serializedRecord + offset, fieldData, sizeof(int));
                    offset += sizeof(int);
                    fieldData += sizeof(int);
                } else if (recordDescriptor[i].type == TypeReal) {
                    std::memcpy(serializedRecord + offset, fieldData, sizeof(float));
                    offset += sizeof(float);
                    fieldData += sizeof(float);
                } else if (recordDescriptor[i].type == TypeVarChar) {
                    // Serialize the varchar: length + string
                    unsigned varcharLength;
                    std::memcpy(&varcharLength, fieldData, sizeof(unsigned)); // Extract length
                    std::memcpy(serializedRecord + offset, &varcharLength, sizeof(unsigned));
                    offset += sizeof(unsigned);
                    fieldData += sizeof(unsigned);

                    std::memcpy(serializedRecord + offset, fieldData, varcharLength); // Copy the actual string
                    offset += varcharLength;
                    fieldData += varcharLength;
                }
            }

        }

        return offset;
    }

    RC RecordBasedFileManager::insertRecord(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                            const void *data, RID &rid) {
        // Step 1: Serialize the record
        char *serializedRecord = (char *)malloc(PAGE_SIZE); // Allocate memory for serialized record
        if (serializedRecord == nullptr) return -1; // Check for allocation failure
        unsigned recordSize = serializeRecord(recordDescriptor, data, serializedRecord);

        if (recordSize + 2 * sizeof(unsigned) > PAGE_SIZE) {
            std::cerr << "Error: Record size exceeds page size\n";
            free(serializedRecord);
            return -1;
        }

        // Step 2: Locate a target page
        unsigned numPages = fileHandle.getNumberOfPages();
        unsigned targetPage = 0;
        char *pageBuffer = (char *)malloc(PAGE_SIZE); // Allocate memory for page buffer
        if (pageBuffer == nullptr) {
            free(serializedRecord);
            return -1;
        }
        unsigned freeSpace = PAGE_SIZE - 2 * sizeof(unsigned), numSlots = 0;

        // Look for a page with enough free space from the start of the file.
        for (unsigned i = 0; i < numPages; ++i) {
            if (fileHandle.readPage(i, pageBuffer) != 0) {
                free(serializedRecord);
                free(pageBuffer);
                return -1;
            }
            // Read free space and number of slots
            std::memcpy(&freeSpace, pageBuffer + PAGE_SIZE - sizeof(unsigned), sizeof(unsigned));
            std::memcpy(&numSlots, pageBuffer + PAGE_SIZE - 2 * sizeof(unsigned), sizeof(unsigned));

            if (freeSpace >= recordSize + 2 * sizeof(unsigned)) { // Record size + slot entry
                targetPage = i;
                break; // Use this page
            }
        }

        // If no page has enough space, append a new page
        if (targetPage == numPages) {
            std::memset(pageBuffer, 0, PAGE_SIZE);
            freeSpace = PAGE_SIZE - 2 * sizeof(unsigned);
            numSlots = 0;
            std::memcpy(pageBuffer + PAGE_SIZE - sizeof(unsigned), &freeSpace, sizeof(unsigned));
            std::memcpy(pageBuffer + PAGE_SIZE - 2 * sizeof(unsigned), &numSlots, sizeof(unsigned));
            if (fileHandle.appendPage(pageBuffer) != 0) {
                free(serializedRecord);
                free(pageBuffer);
                return -1;
            }
        }

        // Step 3: Insert the record
        unsigned insertOffset = 0;
        if (freeSpace < recordSize + 2 * sizeof(unsigned)) { // check for space
            // Initialize a new page
            std::memset(pageBuffer, 0, PAGE_SIZE); // Clear the page buffer
            freeSpace = PAGE_SIZE - 2 * sizeof(unsigned); // Reset free space for a new page
            numSlots = 0; // No slots yet in the new page
            insertOffset = 0; // New page starts at offset 0

            // Update metadata for the new page
            std::memcpy(pageBuffer + PAGE_SIZE - sizeof(unsigned), &freeSpace, sizeof(unsigned)); // Free space
            std::memcpy(pageBuffer + PAGE_SIZE - 2 * sizeof(unsigned), &numSlots, sizeof(unsigned)); // Slot count

            // Append the new page
            if (fileHandle.appendPage(pageBuffer) != 0) {
                free(serializedRecord);
                free(pageBuffer);
                return -1;
            }

            // Update targetPage to the newly appended page
            targetPage = numPages;
        } else {
            if (numSlots > 0) {
                unsigned lastSlotEndOffset = 0;
                // Locate the last slot entry in the slot directory
                unsigned lastSlotOffset = PAGE_SIZE - (numSlots * 2 * sizeof(unsigned)) - 2 * sizeof(unsigned);
                std::memcpy(&lastSlotEndOffset, pageBuffer + lastSlotOffset, sizeof(unsigned));
                insertOffset = lastSlotEndOffset; // Set the insert offset to the end of the last record
            } else {
                insertOffset = 0;
            }
        }

        std::memcpy(pageBuffer + insertOffset, serializedRecord, recordSize); // Copy record to the page

        // Step 4: Update the slot directory
        unsigned newSlotEndOffset = insertOffset + recordSize;
        unsigned newSlotOffset = PAGE_SIZE - ((numSlots + 1) * 2 * sizeof(unsigned)) - 2 * sizeof(unsigned);
        std::memcpy(pageBuffer + newSlotOffset, &newSlotEndOffset, sizeof(unsigned)); // Record end position
        std::memcpy(pageBuffer + newSlotOffset + sizeof(unsigned), &recordSize, sizeof(unsigned)); // Record size
        // Update free space and slot count
        freeSpace -= (recordSize + 2 * sizeof(unsigned));
        numSlots++;
        std::memcpy(pageBuffer + PAGE_SIZE - sizeof(unsigned), &freeSpace, sizeof(unsigned));
        std::memcpy(pageBuffer + PAGE_SIZE - 2 * sizeof(unsigned), &numSlots, sizeof(unsigned));
        // Write the updated page back to disk
        if (fileHandle.writePage(targetPage, pageBuffer) != 0) {
            free(serializedRecord);
            free(pageBuffer);
            return -1;
        }
        // Step 5: Set the RID
        rid.pageNum = targetPage;
        rid.slotNum = numSlots;
        free(serializedRecord);
        free(pageBuffer);
        return 0;
    }

    RC RecordBasedFileManager::readRecord(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                          const RID &rid, void *data) {


        // Step 1: Read the specified page into a buffer
        char *pageBuffer = (char *)malloc(PAGE_SIZE); // Allocate memory for page buffer
        if (pageBuffer == nullptr) return -1; // Check for allocation failure
        if (fileHandle.readPage(rid.pageNum, pageBuffer) != 0) {
            free(pageBuffer);
            return -1;
        }

        // Step 2: Access the slot directory to retrieve the record's offset and size

        unsigned slotOffset = PAGE_SIZE - rid.slotNum * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
        unsigned recordEndOffset = 0, recordSize = 0;

        // Validate the slot entry
        std::memcpy(&recordEndOffset, pageBuffer + slotOffset, sizeof(unsigned));
        std::memcpy(&recordSize, pageBuffer + slotOffset + sizeof(unsigned), sizeof(unsigned));

        if (recordEndOffset == 0 || recordSize == 0) {
            free(pageBuffer);
            return -1;
        }

        // Step 3: Calculate the record's start offset
        unsigned recordStartOffset = recordEndOffset - recordSize;

        // Step 4: Copy the record data from the page buffer into the output buffer
        std::memcpy(data, pageBuffer + recordStartOffset, recordSize);

        free(pageBuffer);
        return 0; // Success
    }

    RC RecordBasedFileManager::deleteRecord(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                            const RID &rid) {
        return -1;
    }

    RC RecordBasedFileManager::printRecord(const std::vector<Attribute> &recordDescriptor, const void *data,
                                           std::ostream &out) {
        unsigned numFields = recordDescriptor.size();
        unsigned nullIndicatorSize = std::ceil((double)numFields / 8);

        const char *nullIndicator = static_cast<const char *>(data); // Null-indicator starts at the beginning of `data`
        const char *fieldData = static_cast<const char *>(data) + nullIndicatorSize; // Data starts after null-indicator

        for (unsigned i = 0; i < numFields; ++i) {
            // Check if the current field is null
            bool isNull = nullIndicator[i / 8] & (1 << (7 - (i % 8)));

            // Append the field name to the output
            out << recordDescriptor[i].name << ": ";

            if (isNull) {
                out << "NULL";
            } else {
                // Print the field value based on its type
                if (recordDescriptor[i].type == TypeInt) {
                    int intValue;
                    std::memcpy(&intValue, fieldData, sizeof(int));
                    out << intValue;
                    fieldData += sizeof(int);
                } else if (recordDescriptor[i].type == TypeReal) {
                    float realValue;
                    std::memcpy(&realValue, fieldData, sizeof(float));
                    float roundedValue = std::round(realValue * 10.0f) / 10.0f;
                    out << roundedValue;
                    fieldData += sizeof(float);
                } else if (recordDescriptor[i].type == TypeVarChar) {
                    unsigned varcharLength;
                    std::memcpy(&varcharLength, fieldData, sizeof(unsigned)); // Get the length of the string
                    fieldData += sizeof(unsigned);

                    std::string varcharValue(fieldData, varcharLength); // Extract the string
                    out << varcharValue;
                    fieldData += varcharLength;
                }
            }

            // Add a comma and space after each field except the last one
            if (i != numFields - 1) {
                out << ", ";
            }
        }

        // Add a newline at the end
        out << "\n";

        return 0;
    }

    RC RecordBasedFileManager::updateRecord(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                            const void *data, const RID &rid) {
        return -1;
    }

    RC RecordBasedFileManager::readAttribute(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                             const RID &rid, const std::string &attributeName, void *data) {
        return -1;
    }

    RC RecordBasedFileManager::scan(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                    const std::string &conditionAttribute, const CompOp compOp, const void *value,
                                    const std::vector<std::string> &attributeNames,
                                    RBFM_ScanIterator &rbfm_ScanIterator) {
        return -1;
    }

} // namespace PeterDB
