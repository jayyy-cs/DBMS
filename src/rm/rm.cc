#include "src/include/rm.h"
#include "src/include/rbfm.h"
#include "src/include/ix.h"
#include <cstring>
#include <iostream>
#include <ostream>
#include <cmath>

namespace PeterDB {
    RelationManager &RelationManager::instance() {
        static RelationManager _relation_manager = RelationManager();
        return _relation_manager;
    }

    RelationManager::RelationManager()
    {
        Attribute attr;
        //tablesAttributes
        attr.name = "table-id"; attr.type = TypeInt; attr.length = 4;
        tablesAttributes.push_back(attr);
        attr.name = "table-name"; attr.type = TypeVarChar; attr.length = 50;
        tablesAttributes.push_back(attr);
        attr.name = "file-name"; attr.type = TypeVarChar; attr.length = 50;
        tablesAttributes.push_back(attr);

        //columnsAttributes
        attr.name = "table-id"; attr.type = TypeInt; attr.length = 4;
        columnsAttributes.push_back(attr);
        attr.name = "column-name"; attr.type = TypeVarChar; attr.length = 50;
        columnsAttributes.push_back(attr);
        attr.name = "column-type"; attr.type = TypeInt; attr.length = 4;
        columnsAttributes.push_back(attr);
        attr.name = "column-length"; attr.type = TypeInt; attr.length = 4;
        columnsAttributes.push_back(attr);
        attr.name = "column-position"; attr.type = TypeInt; attr.length = 4;
        columnsAttributes.push_back(attr);

        // Indexes Attributes
        attr.name = "table-name"; attr.type = TypeVarChar; attr.length = 50;
        indexesAttributes.push_back(attr);
        attr.name = "column-name"; attr.type = TypeVarChar; attr.length = 50;
        indexesAttributes.push_back(attr);
        attr.name = "index-file-name"; attr.type = TypeVarChar; attr.length = 50;
        indexesAttributes.push_back(attr);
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

        // Step 1: Create Catalog Tables
        if (rbfm.createFile("Tables") != 0 ||
            rbfm.createFile("Columns") != 0 ||
            rbfm.createFile("Indexes") != 0) {
            return -1;
            }

        // Step 2: Open Tables, Columns, and Indexes files
        if (rbfm.openFile("Tables", tablesFileHandle) != 0 ||
            rbfm.openFile("Columns", columnsFileHandle) != 0 ||
            rbfm.openFile("Indexes", indexesFileHandle) != 0) {
            return -1;
            }

        // Step 3: Insert records into the "Tables" table
        insertTablesCatalog(tablesFileHandle, tablesAttributes, 1, "Tables", "Tables");
        insertTablesCatalog(tablesFileHandle, tablesAttributes, 2, "Columns", "Columns");
        insertTablesCatalog(tablesFileHandle, tablesAttributes, 3, "Indexes", "Indexes");

        // Step 4: Insert records into the "Columns" table
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "table-id", TypeInt, 4, 1);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "table-name", TypeVarChar, 50, 2);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "file-name", TypeVarChar, 50, 3);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "table-id", TypeInt, 4 ,1);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-name", TypeVarChar, 50,  2);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-type", TypeInt, 4, 3);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-length", TypeInt, 4, 4);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-position", TypeInt, 4, 5);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 3, "table-name", TypeVarChar, 50, 1);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 3, "column-name", TypeVarChar, 50, 2);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 3, "index-file-name", TypeVarChar, 50, 3);

        rbfm.closeFile(tablesFileHandle);
        rbfm.closeFile(columnsFileHandle);
        rbfm.closeFile(indexesFileHandle);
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

        if (rbfm.destroyFile("Indexes") != 0) {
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
        if (tableName == "Tables" || tableName == "Columns" || tableName == "Indexes") {
            return -1;
        }
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        IndexManager &ix = IndexManager::instance();

        auto it = openFileHandles.find(tableName);
        if (it != openFileHandles.end()) {
            rbfm.closeFile(it->second);
            openFileHandles.erase(it);
        }

        // Step 1: Open the "Tables" table
        if (rbfm.openFile("Tables", tablesFileHandle) != 0) {
            std::cerr << "[deleteTable DEBUG] 'Tables' table already open" << std::endl;
            return -1;
        }

        // Step 1.5: Scan the "Tables" table for the tableName
        RM_ScanIterator rmScanIterator;
        std::vector<std::string> projectedAttributes = {"table-id", "file-name"};
        // Serialize the value param for scan()
        unsigned tableNameLength = tableName.length();
        char *value = (char *)malloc(sizeof(unsigned) + tableNameLength);
        memcpy(value, &tableNameLength, sizeof(unsigned)); // Store length
        memcpy(value + sizeof(unsigned), tableName.c_str(), tableNameLength); // Store actual string

        if (scan("Tables", "table-name", EQ_OP, value, projectedAttributes, rmScanIterator) != 0) {
            std::cerr << "[deleteTable DEBUG] Failed to scan 'Tables' table" << std::endl;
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

        // Step 2: Delete all index files for this table
        RM_ScanIterator indexScan;
        std::vector<std::string> projectedAttributesIndex = {"column-name", "index-file-name"};
        char *valueIndex = (char *)malloc(sizeof(unsigned) + tableNameLength);
        memcpy(valueIndex, &tableNameLength, sizeof(unsigned)); // Store length
        memcpy(valueIndex + sizeof(unsigned), tableName.c_str(), tableNameLength); // Store actual string

        if (scan("Indexes", "table-name", EQ_OP, valueIndex, projectedAttributesIndex, indexScan) != 0) {
            std::cerr << "[deleteTable DEBUG] Failed to scan Indexes table after insertion" << std::endl;
            return -1;
        }

        RID rid1;
        char scanData[PAGE_SIZE];
        std::vector<RID> indexRIDs;
        std::vector<std::string> indexColumnNames;

        while (indexScan.getNextTuple(rid1, scanData) != RM_EOF) {
            unsigned scanColNameLength;
            memcpy(&scanColNameLength, scanData + 1, sizeof(unsigned)); // Skip null indicator
            std::string scanColName(scanData + 1 + sizeof(unsigned), scanColNameLength);

            indexColumnNames.push_back(scanColName);
            indexRIDs.push_back(rid1);
        }
        indexScan.close();
        free(valueIndex);

        // Delete index files using `destroyIndex()`
        for (const auto &colName : indexColumnNames) {
            destroyIndex(tableName, colName);
        }

        // Delete corresponding metadata from `Indexes`
        if (rbfm.openFile("Indexes", indexesFileHandle) != 0) {
            std::cerr << "[deleteTable DEBUG] Failed to open Indexes file" << std::endl;
            return -1;
        }

        for (const auto &rid : indexRIDs) {
            if (rbfm.deleteRecord(indexesFileHandle, indexesAttributes, rid) != 0) {
                std::cerr << "[deleteTable DEBUG] Failed to delete index metadata from Indexes" << std::endl;
            }
        }
        rbfm.closeFile(indexesFileHandle);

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
            std::cout << "[getAttributes DEBUG] Failed to open 'Tables' table" << std::endl;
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
            std::cerr << "[getAttributes DEBUG] Get next tuple from 'Tables' table found nothing" << std::endl;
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
        std::vector<std::string> columnProjectedAttributes = {"column-name", "column-type", "column-length", "column-position"};
        if (scan("Columns", "table-id", EQ_OP, &tableId, columnProjectedAttributes, columnScanIterator) != 0) {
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
        IndexManager &ix = IndexManager::instance();

        std::vector<Attribute> recordDescriptor;

        if (tableName == "Tables" || tableName == "Columns" || tableName == "Indexes") {
            return -1;
        }
        if (getAttributes(tableName, recordDescriptor) != 0) {
            std::cerr << "[insertTuple DEBUG] Failed to get attributes for table: " << tableName << std::endl;
            return -1;
        }

        FileHandle *fileHandle;
        if (getFileHandle(tableName, fileHandle) != 0) {
            return -1;
        }

        RC rc = rbfm.insertRecord(*fileHandle, recordDescriptor, data, rid);
        if (rc != 0) {
            std::cerr << "[insertTuple DEBUG] Failed to insert record into table: " << tableName << std::endl;
        }

        // Scan Indexes Catalog for Indexes on this Table
        unsigned tableNameLength = tableName.length();
        RM_ScanIterator indexScan;
        std::vector<std::string> projectedAttributesIndex = {"column-name", "index-file-name"};
        char *valueIndex = (char *)malloc(sizeof(unsigned) + tableNameLength);
        memcpy(valueIndex, &tableNameLength, sizeof(unsigned)); // Store length
        memcpy(valueIndex + sizeof(unsigned), tableName.c_str(), tableNameLength); // Store actual string

        if (scan("Indexes", "table-name", EQ_OP, valueIndex, projectedAttributesIndex, indexScan) != 0) {
            std::cerr << "[deleteTable DEBUG] Failed to scan Indexes table after insertion" << std::endl;
            return -1;
        }

        RID indexrid;
        char scanData[PAGE_SIZE];

        while (indexScan.getNextTuple(indexrid, scanData) != RM_EOF) {
            unsigned scanColNameLength;
            memcpy(&scanColNameLength, scanData + 1, sizeof(unsigned)); // Skip null indicator
            std::string scanColName(scanData + 1 + sizeof(unsigned), scanColNameLength);

            unsigned scanIdxFileNameLength;
            memcpy(&scanIdxFileNameLength, scanData + 1 + sizeof(unsigned) + scanColNameLength, sizeof(unsigned));
            std::string scanIdxFileName(scanData + 1 + sizeof(unsigned) + scanColNameLength + sizeof(unsigned), scanIdxFileNameLength);

            // Find the attribute in the record descriptor
            bool found = false;
            int attrOffset = 1; // Start after the null-indicator
            Attribute indexedAttr;

            for (const auto &attr : recordDescriptor) {
                if (attr.name == scanColName) {
                    indexedAttr = attr;
                    found = true;
                    break;
                }

                // Compute offset for the next attribute
                if (attr.type == TypeInt || attr.type == TypeReal) {
                    attrOffset += sizeof(int);
                } else { // TypeVarChar
                    unsigned varCharLen;
                    memcpy(&varCharLen, (char *)data + attrOffset, sizeof(unsigned));
                    attrOffset += sizeof(unsigned) + varCharLen;
                }
            }

            if (!found) {
                std::cerr << "[insertTuple DEBUG] Attribute not found in table schema: " << scanColName << std::endl;
                continue;
            }

            void *keyData = malloc(PAGE_SIZE);
            if (indexedAttr.type == TypeInt || indexedAttr.type == TypeReal) {
                memcpy(keyData, (char *)data + attrOffset, sizeof(int));
            } else { // TypeVarChar
                unsigned varCharLen;
                memcpy(&varCharLen, (char *)data + attrOffset, sizeof(unsigned));
                memcpy(keyData, (char *)data + attrOffset, sizeof(unsigned) + varCharLen);
            }

            // Open index file and insert entry
            IXFileHandle ixFileHandle;
            if (ix.openFile(scanIdxFileName, ixFileHandle) != 0) {
                std::cerr << "[insertTuple DEBUG] Failed to open index file: " << scanIdxFileName << std::endl;
                free(keyData);
                continue;
            }

            if (ix.insertEntry(ixFileHandle, indexedAttr, keyData, rid) != 0) {
                std::cerr << "[insertTuple DEBUG] Failed to insert into index: " << scanIdxFileName << std::endl;
            }
            ix.closeFile(ixFileHandle);
            free(keyData);

        }
        indexScan.close();

        return rc;
    }

    RC RelationManager::deleteTuple(const std::string &tableName, const RID &rid) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        IndexManager &ix = IndexManager::instance();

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
            std::cerr << "[deleteTuple DEBUG] Failed to delete record from table: " << tableName << std::endl;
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
        } else if (tableName == "Indexes") {
            fileHandle = &indexesFileHandle;
            recordDescriptor = indexesAttributes;
        }
        else {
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
    RC RelationManager::createIndex(const std::string &tableName, const std::string &attributeName) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        IndexManager &ix = IndexManager::instance();

        // Step 1: Generate index file name: <table-name>_<column-name>.idx
        std::string indexFileName = tableName + "_" + attributeName + ".idx";

        // Step 2: Create the index file
        if (ix.createFile(indexFileName) != 0) {
            std::cerr << "[createIndex DEBUG] Failed to create index file: " << indexFileName << std::endl;
            return -1;
        }

        // Step 3: Insert new index metadata into `Indexes`
        if (rbfm.openFile("Indexes", indexesFileHandle) != 0) {
            std::cerr << "[createIndex DEBUG] Failed to open Indexes catalog file" << std::endl;
            return -1;
        }

        RID newRid;
        char record[PAGE_SIZE];
        unsigned offset = 0;
        char nullIndicator = 0x00;

        memcpy(record + offset, &nullIndicator, 1);
        offset += 1;

        unsigned tableNameLength = tableName.size();
        memcpy(record + offset, &tableNameLength, sizeof(unsigned));
        offset += sizeof(unsigned);
        memcpy(record + offset, tableName.c_str(), tableNameLength);
        offset += tableNameLength;

        unsigned columnNameLength = attributeName.size();
        memcpy(record + offset, &columnNameLength, sizeof(unsigned));
        offset += sizeof(unsigned);
        memcpy(record + offset, attributeName.c_str(), columnNameLength);
        offset += columnNameLength;

        unsigned indexFileLen = indexFileName.size();
        memcpy(record + offset, &indexFileLen, sizeof(unsigned));
        offset += sizeof(unsigned);
        memcpy(record + offset, indexFileName.c_str(), indexFileLen);

        if (rbfm.insertRecord(indexesFileHandle, indexesAttributes, record, newRid) != 0) {
            std::cerr << "[createIndex DEBUG] Failed to insert index metadata" << std::endl;
            rbfm.closeFile(indexesFileHandle);
            return -1;
        }

        rbfm.closeFile(indexesFileHandle);

        // Step 4: Populate index with existing data
        std::vector<Attribute> recordDescriptor;
        if (getAttributes(tableName, recordDescriptor) != 0) {
            return -1;
        }

        Attribute indexedAttr;
        bool found = false;
        for (const auto &attr : recordDescriptor) {
            if (attr.name == attributeName) {
                indexedAttr = attr;
                found = true;
                break;
            }
        }

        if (!found) {
            std::cerr << "[createIndex DEBUG] Attribute not found in table schema: " << attributeName << std::endl;
            return -1; // Attribute not found
        }

        RM_ScanIterator tableScan;
        std::vector<std::string> scanAttrs = {attributeName};
        if (scan(tableName, "", NO_OP, nullptr, scanAttrs, tableScan) != 0) {
            std::cerr << "[createIndex DEBUG] Failed to scan table: " << tableName << std::endl;
            return -1;
        }

        IXFileHandle ixFileHandle;
        if (ix.openFile(indexFileName, ixFileHandle) != 0) {
            std::cerr << "[createIndex DEBUG] Failed to open index file: " << indexFileName << std::endl;
            return -1;
        }

        RID rid;
        char data[PAGE_SIZE];

        while (tableScan.getNextTuple(rid, data) != RM_EOF) {
            void *keyData = data + 1; // Skip null-indicator
            if (ix.insertEntry(ixFileHandle, indexedAttr, keyData, rid) != 0) {
                std::cerr << "[createIndex DEBUG] Failed to insert entry into index file" << std::endl;
            }
        }

        tableScan.close();
        ix.closeFile(ixFileHandle);

        return 0;
    }


    RC RelationManager::destroyIndex(const std::string &tableName, const std::string &attributeName) {
        IndexManager &ix = IndexManager::instance();

        // Step 1: Generate Index File Name
        std::string indexFileName = tableName + "_" + attributeName + ".idx";

        // Step 2: Destroy the Index File (No Validation)
        ix.destroyFile(indexFileName);

        return 0;
    }


    // indexScan returns an iterator to allow the caller to go through qualified entries in index
    RC RelationManager::indexScan(const std::string &tableName,
                 const std::string &attributeName,
                 const void *lowKey,
                 const void *highKey,
                 bool lowKeyInclusive,
                 bool highKeyInclusive,
                 RM_IndexScanIterator &rm_IndexScanIterator){
        IndexManager &ix = IndexManager::instance();

        // **Step 1: Get the index file name**
        std::string indexFileName = tableName + "_" + attributeName + ".idx";

        // **Step 2: Open the index file**
        if (ix.openFile(indexFileName, rm_IndexScanIterator.ixFileHandle) != 0) {
            std::cerr << "[indexScan DEBUG] Failed to open index file: " << indexFileName << std::endl;
            return -1;
        }

        // **Step 3: Get the Attribute Descriptor**
        std::vector<Attribute> recordDescriptor;
        if (getAttributes(tableName, recordDescriptor) != 0) {
            std::cerr << "[indexScan DEBUG] Failed to get attributes for table: " << tableName << std::endl;
            return -1;
        }

        Attribute targetAttribute;
        bool found = false;
        for (const auto &attr : recordDescriptor) {
            if (attr.name == attributeName) {
                targetAttribute = attr;
                found = true;
                break;
            }
        }

        if (!found) {
            std::cerr << "[indexScan DEBUG] Attribute not found in table schema: " << attributeName << std::endl;
            return -1;
        }

        // **Step 4: Call `scan()` in `IndexManager` to initialize IX_ScanIterator**
        if (ix.scan(rm_IndexScanIterator.ixFileHandle, targetAttribute, lowKey, highKey,
            lowKeyInclusive, highKeyInclusive, rm_IndexScanIterator.ixScanIterator) != 0) {
            std::cerr << "[indexScan DEBUG] Failed to initialize index scan." << std::endl;
            return -1;
        }


        return 0;
    }


    RM_IndexScanIterator::RM_IndexScanIterator() = default;

    RM_IndexScanIterator::~RM_IndexScanIterator() {close();};

    RC RM_IndexScanIterator::getNextEntry(RID &rid, void *key){
        return ixScanIterator.getNextEntry(rid, key);
    }

    RC RM_IndexScanIterator::close(){
        ixScanIterator.close();
        IndexManager::instance().closeFile(ixFileHandle);
        return 0;
    }

} // namespace PeterDB