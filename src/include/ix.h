#ifndef _ix_h_
#define _ix_h_

#include <vector>
#include <string>
#include <algorithm>
#include <cstring>
#include <sstream>


#include "pfm.h"
#include "rbfm.h" // for some type declarations only, e.g., RID and Attribute

# define IX_EOF (-1)  // end of the index scan

namespace PeterDB {

    class IXFileHandle;

    class IX_ScanIterator;


    enum KeyType { TYPE_INT, TYPE_REAL, TYPE_VARCHAR };
    struct Key {
        KeyType type;
        std::vector<char> data; // Flexible storage for any type.

        Key() : type(TYPE_INT), data(sizeof(int), 0) {}  // Default constructor.

        Key(int value) : type(TYPE_INT), data(sizeof(int)) {
            memcpy(data.data(), &value, sizeof(int));
        }

        Key(float value) : type(TYPE_REAL), data(sizeof(float)) {
            memcpy(data.data(), &value, sizeof(float));
        }

        Key(const char* str, int len) : type(TYPE_VARCHAR), data(len) {
            data.assign(str, str + len);
        }

        bool operator<(const Key& other) const {
            if (type != other.type) return type < other.type;
            switch (type) {
                case TYPE_INT: return *(int*)data.data() < *(int*)other.data.data();
                case TYPE_REAL: return *(float*)data.data() < *(float*)other.data.data();
                case TYPE_VARCHAR: return data < other.data;
            }
            return false;
        }

        bool operator==(const Key& other) const {
            if (type != other.type) return false;
            switch (type) {
                case TYPE_INT: return *(int*)data.data() == *(int*)other.data.data();
                case TYPE_REAL: return *(float*)data.data() == *(float*)other.data.data();
                case TYPE_VARCHAR: return data == other.data;
            }
            return false;
        }

        bool operator<=(const Key& other) const {
            return (*this < other) || (*this == other);
        }

        std::string toString() const {
            std::ostringstream keyStream;
            if (type == TYPE_INT) {
                keyStream << *reinterpret_cast<const int *>(data.data());
            } else if (type == TYPE_REAL) {
                keyStream << *reinterpret_cast<const float *>(data.data());
            } else if (type == TYPE_VARCHAR) {
                keyStream << std::string(data.begin(), data.end());
            }
            return keyStream.str();
        }
    };

    struct SlotDirectoryEntry {
        uint16_t offset;
        uint16_t length;
    };

    struct PageMetadata {
        bool isLeaf;             // 1 byte
        int16_t keyCount;        // 2 bytes
        int16_t parentPage;      // 2 bytes
        int16_t nextLeaf;        // 2 bytes
        uint16_t freeSpaceOffset;// 2 bytes
        uint16_t freeSpace;      // 2 bytes
        uint16_t slotNum;        // 2 bytes
        // Total: 13 bytes
    };

    struct BTreePage {
        std::vector<char> data;

        BTreePage() : data(PAGE_SIZE, 0) {}

        PageMetadata getMetadata() {
            PageMetadata meta;
            memcpy(&meta, &data[PAGE_SIZE - sizeof(PageMetadata)], sizeof(PageMetadata));
            return meta;
        }

        void setMetadata(const PageMetadata &meta) {
            memcpy(&data[PAGE_SIZE - sizeof(PageMetadata)], &meta, sizeof(PageMetadata));
        }

        SlotDirectoryEntry getSlot(uint16_t index) {
            SlotDirectoryEntry entry;
            memcpy(&entry, &data[PAGE_SIZE - sizeof(PageMetadata) - (index + 1) * sizeof(SlotDirectoryEntry)], sizeof(SlotDirectoryEntry));
            return entry;
        }

        void setSlot(uint16_t index, const SlotDirectoryEntry &entry) {
            memcpy(&data[PAGE_SIZE - sizeof(PageMetadata) - (index + 1) * sizeof(SlotDirectoryEntry)], &entry, sizeof(SlotDirectoryEntry));
        }

