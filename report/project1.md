## Project 1 Report


### 1. Basic information
 - Team #:
 - Github Repo Link: https://github.com/weichiy/cs222-winter25-weichiy
 - Student 1 UCI NetID: weichiy
 - Student 1 Name:Jay Yen
 - Student 2 UCI NetID (if applicable):
 - Student 2 Name (if applicable):


### 2. Internal Record Format
- Show your record format design.
  The record format design uses the following layout in serialized form:
  - Null-Indicator: A series of bits to indicate whether each field in the record is null or not.
  - Data Fields: Actual data for each non-null field in the record. The storage format for each field depends on its type:
  - For TypeInt and TypeReal: 4 bytes per field.
  - For TypeVarChar: 4 bytes for the string length (as an unsigned integer) followed by the actual string content.


- Describe how you store a null field. 
  - Null fields are represented using a Null-Indicator. This is a compact bit array at the beginning of the record:

    Each bit corresponds to a field in the record.
    1 in the bit indicates that the corresponding field is null.
    0 in the bit indicates that the field is not null.


- Describe how you store a VarChar field. 
  - Type VarChar fields are stored using:
    - 4 bytes to represent the length of the string. The actual string data immediately follows the length.


- Describe how your record design satisfies O(1) field access.
  - The record design ensures O(1) access to any field due to its predictable structure:
    - The Null-Indicator allows determining whether a field is null in constant time by checking the specific bit in the null-indicator. 
    - The data for each field is stored contiguously, and field offsets can be precomputed as described above.


### 3. Page Format
- Show your page format design. 
  - The page contains records stored from the start of the page, while the slot directory grows backward from the end of the page.
  Metadata for free space and the number of slots is stored at the very end of the page.


- Explain your slot directory design if applicable.
  - The slot directory stores 8-byte entries for each record: 4 bytes for the record's end position and 4 bytes for its length.
  It grows backward, and metadata (slot count and free space) is stored at the very end of each page.
  - It goes backward like this: FreeSpace -> SlotNum -> Slot entry1 -> Slot entry2 ...


### 4. Page Management
- Show your algorithm of finding next available-space page when inserting a record.
  1. Start by iterating through all pages in the file. 
  2. Read the free space metadata stored at the end of each page. 
  3. If a page has enough free space for the new record (including the slot entry), select that page. 
  4. If no page has enough space, create and append a new page, initializing its free space and slot count metadata.


- How many hidden pages are utilized in your design? 
  - Only one hidden page are utilized for the counters of FileHandle class.


- Show your hidden page(s) format design if applicable
  - The hidden page stores metadata for the file:
    4 Counters (16 bytes total):
    Total reads, writes, appends, and the total number of pages.


### 5. Implementation Detail
- Other implementation details goes here. 
  - When a record is inserted, its end position and length are added as a new slot entry at the end of the page.
  The free space and slot count are updated accordingly in the metadata at the end of the page.
  Before inserting a record, I verify if the current page has enough free space for both the record and its slot entry.
  If not, a new page is appended, and the record is stored on the newly appended page.


### 6. Member contribution (for team of two)
- Explain how you distribute the workload in team.
  


### 7. Other (optional)
- Freely use this section to tell us about things that are related to the project 1, but not related to the other sections (optional)



- Feedback on the project to help improve the project. (optional)