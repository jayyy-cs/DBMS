#ifndef _ix_h_
#define _ix_h_

#include <vector>
#include <string>
#include <iostream>
#include <cstring>


#include "pfm.h"
#include "rbfm.h" // for some type declarations only, e.g., RID and Attribute

# define IX_EOF (-1)  // end of the index scan
# define ORDER 2  // Maximum keys per B+ Tree node

namespace PeterDB {

    class IX_ScanIterator;

    class IXFileHandle;

    enum KeyType { TYPE_INT, TYPE_REAL, TYPE_VARCHAR };

    struct Key {
        KeyType type;
        union {
            int intKey;
            float floatKey;
            char varcharKey[100];  // Fixed size VARCHAR (adjust as needed)
        };
        int varcharLength;  // Only used when type == TYPE_VARCHAR

        Key(int value) : type(TYPE_INT), intKey(value), varcharLength(0) {}

        Key(float value) : type(TYPE_REAL), floatKey(value), varcharLength(0) {}

        Key(const char* str, int len) : type(TYPE_VARCHAR), varcharLength(len) {
            memset(varcharKey, 0, sizeof(varcharKey));
            memcpy(varcharKey, str, len > 99 ? 99 : len);
        }

        bool operator<(const Key& other) const {
            if (type != other.type) return false;
            if (type == TYPE_INT) return intKey < other.intKey;
            if (type == TYPE_REAL) return floatKey < other.floatKey;
            if (type == TYPE_VARCHAR) return strncmp(varcharKey, other.varcharKey, 100) < 0;
            return false;
        }

        bool operator==(const Key& other) const {
            if (type != other.type) return false;
            if (type == TYPE_INT) return intKey == other.intKey;
            if (type == TYPE_REAL) return floatKey == other.floatKey;
            if (type == TYPE_VARCHAR) return strncmp(varcharKey, other.varcharKey, 100) == 0;
            return false;
        }
    };

    struct BTreePage {
        bool isLeaf;        // 4 bytes (indicates if it's a leaf)
        int keyCount;       // 4 bytes (number of keys in this node)
        int parentPage;     // 4 bytes (page ID of parent, -1 if root)

        // Internal nodes:
        Key keys[ORDER + 1];    // Stores keys +1 for temp. overflow
        int children[ORDER + 2]; // Stores child page numbers +1 for temp. overflow

        // Leaf nodes:
        std::vector<RID> ridList[ORDER + 1];
        int nextLeaf;       // Page number of the next leaf node (-1 if last)
    };

    class IndexManager {

    public:
        static IndexManager &instance();

        // Create an index file.
        RC createFile(const std::string &fileName);

        // Delete an index file.
        RC destroyFile(const std::string &fileName);

        // Open an index and return an ixFileHandle.
        RC openFile(const std::string &fileName, IXFileHandle &ixFileHandle);

        // Close an ixFileHandle for an index.
        RC closeFile(IXFileHandle &ixFileHandle);

        // Insert an entry into the given index that is indicated by the given ixFileHandle.
        RC insertEntry(IXFileHandle &ixFileHandle, const Attribute &attribute, const void *key, const RID &rid);

        // Delete an entry from the given index that is indicated by the given ixFileHandle.
        RC deleteEntry(IXFileHandle &ixFileHandle, const Attribute &attribute, const void *key, const RID &rid);

        // Initialize and IX_ScanIterator to support a range search
        RC scan(IXFileHandle &ixFileHandle,
                const Attribute &attribute,
                const void *lowKey,
                const void *highKey,
                bool lowKeyInclusive,
                bool highKeyInclusive,
                IX_ScanIterator &ix_ScanIterator);

        // Print the B+ tree in pre-order (in a JSON record format)
        RC printBTree(IXFileHandle &ixFileHandle, const Attribute &attribute, std::ostream &out) const;
        RC printBTreeHelper(IXFileHandle &ixFileHandle, int pageNum, const Attribute &attribute, std::ostringstream &jsonOut) const;
        RC insertIntoParent(IXFileHandle &ixFileHandle, int parentPage, Key promoteKey, int newChildPage);
        Key convertToKey(const Attribute &attribute, const void *key);


    protected:
        IndexManager() = default;                                                   // Prevent construction
        ~IndexManager() = default;                                                  // Prevent unwanted destruction
        IndexManager(const IndexManager &) = default;                               // Prevent construction by copying
        IndexManager &operator=(const IndexManager &) = default;                    // Prevent assignment

    };

    class IX_ScanIterator {
    public:

        // Constructor
        IX_ScanIterator();

        // Destructor
        ~IX_ScanIterator();

        // Get next matching entry
        RC getNextEntry(RID &rid, void *key);

        // Terminate index scan
        RC close();
    };

    class IXFileHandle : public FileHandle {
    public:
        int rootPage; // Stores the root page number

        // Constructor
        IXFileHandle();

        // Destructor
        ~IXFileHandle();

        // Put the current counter values of associated PF FileHandles into variables
        RC collectCounterValues(unsigned &readPageCount, unsigned &writePageCount, unsigned &appendPageCount);
    };
}// namespace PeterDB
#endif // _ix_h_