        RC insertEntry(const Key& key, const std::vector<RID>& ridsOrChildPages) {
            PageMetadata meta = getMetadata();

            uint16_t requiredSize = key.data.size() + sizeof(KeyType) + sizeof(int) + ridsOrChildPages.size() * sizeof(RID);
            uint16_t spaceNeeded = requiredSize + sizeof(SlotDirectoryEntry);

            if (meta.freeSpace < spaceNeeded)
                return -1;  // Not enough space

            // Find correct insert position (sorted order)
            int insertPos = 0;
            Key existingKey;
            for (; insertPos < meta.slotNum; insertPos++) {
                readKey(insertPos, existingKey);
                if (key < existingKey) break;  // Found the correct position
            }

            // Shift existing entries to the right
            for (int j = meta.slotNum; j > insertPos; j--) {
                SlotDirectoryEntry prevSlot = getSlot(j - 1);
                setSlot(j, prevSlot);  // Move slot entries
            }

            // Insert data into free space
            uint16_t offset = meta.freeSpaceOffset;
            memcpy(&data[offset], &key.type, sizeof(KeyType));
            offset += sizeof(KeyType);

            int keyLen = key.data.size();
            memcpy(&data[offset], &keyLen, sizeof(int));
            offset += sizeof(int);

            memcpy(&data[offset], key.data.data(), key.data.size());
            offset += key.data.size();

            for (const RID& rid : ridsOrChildPages) {
                memcpy(&data[offset], &rid, sizeof(RID));
                offset += sizeof(RID);
            }

            // Update slot directory for the new entry
            SlotDirectoryEntry newEntry{meta.freeSpaceOffset, requiredSize};
            setSlot(insertPos, newEntry);

            // Update metadata
            meta.slotNum++;
            meta.keyCount++;
            meta.freeSpaceOffset += requiredSize;
            meta.freeSpace -= spaceNeeded;

            setMetadata(meta);
            return 0;
        }

        RC insertInternalEntry(const Key& key, RID rightChild) {
            PageMetadata meta = getMetadata();

            uint16_t requiredSize = key.data.size() + sizeof(KeyType) + sizeof(int) + sizeof(RID); // Key + RightChild as RID
            uint16_t spaceNeeded = requiredSize + sizeof(SlotDirectoryEntry);

            if (meta.freeSpace < spaceNeeded)
                return -1;  // Not enough space

            // **Step 1: Find the correct insert position (sorted order)**
            int insertPos = 0;
            Key existingKey;
            for (; insertPos < meta.slotNum; insertPos++) {
                readKey(insertPos, existingKey);
                if (key < existingKey) break;
            }

            // **Step 2: Shift entries right to make space**
            for (int j = meta.slotNum; j > insertPos; j--) {
                SlotDirectoryEntry prevSlot = getSlot(j - 1);
                setSlot(j, prevSlot);  // Move slot entries
            }

            // **Step 3: Insert key and right child pointer as RID**
            uint16_t offset = meta.freeSpaceOffset;
            memcpy(&data[offset], &key.type, sizeof(KeyType));
            offset += sizeof(KeyType);

            int keyLen = key.data.size();
            memcpy(&data[offset], &keyLen, sizeof(int));
            offset += sizeof(int);

            memcpy(&data[offset], key.data.data(), key.data.size());
            offset += key.data.size();

            // **Insert right child pointer as RID (pageNum, slotNum)**
            memcpy(&data[offset], &rightChild, sizeof(RID));
            offset += sizeof(RID);

            // **Update slot directory**
            SlotDirectoryEntry newEntry{meta.freeSpaceOffset, requiredSize};
            setSlot(insertPos, newEntry);

            // **Update metadata**
            meta.slotNum++;
            meta.keyCount++;
            meta.freeSpaceOffset += requiredSize;
            meta.freeSpace -= spaceNeeded;

            setMetadata(meta);
            return 0;
        }

