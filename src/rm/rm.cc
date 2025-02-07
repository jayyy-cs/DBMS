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
        attr.type = TypeEnum;
        attr.length = 4;
        columnsAttributes.push_back(attr);
        attr.name = "column-position";
        attr.type = TypeInt;
        attr.length = 4;
        columnsAttributes.push_back(attr);
    };

    RelationManager::~RelationManager() = default;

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
                                         int tableID, const std::string &columnName, int type, int position) {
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
            std::cerr << "Failed to open Tables file\n";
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
        // Step 3: Define fileDescriptor for the `Tables` and `Columns` tables

        // Step 4: Insert records into the "Tables" table
        insertTablesCatalog(tablesFileHandle, tablesAttributes, 1, "Tables", "Tables");
        insertTablesCatalog(tablesFileHandle, tablesAttributes, 2, "Columns", "Columns");

        // Step 5: Insert records into the "Columns" table
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "table-id", TypeInt, 1);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "table-name", TypeVarChar, 2);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 1, "file-name", TypeVarChar, 3);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "table-id", TypeInt, 1);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-name", TypeVarChar, 2);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-type", TypeEnum, 3);
        insertColumnsCatalog(columnsFileHandle, columnsAttributes, 2, "column-position", TypeInt, 4);

        return 0;
    }

    RC RelationManager::deleteCatalog() {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();

        rbfm.closeFile(tablesFileHandle);
        rbfm.closeFile(columnsFileHandle);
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
            std::cerr << "Failed to open Tables file\n" << std::endl;
            return -1;
        }

        // Step 2: Scan the "Tables" table to find the largest table-id
        RM_ScanIterator rmScanIterator;
        std::vector<std::string> projectedAttributes = {"table-id"};
        int maxTableId = 0;

        // Scan for all records in the "Tables" table (NO_OP condition)
        if (scan("Tables", "", NO_OP, nullptr, projectedAttributes, rmScanIterator) != 0) {
            rbfm.closeFile(tablesFileHandle);
            return -1; // Failed to scan "Tables"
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

        // Serialize the record: table-id, table-name, file-name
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
            return -1; // Failed to insert into "Tables"
        }

        rbfm.closeFile(tablesFileHandle);

        // Step 4: Open the "Columns" table
        if (rbfm.openFile("Columns", columnsFileHandle) != 0) {
            std::cerr << "Failed to open Columns file\n";
            return -1;
        }

        // Step 5: Insert records into the "Columns" table for each attribute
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
                return -1; // Failed to insert into "Columns"
            }
        }

        rbfm.closeFile(columnsFileHandle);

        // Step 6: Create the actual file for the new table
        if (rbfm.createFile(tableName) != 0) {
            std::cerr << "Failed to create the actual RBF file for table: " << tableName << "\n";
            return -1;
        }

        return 0;
    }

    RC RelationManager::deleteTable(const std::string &tableName) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();

        // Step 1: Open the "Tables" table
        if (rbfm.openFile("Tables", tablesFileHandle) != 0) {
            std::cerr << "Failed to open Tables file\n";
            return -1;
        }

        // Step 2: Scan the "Tables" table to find the table-id, file-name, and RID
        RM_ScanIterator rmScanIterator;
        std::vector<std::string> projectedAttributes = {"table-id", "file-name"};
        if (scan("Tables", "table-name", EQ_OP, tableName.c_str(), projectedAttributes, rmScanIterator) != 0) {
            rbfm.closeFile(tablesFileHandle);
            return -1; // Failed to scan "Tables"
        }

        // Step 3: Retrieve the record and its RID
        RID tablesTableRid;
        char data[PAGE_SIZE];
        int tableId = -1;
        std::string fileName;

        if (rmScanIterator.getNextTuple(tablesTableRid, data) == RM_EOF) {
            rmScanIterator.close();
            rbfm.closeFile(tablesFileHandle);
            return -1; // Table not found
        }

        // Extract table-id and file-name from the record
        int nullIndicatorSize = 1; // Assuming no NULL values
        unsigned offset = nullIndicatorSize;
        memcpy(&tableId, data + offset, sizeof(int));
        offset += sizeof(int);

        unsigned fileNameLength;
        memcpy(&fileNameLength, data + offset, sizeof(unsigned));
        offset += sizeof(unsigned);

        fileName = std::string(data + offset, fileNameLength);

        // Step 4: Delete the record from the "Tables" table
        if (rbfm.deleteRecord(tablesFileHandle, tablesAttributes, tablesTableRid) != 0) {
            rmScanIterator.close();
            rbfm.closeFile(tablesFileHandle);
            return -1; // Failed to delete record
        }

        rmScanIterator.close();
        rbfm.closeFile(tablesFileHandle);

        // Step 4: Open the "Columns" table
        if (rbfm.openFile("Columns", columnsFileHandle) != 0) {
            std::cerr << "Failed to open Columns file\n" << std::endl;
            return -1;
        }

        // Step 5: Scan the "Columns" table for the matching table-id
        if (scan("Columns", "table-id", EQ_OP, &tableId, {"table-id"}, rmScanIterator) != 0) {
            rbfm.closeFile(columnsFileHandle);
            return -1; // Failed to scan "Columns"
        }

        RID columnsTableRid;
        // Step 6: Delete each record from the "Columns" table
        while (rmScanIterator.getNextTuple(columnsTableRid, data) != RM_EOF) {
            if (rbfm.deleteRecord(columnsFileHandle, columnsAttributes, columnsTableRid) != 0) {
                rmScanIterator.close();
                rbfm.closeFile(columnsFileHandle);
                return -1;
            }
        }
        rmScanIterator.close();
        rbfm.closeFile(columnsFileHandle);

        // Step 7: Delete the RBF file for the table
        if (rbfm.destroyFile(fileName) != 0) {
            std::cerr << "Failed to delete file: " << fileName << std::endl;
            return -1;
        }

        return 0;
    }

    RC RelationManager::getAttributes(const std::string &tableName, std::vector<Attribute> &attrs) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();

        // Step 1: Find the table-id in the Tables table
        RM_ScanIterator rmScanIterator;
        std::vector<std::string> projectedTablesAttrs = {"table-id"}; // Only need the "table-id"
        int tableId = -1;

        // Scan the Tables table to find the table-id for the given tableName
        RC rc = scan("Tables", "table-name", EQ_OP, tableName.c_str(), projectedTablesAttrs, rmScanIterator);
        if (rc != 0) {
            return -1;
        }

        RID rid;
        char data[PAGE_SIZE];
        if (rmScanIterator.getNextTuple(rid, data) != RM_EOF) {
            std::cout << "getAttributes Tables table-id found!!!!!!!" << std::endl;
            // Extract the table-id from the result
            int nullIndicatorSize = 1; // Null-indicator size for the "table-id"
            memcpy(&tableId, data + nullIndicatorSize, sizeof(int));
        }
        rmScanIterator.close();

        if (tableId == -1) {
            std::cout << "getAttributes Tables table-id NOT found!!!!!!!" << std::endl;
            return -1; // Table not found
        }

        // Step 2: Scan the Columns table for attributes with matching table-id
        std::vector<std::string> projectedColumnsAttrs = {"column-name", "column-type", "column-position"};
        rc = scan("Columns", "table-id", EQ_OP, &tableId, projectedColumnsAttrs, rmScanIterator);
        if (rc != 0) {
            return -1; // Failed to scan the Columns table
        }

        // Step 3: Extract attributes from the Columns table
        attrs.clear();
        while (rmScanIterator.getNextTuple(rid, data) != RM_EOF) {
            int nullIndicatorSize = 1; // Null-indicator size for the Columns attributes
            unsigned offset = nullIndicatorSize;

            // Extract column-name
            unsigned varcharLength;
            memcpy(&varcharLength, data + offset, sizeof(unsigned));
            offset += sizeof(unsigned);
            std::string columnName(data + offset, varcharLength);
            offset += varcharLength;

            // Extract column-type
            AttrType columnType;
            memcpy(&columnType, data + offset, sizeof(unsigned));
            offset += sizeof(unsigned);

            // Extract column-position
            int columnPosition;
            memcpy(&columnPosition, data + offset, sizeof(int));


            unsigned columnLength;
            if (columnType == TypeVarChar) {
                columnLength = varcharLength;
            } else {
                columnLength = sizeof(unsigned);
            }
            // Construct the Attribute structure and push it into the vector
            Attribute attr;
            attr.name = columnName;
            attr.type = columnType;
            attr.length = columnLength;
            attrs.push_back(attr);
        }
        rmScanIterator.close();

        return 0;
    }

    RC RelationManager::insertTuple(const std::string &tableName, const void *data, RID &rid) {
        return -1;
    }

    RC RelationManager::deleteTuple(const std::string &tableName, const RID &rid) {
        return -1;
    }

    RC RelationManager::updateTuple(const std::string &tableName, const void *data, const RID &rid) {
        return -1;
    }

    RC RelationManager::readTuple(const std::string &tableName, const RID &rid, void *data) {
        return -1;
    }

    RC RelationManager::printTuple(const std::vector<Attribute> &attrs, const void *data, std::ostream &out) {
        return -1;
    }

    RC RelationManager::readAttribute(const std::string &tableName, const RID &rid, const std::string &attributeName,
                                      void *data) {
        return -1;
    }

    RC RelationManager::scan(const std::string &tableName,
                             const std::string &conditionAttribute,
                             const CompOp compOp,
                             const void *value,
                             const std::vector<std::string> &attributeNames,
                             RM_ScanIterator &rm_ScanIterator) {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        FileHandle *fileHandle;
        std::vector<Attribute> *recordDescriptor;

        if (tableName == "Tables") {
            fileHandle = &tablesFileHandle;
            recordDescriptor = &tablesAttributes;
        } else if (tableName == "Columns") {
            fileHandle = &columnsFileHandle;
            recordDescriptor = &columnsAttributes;
        } else {
            std::cout << "SCAN ONLY SUPPORT TABLES and COLUMNS FOR NOW!!!" << std::endl;
        }

        // Initialize the RBFM scan iterator
        RBFM_ScanIterator rbfmScanIterator;
        RC rc = rbfm.scan(*fileHandle, *recordDescriptor, conditionAttribute, compOp, value, attributeNames, rbfmScanIterator);
        if (rc != 0) {
            return rc; // Failed to initialize the RBFM scan
        }

        // Set up the RM_ScanIterator to use the RBFM_ScanIterator
        rm_ScanIterator.rbfmScanIterator = std::move(rbfmScanIterator);
        return 0;
    }

    RM_ScanIterator::RM_ScanIterator() = default;

    RM_ScanIterator::~RM_ScanIterator() = default;

    RC RM_ScanIterator::getNextTuple(RID &rid, void *data) {
        RC rc = rbfmScanIterator.getNextRecord(rid, data);
        return rc;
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