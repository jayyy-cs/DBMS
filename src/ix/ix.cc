#include "src/include/ix.h"
#include <sstream>
#include <cstring>
#include <fstream>
#include <algorithm>
#include <iostream>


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

    RC IndexManager::insertEntry(IXFileHandle &ixFileHandle, const Attribute &attribute, const void *key, const RID &rid) {
        Key newKey = convertToKey(attribute, key);

        // Empty tree case
        if (ixFileHandle.getNumberOfPages() == 0) {
            void *rootPointerPage = malloc(PAGE_SIZE);
            memset(rootPointerPage, 0, PAGE_SIZE);
            int rootPageNum = 1; // Logical root page number
            memcpy(rootPointerPage, &rootPageNum, sizeof(int));
            ixFileHandle.appendPage(rootPointerPage);
            free(rootPointerPage);

            // First leaf node (root)
            BTreePage leafNode;
            PageMetadata leafMeta = {true,
                0, -1,
                -1, 0,
                PAGE_SIZE - sizeof(PageMetadata),0
            };
            leafNode.setMetadata(leafMeta);
            if (leafNode.insertEntry(newKey, {rid}) != 0) {
                return -1;  // handle insertion failure
            }

            ixFileHandle.appendPage(leafNode.data.data());

            ixFileHandle.rootPage = 1;
            return 0;
        }

        //  **Step 2: Traverse Down to the Correct Leaf Node**
        int currentPage = ixFileHandle.rootPage;
        BTreePage node;
        while (true) {
            if (ixFileHandle.readPage(currentPage, node.data.data()) != 0) return -1;

            PageMetadata meta = node.getMetadata();
            if (meta.isLeaf) break;

            // **Step 1: Check If It Should Go to the Leftmost Child**
            int nextPage;
            Key firstKey;
            node.readKey(0, firstKey);

            if (newKey < firstKey) {
                nextPage = node.getLeftmostChildPointerRID().pageNum;  // Go to leftmost child
            } else {
                // **Step 2: Default to Rightmost Child**
                nextPage = node.getChildPointer(meta.slotNum - 1); // Default to rightmost child

                for (int i = 0; i < meta.slotNum; i++) {
                    Key entryKey;
                    node.readKey(i, entryKey);

                    if (newKey < entryKey) {
                        nextPage = node.getChildPointer(i - 1); // **Move to left child of entryKey**
                        break;
                    }
                    if (newKey == entryKey) {
                        nextPage = node.getChildPointer(i);
                        break;
                    }
                }
            }

            currentPage = nextPage;  // Move to next node
        }

        // **Step 3: Insert into Leaf Node**
        BTreePage leafNode = node;
        PageMetadata leafMeta = leafNode.getMetadata();

        // Check if key exists, append rid
        for (int i = 0; i < leafMeta.slotNum; i++) {
            Key existingKey;
            std::vector<RID> rids;
            leafNode.readEntry(i, existingKey, rids);

            if (existingKey == newKey) {
                rids.push_back(rid);
                leafNode.updateEntry(i, existingKey, rids);
                ixFileHandle.writePage(currentPage, leafNode.data.data());
                return 0;
            }
        }

        // Step 4 Try Inserting Normally
        if (leafNode.insertEntry(newKey, {rid}) == 0) {
            ixFileHandle.writePage(currentPage, leafNode.data.data());
            return 0;
        }

        //  **Step 5: Leaf is Full – Split it**
        BTreePage newLeafNode;
        PageMetadata newLeafMeta = {true, 0, leafMeta.parentPage, leafMeta.nextLeaf,
            0, PAGE_SIZE - sizeof(PageMetadata), 0};
        newLeafNode.setMetadata(newLeafMeta);


        //  **Redistribute Keys Between Old and New Leaf**
        std::vector<std::pair<Key, std::vector<RID>>> allEntries;
        for (int i = 0; i < leafMeta.slotNum; i++) {
            Key existingKey;
            std::vector<RID> rids;
            leafNode.readEntry(i, existingKey, rids);
            allEntries.emplace_back(existingKey, rids);
        }
        allEntries.emplace_back(newKey, std::vector<RID>{rid});

        //  **Sort Entries**
        std::sort(allEntries.begin(), allEntries.end(),
          [](const std::pair<Key, std::vector<RID>> &a, const std::pair<Key, std::vector<RID>> &b) {
              return a.first < b.first;});

        // 🔹 **Split the Entries**
        int mid = allEntries.size() / 2;
        Key promoteKey = allEntries[mid].first;

        // **Move First Half to the Original Leaf**
        memset(leafNode.data.data(), 0, PAGE_SIZE - sizeof(PageMetadata)); // Wipe old data
        leafNode.clearEntries();
        for (int i = 0; i < mid; i++) {
            if (leafNode.insertEntry(allEntries[i].first, allEntries[i].second) != 0) {
                return -1;
            }
        }

        // **Move Second Half (After Promoted Key) to New Leaf**
        for (int i = mid; i < allEntries.size(); i++) {
            if (newLeafNode.insertEntry(allEntries[i].first, allEntries[i].second) != 0) {
                return -1;
            }
        }

        // **Adjust Next Leaf Pointers**
        newLeafMeta = newLeafNode.getMetadata();
        leafMeta = leafNode.getMetadata();
        newLeafMeta.nextLeaf = leafMeta.nextLeaf;
        leafMeta.nextLeaf = ixFileHandle.getNumberOfPages();
        newLeafNode.setMetadata(newLeafMeta);
        leafNode.setMetadata(leafMeta);

        //  Write Updated Leafs
        if (ixFileHandle.writePage(currentPage, leafNode.data.data()) != 0 ||
        ixFileHandle.appendPage(newLeafNode.data.data()) != 0) {
            return -1;
        }
        // **Step 6: Promote First Key of New Leaf to Parent**
        int newLeafPageNum = ixFileHandle.getNumberOfPages() - 1;

        if (leafMeta.parentPage == -1) { // **If the leaf was the root, create a new root**

            BTreePage newRootNode;
            PageMetadata rootMeta = {false, 1, -1, -1,
                                     static_cast<uint16_t>(sizeof(RID)),
                static_cast<uint16_t>(PAGE_SIZE - sizeof(PageMetadata) - sizeof(RID))
                ,0};
            newRootNode.setMetadata(rootMeta);

            // **Manually insert leftmost child pointer as an RID**
            RID leftChildRID = {static_cast<unsigned>(currentPage), 0};
            memcpy(newRootNode.data.data(), &leftChildRID, sizeof(RID));

            // **Insert first key with right child pointer as RID**
            RID rightChildRID = {static_cast<unsigned>(newLeafPageNum), 0};
            newRootNode.insertInternalEntry(promoteKey, rightChildRID);


            // **Append new root and update parent pointers**
            ixFileHandle.appendPage(newRootNode.data.data());
            int newRootPageNum = ixFileHandle.getNumberOfPages() - 1;
            ixFileHandle.rootPage = newRootPageNum;

            // **Write Root Page Pointer to Page 0**
            void *rootPointerData = malloc(PAGE_SIZE);
            if (!rootPointerData) return -1;
            memset(rootPointerData, 0, PAGE_SIZE);
            memcpy(rootPointerData, &newRootPageNum, sizeof(int)); // Store new root page number
            ixFileHandle.writePage(0, rootPointerData);
            free(rootPointerData);

            // **Update parent pointers of the split leaf nodes**
            leafMeta.parentPage = newRootPageNum;
            newLeafMeta.parentPage = newRootPageNum;
            leafNode.setMetadata(leafMeta);
            newLeafNode.setMetadata(newLeafMeta);

            // **Write back updates**
            ixFileHandle.writePage(currentPage, leafNode.data.data());
            ixFileHandle.writePage(newLeafPageNum, newLeafNode.data.data());

            return 0;

        } else {
            newLeafMeta.parentPage = leafMeta.parentPage;
            newLeafNode.setMetadata(newLeafMeta);
            return insertIntoParent(ixFileHandle, leafMeta.parentPage, promoteKey, newLeafPageNum);

        }

    }
    RC IndexManager::insertIntoParent(IXFileHandle &ixFileHandle, int16_t parentPage, Key promoteKey, int newChildPage) {
        void *pageData = malloc(PAGE_SIZE);
        if (!pageData) return -1;

        // **Step 1: Read the Parent Page**
        if (ixFileHandle.readPage(parentPage, pageData) != 0) {
            free(pageData);
            return -1;
        }

        BTreePage parentNode;
        memcpy(parentNode.data.data(), pageData, PAGE_SIZE);
        PageMetadata parentMeta = parentNode.getMetadata();

        // **Step 2: Insert the Promote Key into Parent**
        int insertPos = 0;
        Key existingKey;
        for (; insertPos < parentMeta.slotNum; insertPos++) {
            parentNode.readKey(insertPos, existingKey);
            if (promoteKey < existingKey) break;
        }

        // Step3: if have parent node have space Promote Key & Right Child Pointer**
        if (parentNode.insertInternalEntry(promoteKey, {static_cast<unsigned>(newChildPage), 0}) == 0) {
            ixFileHandle.writePage(parentPage, parentNode.data.data());
            free(pageData);
            return 0;
        }

        // **Step 3: Parent is FULL - split parent node**
        BTreePage newRightParent;
        PageMetadata newRightMeta = {false, 0, parentMeta.parentPage, -1, 0, PAGE_SIZE - sizeof(PageMetadata), 0};
        newRightParent.setMetadata(newRightMeta);

        // **Copy Entries to New Parent**
        std::vector<std::pair<Key, RID>> allEntries;
        RID LeftMostchildPointers = parentNode.getLeftmostChildPointerRID();

        for (int i = 0; i < parentMeta.slotNum; i++) {
            Key existingKey;
            RID childPointer = parentNode.getChildPointerRID(i);
            parentNode.readKey(i, existingKey);
            allEntries.emplace_back(existingKey, childPointer);

        }
        allEntries.emplace_back(promoteKey, RID{static_cast<unsigned>(newChildPage), 0});

        std::sort(allEntries.begin(), allEntries.end(),
                  [](const std::pair<Key, RID> &a, const std::pair<Key, RID> &b) { return a.first < b.first; });

        // **Split the Entries**
        int mid = allEntries.size() / 2;
        Key promoteNewKey = allEntries[mid].first;

        // **Move Left Half to Original Parent**
        memset(parentNode.data.data(), 0, PAGE_SIZE - sizeof(PageMetadata)); // Wipe old data
        parentNode.clearEntries();
        parentNode.setLeftmostChildPointer(LeftMostchildPointers);
        parentMeta = parentNode.getMetadata();
        parentMeta.freeSpace -= sizeof(RID);
        parentMeta.freeSpaceOffset += sizeof(RID);
        parentNode.setMetadata(parentMeta);
        for (int i = 0; i < mid; i++) {
            parentNode.insertInternalEntry(allEntries[i].first, allEntries[i].second);
        }

        newRightParent.setLeftmostChildPointer(allEntries[mid].second);
        newRightMeta.freeSpace -= sizeof(RID);
        newRightMeta.freeSpaceOffset += sizeof(RID);
        newRightParent.setMetadata(newRightMeta);
        // **Move Right Half to New Right Parent**
        for (int i = mid + 1; i < allEntries.size(); i++) {
            newRightParent.insertInternalEntry(allEntries[i].first, allEntries[i].second);
        }


        parentMeta = parentNode.getMetadata();
        newRightMeta = newRightParent.getMetadata();

        // **Write Updated Parent & New Parent**
        ixFileHandle.writePage(parentPage, parentNode.data.data());
        ixFileHandle.appendPage(newRightParent.data.data());

        int newRightParentPage = ixFileHandle.getNumberOfPages() - 1;

        // **Step 4: Update Child Parent Pointers**
        for (int i = 0; i < newRightParent.getMetadata().slotNum; i++) {
            int childPage = newRightParent.getChildPointer(i);
            void *childData = malloc(PAGE_SIZE);
            if (childData) {
                if (ixFileHandle.readPage(childPage, childData) == 0) {
                    BTreePage childNode;
                    memcpy(childNode.data.data(), childData, PAGE_SIZE);
                    PageMetadata childMeta = childNode.getMetadata();
                    childMeta.parentPage = newRightParentPage;
                    childNode.setMetadata(childMeta);
                    ixFileHandle.writePage(childPage, childNode.data.data());
                }
                free(childData);
            }
        }

        // **Step 5: If Parent was Root, Create a New Root**
        if (parentPage == ixFileHandle.rootPage) {
            BTreePage newRootNode;
            PageMetadata rootMeta = {false, 1, -1, -1,
                static_cast<uint16_t>(sizeof(RID)),
                static_cast<uint16_t>(PAGE_SIZE - sizeof(PageMetadata) - sizeof(RID)), 0};
            newRootNode.setMetadata(rootMeta);

            // Insert left most pointer
            RID leftChildRID = {static_cast<unsigned>(parentPage), 0};
            memcpy(newRootNode.data.data(), &leftChildRID, sizeof(RID));

            // **Insert Promote Key and Set Children**
            newRootNode.insertInternalEntry(promoteNewKey, {static_cast<unsigned>(newRightParentPage), 0});

            // **Append New Root to Disk**
            ixFileHandle.appendPage(newRootNode.data.data());
            int newRootPageNum = ixFileHandle.getNumberOfPages() - 1;
            ixFileHandle.rootPage = newRootPageNum;

            // **Write Root Page Pointer to Page 0**
            void *rootPointerData = malloc(PAGE_SIZE);
            if (!rootPointerData) return -1;
            memset(rootPointerData, 0, PAGE_SIZE);
            memcpy(rootPointerData, &newRootPageNum, sizeof(int)); // Store new root page number
            ixFileHandle.writePage(0, rootPointerData);
            free(rootPointerData);

            // **Update Parent Pointers**
            parentMeta.parentPage = newRootPageNum;
            newRightMeta.parentPage = newRootPageNum;
            parentNode.setMetadata(parentMeta);
            newRightParent.setMetadata(newRightMeta);


            // **Write Back Updates**
            ixFileHandle.writePage(parentPage, parentNode.data.data());
            ixFileHandle.writePage(newRightParentPage, newRightParent.data.data());
            ixFileHandle.writePage(newRootPageNum, newRootNode.data.data());

            return 0;
        }

        // **Step 6: Recursively Insert Promote Key into Grandparent**
        free(pageData);
        return insertIntoParent(ixFileHandle, parentMeta.parentPage, promoteNewKey, newRightParentPage);
    }

    RC IndexManager::deleteEntry(IXFileHandle &ixFileHandle, const Attribute &attribute, const void *key, const RID &rid) {
        Key deleteKey = convertToKey(attribute, key);
        //  **Step 1: Traverse Down to the Correct Leaf Node**

        void *rootPointerData = malloc(PAGE_SIZE);
        if (!rootPointerData) return -1;
        if (ixFileHandle.readPage(0, rootPointerData) != 0) {
            free(rootPointerData);
            return -1;
        }
        memcpy(&ixFileHandle.rootPage, rootPointerData, sizeof(int));
        free(rootPointerData);
        int currentPage = ixFileHandle.rootPage;

        BTreePage node;
        while (true) {
            if (ixFileHandle.readPage(currentPage, node.data.data()) != 0) return -1;

            PageMetadata meta = node.getMetadata();
            if (meta.isLeaf) break;

            // **Step 1: Check If It Should Go to the Leftmost Child**
            int nextPage;
            Key firstKey;
            node.readKey(0, firstKey);

            if (deleteKey < firstKey) {
                nextPage = node.getLeftmostChildPointerRID().pageNum;  // Go to leftmost child
            } else {
                // **Step 2: Default to Rightmost Child**
                nextPage = node.getChildPointer(meta.slotNum - 1); // Default to rightmost child

                for (int i = 0; i < meta.slotNum; i++) {
                    Key entryKey;
                    node.readKey(i, entryKey);

                    if (deleteKey < entryKey) {
                        nextPage = node.getChildPointer(i - 1); // **Move to left child of entryKey**
                        break;
                    }
                    if (deleteKey == entryKey) {
                        nextPage = node.getChildPointer(i);
                        break;
                    }
                }
            }

            currentPage = nextPage;  // Move to next node
        }

        // Step 2: Delete the Key (Lazy Deletion)
        PageMetadata leafMeta = node.getMetadata();
        bool keyFound = false;

        for (int i = 0; i < leafMeta.slotNum; i++) {
            Key existingKey;
            std::vector<RID> rids;
            node.readEntry(i, existingKey, rids);

            if (existingKey == deleteKey) {
                keyFound = true;

                // **Step 4: Remove the Matching RID**
                auto it = std::find_if(rids.begin(), rids.end(), [&](const RID &entry) {
                    return entry.pageNum == rid.pageNum && entry.slotNum == rid.slotNum;
                });

                if (it != rids.end()) {
                    node.removeRIDFromEntry(i, rid);

                    // **Step 6: Write the updated page back**
                    ixFileHandle.writePage(currentPage, node.data.data());
                    return 0;  // Success
                }
            }
        }

        return keyFound ? -1 : -1; // If key was found but RID not matched, return failure
    }

    RC IndexManager::scan(IXFileHandle &ixFileHandle,
                          const Attribute &attribute,
                          const void *lowKey,
                          const void *highKey,
                          bool lowKeyInclusive,
                          bool highKeyInclusive,
                          IX_ScanIterator &ix_ScanIterator) {
        ix_ScanIterator.ixfileHandle = &ixFileHandle;
        ix_ScanIterator.attribute = attribute;
        ix_ScanIterator.lowKey = (lowKey != nullptr) ? malloc(PAGE_SIZE) : nullptr;
        ix_ScanIterator.highKey = (highKey != nullptr) ? malloc(PAGE_SIZE) : nullptr;

        if (lowKey != nullptr) {
            memcpy(ix_ScanIterator.lowKey, lowKey, PAGE_SIZE);
        }
        if (highKey != nullptr) {
            memcpy(ix_ScanIterator.highKey, highKey, PAGE_SIZE);
        }
        ix_ScanIterator.lowKeyInclusive = lowKeyInclusive;
        ix_ScanIterator.highKeyInclusive = highKeyInclusive;
        ix_ScanIterator.currentRIDIndex = 0;
        ix_ScanIterator.currentSlot = 0;

        // **Step 1: Read the Root Pointer Page (Page 0)**
        void *rootPointerData = malloc(PAGE_SIZE);
        if (!rootPointerData) return -1;

        if (ixFileHandle.readPage(0, rootPointerData) != 0) {
            free(rootPointerData);
            return -1;
        }

        memcpy(&ixFileHandle.rootPage, rootPointerData, sizeof(int)); // Extract root page number
        free(rootPointerData);

        if (ixFileHandle.rootPage == -1) return IX_EOF; // Empty tree

        int currentPage = ixFileHandle.rootPage;
        BTreePage node;

        while (true) {
            if (ixFileHandle.readPage(currentPage, node.data.data()) != 0) {
                return -1; // Failed to read page
            }

            PageMetadata meta = node.getMetadata();

            if (meta.isLeaf) break; // Stop when we reach a leaf node

            // **Step 2: Traverse Internal Nodes to Find the First Matching Key**
            int nextPage = node.getLeftmostChildPointerRID().pageNum; // Default to leftmost child

            if (lowKey != nullptr) {
                Key scanLowKey = convertToKey(attribute, lowKey);

                Key firstKey;
                node.readKey(0, firstKey);

                if (scanLowKey < firstKey) {
                    nextPage = node.getLeftmostChildPointerRID().pageNum; // Go to leftmost child
                } else {
                    // **Step 3: Default to Rightmost Child**
                    nextPage = node.getChildPointer(meta.slotNum - 1); // Default to rightmost child

                    for (int i = 0; i < meta.slotNum; i++) {
                        Key entryKey;
                        node.readKey(i, entryKey);

                        if (scanLowKey < entryKey) {
                            nextPage = node.getChildPointer(i - 1); // Move to left child of entryKey
                            break;
                        }
                        if (scanLowKey == entryKey) {
                            nextPage = node.getChildPointer(i);
                            break;
                        }
                    }
                }
            }

            currentPage = nextPage;
        }

        // **Step 4: Initialize the Scan Iterator with the Found Leaf Node**
        ix_ScanIterator.currentPage = currentPage;
        if (ixFileHandle.readPage(currentPage, ix_ScanIterator.currentNode.data.data()) != 0) {
            return -1;
        }

        return 0; // Scan initialized successfully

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

    RC IndexManager::printBTreeHelper(IXFileHandle &ixFileHandle, int pageNum, const Attribute &attribute,
                                  std::ostringstream &jsonOut) const {
        if (pageNum == -1) return 0;

        void *pageData = malloc(PAGE_SIZE);
        if (!pageData) return -1;

        if (ixFileHandle.readPage(pageNum, pageData) != 0) {
            free(pageData);
            return -1;
        }

        BTreePage node;
        memcpy(node.data.data(), pageData, PAGE_SIZE);
        PageMetadata metadata = node.getMetadata();

        jsonOut << "\"keys\":[";

        for (int i = 0; i < metadata.slotNum; ++i) {
            if (i > 0) jsonOut << ",";

            Key key;
            node.readKey(i, key);

            std::ostringstream keyStream;
            if (key.type == TYPE_INT) {
                keyStream << *reinterpret_cast<const int *>(key.data.data());
            } else if (key.type == TYPE_REAL) {
                keyStream << *reinterpret_cast<const float *>(key.data.data());
            } else if (key.type == TYPE_VARCHAR) {
                keyStream << std::string(key.data.begin(), key.data.end());
            }

            if (metadata.isLeaf) {
                jsonOut << "\"" << keyStream.str() << ":[";

                std::vector<RID> rids;
                node.readEntry(i, key, rids);

                for (size_t j = 0; j < rids.size(); ++j) {
                    if (j > 0) jsonOut << ",";
                    jsonOut << "(" << rids[j].pageNum << "," << rids[j].slotNum << ")";
                }
                jsonOut << "]\"";
            } else {
                jsonOut << "\"" << keyStream.str() << "\"";
            }
        }

        jsonOut << "]";

        // **Log `nextLeaf` in `std::cout` (but NOT in JSON)**
        if (metadata.isLeaf) {
            std::cout << "[DEBUG] Leaf Page: " << pageNum
                      << " | nextLeaf: " << metadata.nextLeaf
                      << " | Key Count: " << metadata.keyCount << std::endl;
        }

        // **Handle Internal Node Child Pointers**
        if (!metadata.isLeaf) {
            jsonOut << ",\"children\":[";

            // **Read Leftmost Child Pointer**
            int leftmostChild;
            memcpy(&leftmostChild, node.data.data(), sizeof(int));

            jsonOut << "{";
            printBTreeHelper(ixFileHandle, leftmostChild, attribute, jsonOut);
            jsonOut << "}";

            // **Iterate Through Keys and Their Right Child Pointers**
            for (int i = 0; i < metadata.slotNum; ++i) {
                int rightChild;
                rightChild = node.getChildPointer(i); // Get right child

                jsonOut << ",{";
                printBTreeHelper(ixFileHandle, rightChild, attribute, jsonOut);
                jsonOut << "}";
            }

            jsonOut << "]";
        }

        free(pageData);
        return 0;
    }


    IX_ScanIterator::~IX_ScanIterator() {
    }

    RC IX_ScanIterator::getNextEntry(RID &rid, void *key) {
        if (currentPage == -1) return IX_EOF; // No valid page

        PageMetadata meta = currentNode.getMetadata();

        // **Step 1: Scan current page**
        while (true) {
            std::cout << "[DEBUG] Scanning Page: " << currentPage
                  << " | Slot: " << currentSlot
                  << " | Total Slots: " << meta.slotNum << std::endl;

            // **Step 1: Scan the Current Page**
            while (currentSlot < meta.slotNum) {
                Key entryKey;
                currentNode.readEntry(currentSlot, entryKey, currentRIDs);

                // Debug: Print the current key being checked
                std::cout << "[DEBUG] Checking Key: " << entryKey.toString()
                          << " | Current RIDs: " << currentRIDs.size() << std::endl;

                // **Step 2: Handle Five Possible Cases**
                bool withinRange = false;

                if (lowKey == nullptr && highKey == nullptr) {
                    // **Case 1: No Boundaries - Scan Everything**
                    withinRange = true;
                } else if (lowKey != nullptr && highKey == nullptr) {
                    // **Case 2: Scan from LowKey (Inclusive or Exclusive)**
                    Key scanLowKey = convertToKey(attribute, lowKey);
                    withinRange = (lowKeyInclusive) ? (scanLowKey <= entryKey) : (scanLowKey < entryKey);
                } else if (lowKey == nullptr && highKey != nullptr) {
                    // **Case 3: Scan Up To HighKey (Inclusive or Exclusive)**
                    Key scanHighKey = convertToKey(attribute, highKey);
                    withinRange = (highKeyInclusive) ? (entryKey <= scanHighKey) : (entryKey < scanHighKey);
                } else {
                    // **Case 4 & 5: Scan Between LowKey and HighKey**
                    Key scanLowKey = convertToKey(attribute, lowKey);
                    Key scanHighKey = convertToKey(attribute, highKey);

                    if (lowKeyInclusive && highKeyInclusive) {
                        withinRange = (scanLowKey <= entryKey && entryKey <= scanHighKey);
                    } else if (lowKeyInclusive && !highKeyInclusive) {
                        withinRange = (scanLowKey <= entryKey && entryKey < scanHighKey);
                    } else if (!lowKeyInclusive && highKeyInclusive) {
                        withinRange = (scanLowKey < entryKey && entryKey <= scanHighKey);
                    } else {
                        withinRange = (scanLowKey < entryKey && entryKey < scanHighKey);
                    }
                }

                if (withinRange) {
                    // Debugging
                    std::cout << "[DEBUG] Key Matched: " << entryKey.toString()
                              << " | RID Returned: " << currentRIDs[currentRIDIndex].pageNum
                              << "," << currentRIDs[currentRIDIndex].slotNum << std::endl;

                    // **Copy Key to Output Buffer**
                    memcpy(key, entryKey.data.data(), entryKey.data.size());

                    // **Return the Next Available RID**
                    rid = currentRIDs[currentRIDIndex++];
                    if (currentRIDIndex < currentRIDs.size()) {
                        return 0;  // More RIDs available for this key
                    }

                    // **Move to Next Key**
                    currentRIDIndex = 0;
                    ++currentSlot;
                    return 0;
                }

                // **Move to Next Key**
                ++currentSlot;
            }
            // **Step 2: Move to the Next Leaf Node**
            if (meta.nextLeaf == -1) {
                std::cout << "[DEBUG] End of Scan. No more leaves to scan.\n";
                return IX_EOF; // End of scan
            }

            std::cout << "[DEBUG] Moving to Next Leaf: " << meta.nextLeaf << std::endl;
            if (ixfileHandle->readPage(meta.nextLeaf, currentNode.data.data()) != 0) {
                return -1;
            }

            meta = currentNode.getMetadata();
            currentPage = meta.nextLeaf;
            currentSlot = 0;
            currentRIDIndex = 0;
        }
    }

    RC IX_ScanIterator::close() {
        ixfileHandle = nullptr;
        currentPage = -1;
        currentSlot = 0;
        currentRIDs.clear();
        currentRIDIndex = 0;
        return 0;
    }

    IXFileHandle::IXFileHandle() {
        rootPage = -1;
    };

    IXFileHandle::~IXFileHandle() = default;

    RC IXFileHandle::collectCounterValues(unsigned &readPageCount, unsigned &writePageCount, unsigned &appendPageCount) {
        return FileHandle::collectCounterValues(readPageCount, writePageCount, appendPageCount);
    }

} // namespace PeterDB