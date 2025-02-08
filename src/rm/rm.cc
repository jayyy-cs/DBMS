#include "src/include/rm.h"
#include "src/include/rbfm.h"
#include <cstring>
#include <iostream>
#include <ostream>

namespace PeterDB {
    RelationManager &RelationManager::instance() {
        static RelationManager _relation_manager = RelationManager();
        return _relation_manager;
    }

    RelationManager::RelationManager()
    {
        Attribute attr;
        //tablesAttributes
        attr.name = "table-id";
        attr.type = TypeInt;
        attr.length = 4;
        tablesAttributes.push_back(attr);
        attr.name = "table-name";
        attr.type = TypeVarChar;
        attr.length = 50;
        tablesAttributes.push_back(attr);
        attr.name = "file-name";
        attr.type = TypeVarChar;
        attr.length = 50;
        tablesAttributes.push_back(attr);

        //columnsAttributes
        attr.name = "table-id";
        attr.type = TypeInt;
        attr.length = 4;
        columnsAttributes.push_back(attr);
        attr.name = "column-name";
        attr.type = TypeVarChar;
        attr.length = 50;
        columnsAttributes.push_back(attr);
        attr.name = "column-type";
        attr.type = TypeInt;
        attr.length = 4;
        columnsAttributes.push_back(attr);
        attr.name = "column-length";
        attr.type = TypeInt;
        attr.length = 4;
        columnsAttributes.push_back(attr);
        attr.name = "column-position";
        attr.type = TypeInt;
        attr.length = 4;
        columnsAttributes.push_back(attr);
    };

    RelationManager::~RelationManager() {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        for (auto &entry : openFileHandles) {
            rbfm.closeFile(entry.second);
        }
        openFileHandles.clear();
    };

    RelationManager::RelationManager(const RelationManager &) = default;

    RelationManager &RelationManager::operator=(const RelationManager &) = default;

    RC RelationManager::insertTablesCatalog(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                        int id, const std::string &name, const std::string &fileName) {
        char *record = (char *)malloc(PAGE_SIZE); // Allocate memory for the record
        if (!record) {
            std::cerr << "Failed to allocate memory for record\n";
            return -1; // Memory allocation error
        }

        unsigned offset = 0;
        // Null-indicator: No nulls for this record
        char nullIndicator = 0x00;
        memcpy(record, &nullIndicator, 1);
        offset += 1;

        // Serialize the data
        // id
        memcpy(record + offset, &id, sizeof(int));
        offset += sizeof(int);

        // name
        unsigned nameLength = name.size();
        memcpy(record + offset, &nameLength, sizeof(unsigned)); // Length
        offset += sizeof(unsigned);
        memcpy(record + offset, name.c_str(), nameLength); // String
        offset += nameLength;

        // fileName
        unsigned fileNameLength = fileName.size();
        memcpy(record + offset, &fileNameLength, sizeof(unsigned)); // Length
        offset += sizeof(unsigned);
        memcpy(record + offset, fileName.c_str(), fileNameLength); // String
        offset += fileNameLength;

        // Insert the record into the file
        RID rid;
        RC rc = RecordBasedFileManager::instance().insertRecord(fileHandle, recordDescriptor, record, rid);
        free(record); // Free the allocated memory after use
        return rc;
    }

