#include "src/include/ix.h"
#include <sstream>
#include <algorithm>
#include <cstring>

#define ORDER 10  // Maximum keys per B+ Tree node

namespace PeterDB {
    IndexManager &IndexManager::instance() {
        static IndexManager _index_manager;
        return _index_manager;
    }

    RC IndexManager::createFile(const std::string &fileName) {
        return RecordBasedFileManager::instance().createFile(fileName);
    }

    RC IndexManager::destroyFile(const std::string &fileName) {
        return RecordBasedFileManager::instance().destroyFile(fileName);
    }

    RC IndexManager::openFile(const std::string &fileName, IXFileHandle &ixFileHandle) {
        return RecordBasedFileManager::instance().openFile(fileName, ixFileHandle.fileHandle);
    }

    RC IndexManager::closeFile(IXFileHandle &ixFileHandle) {
        return RecordBasedFileManager::instance().closeFile(ixFileHandle.fileHandle);
    }

    RC
    IndexManager::insertEntry(IXFileHandle &ixFileHandle, const Attribute &attribute, const void *key, const RID &rid) {
        return -1;
    }

    RC
    IndexManager::deleteEntry(IXFileHandle &ixFileHandle, const Attribute &attribute, const void *key, const RID &rid) {
        return -1;
    }

    RC IndexManager::scan(IXFileHandle &ixFileHandle,
                          const Attribute &attribute,
                          const void *lowKey,
                          const void *highKey,
                          bool lowKeyInclusive,
                          bool highKeyInclusive,
                          IX_ScanIterator &ix_ScanIterator) {
        return -1;
    }

    RC IndexManager::printBTree(IXFileHandle &ixFileHandle, const Attribute &attribute, std::ostream &out) const {
        return -1;
    }

    void IndexManager::printBTreeHelper(BTreeNode* node, const Attribute &attribute, std::ostringstream &out) const {
        if (!node) return;

        out << "{";
        out << "\"keys\":[";
        for (size_t i = 0; i < node->keys.size(); ++i) {
            if (i > 0) out << ",";
            if (attribute.type == TypeInt) {
                out << node->keys[i];
            } else if (attribute.type == TypeReal) {
                float key;
                memcpy(&key, &node->keys[i], sizeof(float));
                out << key;
            } else if (attribute.type == TypeVarChar) {
                int length;
                memcpy(&length, &node->keys[i], sizeof(int));
                std::string key(reinterpret_cast<const char*>(&node->keys[i]) + sizeof(int), length);
                out << "\"" << key << "\"";
            }
        }
        out << "]";

        if (!node->isLeaf) {
            BTreeInternalNode* internal = static_cast<BTreeInternalNode*>(node);
            out << ",\"children\":[";
            for (size_t i = 0; i < internal->children.size(); ++i) {
                if (i > 0) out << ",";
                printBTreeHelper(internal->children[i], attribute, out);
            }
            out << "]";
        } else {
            BTreeLeafNode* leaf = static_cast<BTreeLeafNode*>(node);
            out << ",\"rids\":[";
            for (size_t i = 0; i < leaf->rids.size(); ++i) {
                if (i > 0) out << ",";
                out << "[" << leaf->rids[i].pageNum << "," << leaf->rids[i].slotNum << "]";
            }
            out << "]";
        }
        out << "}";
    }


    IX_ScanIterator::IX_ScanIterator() {
    }

    IX_ScanIterator::~IX_ScanIterator() {
    }

    RC IX_ScanIterator::getNextEntry(RID &rid, void *key) {
        return -1;
    }

    RC IX_ScanIterator::close() {
        return -1;
    }

    IXFileHandle::IXFileHandle() : fileHandle() {}

    IXFileHandle::~IXFileHandle() {
    }

    RC
    IXFileHandle::collectCounterValues(unsigned &readPageCount, unsigned &writePageCount, unsigned &appendPageCount) {
        return fileHandle.collectCounterValues(readPageCount, writePageCount, appendPageCount);
    }

    BTree::BTree() {
        root = new BTreeLeafNode();
    }

    BTree::~BTree() {
        //TODO: Implement recursive deletion
    }

    void BTree::insert(int key, const RID& rid) {
        BTreeNode* newChildEntry = nullptr;
        insertRecursive(root, key, rid, newChildEntry);
        if (newChildEntry) {
            BTreeInternalNode* newRoot = new BTreeInternalNode();
            newRoot->keys.push_back(newChildEntry->keys[0]);
            newRoot->children.push_back(root);
            newRoot->children.push_back(newChildEntry);
            newRoot->keyCount = 1;
            root = newRoot;
        }
    }

