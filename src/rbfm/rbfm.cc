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


        // Ensure record size is at least 8 bytes
        if (recordSize < 8) {
            recordSize = 8; // Enforce minimum record size
        }

        if (recordSize + 2 * sizeof(unsigned) > PAGE_SIZE) {
            std::cerr << "Error: Record size exceeds page size\n";
            free(serializedRecord);
            return -1;
        }

        // Step 2: Locate a target page
        unsigned numPages = fileHandle.getNumberOfPages();
        char *pageBuffer = (char *)malloc(PAGE_SIZE); // Allocate memory for page buffer
        if (pageBuffer == nullptr) {
            free(serializedRecord);
            return -1;
        }
        unsigned freeSpace = PAGE_SIZE - 2 * sizeof(unsigned), numSlots = 0;

        // Step 2: Locate a target page using a free space index (unordered_map)
        std::unordered_map<unsigned, unsigned>::iterator it;
        unsigned targetPage = numPages;  // Default to a new page

        for (it = freeSpaceIndex.begin(); it != freeSpaceIndex.end(); ++it) {
            if (it->second >= recordSize + 2 * sizeof(unsigned)) {
                targetPage = it->first;
                freeSpace = it->second;
                break;
            }
        }

        // If no existing page has enough space, allocate a new page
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
            // Add new page to free space index
            freeSpaceIndex[targetPage] = freeSpace;
        } else {
            if (fileHandle.readPage(targetPage, pageBuffer) != 0) {
                free(serializedRecord);
                free(pageBuffer);
                return -1;
            }
            std::memcpy(&freeSpace, pageBuffer + PAGE_SIZE - sizeof(unsigned), sizeof(unsigned));
            std::memcpy(&numSlots, pageBuffer + PAGE_SIZE - 2 * sizeof(unsigned), sizeof(unsigned));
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
                unsigned greatestRecordPosition = 0;
                // Iterate through the slot directory to find the greatest record position
                for (unsigned i = 1; i <= numSlots; ++i) {
                    unsigned slotEntryOffset = PAGE_SIZE - i * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
                    unsigned recordEndOffset = 0, slotEntryRecordSize = 0;
                    // Read record end offset and size
                    std::memcpy(&recordEndOffset, pageBuffer + slotEntryOffset, sizeof(unsigned));
                    std::memcpy(&slotEntryRecordSize, pageBuffer + slotEntryOffset + sizeof(unsigned), sizeof(unsigned));

                    // Skip empty slots
                    if (recordEndOffset == 0 && slotEntryRecordSize == 0) {
                        continue;
                    }

                    // Update the greatest record position
                    if (recordEndOffset > greatestRecordPosition) {
                        greatestRecordPosition = recordEndOffset;
                    }
                }

                // Set the insert offset to the greatest record position
                insertOffset = greatestRecordPosition;
            } else {
                insertOffset = 0;
            }
        }

        std::memcpy(pageBuffer + insertOffset, serializedRecord, recordSize); // Copy record to the page

        // Step 4: Update the slot directory
        unsigned emptySlotIndex = 0;
        bool foundEmptySlot = false;

        for (unsigned i = 0; i < numSlots; ++i) {
            unsigned slotEntryOffset = PAGE_SIZE - (i + 1) * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
            unsigned offset = 0, size = 0;
            std::memcpy(&offset, pageBuffer + slotEntryOffset, sizeof(unsigned));
            std::memcpy(&size, pageBuffer + slotEntryOffset + sizeof(unsigned), sizeof(unsigned));

            if (offset == 0 && size == 0) { // Empty slot found
                emptySlotIndex = i;
                foundEmptySlot = true;
                break;
            }
        }
        unsigned newSlotIndex = foundEmptySlot ? emptySlotIndex : numSlots; // Use empty slot or next slot
        unsigned newSlotOffset = PAGE_SIZE - (newSlotIndex + 1) * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
        unsigned recordEndOffset = insertOffset + recordSize;

        std::memcpy(pageBuffer + newSlotOffset, &recordEndOffset, sizeof(unsigned));
        std::memcpy(pageBuffer + newSlotOffset + sizeof(unsigned), &recordSize, sizeof(unsigned));

        if (!foundEmptySlot) numSlots++;
        freeSpace -= (recordSize + 2 * sizeof(unsigned));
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
        rid.slotNum = newSlotIndex + 1;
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
            std::cerr << "[readRecord ERROR] read PageNum failed." << std::endl;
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
            std::cerr << "[readRecord ERROR] recordEndOffset == 0 || recordSize == 0" << std::endl;
            return -1;
        }

        // Step 3: Check for tombstone
        if (recordSize == 0xFFFFFFFF) {
            // The current record is a tombstone, follow the pointer
            unsigned newPageNum = 0, newSlotNum = 0;
            char nullIndicator = 0;

            // The tombstone contains the new RID
            unsigned recordStartOffset = recordEndOffset - (1 + 2 * sizeof(unsigned)); // (NullIndicator + 2 unsigned)

            // Read the null-indicator
            std::memcpy(&nullIndicator, pageBuffer + recordStartOffset, 1);

            std::memcpy(&newPageNum, pageBuffer + recordStartOffset + 1, sizeof(unsigned));
            std::memcpy(&newSlotNum, pageBuffer + recordStartOffset + 1 + sizeof(unsigned), sizeof(unsigned));

            // Follow the tombstone to the new RID and recursively call readRecord
            RID newRID;
            newRID.pageNum = newPageNum;
            newRID.slotNum = newSlotNum;

            free(pageBuffer);
            return readRecord(fileHandle, recordDescriptor, newRID, data);
        }

        // Step 4: Calculate the record's start offset
        unsigned recordStartOffset = recordEndOffset - recordSize;

        // Step 4: Copy the record data from the page buffer into the output buffer
        std::memcpy(data, pageBuffer + recordStartOffset, recordSize);

        free(pageBuffer);
        return 0; // Success
    }

    RC RecordBasedFileManager::deleteRecord(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                            const RID &rid) {
         // Step 1: Validate Input
        if (rid.pageNum >= fileHandle.getNumberOfPages()) {
            std::cerr << "[deleteRecord ERROR] Invalid page number." << std::endl;
            return -1; // Invalid page number
        }

        char *pageBuffer = (char *)malloc(PAGE_SIZE); // Allocate memory for the page
        if (pageBuffer == nullptr) {
            std::cerr << "[deleteRecord ERROR] Failed to allocate memory." << std::endl;
            return -1; // Memory allocation failure
        }

        // Step 2: Read Page
        if (fileHandle.readPage(rid.pageNum, pageBuffer) != 0) {
            free(pageBuffer);
            std::cerr << "[deleteRecord ERROR] read PageNum failed." << std::endl;
            return -1; // Failed to read page
        }

        unsigned freeSpace = 0, numSlots = 0;
        std::memcpy(&freeSpace, pageBuffer + PAGE_SIZE - sizeof(unsigned), sizeof(unsigned));
        std::memcpy(&numSlots, pageBuffer + PAGE_SIZE - 2 * sizeof(unsigned), sizeof(unsigned));

        // Step 3: Access Slot Directory and Retrieve Record Details
        unsigned slotOffset = PAGE_SIZE - rid.slotNum * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
        unsigned recordEndOffset = 0, recordSize = 0;
        std::memcpy(&recordEndOffset, pageBuffer + slotOffset, sizeof(unsigned));
        std::memcpy(&recordSize, pageBuffer + slotOffset + sizeof(unsigned), sizeof(unsigned));

        // Validate Slot
        if (recordEndOffset == 0 && recordSize == 0) {
            free(pageBuffer);
            std::cerr << "[deleteRecord ERROR] recordEndOffset == 0 && recordSize == 0" << std::endl;
            return -1; // Slot is already empty or invalid
        }

         // Step 4: Handle Tombstone Records
        if (recordSize == 0xFFFFFFFF) { // Check if it's a tombstone marker
            // Read the newRID stored in the tombstone record
            RID newRID;
            std::memcpy(&newRID.pageNum, pageBuffer + recordEndOffset - 8, sizeof(unsigned));
            std::memcpy(&newRID.slotNum, pageBuffer + recordEndOffset - 4, sizeof(unsigned));

            // Recursively delete the actual record
            if (deleteRecord(fileHandle, recordDescriptor, newRID) != 0) {
                free(pageBuffer);
                return -1; // Failed to delete the actual record
            }

            // Mark this tombstone slot as empty
            recordSize = 8; // A tombstone record occupies 8 bytes
        }

        // Step 5: Shift Records Left
        unsigned recordStartOffset = recordEndOffset - recordSize;
        unsigned remainingDataSize = PAGE_SIZE - recordEndOffset - (numSlots * 2 * sizeof(unsigned)) - 2 * sizeof(unsigned);
        if (remainingDataSize > 0) {
            std::memmove(pageBuffer + recordStartOffset, pageBuffer + recordEndOffset, remainingDataSize);
        }

        // Step 6: Update Slot Entries
        for (unsigned i = 1; i <= numSlots; ++i) {
            unsigned currentSlotOffset = PAGE_SIZE - i * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
            unsigned currentPosition = 0;

            std::memcpy(&currentPosition, pageBuffer + currentSlotOffset, sizeof(unsigned));

            if (i == rid.slotNum) {
                // Mark the deleted slot as empty
                unsigned emptyPosition = 0, emptySize = 0;
                std::memcpy(pageBuffer + currentSlotOffset, &emptyPosition, sizeof(unsigned));
                std::memcpy(pageBuffer + currentSlotOffset + sizeof(unsigned), &emptySize, sizeof(unsigned));
            } else if (currentPosition > recordStartOffset) {
                // Update the record position for shifted records
                currentPosition -= recordSize;
                std::memcpy(pageBuffer + currentSlotOffset, &currentPosition, sizeof(unsigned));
            }
        }

        // Step 7: Update Metadata
        freeSpace += recordSize + 2 * sizeof(unsigned); // Increase free space by the record size and slot entry
        std::memcpy(pageBuffer + PAGE_SIZE - sizeof(unsigned), &freeSpace, sizeof(unsigned));

        // Step 8: Write Page Back
        if (fileHandle.writePage(rid.pageNum, pageBuffer) != 0) {
            free(pageBuffer);
            std::cerr << "[deleteRecord ERROR] write page failed." << std::endl;
            return -1; // Failed to write page
        }

        free(pageBuffer);
        return 0;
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
                    out << realValue;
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

        out << "\n";

        return 0;
    }

    RC RecordBasedFileManager::updateRecord(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                            const void *data, const RID &rid) {
        if (rid.pageNum >= fileHandle.getNumberOfPages()) {
            return -1; // Invalid page number
        }

        char *pageBuffer = (char *)malloc(PAGE_SIZE); // Allocate memory for the page
        if (pageBuffer == nullptr) {
            return -1; // Memory allocation failure
        }

        // Step 2: Read Page
        if (fileHandle.readPage(rid.pageNum, pageBuffer) != 0) {
            free(pageBuffer);
            return -1; // Failed to read page
        }
        unsigned freeSpace = 0, numSlots = 0;
        std::memcpy(&freeSpace, pageBuffer + PAGE_SIZE - sizeof(unsigned), sizeof(unsigned));
        std::memcpy(&numSlots, pageBuffer + PAGE_SIZE - 2 * sizeof(unsigned), sizeof(unsigned));

        // Step 3: Access Slot Directory of the Update Record
        unsigned slotOffset = PAGE_SIZE - rid.slotNum * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
        unsigned recordEndOffset = 0, recordSize = 0;
        std::memcpy(&recordEndOffset, pageBuffer + slotOffset, sizeof(unsigned));
        std::memcpy(&recordSize, pageBuffer + slotOffset + sizeof(unsigned), sizeof(unsigned));

        // Validate Slot
        if (recordEndOffset == 0 || recordSize == 0) {
            free(pageBuffer);
            return -1; // Slot is empty or invalid
        }

        // Step 4: Serialize the new record
        char *serializedRecord = (char *)malloc(PAGE_SIZE); // Allocate memory for serialized record
        if (serializedRecord == nullptr) {
            free(pageBuffer);
            return -1; // Memory allocation failure
        }
        unsigned newRecordSize = serializeRecord(recordDescriptor, data, serializedRecord);
        unsigned recordStartOffset = recordEndOffset - recordSize;  // Calculate the current record start position
        // Find the endOffset of the record in the page.
        unsigned largestRecordEndOffset = 0;
        for (unsigned i = 1; i <= numSlots; ++i) {
            unsigned currentSlotOffset = PAGE_SIZE - i * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
            unsigned currentEndOffset = 0;
            std::memcpy(&currentEndOffset, pageBuffer + currentSlotOffset, sizeof(unsigned));
            largestRecordEndOffset = std::max(largestRecordEndOffset, currentEndOffset);
        }

        if (newRecordSize <= recordSize) {
            // --- Case 1: New record is shorter ---
            unsigned shiftSize = recordSize - newRecordSize;
            std::cout << "Update record Case 1" << std::endl;

            // Shift records left to fill the space
            unsigned remainingDataSize = largestRecordEndOffset - recordEndOffset;
            if (remainingDataSize > 0) {
                std::memmove(pageBuffer + recordStartOffset + newRecordSize, pageBuffer + recordEndOffset, remainingDataSize);

                // Update affected slot entries
                for (unsigned i = 1; i <= numSlots; ++i) {
                    if (i == rid.slotNum) continue;
                    unsigned currentSlotOffset = PAGE_SIZE - i * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
                    unsigned currentPosition = 0;
                    std::memcpy(&currentPosition, pageBuffer + currentSlotOffset, sizeof(unsigned));

                    if (currentPosition > recordStartOffset + newRecordSize) {
                        currentPosition -= shiftSize;
                        std::memcpy(pageBuffer + currentSlotOffset, &currentPosition, sizeof(unsigned));
                    }
                }
            }

            // Copy the new record
            std::memcpy(pageBuffer + recordStartOffset, serializedRecord, newRecordSize);

            // Update the slot entry
            unsigned newRecordEndOffset = recordStartOffset + newRecordSize;
            std::memcpy(pageBuffer + slotOffset, &newRecordEndOffset, sizeof(unsigned));
            std::memcpy(pageBuffer + slotOffset + sizeof(unsigned), &newRecordSize, sizeof(unsigned));

            // Update metadata
            freeSpace += shiftSize;
            std::memcpy(pageBuffer + PAGE_SIZE - sizeof(unsigned), &freeSpace, sizeof(unsigned));

        } else if (newRecordSize > recordSize && freeSpace >= (newRecordSize - recordSize)) {
            // --- Case 2: New record is longer but fits on the page ---
            unsigned shiftSize = newRecordSize - recordSize;
            std::cout << "Update record Case 2" << std::endl;
            // Shift records right to make space for the new record
            unsigned remainingDataSize = largestRecordEndOffset - recordEndOffset;
            if (remainingDataSize > 0) {
                std::memmove(pageBuffer + recordEndOffset + shiftSize, pageBuffer + recordEndOffset, remainingDataSize);
                // Update affected slot entries
                for (unsigned i = 1; i <= numSlots; ++i) {
                    if (i == rid.slotNum) continue;
                    unsigned currentSlotOffset = PAGE_SIZE - i * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
                    unsigned currentPosition = 0;
                    std::memcpy(&currentPosition, pageBuffer + currentSlotOffset, sizeof(unsigned));

                    if (currentPosition > recordEndOffset) {
                        currentPosition += shiftSize;
                        std::memcpy(pageBuffer + currentSlotOffset, &currentPosition, sizeof(unsigned));
                    }
                }
            }

            // Copy the new record
            std::memcpy(pageBuffer + recordStartOffset, serializedRecord, newRecordSize);

            // Update the slot entry
            recordEndOffset += shiftSize;
            std::memcpy(pageBuffer + slotOffset, &recordEndOffset, sizeof(unsigned));
            std::memcpy(pageBuffer + slotOffset + sizeof(unsigned), &newRecordSize, sizeof(unsigned));

            // Update metadata
            freeSpace -= shiftSize;
            std::memcpy(pageBuffer + PAGE_SIZE - sizeof(unsigned), &freeSpace, sizeof(unsigned));

        } else if (newRecordSize > recordSize && freeSpace < (newRecordSize - recordSize)) {
            // --- Case 3: Not enough space, record migration required ---
            std::cout << "Update record Case 3" << std::endl;
            // Locate a new page for the migrated record
            RID newRID;
            if (insertRecord(fileHandle, recordDescriptor, data, newRID) != 0) {
                free(serializedRecord);
                free(pageBuffer);
                return -1; // Failed to insert record on a new page
            }

            char nullIndicator = 0x00; // Assuming a 1-byte null-indicator where the first field is NULL
            std::memcpy(pageBuffer + recordStartOffset, &nullIndicator, sizeof(char)); // Store null-indicator

            // Store the new RID (pageNum and slotNum)
            std::memcpy(pageBuffer + recordStartOffset + sizeof(char), &newRID.pageNum, sizeof(unsigned));
            std::memcpy(pageBuffer + recordStartOffset + sizeof(char) + sizeof(unsigned), &newRID.slotNum, sizeof(unsigned));

            // Adjust the record size to 8 bytes
            unsigned tombstoneSize = 9;
            unsigned shiftSize = recordSize - tombstoneSize;

            // Shift records to the left
            unsigned remainingDataSize = largestRecordEndOffset - recordEndOffset;
            if (remainingDataSize > 0) {
                std::memmove(pageBuffer + recordStartOffset + tombstoneSize, pageBuffer + recordEndOffset, remainingDataSize);

                // Update affected slot entries
                for (unsigned i = 1; i <= numSlots; ++i) {
                    if (i == rid.slotNum) continue;
                    unsigned currentSlotOffset = PAGE_SIZE - i * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
                    unsigned currentPosition = 0;
                    std::memcpy(&currentPosition, pageBuffer + currentSlotOffset, sizeof(unsigned));

                    if (currentPosition > recordEndOffset) {
                        currentPosition -= shiftSize;
                        std::memcpy(pageBuffer + currentSlotOffset, &currentPosition, sizeof(unsigned));
                    }
                }
            }

            // Update the slot entry for the tombstone record
            recordEndOffset = recordStartOffset + tombstoneSize;
            unsigned tombstoneMarker = 0xFFFFFFFF;
            std::memcpy(pageBuffer + slotOffset, &recordEndOffset, sizeof(unsigned));
            std::memcpy(pageBuffer + slotOffset + sizeof(unsigned), &tombstoneMarker, sizeof(unsigned));

            // Update metadata
            freeSpace += shiftSize;
            std::memcpy(pageBuffer + PAGE_SIZE - sizeof(unsigned), &freeSpace, sizeof(unsigned));
        }

        // Step 6: Write the updated page back to disk
        if (fileHandle.writePage(rid.pageNum, pageBuffer) != 0) {
            free(serializedRecord);
            free(pageBuffer);
            return -1; // Failed to write page
        }

        std::memcpy(&recordSize, pageBuffer + slotOffset + sizeof(unsigned), sizeof(unsigned));
        free(serializedRecord);
        free(pageBuffer);
        return 0;
    }

    RC RecordBasedFileManager::readAttribute(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                             const RID &rid, const std::string &attributeName, void *data) {
        // Step 1: Read the specified page into a buffer
        char *pageBuffer = (char *)malloc(PAGE_SIZE);
        if (pageBuffer == nullptr) return -1; // Memory allocation failure
        if (fileHandle.readPage(rid.pageNum, pageBuffer) != 0) {
            free(pageBuffer);
            return -1; // Failed to read page
        }

        // Step 2: Access the slot directory to retrieve the record's offset and size
        unsigned slotOffset = PAGE_SIZE - rid.slotNum * 2 * sizeof(unsigned) - 2 * sizeof(unsigned);
        unsigned recordEndOffset, recordSize;
        memcpy(&recordEndOffset, pageBuffer + slotOffset, sizeof(unsigned));
        memcpy(&recordSize, pageBuffer + slotOffset + sizeof(unsigned), sizeof(unsigned));

        // Step 3: Handle tombstone (if applicable)
        if (recordSize == 0xFFFFFFFF) { // Tombstone marker
            RID newRID;
            memcpy(&newRID.pageNum, pageBuffer + recordEndOffset - 8, sizeof(unsigned));
            memcpy(&newRID.slotNum, pageBuffer + recordEndOffset - 4, sizeof(unsigned));
            free(pageBuffer);
            return readAttribute(fileHandle, recordDescriptor, newRID, attributeName, data);
        }

         // Step 4: Locate the Record in the Page
        unsigned recordStartOffset = recordEndOffset - recordSize;
        char *recordData = pageBuffer + recordStartOffset;

        // Step 5: Locate the Attribute's Index in the Record Descriptor
        int attrIndex = -1;
        for (unsigned i = 0; i < recordDescriptor.size(); ++i) {
            if (recordDescriptor[i].name == attributeName) {
                attrIndex = i;
                break;
            }
        }
        if (attrIndex == -1) {
            free(pageBuffer);
            return -1; // Attribute not found
        }

        // Step 6: Parse the Null Indicator
        unsigned nullIndicatorSize = ceil((double)recordDescriptor.size() / 8);
        const char *nullIndicator = recordData;

        // Check if the attribute is NULL
        if (nullIndicator[attrIndex / 8] & (1 << (7 - (attrIndex % 8)))) {
            char nullFlag = 0x80;
            memcpy(data, &nullFlag, sizeof(char)); // Store NULL flag
            free(pageBuffer);
            return 0; // Attribute is NULL
        }

        // Step 7: Locate the Attribute’s Value in the Record
        unsigned offset = nullIndicatorSize; // Start after null-indicator
        for (unsigned i = 0; i < attrIndex; ++i) {
            if (!(nullIndicator[i / 8] & (1 << (7 - (i % 8))))) { // If not NULL
                if (recordDescriptor[i].type == TypeInt || recordDescriptor[i].type == TypeReal) {
                    offset += sizeof(int);
                } else if (recordDescriptor[i].type == TypeVarChar) {
                    unsigned varcharLength;
                    memcpy(&varcharLength, recordData + offset, sizeof(unsigned));
                    offset += sizeof(unsigned) + varcharLength;
                }
            }
        }

        char nullFlag = 0; // Initialize null-indicator as "not NULL"

        // Copy the null-indicator to the output buffer
        memcpy(data, &nullFlag, 1);

        if (recordDescriptor[attrIndex].type == TypeInt || recordDescriptor[attrIndex].type == TypeReal) {
            // Copy 4 bytes of integer/real data after the null-indicator
            memcpy((char *)data + 1, recordData + offset, sizeof(int));
        } else if (recordDescriptor[attrIndex].type == TypeVarChar) {
            unsigned varcharLength;
            memcpy(&varcharLength, recordData + offset, sizeof(unsigned)); // Get the length
            offset += sizeof(unsigned);

            // Copy the length and the actual varchar string into data
            memcpy((char *)data + 1, &varcharLength, sizeof(unsigned));
            memcpy((char *)data + 1 + sizeof(unsigned), recordData + offset, varcharLength);
        }

        // Step 9: Cleanup and Return
        free(pageBuffer);
        return 0; // Success
    }

    RC RecordBasedFileManager::scan(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                    const std::string &conditionAttribute, const CompOp compOp, const void *value,
                                    const std::vector<std::string> &attributeNames,
                                    RBFM_ScanIterator &rbfm_ScanIterator) {

        // Step 2: Initialize the scan iterator
        rbfm_ScanIterator.fileHandle = &fileHandle; // Assign the fileHandle to the iterator
        rbfm_ScanIterator.recordDescriptor = recordDescriptor; // Copy the record descriptor into the iterator
        rbfm_ScanIterator.projectedAttributes = attributeNames;// Set up the projected attributes

        // Identify the condition attribute index
        rbfm_ScanIterator.conditionAttrIndex = -1;
        for (unsigned i = 0; i < recordDescriptor.size(); ++i) {
            if (recordDescriptor[i].name == conditionAttribute) {
                rbfm_ScanIterator.conditionAttrIndex = i;
                break;
            }
        }

        // If the condition attribute is not found and compOp is not NO_OP, return an error
        if (rbfm_ScanIterator.conditionAttrIndex == -1 && compOp != NO_OP) {
            std::cerr << "condition attribute is not found and compOp is not NO_OP" << std::endl;
            return -1;
        }

        // Store the comparison operator and condition value
        rbfm_ScanIterator.compOp = compOp;
        rbfm_ScanIterator.value = value;

        // Initialize the iterator's state
        rbfm_ScanIterator.currentPageNum = 0; // Start at the first page
        rbfm_ScanIterator.currentSlotNum = 1; // Start at the first slot

        // Allocate memory for the page buffer
        rbfm_ScanIterator.pageBuffer = malloc(PAGE_SIZE);
        if (!rbfm_ScanIterator.pageBuffer) {
            std::cout << "Memory allocation failure" << std::endl;
            return -1;
        }

        // Load the first page
        if (fileHandle.readPage(rbfm_ScanIterator.currentPageNum, rbfm_ScanIterator.pageBuffer) != 0) {
            free(rbfm_ScanIterator.pageBuffer);
            rbfm_ScanIterator.pageBuffer = nullptr;
            return 0;
        }

        return 0;
    }

    RC RBFM_ScanIterator::getNextRecord(RID &rid, void *data) {
        while (true) {
            // Step 1: Check if all pages have been scanned
            if (currentPageNum > fileHandle->getNumberOfPages()) {
                return RBFM_EOF; // End of file
            }

            // Step 2: Load the page if necessary
            if (!pageBuffer) {
                pageBuffer = malloc(PAGE_SIZE);
                if (!pageBuffer) return -1; // Memory allocation failure

                if (fileHandle->readPage(currentPageNum, pageBuffer) != 0) {
                    free(pageBuffer);
                    pageBuffer = nullptr;
                    return RBFM_EOF; // Unable to read the page
                }
            }

            // Step 3: Iterate through the slots in the current page
            unsigned numSlots = getNumberOfSlots(static_cast<char *>(pageBuffer));
            while (currentSlotNum <= numSlots) {
                // Get the record at the current slot
                char *record = getRecordAtSlot(static_cast<char *>(pageBuffer), currentSlotNum);

                // Check for tombstones or invalid slots
                if (!record) {
                    ++currentSlotNum;
                    continue;
                }
                // Step 4: Check if the record satisfies the filter condition
                if (satisfiesCondition(record)) {
                    // Project the attributes and populate the output buffer
                    projectAttributes(record, data);

                    // Set the RID for the current record
                    rid.pageNum = currentPageNum;
                    rid.slotNum = currentSlotNum;

                    ++currentSlotNum; // Move to the next slot
                    return 0; // Success
                }

                ++currentSlotNum; // Move to the next slot
            }

            // Step 5: Move to the next page if all slots are processed
            ++currentPageNum;
            currentSlotNum = 1; // Reset slot number for the new page
            free(pageBuffer);
            pageBuffer = nullptr; // Clear the buffer for the next page
        }
    }

    unsigned RBFM_ScanIterator::getNumberOfSlots(const char *pageBuffer) {
        unsigned numSlots;
        memcpy(&numSlots, pageBuffer + PAGE_SIZE - 2 * sizeof(unsigned), sizeof(unsigned));
        return numSlots;
    }

    char *RBFM_ScanIterator::getRecordAtSlot(const char *pageBuffer, unsigned slotNum) {
        // Calculate the offset of the slot entry in the slot directory
        unsigned slotEntryOffset = PAGE_SIZE - (slotNum * 2 * sizeof(unsigned)) - 2 * sizeof(unsigned);

        // Retrieve the `recordEndOffset` and `recordSize` from the slot directory
        unsigned recordEndOffset, recordSize;
        memcpy(&recordEndOffset, pageBuffer + slotEntryOffset, sizeof(unsigned));
        memcpy(&recordSize, pageBuffer + slotEntryOffset + sizeof(unsigned), sizeof(unsigned));

        // Check for tombstone (recordSize == 0xFFFFFFFF) or empty slot (recordEndOffset == 0)
        if (recordSize == 0xFFFFFFFF || recordEndOffset == 0) {
            return nullptr; // Skip tombstones or empty slots
        }
        unsigned recordStartOffset = recordEndOffset - recordSize;// Calculate the record's start offset
        return const_cast<char *>(pageBuffer) + recordStartOffset; // Return the pointer to the record
    }

    bool RBFM_ScanIterator::satisfiesCondition(const char *record) {
        if (conditionAttrIndex == -1 || compOp == NO_OP) {
            return true; // No filtering condition, always satisfies
        }
        // Null-indicator size and pointer
        unsigned nullIndicatorSize = ceil((double)recordDescriptor.size() / 8);
        const char *nullIndicator = record;
        //  1. Check if the condition attribute is NULL
        if (nullIndicator[conditionAttrIndex / 8] & (1 << (7 - (conditionAttrIndex % 8)))) {
            return false; // NULL values cannot satisfy any condition
        }
        unsigned offset = nullIndicatorSize; // Move offset past the null-indicator

        // Locate the condition attribute's value in the record
        for (int i = 0; i < conditionAttrIndex; ++i) {
            if (!(nullIndicator[i / 8] & (1 << (7 - (i % 8))))) { // If not NULL
                if (recordDescriptor[i].type == TypeInt || recordDescriptor[i].type == TypeReal) {
                    offset += sizeof(int);
                } else if (recordDescriptor[i].type == TypeVarChar) {
                    unsigned varcharLength;
                    memcpy(&varcharLength, record + offset, sizeof(unsigned));

                    // 🔹 Validate the varchar length before using it
                    if (varcharLength > PAGE_SIZE - offset) {
                        return false; // Prevents out-of-bounds read
                    }

                    offset += sizeof(unsigned) + varcharLength;
                }
            }
        }
        // Perform the comparison based on the attribute type
        if (recordDescriptor[conditionAttrIndex].type == TypeInt) {
            int actualValue;
            memcpy(&actualValue, record + offset, sizeof(int));
            int conditionValue = *(int *)value;

            switch (compOp) {
                case EQ_OP: return actualValue == conditionValue;
                case LT_OP: return actualValue < conditionValue;
                case LE_OP: return actualValue <= conditionValue;
                case GT_OP: return actualValue > conditionValue;
                case GE_OP: return actualValue >= conditionValue;
                case NE_OP: return actualValue != conditionValue;
                default: return false;
            }
        }
        if (recordDescriptor[conditionAttrIndex].type == TypeReal) {
            float actualValue;
            memcpy(&actualValue, record + offset, sizeof(float));
            float conditionValue = *(float *)value;

            switch (compOp) {
                case EQ_OP: return actualValue == conditionValue;
                case LT_OP: return actualValue < conditionValue;
                case LE_OP: return actualValue <= conditionValue;
                case GT_OP: return actualValue > conditionValue;
                case GE_OP: return actualValue >= conditionValue;
                case NE_OP: return actualValue != conditionValue;
                default: return false;
            }
        }
        if (recordDescriptor[conditionAttrIndex].type == TypeVarChar) {
            unsigned varcharLength;
            memcpy(&varcharLength, record + offset, sizeof(unsigned));
            std::string actualValue(record + offset + sizeof(unsigned), varcharLength);
            unsigned conditionVarCharLength;
            memcpy(&conditionVarCharLength, value, sizeof(unsigned));
            std::string conditionValue((char *)value + sizeof(unsigned), conditionVarCharLength);

            switch (compOp) {
                case EQ_OP: return actualValue == conditionValue;
                case LT_OP: return actualValue < conditionValue;
                case LE_OP: return actualValue <= conditionValue;
                case GT_OP: return actualValue > conditionValue;
                case GE_OP: return actualValue >= conditionValue;
                case NE_OP: return actualValue != conditionValue;
                default: return false;
            }
        }

        return false; // Fallback for unsupported types
    }

    void RBFM_ScanIterator::projectAttributes(const char *record, void *data) {
        // Null-indicator sizes
        unsigned projectedNullIndicatorSize = ceil((double)projectedAttributes.size() / 8);
        char *projectedNullIndicator = (char *)data;
        memset(projectedNullIndicator, 0, projectedNullIndicatorSize); // Initialize null-indicator to 0

        unsigned recordNullIndicatorSize = ceil((double)recordDescriptor.size() / 8);
        const char *recordNullIndicator = record;

        unsigned dataOffset = projectedNullIndicatorSize; // Start after null-indicator in the output data

        // Iterate through each attribute in the projectedAttributes list
        for (unsigned i = 0; i < projectedAttributes.size(); ++i) {
            // Find the index of the attribute in the recordDescriptor
            int attrIndex = -1;
            unsigned recordOffset = recordNullIndicatorSize;

            for (unsigned j = 0; j < recordDescriptor.size(); ++j) {
                if (recordDescriptor[j].name == projectedAttributes[i]) {
                    attrIndex = j;
                    break;
                }
                if (!(recordNullIndicator[j / 8] & (1 << (7 - (j % 8))))) {
                    if (recordDescriptor[j].type == TypeInt || recordDescriptor[j].type == TypeReal) {
                        recordOffset += sizeof(int);
                    } else if (recordDescriptor[j].type == TypeVarChar) {
                        unsigned varcharLength;
                        memcpy(&varcharLength, record + recordOffset, sizeof(unsigned));
                        recordOffset += sizeof(unsigned) + varcharLength;
                    }
                }
            }

            if (attrIndex == -1) {
                continue; // Attribute not found, skip it
            }

            // Check if the attribute is NULL
            if (recordNullIndicator[attrIndex / 8] & (1 << (7 - (attrIndex % 8)))) {
                // Mark the NULL bit in the projectedNullIndicator
                projectedNullIndicator[i / 8] |= (1 << (7 - (i % 8)));
                continue;
            }

            // Copy the attribute value into the output buffer
            if (recordDescriptor[attrIndex].type == TypeInt || recordDescriptor[attrIndex].type == TypeReal) {
                memcpy((char *)data + dataOffset, record + recordOffset, sizeof(int));
                dataOffset += sizeof(int);
            } else if (recordDescriptor[attrIndex].type == TypeVarChar) {
                unsigned varcharLength;
                memcpy(&varcharLength, record + recordOffset, sizeof(unsigned));
                memcpy((char *)data + dataOffset, &varcharLength, sizeof(unsigned));
                recordOffset += sizeof(unsigned);
                dataOffset += sizeof(unsigned);

                memcpy((char *)data + dataOffset, record + recordOffset, varcharLength);
                dataOffset += varcharLength;
            }
        }
    }

    RC RBFM_ScanIterator::close() {
        if (pageBuffer) {
            free(pageBuffer);
            pageBuffer = nullptr;
        }

        fileHandle = nullptr;
        recordDescriptor.clear();
        projectedAttributes.clear();
        conditionAttrIndex = -1;
        compOp = NO_OP;
        value = nullptr;
        currentPageNum = 0;
        currentSlotNum = 1;
        return 0;
    }

} // namespace PeterDB