        void readKey(uint16_t slotIndex, Key &key) {
            SlotDirectoryEntry slot = getSlot(slotIndex);
            uint16_t offset = slot.offset;

            // Read KeyType
            key.type = *reinterpret_cast<KeyType *>(&data[offset]);
            offset += sizeof(KeyType);

            // Read Key Data
            int keyLen = *reinterpret_cast<int *>(&data[offset]);
            offset += sizeof(int);

            key.data.resize(keyLen);
            memcpy(key.data.data(), &data[offset], keyLen);
        }

        RID getLeftmostChildPointerRID() {
            RID leftmostChild;
            memcpy(&leftmostChild, data.data(), sizeof(RID));
            return leftmostChild;
        }

        void setLeftmostChildPointer(const RID &leftmostChild) {
            memcpy(data.data(), &leftmostChild, sizeof(RID));
        }

        int getChildPointer(uint16_t slotIndex) {
            SlotDirectoryEntry slot = getSlot(slotIndex);
            uint16_t offset = slot.offset;

            // **Skip KeyType**
            offset += sizeof(KeyType);

            // **Skip Key Length (for correct alignment)**
            int keyLen;
            memcpy(&keyLen, &data[offset], sizeof(int));
            offset += sizeof(int) + keyLen;

            // **Read Right Child Pointer**
            int childPageNum;
            memcpy(&childPageNum, &data[offset], sizeof(int));

            return childPageNum;
        }

        RID getChildPointerRID(uint16_t slotIndex) {
            SlotDirectoryEntry slot = getSlot(slotIndex);
            uint16_t offset = slot.offset;

            // **Skip KeyType**
            offset += sizeof(KeyType);

            // **Skip Key Length**
            int keyLen;
            memcpy(&keyLen, &data[offset], sizeof(int));
            offset += sizeof(int) + keyLen;

            // **Read and Return Full RID**
            RID childRID;
            memcpy(&childRID, &data[offset], sizeof(RID));
            return childRID;
        }

        void readEntry(uint16_t slotIndex, Key &key, std::vector<RID> &rids) {
            SlotDirectoryEntry slot = getSlot(slotIndex);
            uint16_t offset = slot.offset;

            // Read KeyType
            key.type = *reinterpret_cast<KeyType *>(&data[offset]);
            offset += sizeof(KeyType);

            // Read Key Data
            int keyLen = *reinterpret_cast<int *>(&data[offset]);
            offset += sizeof(int);

            key.data.resize(keyLen);
            memcpy(key.data.data(), &data[offset], keyLen);
            offset += keyLen;

            // Read RIDs
            size_t numRIDs = (slot.length - (sizeof(KeyType) + sizeof(int) + keyLen)) / sizeof(RID);
            rids.resize(numRIDs);

            memcpy(rids.data(), &data[offset], numRIDs * sizeof(RID));
        }

        RC updateEntry(uint16_t slotIndex, const Key &key, const std::vector<RID> &rids) {
            PageMetadata meta = getMetadata();
            SlotDirectoryEntry slot = getSlot(slotIndex);
            uint16_t offset = slot.offset;

            // Calculate new required space
            uint16_t newSize = sizeof(KeyType) + sizeof(int) + key.data.size() + rids.size() * sizeof(RID);
            int diff = newSize - slot.length;

            if (meta.freeSpace < diff) {
                meta.freeSpaceOffset += diff;  // **Ensure freeSpaceOffset moves forward**
                meta.freeSpace -= diff;        // **Ensure freeSpace is updated**
                setMetadata(meta);
                return -1; // Not enough space
            }
            
            // **Step 1: Find the first slot with offset > current key offset**
            uint16_t shiftStartOffset = offset + slot.length;  // Start shifting from the end of this key's data
            for (uint16_t i = 0; i < meta.slotNum; i++) {
                SlotDirectoryEntry otherSlot = getSlot(i);
                if (otherSlot.offset > slot.offset) {
                    shiftStartOffset = std::min(shiftStartOffset, otherSlot.offset);
                }
            }

            // **Step 2: Shift right from shiftStartOffset to freeSpaceOffset**
            uint16_t moveSize = meta.freeSpaceOffset - shiftStartOffset;
            if (moveSize > 0) {
                memmove(&data[shiftStartOffset + diff], &data[shiftStartOffset], moveSize);
            }

            // **Step 3: Update affected slot entries**
            for (uint16_t i = 0; i < meta.slotNum; i++) {
                SlotDirectoryEntry otherSlot = getSlot(i);
                if (otherSlot.offset >= shiftStartOffset) {
                    otherSlot.offset += diff;
                    setSlot(i, otherSlot);
                }
            }

            // **Step 4: Update the target key entry in-place**
            offset = slot.offset;
            memcpy(&data[offset], &key.type, sizeof(KeyType));
            offset += sizeof(KeyType);

            int keyLen = key.data.size();
            memcpy(&data[offset], &keyLen, sizeof(int));
            offset += sizeof(int);
            memcpy(&data[offset], key.data.data(), key.data.size());
            offset += key.data.size();

            // Update RIDs
            memcpy(&data[offset], rids.data(), rids.size() * sizeof(RID));

            // **Step 5: Update slot directory and metadata**
            slot.length = newSize;
            setSlot(slotIndex, slot);
            meta.freeSpaceOffset += diff;
            meta.freeSpace -= diff;
            setMetadata(meta);

            return 0;
        }

