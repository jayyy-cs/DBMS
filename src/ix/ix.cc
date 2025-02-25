#include "src/include/ix.h"
#include <sstream>
#include <cstring>
#include <fstream>

# define ORDER 2
namespace PeterDB {
    IndexManager &IndexManager::instance() {
        static IndexManager _index_manager;
        return _index_manager;
    }

    RC IndexManager::createFile(const std::string &fileName) {
        return PagedFileManager::instance().createFile(fileName);
    }

    RC IndexManager::destroyFile(const std::string &fileName) {
        return PagedFileManager::instance().destroyFile(fileName);
    }

    RC IndexManager::openFile(const std::string &fileName, IXFileHandle &ixFileHandle) {
        if (PagedFileManager::instance().openFile(fileName, ixFileHandle) != 0) {
            return -1;
        }

        // Read root page pointer **only once** from Page 0
        void *pageData = malloc(PAGE_SIZE);
        if (!pageData) return -1;

        if (ixFileHandle.readPage(0, pageData) == 0) {
            memcpy(&ixFileHandle.rootPage, pageData, sizeof(int));
        } else {
            ixFileHandle.rootPage = -1;  // Default if failed to read
        }

        free(pageData);
        return 0;
    }

    RC IndexManager::closeFile(IXFileHandle &ixFileHandle) {
        // **Step 1: Write updated rootPage back to Page 0 before closing**
        void *pageData = malloc(PAGE_SIZE);
        if (!pageData) return -1;

        memcpy(pageData, &ixFileHandle.rootPage, sizeof(int));
        if (ixFileHandle.writePage(0, pageData) != 0) {
            free(pageData);
            return -1;
        }

        free(pageData);

        // **Step 2: Call PFM to close file**
        return PagedFileManager::instance().closeFile(ixFileHandle);
    }

    Key IndexManager::convertToKey(const Attribute &attribute, const void *key) {
        if (attribute.type == TypeInt) {
            return Key(*(int *)key);
        } else if (attribute.type == TypeReal) {
            return Key(*(float *)key);
        } else if (attribute.type == TypeVarChar) {
            int strLen;
            memcpy(&strLen, key, sizeof(int));
            return Key((char *)key + sizeof(int), strLen);
        }
        return Key(0); // Default case
    }

