#ifndef _ix_h_
#define _ix_h_

#include <vector>
#include <string>

#include "pfm.h"
#include "rbfm.h" // for some type declarations only, e.g., RID and Attribute

# define IX_EOF (-1)  // end of the index scan

namespace PeterDB {
    class BTreeNode {
    public:
        bool isLeaf;
        int keyCount;
        std::vector<int> keys;
        BTreeNode(bool leaf) : isLeaf(leaf), keyCount(0) {}
        virtual ~BTreeNode() = default;
    };

    class BTreeLeafNode : public BTreeNode {
    public:
        std::vector<RID> rids;
        BTreeLeafNode* nextLeaf;
        BTreeLeafNode() : BTreeNode(true), nextLeaf(nullptr) {}
    };

    class BTreeInternalNode : public BTreeNode {
    public:
        std::vector<BTreeNode*> children;
        BTreeInternalNode() : BTreeNode(false) {}
    };

    class BTree {
    private:
        BTreeNode* root;
    public:
        BTree();
        ~BTree();
        void insert(int key, const RID& rid);
        void insertRecursive(BTreeNode* node, int key, const RID& rid, BTreeNode*& newChildEntry);
        void deleteKey(int key);
        bool search(int key, RID& rid);
    private:
        void splitLeafNode(BTreeLeafNode* leaf, BTreeNode*& newChildEntry);
        void splitInternalNode(BTreeInternalNode* internal, BTreeNode*& newChildEntry);
        void insertInternal(int key, BTreeNode* child, BTreeInternalNode* parent);
        void deleteRecursive(BTreeNode* parent, BTreeNode* node, int key, BTreeNode*& oldChildEntry);
        void handleUnderflow(BTreeNode* parent, BTreeNode* node, BTreeNode*& oldChildEntry);
        void redistributeNodes(BTreeInternalNode* parent, BTreeNode* node, BTreeNode* sibling, int index);
        void mergeNodes(BTreeInternalNode* parent, BTreeNode* node, BTreeNode* sibling, int index);
    };

    class IX_ScanIterator;

    class IXFileHandle;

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

        void printBTreeHelper(BTreeNode* node, const Attribute &attribute, std::ostringstream &out) const;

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

    class IXFileHandle {
    public:
        FileHandle fileHandle;

        // Constructor
        IXFileHandle();

        // Destructor
        ~IXFileHandle();

        // Put the current counter values of associated PF FileHandles into variables
        RC collectCounterValues(unsigned &readPageCount, unsigned &writePageCount, unsigned &appendPageCount);

    };
}// namespace PeterDB
#endif // _ix_h_