    void BTree::insertRecursive(BTreeNode* node, int key, const RID& rid, BTreeNode*& newChildEntry) {
        if (node->isLeaf) {
            BTreeLeafNode* leaf = static_cast<BTreeLeafNode*>(node);
            auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), key);
            int idx = it - leaf->keys.begin();
            leaf->keys.insert(it, key);
            leaf->rids.insert(leaf->rids.begin() + idx, rid);
            leaf->keyCount++;

            if (leaf->keyCount < ORDER) {
                newChildEntry = nullptr;
            } else {
                splitLeafNode(leaf, newChildEntry);
            }
        } else {
            BTreeInternalNode* internal = static_cast<BTreeInternalNode*>(node);
            int i = 0;
            while (i < internal->keyCount && key > internal->keys[i]) i++;
            insertRecursive(internal->children[i], key, rid, newChildEntry);

            if (!newChildEntry) return;

            if (internal->keyCount < ORDER) {
                internal->keys.insert(internal->keys.begin() + i, newChildEntry->keys[0]);
                internal->children.insert(internal->children.begin() + i + 1, newChildEntry);
                internal->keyCount++;
                newChildEntry = nullptr;
            } else {
                splitInternalNode(internal, newChildEntry);
            }
        }
    }
    void BTree::splitLeafNode(BTreeLeafNode* leaf, BTreeNode*& newChildEntry) {
        int mid = ORDER / 2;
        BTreeLeafNode* newLeaf = new BTreeLeafNode();
        newLeaf->keys.assign(leaf->keys.begin() + mid, leaf->keys.end());
        newLeaf->rids.assign(leaf->rids.begin() + mid, leaf->rids.end());
        newLeaf->keyCount = leaf->keyCount - mid;
        leaf->keys.resize(mid);
        leaf->rids.resize(mid);
        leaf->keyCount = mid;

        newLeaf->nextLeaf = leaf->nextLeaf;
        leaf->nextLeaf = newLeaf;

        newChildEntry = newLeaf;
    }

    void BTree::splitInternalNode(BTreeInternalNode* internal, BTreeNode*& newChildEntry) {
        int mid = ORDER / 2;
        BTreeInternalNode* newInternal = new BTreeInternalNode();
        newInternal->keys.assign(internal->keys.begin() + mid + 1, internal->keys.end());
        newInternal->children.assign(internal->children.begin() + mid + 1, internal->children.end());
        newInternal->keyCount = internal->keyCount - mid - 1;
        internal->keys.resize(mid);
        internal->children.resize(mid + 1);
        internal->keyCount = mid;

        newChildEntry = newInternal;
    }

    void BTree::deleteKey(int key) {
        BTreeNode* oldChildEntry = nullptr;
        deleteRecursive(nullptr, root, key, oldChildEntry);
        if (oldChildEntry && root->keyCount == 0) {
            if (!root->isLeaf) { // Check if root is an internal node
                BTreeInternalNode* internalRoot = static_cast<BTreeInternalNode*>(root);
                root = internalRoot->children[0]; // Promote the first child as root
                delete internalRoot; // Free the old root
            }
        }
    }

    void BTree::deleteRecursive(BTreeNode* parent, BTreeNode* node, int key, BTreeNode*& oldChildEntry) {
        if (node->isLeaf) {
            BTreeLeafNode* leaf = static_cast<BTreeLeafNode*>(node);
            auto it = std::find(leaf->keys.begin(), leaf->keys.end(), key);
            if (it != leaf->keys.end()) {
                int idx = it - leaf->keys.begin();
                leaf->keys.erase(it);
                leaf->rids.erase(leaf->rids.begin() + idx);
                leaf->keyCount--;
            }
            if (leaf->keyCount >= ORDER / 2) {
                oldChildEntry = nullptr;
            } else {
                handleUnderflow(parent, leaf, oldChildEntry);
            }
        } else {
            BTreeInternalNode* internal = static_cast<BTreeInternalNode*>(node);
            int i = 0;
            while (i < internal->keyCount && key > internal->keys[i]) i++;
            deleteRecursive(internal, internal->children[i], key, oldChildEntry);
            if (!oldChildEntry) return;
            internal->keys.erase(internal->keys.begin() + i);
            internal->children.erase(internal->children.begin() + i + 1);
            internal->keyCount--;
            if (internal->keyCount >= ORDER / 2) {
                oldChildEntry = nullptr;
            } else {
                handleUnderflow(parent, internal, oldChildEntry);
            }
        }
    }

    void BTree::handleUnderflow(BTreeNode* parent, BTreeNode* node, BTreeNode*& oldChildEntry) {
        if (!parent) return;
        BTreeInternalNode* internalParent = static_cast<BTreeInternalNode*>(parent);
        int i = 0;
        while (i < internalParent->keyCount && internalParent->children[i] != node) i++;
        BTreeNode* sibling = (i > 0) ? internalParent->children[i - 1] : internalParent->children[i + 1];

        if (sibling->keyCount > ORDER / 2) {
            redistributeNodes(internalParent, node, sibling, i);
            oldChildEntry = nullptr;
        } else {
            mergeNodes(internalParent, node, sibling, i);
            oldChildEntry = node;
        }
    }

    void BTree::redistributeNodes(BTreeInternalNode* parent, BTreeNode* node, BTreeNode* sibling, int index) {
        if (index > 0) {  // Borrow from left sibling
            node->keys.insert(node->keys.begin(), parent->keys[index - 1]);
            parent->keys[index - 1] = sibling->keys.back();
            sibling->keys.pop_back();

            if (!node->isLeaf) {  // Internal node: Move a child pointer too
                BTreeInternalNode* internalSibling = static_cast<BTreeInternalNode*>(sibling);
                BTreeInternalNode* internalNode = static_cast<BTreeInternalNode*>(node);
                internalNode->children.insert(internalNode->children.begin(), internalSibling->children.back());
                internalSibling->children.pop_back();
            }
        } else {  // Borrow from right sibling
            node->keys.push_back(parent->keys[index]);
            parent->keys[index] = sibling->keys.front();
            sibling->keys.erase(sibling->keys.begin());

            if (!node->isLeaf) {  // Internal node: Move a child pointer too
                BTreeInternalNode* internalSibling = static_cast<BTreeInternalNode*>(sibling);
                BTreeInternalNode* internalNode = static_cast<BTreeInternalNode*>(node);
                internalNode->children.push_back(internalSibling->children.front());
                internalSibling->children.erase(internalSibling->children.begin());
            }
        }
        node->keyCount++;
        sibling->keyCount--;
    }

   void BTree::mergeNodes(BTreeInternalNode* parent, BTreeNode* node, BTreeNode* sibling, int index) {
        if (index > 0) { // Merge node into left sibling
            sibling->keys.push_back(parent->keys[index - 1]);
            sibling->keys.insert(sibling->keys.end(), node->keys.begin(), node->keys.end());
            if (!node->isLeaf) {
                BTreeInternalNode* internalSibling = static_cast<BTreeInternalNode*>(sibling);
                BTreeInternalNode* internalNode = static_cast<BTreeInternalNode*>(node);
                internalSibling->children.insert(internalSibling->children.end(), internalNode->children.begin(), internalNode->children.end());
            }
            sibling->keyCount += node->keyCount;
            parent->keys.erase(parent->keys.begin() + index - 1);
            parent->children.erase(parent->children.begin() + index);
        } else { // Merge right sibling into node
            node->keys.push_back(parent->keys[index]);
            node->keys.insert(node->keys.end(), sibling->keys.begin(), sibling->keys.end());
            if (!node->isLeaf) {
                BTreeInternalNode* internalNode = static_cast<BTreeInternalNode*>(node);
                BTreeInternalNode* internalSibling = static_cast<BTreeInternalNode*>(sibling);
                internalNode->children.insert(internalNode->children.end(), internalSibling->children.begin(), internalSibling->children.end());
            }
            node->keyCount += sibling->keyCount;
            parent->keys.erase(parent->keys.begin() + index);
            parent->children.erase(parent->children.begin() + index + 1);
        }
        parent->keyCount--;
        if (parent->keyCount == 0 && parent == root) {
            root = (index > 0) ? sibling : node;  // Promote merged node as new root
            delete parent;
        }

        if (node->isLeaf) {
            BTreeLeafNode* leftLeaf = static_cast<BTreeLeafNode*>(node);
            BTreeLeafNode* rightLeaf = static_cast<BTreeLeafNode*>(sibling);
            leftLeaf->nextLeaf = rightLeaf->nextLeaf;  // Maintain linked list
        }
        delete sibling;
    }

} // namespace PeterDB