    RC IndexManager::insertEntry(IXFileHandle &ixFileHandle, const Attribute &attribute, const void *key, const RID &rid) {
        void *pageData = malloc(PAGE_SIZE);
        if (!pageData) return -1;

        Key newKey = convertToKey(attribute, key);

        // **Case 1: Empty Tree**
        if (ixFileHandle.getNumberOfPages() == 0) {
            memset(pageData, 0, PAGE_SIZE);
            int rootPointer = 1;
            mempcpy(pageData, &rootPointer, sizeof(int));

            if (ixFileHandle.appendPage(pageData) != 0) {
                free(pageData);
                return -1;
            }

            // **Create First Leaf Node (Page 1)**
            memset(pageData, 0, PAGE_SIZE);
            BTreePage *leafNode = (BTreePage *)pageData;
            leafNode->isLeaf = true;
            leafNode->keyCount = 1;
            leafNode->nextLeaf = -1;
            leafNode->parentPage = -1;

            // **Store Key in First Position**
            leafNode->keys[0] = newKey;
            leafNode->ridList[0].push_back(rid);  // **Store first RID in list**

            if (ixFileHandle.appendPage(pageData) != 0) {
                free(pageData);
                return -1;
            }

            // **Update Root Page**
            ixFileHandle.rootPage = 1;

            free(pageData);
            return 0;
        }

        // **Step 1: Traverse Down to the Correct Leaf Node**
        int currentPage = ixFileHandle.rootPage;

        while (true) {
            if (ixFileHandle.readPage(currentPage, pageData) != 0) {
                free(pageData);
                return -1;
            }

            BTreePage *node = (BTreePage *)pageData;
            if (node->isLeaf) break;  // Stop when we reach a leaf node

            // **Find the correct child pointer to follow**
            int i = 0;
            while (i < node->keyCount && node->keys[i] < newKey) {
                i++;
            }
            currentPage = node->children[i];  // Follow the correct child
        }

        // **Step 2: Insert Key into Leaf Node (or Update Existing Key)**
        BTreePage *leafNode = (BTreePage *)pageData;

        // **Search if Key Exists**
        for (int i = 0; i < leafNode->keyCount; i++) {
            if (leafNode->keys[i] == newKey) {
                leafNode->ridList[i].push_back(rid);  // **Append RID to existing key**
                if (ixFileHandle.writePage(currentPage, pageData) != 0) {
                    free(pageData);
                    return -1;
                }
                free(pageData);
                return 0;  // **Success (Key already existed, just updated RIDs)**
            }
        }

        // **If Leaf Has Space, Insert Key Normally**
        if (leafNode->keyCount < ORDER) {
            // **Find correct position to insert**
            int i = leafNode->keyCount - 1;
            while (i >= 0 && newKey < leafNode->keys[i]) {
                leafNode->keys[i + 1] = leafNode->keys[i];
                leafNode->ridList[i + 1] = std::move(leafNode->ridList[i]);
                i--;
            }

            // **Insert Key and RID**
            leafNode->keys[i + 1] = newKey;
            leafNode->ridList[i + 1].push_back(rid);  // Store RID in list
            leafNode->keyCount++;

            if (ixFileHandle.writePage(currentPage, pageData) != 0) {
                free(pageData);
                return -1;
            }

            free(pageData);
            return 0;
        }

        // **Step 4: Leaf Node is Full – Split it**
        void *newPageData = malloc(PAGE_SIZE);
        if (!newPageData) {
            free(pageData);
            return -1;
        }
        memset(newPageData, 0, PAGE_SIZE);
        BTreePage *newLeaf = (BTreePage *)newPageData;
        newLeaf->isLeaf = true;

        // **Insert Key First Before Splitting**
        int i = leafNode->keyCount - 1;
        while (i >= 0 && newKey < leafNode->keys[i]) {
            leafNode->keys[i + 1] = leafNode->keys[i];
            leafNode->ridList[i + 1] = std::move(leafNode->ridList[i]);
            i--;
        }
        leafNode->keys[i + 1] = newKey;
        leafNode->ridList[i + 1].push_back(rid);
        leafNode->keyCount++;

        // **Redistribute Keys Between Old and New Leaf**
        int mid = leafNode->keyCount / 2;
        int newLeafKeyCount = leafNode->keyCount - mid;

        for (int j = 0; j < newLeafKeyCount; j++) {
            int index = mid + j;
            newLeaf->keys[j] = leafNode->keys[index];
            newLeaf->ridList[j] = std::move(leafNode->ridList[index]);
        }

        leafNode->keyCount = mid;
        newLeaf->keyCount = newLeafKeyCount;

        // **Update Next Leaf Pointers**
        newLeaf->nextLeaf = leafNode->nextLeaf;
        leafNode->nextLeaf = ixFileHandle.getNumberOfPages();

        int originalParentPage = leafNode->parentPage;

        if (originalParentPage == -1) {  // If this leaf was the root, create a new root
            leafNode->parentPage = ixFileHandle.getNumberOfPages() + 1;
            newLeaf->parentPage = ixFileHandle.getNumberOfPages() + 1;
        } else {  // Otherwise, inherit the same parent
            newLeaf->parentPage = leafNode->parentPage;
        }
        // **Write Updated Nodes**
        if (ixFileHandle.writePage(currentPage, pageData) != 0 || ixFileHandle.appendPage(newPageData) != 0) {
            free(pageData);
            free(newPageData);
            return -1;
        }

        // **Step 5: Promote First Key of L2**
        Key promoteKey = newLeaf->keys[0];
        int newLeafPageNum = ixFileHandle.getNumberOfPages() - 1;

        if (originalParentPage == -1) {  // If Leaf is Root, Create New Root
            memset(pageData, 0, PAGE_SIZE);
            BTreePage *newRoot = (BTreePage *)pageData;
            newRoot->isLeaf = false;
            newRoot->keyCount = 1;
            newRoot->parentPage = -1;
            newRoot->keys[0] = promoteKey;
            newRoot->children[0] = currentPage;
            newRoot->children[1] = newLeafPageNum;

            if (ixFileHandle.appendPage(pageData) != 0) {
                free(pageData);
                free(pageData);
                free(newPageData);
                return -1;
            }

            ixFileHandle.rootPage = ixFileHandle.getNumberOfPages() - 1;
        }
        else {
            if (insertIntoParent(ixFileHandle, originalParentPage, promoteKey, newLeafPageNum) != 0) {
                free(pageData);
                free(newPageData);
                return -1;
            }
        }

        free(newPageData);
        free(pageData);
        return 0;
    }