    RC RelationManager::insertColumnsCatalog(FileHandle &fileHandle, const std::vector<Attribute> &recordDescriptor,
                                         int tableID, const std::string &columnName, int type, int length, int position) {
        char *record = (char *)malloc(PAGE_SIZE); // Allocate memory for the record
        if (!record) {
            std::cerr << "Failed to allocate memory for record\n";
            return -1; // Memory allocation error
        }

        unsigned offset = 0;
        // Null-indicator: No nulls for this record
        char nullIndicator = 0x00;
        memcpy(record, &nullIndicator, 1);
        offset += 1;

        // Serialize the data
        // tableID
        memcpy(record + offset, &tableID, sizeof(int));
        offset += sizeof(int);

        // columnName
        unsigned columnNameLength = columnName.size();
        memcpy(record + offset, &columnNameLength, sizeof(unsigned)); // Length
        offset += sizeof(unsigned);
        memcpy(record + offset, columnName.c_str(), columnNameLength); // String
        offset += columnNameLength;

        // type
        memcpy(record + offset, &type, sizeof(int));
        offset += sizeof(int);

        // length
        memcpy(record + offset, &length, sizeof(int));
        offset += sizeof(int);

        // position
        memcpy(record + offset, &position, sizeof(int));

        // Insert the record into the file
        RID rid;
        RC rc = RecordBasedFileManager::instance().insertRecord(fileHandle, recordDescriptor, record, rid);
        free(record); // Free the allocated memory after use
        return rc;
    }