        void clearEntries() {
            PageMetadata meta = getMetadata();

            // Reset slot directory and free space tracking
            meta.slotNum = 0;
            meta.keyCount = 0;
            meta.freeSpaceOffset = 0;
            meta.freeSpace = PAGE_SIZE - sizeof(PageMetadata);

            // Set updated metadata back
            setMetadata(meta);
        }

        RC deleteEntry(uint16_t slotIndex) {
            PageMetadata meta = getMetadata();
            if (slotIndex >= meta.slotNum) return -1; // Invalid slot index

            // **Step 1: Locate the entry and its offset**
            SlotDirectoryEntry targetSlot = getSlot(slotIndex);
            uint16_t targetOffset = targetSlot.offset;
            uint16_t targetLength = targetSlot.length;

            // **Step 2: Find the first slot after this one**
            uint16_t shiftStartOffset = targetOffset + targetLength; // First byte after the deleted entry
            for (uint16_t i = 0; i < meta.slotNum; i++) {
                SlotDirectoryEntry otherSlot = getSlot(i);
                if (otherSlot.offset > targetOffset) {
                    shiftStartOffset = std::min(shiftStartOffset, otherSlot.offset);
                }
            }

            uint16_t moveSize = meta.freeSpaceOffset - shiftStartOffset; // How much to shift left

            // **Step 3: Shift Data Left**
            if (moveSize > 0) {
                memmove(&data[targetOffset], &data[shiftStartOffset], moveSize);
            }

            // **Step 4: Update slot directory**
            for (uint16_t i = 0; i < meta.slotNum; i++) {
                SlotDirectoryEntry otherSlot = getSlot(i);
                if (otherSlot.offset >= shiftStartOffset) {
                    otherSlot.offset -= targetLength;  // Shift slot offsets left
                    setSlot(i, otherSlot);
                }
            }

            // **Step 5: Shift slot entries right to overwrite deleted slot**
            for (uint16_t i = slotIndex; i < meta.slotNum - 1; i++) {
                SlotDirectoryEntry nextSlot = getSlot(i + 1);
                setSlot(i, nextSlot); // Move slot entry forward
            }

            // **Step 6: Update Metadata**
            meta.slotNum--;
            meta.keyCount--;
            meta.freeSpace += targetLength;
            meta.freeSpaceOffset -= targetLength;
            setMetadata(meta);

            return 0;
        }

