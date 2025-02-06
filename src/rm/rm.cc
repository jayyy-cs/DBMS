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

    RelationManager::RelationManager() = default;

    RelationManager::~RelationManager() = default;

    RelationManager::RelationManager(const RelationManager &) = default;

    RelationManager &RelationManager::operator=(const RelationManager &) = default;

    RC RelationManager::createCatalog() {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();
        // Step 1: Check if the catalog already exists by creating the files
        // Create the Tables file
        if (rbfm.createFile("Tables.bin") != 0) {
            std::cerr << "Failed to create Tables.bin\n";
            return -1;
        }

        // Create the Columns file
        if (rbfm.createFile("Columns.bin") != 0) {
            std::cerr << "Failed to create Columns.bin\n";
            rbfm.destroyFile("Tables.bin"); // Clean up Tables file
            return -1;
        }

        FileHandle tablesFileHandle, columnsFileHandle;
        // Step 2: Open the created files
        // Open the Tables file
        if (rbfm.openFile("Tables.bin", tablesFileHandle) != 0) {
            std::cerr << "Failed to open Tables.bin\n";
            rbfm.destroyFile("Tables.bin");
            rbfm.destroyFile("Columns.bin");
            return -1;
        }

        // Open the Columns file
        if (rbfm.openFile("Columns.bin", columnsFileHandle) != 0) {
            std::cerr << "Failed to open Columns.bin\n";
            rbfm.closeFile(tablesFileHandle);
            rbfm.destroyFile("Tables.bin");
            rbfm.destroyFile("Columns.bin");
            return -1;
        }

        // Step 3: Define attributes for the `Tables` and `Columns` tables
        std::vector<Attribute> tablesAttributes = {
            {"id", TypeInt, 4},
            {"name", TypeVarChar, 50},
            {"fileName", TypeVarChar, 50}
        };

        std::vector<Attribute> columnsAttributes = {
            {"tableID", TypeInt, 4},
            {"columnName", TypeVarChar, 50},
            {"type", TypeEnum, 4},
            {"position", TypeInt, 4}
        };

         // Step 4: Insert records into the `Tables` table
        RID rid;
        void *tablesData = malloc(PAGE_SIZE);

        // Record 1: `Tables` table metadata
        int id = 1;
        unsigned offset = 0;
        memcpy((char *)tablesData + offset, &id, sizeof(int)); // id: 1
        offset += sizeof(int);

        unsigned nameLength = strlen("Tables");
        memcpy((char *)tablesData + offset, &nameLength, sizeof(unsigned));
        offset += sizeof(unsigned);
        memcpy((char *)tablesData + offset, "Tables", nameLength); // name: Tables
        offset += nameLength;

        unsigned fileNameLength = strlen("Tables");
        memcpy((char *)tablesData + offset, &fileNameLength, sizeof(unsigned));
        offset += sizeof(unsigned);
        memcpy((char *)tablesData + offset, "Tables", fileNameLength); // fileName: Tables

        if (rbfm.insertRecord(tablesFileHandle, tablesAttributes, tablesData, rid) != 0) {
            std::cout << "Failed here 33333333333333333333333333333333333" << std::endl;
            free(tablesData);
            rbfm.closeFile(tablesFileHandle);
            rbfm.closeFile(columnsFileHandle);
            rbfm.destroyFile("Tables.bin");
            rbfm.destroyFile("Columns.bin");
            return -1;
        }

        // Record 2: `Columns` table metadata
        id = 2;
        offset = 0;
        memcpy((char *)tablesData + offset, &id, sizeof(int)); // id: 2
        offset += sizeof(int);

        nameLength = strlen("Columns");
        memcpy((char *)tablesData + offset, &nameLength, sizeof(unsigned));
        offset += sizeof(unsigned);
        memcpy((char *)tablesData + offset, "Columns", nameLength); // name: Columns
        offset += nameLength;

        fileNameLength = strlen("Columns");
        memcpy((char *)tablesData + offset, &fileNameLength, sizeof(unsigned));
        offset += sizeof(unsigned);
        memcpy((char *)tablesData + offset, "Columns", fileNameLength); // fileName: Columns

        if (rbfm.insertRecord(tablesFileHandle, tablesAttributes, tablesData, rid) != 0) {
            std::cout << "Failed here 444444444444444444444444444444" << std::endl;
            free(tablesData);
            rbfm.closeFile(tablesFileHandle);
            rbfm.closeFile(columnsFileHandle);
            rbfm.destroyFile("Tables.bin");
            rbfm.destroyFile("Columns.bin");
            return -1;
        }

        free(tablesData);

        // Step 5: Insert records into the `Columns` table
        void *columnsData = malloc(PAGE_SIZE);

        int tableID, type, position;
        std::string columnName;

        // Insert attributes of `Tables` table into `Columns`
        tableID = 1; // `Tables` table ID
        std::vector<std::string> tableColumnNames = {"id", "name", "fileName"};
        std::vector<int> tableColumnTypes = {TypeInt, TypeVarChar, TypeVarChar};
        std::vector<int> tableColumnPositions = {1, 2, 3};

        for (size_t i = 0; i < tableColumnNames.size(); ++i) {
            offset = 0;

            memcpy((char *)columnsData + offset, &tableID, sizeof(int)); // tableID
            offset += sizeof(int);

            unsigned colNameLength = tableColumnNames[i].length();
            memcpy((char *)columnsData + offset, &colNameLength, sizeof(unsigned)); // columnName length
            offset += sizeof(unsigned);
            memcpy((char *)columnsData + offset, tableColumnNames[i].c_str(), colNameLength); // columnName
            offset += colNameLength;

            type = tableColumnTypes[i];
            memcpy((char *)columnsData + offset, &type, sizeof(int)); // type
            offset += sizeof(int);

            position = tableColumnPositions[i];
            memcpy((char *)columnsData + offset, &position, sizeof(int)); // position
            offset += sizeof(int);

            if (rbfm.insertRecord(columnsFileHandle, columnsAttributes, columnsData, rid) != 0) {
                std::cout << "Failed here 555555555555555555555555555555" << std::endl;
                free(columnsData);
                rbfm.closeFile(tablesFileHandle);
                rbfm.closeFile(columnsFileHandle);
                rbfm.destroyFile("Tables.bin");
                rbfm.destroyFile("Columns.bin");
                return -1;
            }
        }

        // Insert attributes of `Columns` table into `Columns`
        tableID = 2; // `Columns` table ID
        std::vector<std::string> columnColumnNames = {"tableID", "columnName", "type", "position"};
        std::vector<int> columnColumnTypes = {TypeInt, TypeVarChar, TypeEnum, TypeInt};
        std::vector<int> columnColumnPositions = {1, 2, 3, 4};

        for (size_t i = 0; i < columnColumnNames.size(); ++i) {
            offset = 0;

            memcpy((char *)columnsData + offset, &tableID, sizeof(int)); // tableID
            offset += sizeof(int);

            unsigned colNameLength = columnColumnNames[i].length();
            memcpy((char *)columnsData + offset, &colNameLength, sizeof(unsigned)); // columnName length
            offset += sizeof(unsigned);
            memcpy((char *)columnsData + offset, columnColumnNames[i].c_str(), colNameLength); // columnName
            offset += colNameLength;

            type = columnColumnTypes[i];
            memcpy((char *)columnsData + offset, &type, sizeof(int)); // type
            offset += sizeof(int);

            position = columnColumnPositions[i];
            memcpy((char *)columnsData + offset, &position, sizeof(int)); // position
            offset += sizeof(int);

            if (rbfm.insertRecord(columnsFileHandle, columnsAttributes, columnsData, rid) != 0) {
                std::cout << "Failed here 6666666666666666666666666666666" << std::endl;
                free(columnsData);
                rbfm.closeFile(tablesFileHandle);
                rbfm.closeFile(columnsFileHandle);
                rbfm.destroyFile("Tables.bin");
                rbfm.destroyFile("Columns.bin");
                return -1;
            }
        }

        free(columnsData);
        // Step 6: Close the files
        rbfm.closeFile(tablesFileHandle);
        rbfm.closeFile(columnsFileHandle);

        return 0; // Success
    }

    RC RelationManager::deleteCatalog() {
        RecordBasedFileManager &rbfm = RecordBasedFileManager::instance();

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
        return -1;
    }

    RC RelationManager::deleteTable(const std::string &tableName) {
        return -1;
    }

    RC RelationManager::getAttributes(const std::string &tableName, std::vector<Attribute> &attrs) {
        return -1;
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
        return -1;
    }

    RM_ScanIterator::RM_ScanIterator() = default;

    RM_ScanIterator::~RM_ScanIterator() = default;

    RC RM_ScanIterator::getNextTuple(RID &rid, void *data) {
        return RM_EOF;
    }

    RC RM_ScanIterator::close() {
        return -1;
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