    RC RelationManager::createCatalog() {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        // Step 1: Check if the catalog already exists by creating the files
        // Create the Tables file
        if (rbfm.createFile("Tables") != 0) {
            std::cerr << "Failed to create Tables file\n";
            return -1;
        }

        // Create the Columns file
        if (rbfm.createFile("Columns") != 0) {
            std::cerr << "Failed to create Columns file\n";
            rbfm.destroyFile("Tables"); // Clean up Tables file
            return -1;
        }

        // Step 2: Open the created files
        // Open the Tables file
        if (rbfm.openFile("Tables", tablesFileHandle) != 0) {
            std::cerr << "createCatalog Failed to open Tables file\n";
            rbfm.destroyFile("Tables");
            rbfm.destroyFile("Columns");
            return -1;
        }

        // Open the Columns file
        if (rbfm.openFile("Columns", columnsFileHandle) != 0) {
            std::cerr << "Failed to open Columns file\n";
            rbfm.closeFile(tablesFileHandle);
            rbfm.destroyFile("Tables");
            rbfm.destroyFile("Columns");
            return -1;
        }

        // Step 3: Insert records into the "Tables" table
        insertTablesCatalog(tablesFileHandle, tablesAttributes, 1, "Tables", "Tables");
        insertTablesCatalog(tablesFileHandle, tablesAttributes, 2, "Columns", "Columns");

        // Step 4: Insert records into the "Columns" table
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "table-id", TypeInt, 4, 1);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "table-name", TypeVarChar, 50, 2);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "file-name", TypeVarChar, 50, 3);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "table-id", TypeInt, 4 ,1);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-name", TypeVarChar, 50,  2);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-type", TypeInt, 4, 3);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-length", TypeInt, 4, 4);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-position", TypeInt, 4, 5);

        rbfm.closeFile(tablesFileHandle);
        rbfm.closeFile(columnsFileHandle);
        return 0;
    }

    RC RelationManager::deleteCatalog() {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();

        // Close and free any open file handles
        for (auto &entry : openFileHandles) {
            rbfm.closeFile(entry.second);
        }
        openFileHandles.clear();

        // Attempt to destroy the "Tables" catalog file
        if (rbfm.destroyFile("Tables") != 0) {
            return -1;
        }

        // Attempt to destroy the "Columns" catalog file
        if (rbfm.destroyFile("Columns") != 0) {
            return -1;
        }

        return 0;
    }

    RC RelationManager::createTable(const std::string &tableName, const std::vector<Attribute> &attrs) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();

        // Step 1: Open the "Tables" table
        if (rbfm.openFile("Tables", tablesFileHandle) != 0) {
            return -1;
        }

        // Step 2: Scan the "Tables" table to find the largest table-id
        RM_ScanIterator rmScanIterator;
        std::vector<std::string> projectedAttributes = {"table-id"};
        int maxTableId = 0;

        if (scan("Tables", "", NO_OP, nullptr, projectedAttributes, rmScanIterator) != 0) {
            std::cerr << "[DEBUG] Failed to scan 'Tables' table" << std::endl;
            rbfm.closeFile(tablesFileHandle);
            return -1;
        }

        RID rid;
        char data[PAGE_SIZE];

        while (rmScanIterator.getNextTuple(rid, data) != RM_EOF) {
            int nullIndicatorSize = 1; // Assuming a single attribute (table-id) is projected
            int tableId;
            memcpy(&tableId, data + nullIndicatorSize, sizeof(int));
            maxTableId = std::max(maxTableId, tableId);
        }
        rmScanIterator.close();
        int newTableId = maxTableId + 1;

        // Step 3: Insert a record into the "Tables" table
        char tableRecord[PAGE_SIZE];
        int nullIndicatorSize = 1; // Single-byte null indicator for 3 fields
        char nullIndicator[1] = {0}; // No NULL fields

        unsigned offset = 0;
        memcpy(tableRecord + offset, nullIndicator, nullIndicatorSize);
        offset += nullIndicatorSize;

        memcpy(tableRecord + offset, &newTableId, sizeof(int));
        offset += sizeof(int);

        unsigned tableNameLength = tableName.length();
        memcpy(tableRecord + offset, &tableNameLength, sizeof(unsigned));
        offset += sizeof(unsigned);

        memcpy(tableRecord + offset, tableName.c_str(), tableNameLength);
        offset += tableNameLength;

        unsigned fileNameLength = tableName.length();
        memcpy(tableRecord + offset, &fileNameLength, sizeof(unsigned));
        offset += sizeof(unsigned);

        memcpy(tableRecord + offset, tableName.c_str(), fileNameLength);
        offset += fileNameLength;

        if (rbfm.insertRecord(tablesFileHandle, tablesAttributes, tableRecord, rid) != 0) {
            rbfm.closeFile(tablesFileHandle);
            return -1;
        }

        rbfm.closeFile(tablesFileHandle);

        // Step 4: Insert records into the "Columns" table for each attribute
        for (unsigned i = 0; i < attrs.size(); ++i) {
            char columnRecord[PAGE_SIZE];
            char columnNullIndicator[1] = {0}; // No NULL fields
            unsigned columnOffset = 0;

            memcpy(columnRecord + columnOffset, columnNullIndicator, nullIndicatorSize);
            columnOffset += nullIndicatorSize;

            memcpy(columnRecord + columnOffset, &newTableId, sizeof(int));
            columnOffset += sizeof(int);

            unsigned columnNameLength = attrs[i].name.length();
            memcpy(columnRecord + columnOffset, &columnNameLength, sizeof(unsigned));
            columnOffset += sizeof(unsigned);

            memcpy(columnRecord + columnOffset, attrs[i].name.c_str(), columnNameLength);
            columnOffset += columnNameLength;

            memcpy(columnRecord + columnOffset, &attrs[i].type, sizeof(int));
            columnOffset += sizeof(int);

            memcpy(columnRecord + columnOffset, &attrs[i].length, sizeof(int));
            columnOffset += sizeof(int);

            int columnPosition = i + 1;
            memcpy(columnRecord + columnOffset, &columnPosition, sizeof(int));
            columnOffset += sizeof(int);

            if (rbfm.insertRecord(columnsFileHandle, columnsAttributes, columnRecord, rid) != 0) {
                rbfm.closeFile(columnsFileHandle);
                return -1;
            }
        }

        rbfm.closeFile(columnsFileHandle);

        // Create the actual file for the new table
        if (rbfm.createFile(tableName) != 0) {
            return -1;
        }

        return 0;
    }

    RC RelationManager::deleteTable(const std::string &tableName) {
        if (tableName == "Tables" || tableName == "Columns") {
            return -1;
        }
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();

        auto it = openFileHandles.find(tableName);
        if (it != openFileHandles.end()) {
            rbfm.closeFile(it->second);
            openFileHandles.erase(it);
        }

        auto attriIt = attributesCache.find(tableName);
        if (attriIt != attributesCache.end()) {
            rbfm.closeFile(it->second);
            attributesCache.erase(attriIt);
        }

        // Step 1: Open the "Tables" table
        if (rbfm.openFile("Tables", tablesFileHandle) != 0) {
            std::cerr << "[deleteTable DEBUG] 'Tables' table already open" << std::endl;
            return -1;
        }

        // Step 2: Scan the "Tables" table for the tableName
        RM_ScanIterator rmScanIterator;
        std::vector<std::string> projectedAttributes = {"table-id", "file-name"};
        // Serialize the value param for scan()
        unsigned tableNameLength = tableName.length();
        char *value = (char *)malloc(sizeof(unsigned) + tableNameLength);
        memcpy(value, &tableNameLength, sizeof(unsigned)); // Store length
        memcpy(value + sizeof(unsigned), tableName.c_str(), tableNameLength); // Store actual string

        if (scan("Tables", "table-name", EQ_OP, value, projectedAttributes, rmScanIterator) != 0) {
            std::cerr << "[DEBUG] Failed to scan 'Tables' table" << std::endl;
            rbfm.closeFile(tablesFileHandle);
            return -1;
        }
        RID rid;
        char data[PAGE_SIZE];
        int tableId;
        std::string fileName;

        if (rmScanIterator.getNextTuple(rid, data) == RM_EOF) {
            rmScanIterator.close();
            rbfm.closeFile(tablesFileHandle);
            return -1; // Table not found
        }

        // Extract tableId and fileName from the record
        int offset = 1; // Null-indicator size
        memcpy(&tableId, data + offset, sizeof(int));
        offset += sizeof(int);

        unsigned fileNameLength;
        memcpy(&fileNameLength, data + offset, sizeof(unsigned));
        offset += sizeof(unsigned);

        fileName.resize(fileNameLength);
        memcpy(&fileName[0], data + offset, fileNameLength);

        rmScanIterator.close();

        // Step 3: Delete record from "Tables" table
        if (rbfm.deleteRecord(tablesFileHandle, tablesAttributes, rid) != 0) {
            rbfm.closeFile(tablesFileHandle);
            return -1;
        }
        // Step 4: Close "Tables" table
        rbfm.closeFile(tablesFileHandle);


        // Step 5: Open "Columns" table
        if (rbfm.openFile("Columns", columnsFileHandle) != 0) {
            std::cerr << "[DEBUG] Failed to open 'Columns' table" << std::endl;
            return -1;
        }

        // Step 6: Scan "Columns" table for table-id
        RM_ScanIterator columnScanIterator;
        std::vector<std::string> columnProjectedAttributes = {"table-id"};
        if (scan("Columns", "table-id", EQ_OP, &tableId, columnProjectedAttributes, columnScanIterator) != 0) {
            rbfm.closeFile(columnsFileHandle);
            return -1;
        }

        // Step 7: Delete all records in "Columns" with matching table-id
        while (columnScanIterator.getNextTuple(rid, data) != RM_EOF) {
            if (rbfm.deleteRecord(columnsFileHandle, columnsAttributes, rid) != 0) {
                columnScanIterator.close();
                rbfm.closeFile(columnsFileHandle);
                return -1;
            }
        }

        columnScanIterator.close();

        // Step 8: Close "Columns" table
        rbfm.closeFile(columnsFileHandle);

        // Step 9: Delete the actual file
        if (rbfm.destroyFile(fileName) != 0) {
            return -1;
        }

        return 0; // Success
    }

    RC RelationManager::getAttributes(const std::string &tableName, std::vector<Attribute> &attrs) {
        auto it = attributesCache.find(tableName);
        if (it != attributesCache.end()) {
            attrs = it->second; // Return cached attributes
            return 0;
        }

        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        // Step 1: Open the "Tables" table
        if (rbfm.openFile("Tables", tablesFileHandle) != 0) {
            std::cout << "[DEBUG] Failed to open 'Tables' table" << std::endl;
            return -1;
        }

        // Step 2: Scan the "Tables" table for the tableName
        RM_ScanIterator rmScanIterator;
        std::vector<std::string> projectedAttributes = {"table-id"};
        // Serialize the value param for scan()
        unsigned tableNameLength = tableName.length();
        char *value = (char *)malloc(sizeof(unsigned) + tableNameLength);
        memcpy(value, &tableNameLength, sizeof(unsigned)); // Store length
        memcpy(value + sizeof(unsigned), tableName.c_str(), tableNameLength); // Store actual string

        if (scan("Tables", "table-name", EQ_OP, value, projectedAttributes, rmScanIterator) != 0) {
            std::cerr << "[DEBUG] Failed to scan 'Tables' table" << std::endl;
            rbfm.closeFile(tablesFileHandle);
            return -1;
        }
        RID rid;
        char data[PAGE_SIZE];
        int tableId;
        std::string fileName;

        if (rmScanIterator.getNextTuple(rid, data) == RM_EOF) {
            std::cerr << "[getAttributes DEBUG] Failed to getNextTuple in Tables table" << std::endl;
            rmScanIterator.close();
            rbfm.closeFile(tablesFileHandle);
            return -1; // Table not found
        }

        // Extract tableId
        int offset = 1; // Null-indicator size
        memcpy(&tableId, data + offset, sizeof(int));

        rmScanIterator.close();
        // Step 4: Close "Tables" table
        rbfm.closeFile(tablesFileHandle);

        if (rbfm.openFile("Columns", columnsFileHandle) != 0) {
            std::cerr << "[DEBUG] Failed to open 'Columns' table" << std::endl;
            return -1;
        }

        // Step 6: Scan "Columns" table for table-id
        RM_ScanIterator columnScanIterator;
        std::vector<std::string> columnProjectedAttributes = {"column-name", "column-type", "column-length", "column-position"};;
        if (scan("Columns", "table-id", EQ_OP, &tableId, columnProjectedAttributes, columnScanIterator) != 0) {
            std::cerr << "[getAttributes DEBUG] Failed to scan 'Columns' table" << std::endl;
            rbfm.closeFile(columnsFileHandle);
            return -1;
        }
        // Step 7: Get the col-name, col-type, col-length, and col-position

        while (columnScanIterator.getNextTuple(rid, data) != RM_EOF) {
            int nullIndicatorSize = 1;
            unsigned offset = nullIndicatorSize;

            // Extract column-name
            unsigned varcharLength;
            memcpy(&varcharLength, data + offset, sizeof(unsigned));
            offset += sizeof(unsigned);
            std::string columnName(data + offset, varcharLength);
            offset += varcharLength;

            // Extract column-type
            AttrType columnType;
            memcpy(&columnType, data + offset, sizeof(int));
            offset += sizeof(int);

            // Extract column-length
            int columnLength;
            memcpy(&columnLength, data + offset, sizeof(int));
            offset += sizeof(int);

            // Extract column-position
            int columnPosition;
            memcpy(&columnPosition, data + offset, sizeof(int));

            Attribute attr;
            attr.name = columnName;
            attr.type = columnType;
            attr.length = columnLength;
            attrs.push_back(attr);
        }
        columnScanIterator.close();
        rbfm.closeFile(columnsFileHandle);

        attributesCache[tableName] = attrs;
        return 0;
    }

    RC RelationManager::getFileHandle(const std::string &tableName, FileHandle *&fileHandle) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();

        // Check if file is already open
        if (openFileHandles.find(tableName) != openFileHandles.end()) {
            fileHandle = &openFileHandles[tableName];
            return 0;
        }

        // If not open, open it and store in cache
        FileHandle newFileHandle;
        if (rbfm.openFile(tableName, newFileHandle) != 0) {
            std::cerr << "[getFileHandle DEBUG] Failed to open table file: " << tableName << std::endl;
            return -1;
        }

        auto [insertedIt, success] = openFileHandles.emplace(tableName, std::move(newFileHandle));
        if (!success) {
            std::cerr << "[getFileHandle DEBUG] Failed to insert file handle for: " << tableName << std::endl;
            return -1;
        }

        // Correctly set fileHandle to point to the stored object
        fileHandle = &(insertedIt->second);
        return 0;
    }

    RC RelationManager::insertTuple(const std::string &tableName, const void *data, RID &rid) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        std::vector<Attribute> recordDescriptor;

        if (tableName == "Tables" || tableName == "Columns") {
            return -1;
        }
        if (getAttributes(tableName, recordDescriptor) != 0) {
            std::cerr << "[DEBUG] Failed to get attributes for table: " << tableName << std::endl;
            return -1;
        }

        FileHandle *fileHandle;
        if (getFileHandle(tableName, fileHandle) != 0) {
            return -1;
        }

        RC rc = rbfm.insertRecord(*fileHandle, recordDescriptor, data, rid);
        if (rc != 0) {
            std::cerr << "[DEBUG] Failed to insert record into table: " << tableName << std::endl;
        }

        return rc;
    }

    RC RelationManager::deleteTuple(const std::string &tableName, const RID &rid) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        std::vector<Attribute> recordDescriptor;

        if (tableName == "Tables" || tableName == "Columns") {
            return -1;
        }

        if (getAttributes(tableName, recordDescriptor) != 0) {
            std::cerr << "[DEBUG] Failed to get attributes for table: " << tableName << std::endl;
            return -1;
        }

        FileHandle *fileHandle;
        if (getFileHandle(tableName, fileHandle) != 0) {
            return -1;
        }

        RC rc = rbfm.deleteRecord(*fileHandle, recordDescriptor, rid);
        if (rc != 0) {
            std::cerr << "[DEBUG] Failed to delete record into table: " << tableName << std::endl;
        }

        return rc;
    }

    RC RelationManager::updateTuple(const std::string &tableName, const void *data, const RID &rid) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        std::vector<Attribute> recordDescriptor;
        if (getAttributes(tableName, recordDescriptor) != 0) {
            std::cerr << "[DEBUG] Failed to get attributes for table: " << tableName << std::endl;
            return -1;
        }

        FileHandle *fileHandle;
        if (getFileHandle(tableName, fileHandle) != 0) {
            return -1;
        }

        RC rc = rbfm.updateRecord(*fileHandle, recordDescriptor, data, rid);
        if (rc != 0) {
            std::cerr << "[DEBUG] Failed to update record into table: " << tableName << std::endl;
        }

        return rc;
    }

    RC RelationManager::readTuple(const std::string &tableName, const RID &rid, void *data) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        std::vector<Attribute> recordDescriptor;

        if (getAttributes(tableName, recordDescriptor) != 0) {
            std::cerr << "[DEBUG] Failed to get attributes for table: " << tableName << std::endl;
            return -1;
        }

        FileHandle *fileHandle;
        if (getFileHandle(tableName, fileHandle) != 0) {
            return -1;
        }

        RC rc = rbfm.readRecord(*fileHandle, recordDescriptor, rid, data);
        if (rc != 0) {
            std::cerr << "[DEBUG] Failed to read record into table: " << tableName << std::endl;
        }

        return rc;
    }

    RC RelationManager::printTuple(const std::vector<Attribute> &attrs, const void *data, std::ostream &out) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        return rbfm.printRecord(attrs, data, out);
    }

    RC RelationManager::readAttribute(const std::string &tableName, const RID &rid, const std::string &attributeName,
                                      void *data) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        // Step 1: Retrieve the record descriptor for the table
        std::vector<Attribute> recordDescriptor;
        if (getAttributes(tableName, recordDescriptor) != 0) {
            std::cerr << "[readAttribute DEBUG] Failed to get attributes for table: " << tableName << std::endl;
            return -1;
        }

        // Step 2: Open the file corresponding to the table
        FileHandle fileHandle;
        if (rbfm.openFile(tableName, fileHandle) != 0) {
            std::cerr << "[readAttribute DEBUG] Failed to open table file: " << tableName << std::endl;
            return -1;
        }

        // Step 3: Read the specific attribute from the record
        RC rc = rbfm.readAttribute(fileHandle, recordDescriptor, rid, attributeName, data);
        if (rc != 0) {
            std::cerr << "[readAttribute DEBUG] Failed to read attribute: " << attributeName << " from table: " << tableName << std::endl;
        }

        // Step 4: Close the file
        rbfm.closeFile(fileHandle);

        return rc;
    }

    RC RelationManager::scan(const std::string &tableName,
                             const std::string &conditionAttribute,
                             const CompOp compOp,
                             const void *value,
                             const std::vector<std::string> &attributeNames,
                             RM_ScanIterator &rm_ScanIterator) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        FileHandle *fileHandle = nullptr;
        std::vector<Attribute> recordDescriptor;

        if (tableName == "Tables") {
            fileHandle = &tablesFileHandle;
            recordDescriptor = tablesAttributes;
        } else if (tableName == "Columns") {
            fileHandle = &columnsFileHandle;
            recordDescriptor = columnsAttributes;
        } else {
            if (getFileHandle(tableName, fileHandle) != 0) {
                std::cerr << "[scan DEBUG] Failed to open table: " << tableName << std::endl;
                return -1;
            }
            //  Retrieve the record descriptor
            if (getAttributes(tableName, recordDescriptor) != 0) {
                std::cerr << "[scan DEBUG] Failed to get attributes for table: " << tableName << std::endl;
                return -1;
            }
        }

        // Initialize the RBFM scan iterator
        RBFM_ScanIterator rbfmScanIterator;
        RC rc = rbfm.scan(*fileHandle, recordDescriptor, conditionAttribute, compOp, value, attributeNames, rbfmScanIterator);

        if (rc != 0) {
            std::cerr << "[DEBUG] Failed to initialize RBFM scan for table: " << tableName << std::endl;
            return rc;
        }

        // Step 3: Assign the RBFM scan iterator to the RM_ScanIterator
        rm_ScanIterator.rbfmScanIterator = std::move(rbfmScanIterator);

        return 0;
    }

    RM_ScanIterator::RM_ScanIterator() = default;

    RM_ScanIterator::~RM_ScanIterator() = default;

    RC RM_ScanIterator::getNextTuple(RID &rid, void *data) {
        return rbfmScanIterator.getNextRecord(rid, data);;
    }

    RC RM_ScanIterator::close() {
        return rbfmScanIterator.close();
    }

    // Extra credit work
    RC RelationManager::dropAttribute(const std::string &tableName, const std::string &attributeName) {
        return -1;
    }

    // Extra credit work
    RC RelationManager::addAttribute(const std::string &tableName, const Attribute &attr) {
        return -1;
    }

    // QE IX related
    RC RelationManager::createIndex(const std::string &tableName, const std::string &attributeName){
        return -1;
    }

    RC RelationManager::destroyIndex(const std::string &tableName, const std::string &attributeName){
        return -1;
    }

    // indexScan returns an iterator to allow the caller to go through qualified entries in index
    RC RelationManager::indexScan(const std::string &tableName,
                 const std::string &attributeName,
                 const void *lowKey,
                 const void *highKey,
                 bool lowKeyInclusive,
                 bool highKeyInclusive,
                 RM_IndexScanIterator &rm_IndexScanIterator){
        return -1;
    }


    RM_IndexScanIterator::RM_IndexScanIterator() = default;

    RM_IndexScanIterator::~RM_IndexScanIterator() = default;

    RC RM_IndexScanIterator::getNextEntry(RID &rid, void *key){
        return -1;
    }

    RC RM_IndexScanIterator::close(){
        return -1;
    }

} // namespace PeterDB