        RC removeRIDFromEntry(uint16_t slotIndex, const RID &ridToRemove) {
            PageMetadata meta = getMetadata();
            SlotDirectoryEntry slot = getSlot(slotIndex);
            uint16_t offset = slot.offset;

            // **Step 1: Read Key and Existing RIDs**
            Key existingKey;
            std::vector<RID> rids;
            readEntry(slotIndex, existingKey, rids);

            // **Step 2: Find and Remove the RID**
            auto it = std::find_if(rids.begin(), rids.end(), [&](const RID &entry) {
                return entry.pageNum == ridToRemove.pageNum && entry.slotNum == ridToRemove.slotNum;});
            if (it == rids.end()) return -1; // RID not found

            rids.erase(it); // Remove the specific RID

            // **Step 3: If No RIDs Left, Delete Entire Key**
            if (rids.empty()) {
                return deleteEntry(slotIndex); // Call `deleteEntry` to remove the key
            }

            // **Step 4: Calculate New Space Required**
            uint16_t newSize = sizeof(KeyType) + sizeof(int) + existingKey.data.size() + rids.size() * sizeof(RID);
            int diff = slot.length - newSize;

            // **Step 5: Shift Data Left (If Necessary)**
            uint16_t shiftStartOffset = offset + slot.length;  // First byte after entry
            for (uint16_t i = 0; i < meta.slotNum; i++) {
                SlotDirectoryEntry otherSlot = getSlot(i);
                if (otherSlot.offset > offset) {
                    shiftStartOffset = std::min(shiftStartOffset, otherSlot.offset);
                }
            }

            uint16_t moveSize = meta.freeSpaceOffset - shiftStartOffset;
            if (moveSize > 0) {
                memmove(&data[offset + diff], &data[offset + slot.length], moveSize);
            }

            // **Step 6: Update Slot Directory Entries**
            for (uint16_t i = 0; i < meta.slotNum; i++) {
                SlotDirectoryEntry otherSlot = getSlot(i);
                if (otherSlot.offset > offset) {
                    otherSlot.offset -= diff;
                    setSlot(i, otherSlot);
                }
            }

            // **Step 7: Update Entry in Place**
            offset = slot.offset;
            memcpy(&data[offset], &existingKey.type, sizeof(KeyType));
            offset += sizeof(KeyType);

            int keyLen = existingKey.data.size();
            memcpy(&data[offset], &keyLen, sizeof(int));
            offset += sizeof(int);
            memcpy(&data[offset], existingKey.data.data(), keyLen);
            offset += keyLen;

            memcpy(&data[offset], rids.data(), rids.size() * sizeof(RID));

            // **Step 8: Update Slot Directory and Metadata**
            slot.length = newSize;
            setSlot(slotIndex, slot);
            meta.freeSpace += diff;
            meta.freeSpaceOffset -= diff;
            setMetadata(meta);

            return 0;
        }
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
        RC insertIntoParent(IXFileHandle &ixFileHandle, int16_t parentPage, Key promoteKey, int newChildPage);
        Key convertToKey(const Attribute &attribute, const void *key);


    protected:
        IndexManager() = default;                                                   // Prevent construction
        ~IndexManager() = default;                                                  // Prevent unwanted destruction
        IndexManager(const IndexManager &) = default;                               // Prevent construction by copying
        IndexManager &operator=(const IndexManager &) = default;                    // Prevent assignment

    };

    class IX_ScanIterator {
    public:

        IXFileHandle *ixfileHandle;
        Attribute attribute;
        void *lowKey;
        void *highKey;
        bool lowKeyInclusive;
        bool highKeyInclusive;

        int currentPage;
        int currentSlot;
        BTreePage currentNode;
        std::vector<RID> currentRIDs;
        int currentRIDIndex;

        // Constructor
        IX_ScanIterator()
            : ixfileHandle(nullptr), lowKey(nullptr), highKey(nullptr), currentPage(-1), currentSlot(0), currentRIDIndex(0) {}

        // Destructor
        ~IX_ScanIterator();


        // Get next matching entry
        RC getNextEntry(RID &rid, void *key);

        // Terminate index scan
        RC close();

        Key convertToKey(const Attribute &attribute, const void *key) {
            if (attribute.type == TypeInt) {
                return Key(*(int *)key);
            } else if (attribute.type == TypeReal) {
                float value;
                memcpy(&value, key, sizeof(float));
                return Key(value);
            } else if (attribute.type == TypeVarChar) {
                int strLen;
                memcpy(&strLen, key, sizeof(int));
                return Key((char *)key + sizeof(int), strLen);
            }
            return Key(); // Default case
        }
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