    RC IndexManager::insertIntoParent(IXFileHandle &ixFileHandle, int parentPage, Key promoteKey, int newChildPage) {
        void *pageData = malloc(PAGE_SIZE);
        if (!pageData) return -1;

        // **Step 1: Read the Parent Page**
        if (ixFileHandle.readPage(parentPage, pageData) != 0) {
            free(pageData);
            return -1;
        }
        BTreePage *parentNode = (BTreePage *)pageData;

        // **Step 2: Insert `promoteKey` into Parent Node**
        int i = parentNode->keyCount - 1;
        while (i >= 0 && promoteKey < parentNode->keys[i]) {
            parentNode->keys[i + 1] = parentNode->keys[i];  // Shift keys right
            parentNode->children[i + 2] = parentNode->children[i + 1];  // Shift children right
            i--;
        }

        // **Insert Key and Update Child Pointer**
        parentNode->keys[i + 1] = promoteKey;
        parentNode->children[i + 2] = newChildPage;
        parentNode->keyCount++;

        // **Step 3: If Parent Has Space, Write Back and Return**
        if (parentNode->keyCount <= ORDER) {
            if (ixFileHandle.writePage(parentPage, pageData) != 0) {
                free(pageData);
                return -1;
            }
            free(pageData);
            return 0;
        }

        if (parentPage == ixFileHandle.rootPage) {
            void *newPageData = malloc(PAGE_SIZE);
            if (!newPageData) {
                free(pageData);
                return -1;
            }
            memset(newPageData, 0, PAGE_SIZE);
            BTreePage *newRightParent  = (BTreePage *)newPageData;
            newRightParent ->isLeaf = false;
            newRightParent ->parentPage = -1;

            // **Step 5: Split the Parent Node**
            int mid = parentNode->keyCount / 2;
            Key promoteNewKey = parentNode->keys[mid];

            // **Move the right half to new parent node**
            int newParentKeyCount = parentNode->keyCount - mid - 1; // Right half keys
            for (int j = 0; j < newParentKeyCount; j++) {
                newRightParent ->keys[j] = parentNode->keys[mid + 1 + j];
                newRightParent ->children[j] = parentNode->children[mid + 1 + j];

                // **Update the child's parentPage to newParent**
                void *childData = malloc(PAGE_SIZE);
                if (childData) {
                    if (ixFileHandle.readPage(newRightParent ->children[j], childData) == 0) {
                        BTreePage *childNode = (BTreePage *)childData;
                        childNode->parentPage = ixFileHandle.getNumberOfPages();  // New parent page number
                        ixFileHandle.writePage(newRightParent ->children[j], childData);
                    }
                    free(childData);
                }
            }
            newRightParent ->children[newParentKeyCount] = parentNode->children[parentNode->keyCount];

            // **Update last child's parentPage**
            void *childData = malloc(PAGE_SIZE);
            if (childData) {
                if (ixFileHandle.readPage(newRightParent->children[newParentKeyCount], childData) == 0) {
                    BTreePage *childNode = (BTreePage *)childData;
                    childNode->parentPage = ixFileHandle.getNumberOfPages();
                    ixFileHandle.writePage(newRightParent->children[newParentKeyCount], childData);
                }
                free(childData);
            }

            parentNode->keyCount = mid;
            newRightParent ->keyCount = newParentKeyCount;

            // **Write Back Parent & New Split Node**
            if (ixFileHandle.writePage(parentPage, pageData) != 0 || ixFileHandle.appendPage(newPageData) != 0) {
                free(pageData);
                free(newPageData);
                return -1;
            }

            // **Step 6: Create a New Root**
            void *rootPageData = malloc(PAGE_SIZE);
            if (!rootPageData) {
                free(pageData);
                free(newPageData);
                return -1;
            }
            memset(rootPageData, 0, PAGE_SIZE);
            BTreePage *newRoot = (BTreePage *)rootPageData;
            newRoot->isLeaf = false;
            newRoot->keyCount = 1;
            newRoot->parentPage = -1;
            newRoot->keys[0] = promoteNewKey;
            newRoot->children[0] = parentPage;
            newRoot->children[1] = ixFileHandle.getNumberOfPages() - 1;

            // **Set Parent Pointers for Old and New Parent**
            parentNode->parentPage = ixFileHandle.getNumberOfPages();
            newRightParent->parentPage = ixFileHandle.getNumberOfPages();

            if (ixFileHandle.writePage(parentPage, pageData) != 0 ||
            ixFileHandle.writePage(ixFileHandle.getNumberOfPages() - 1, newPageData) != 0) {
                free(rootPageData);
                free(pageData);
                free(newPageData);
                return -1;
            }

            // **Append the New Root to Disk**
            if (ixFileHandle.appendPage(rootPageData) != 0) {
                free(rootPageData);
                free(pageData);
                free(newPageData);
                return -1;
            }

            ixFileHandle.rootPage = ixFileHandle.getNumberOfPages() - 1;

            free(rootPageData);
            free(newPageData);
            free(pageData);
            return 0;
        } else {

            void *newPageData = malloc(PAGE_SIZE);
            if (!newPageData) {
                free(pageData);
                return -1;
            }
            memset(newPageData, 0, PAGE_SIZE);
            BTreePage *newRightParent = (BTreePage *)newPageData;
            newRightParent->isLeaf = false;
            newRightParent->parentPage = parentNode->parentPage;

            // **Step 5: Split the Parent Node**
            int mid = parentNode->keyCount / 2;
            Key promoteNewKey = parentNode->keys[mid];

            // **Move the right half to newRightParent**
            int newParentKeyCount = parentNode->keyCount - mid - 1;
            for (int j = 0; j < newParentKeyCount; j++) {
                newRightParent->keys[j] = parentNode->keys[mid + 1 + j];
                newRightParent->children[j] = parentNode->children[mid + 1 + j];

                // **Update child's parentPage to newRightParent**
                void *childData = malloc(PAGE_SIZE);
                if (childData) {
                    if (ixFileHandle.readPage(newRightParent->children[j], childData) == 0) {
                        BTreePage *childNode = (BTreePage *)childData;
                        childNode->parentPage = ixFileHandle.getNumberOfPages();  // New parent page number
                        ixFileHandle.writePage(newRightParent->children[j], childData);
                    }
                    free(childData);
                }
            }
            newRightParent->children[newParentKeyCount] = parentNode->children[parentNode->keyCount];

            // **Update last child's parentPage**
            void *childData = malloc(PAGE_SIZE);
            if (childData) {
                if (ixFileHandle.readPage(newRightParent->children[newParentKeyCount], childData) == 0) {
                    BTreePage *childNode = (BTreePage *)childData;
                    childNode->parentPage = ixFileHandle.getNumberOfPages();
                    ixFileHandle.writePage(newRightParent->children[newParentKeyCount], childData);
                }
                free(childData);
            }

            // **Adjust Parent Node (Left Half)**
            parentNode->keyCount = mid;
            newRightParent->keyCount = newParentKeyCount;

            // **Write Back Parent & New Split Node**
            if (ixFileHandle.writePage(parentPage, pageData) != 0 || ixFileHandle.appendPage(newPageData) != 0) {
                free(pageData);
                free(newPageData);
                return -1;
            }

            int newRightParentPage = ixFileHandle.getNumberOfPages() - 1;

            // **Step 6: Recursively Insert Promoted Key into Grandparent**
            free(newPageData);
            free(pageData);
            return insertIntoParent(ixFileHandle, parentNode->parentPage, promoteNewKey, newRightParentPage);
        }
    }


