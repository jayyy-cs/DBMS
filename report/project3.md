## Project 3 Report


### 1. Basic information
 - Team #:
 - Github Repo Link:https://github.com/weichiy/cs222-winter25-weichiy
 - Student 1 UCI NetID: weichiy
 - Student 1 Name: Jay Yen
 - Student 2 UCI NetID (if applicable):
 - Student 2 Name (if applicable):


### 2. Meta-data page in an index file
- Show your meta-data page of an index design if you have any. 
My meta data is store on each page at the very end of each page.
 PageMetadata {
  bool isLeaf;             // 1 byte
  int16_t keyCount;        // 2 bytes
  int16_t parentPage;      // 2 bytes
  int16_t nextLeaf;        // 2 bytes
  uint16_t freeSpaceOffset;// 2 bytes
  uint16_t freeSpace;      // 2 bytes
  uint16_t slotNum;        // 2 bytes
  // Total: 13 bytes
  };


### 3. Index Entry Format
- Show your index entry design (structure). 

  - entries on internal nodes:
   key 1 | child pointer 1 -> key and it right hand child will form an entry
  - entries on leaf nodes:
  key1| RID List for key1 -> key and its rid list will form an entry


### 4. Page Format
- Show your internal-page (non-leaf node) design.

| left most child pointer| key 1 | child pointer 1 | key 2 | child pointer 2| ...

- Show your leaf-page (leaf node) design.
  |key1| RID List for key1 | key2| RID list for key2 | ...


### 5. Describe the following operation logic.
- Split
Break the node into two i called it old node and new node. 
update the pointer of each node and the keys will be cut in half.
The promoted key should be on the right child.


- Rotation (if applicable)



- Merge/non-lazy deletion (if applicable)



- Duplicate key span in a page
Before insert i check if the key is in the tree. If so I add the rid to the key's rid list instead of adding new entry.
Also it checkes if the rid lists cause node overflow if it does i split the page base on the keys (will not split in between
rid list)


- Duplicate key span multiple pages (if applicable)



### 6. Implementation Detail
- Have you added your own module or source file (.cc or .h)? 
  Clearly list the changes on files and CMakeLists.txt, if any.
I add my own struct class for the page design. 


- Other implementation details:
I have a struct for key (handle all three types and the comparison operator) 
struct for slot entry.
struct for pageMetaData
and a struct for BTreePage where basically every thing come together.


### 7. Member contribution (for team of two)
- Explain how you distribute the workload in team.
I work on this solo.


### 8. Other (optional)
- Freely use this section to tell us about things that are related to the project 3, but not related to the other sections (optional)



- Feedback on the project to help improve the project. (optional)