    RC IndexManager::deleteEntry(IXFileHandle &ixFileHandle, const Attribute &attribute, const void *key, const RID &rid) {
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
        if (ixFileHandle.rootPage == -1) {
            out << "{}";
            return 0;
        }

        std::ostringstream jsonOut;
        jsonOut << "{";

        // Start recursive traversal from the root
        if (printBTreeHelper(ixFileHandle, ixFileHandle.rootPage, attribute, jsonOut) != 0) {
            return -1;
        }

        jsonOut << "}";

        // Output the final JSON string
        out << jsonOut.str();
        return 0;
    }

    RC IndexManager::printBTreeHelper(IXFileHandle &ixFileHandle, int pageNum, const Attribute &attribute, std::ostringstream &jsonOut) const {
        if (pageNum == -1) return 0;  // No child exists

        void *pageData = malloc(PAGE_SIZE);
        if (!pageData) return -1;

        if (ixFileHandle.readPage(pageNum, pageData) != 0) {
            free(pageData);
            return -1;
        }

        BTreePage *node = (BTreePage *)pageData;

        jsonOut << "\"keys\":[";

        for (int i = 0; i < node->keyCount; ++i) {
            if (i > 0) jsonOut << ",";

            std::ostringstream keyStream;
            if (attribute.type == TypeInt) {
                keyStream << node->keys[i].intKey;
            } else if (attribute.type == TypeReal) {
                keyStream << node->keys[i].floatKey;
            } else if (attribute.type == TypeVarChar) {
                int length;
                memcpy(&length, node->keys[i].varcharKey, sizeof(int));  // Extract the 4-byte length
                std::string keyStr(node->keys[i].varcharKey + sizeof(int), length);
                jsonOut << keyStr;
            }

            // **If Leaf Node, Print RIDs with Key**
            if (node->isLeaf) {
                jsonOut << "\"" << keyStream.str() << ":[";
                for (size_t j = 0; j < node->ridList[i].size(); ++j) {
                    if (j > 0) jsonOut << ",";  // Separate RIDs with comma
                    jsonOut << "(" << node->ridList[i][j].pageNum << "," << node->ridList[i][j].slotNum << ")";
                }
                jsonOut << "]\"";
            } else {
                jsonOut << "\"" << keyStream.str() << "\"";
            }
        }
        jsonOut << "]";

        // **Step 2: Print Children (If Internal Node)**
        if (!node->isLeaf) {
            jsonOut << ",\"children\":[";
            for (int i = 0; i <= node->keyCount; ++i) {
                if (i > 0) jsonOut << ",";  // Separate child nodes with a comma
                jsonOut << "{";
                printBTreeHelper(ixFileHandle, node->children[i], attribute, jsonOut);
                jsonOut << "}";
            }
            jsonOut << "]";
        }

        free(pageData);
        return 0;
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

    IXFileHandle::IXFileHandle() {
        rootPage = -1;
    };

    IXFileHandle::~IXFileHandle() = default;

    RC IXFileHandle::collectCounterValues(unsigned &readPageCount, unsigned &writePageCount, unsigned &appendPageCount) {
        return FileHandle::collectCounterValues(readPageCount, writePageCount, appendPageCount);
    }

} // namespace PeterDB