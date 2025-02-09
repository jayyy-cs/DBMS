## Project 2 Report


### 1. Basic information
 - Team #:
 - Github Repo Link: https://github.com/weichiy/cs222-winter25-weichiy
 - Student 1 UCI NetID: weichiy
 - Student 1 Name: Jay Yen
 - Student 2 UCI NetID (if applicable):
 - Student 2 Name (if applicable):

### 2. Meta-data
- Show your meta-data design (Tables and Columns table) and information about each column.
Tables
  (1, "Tables", "Tables")
  (2, "Columns", "Columns")
Columns
  (1, "table-id", TypeInt, 4 , 1)
  (1, "table-name", TypeVarChar, 50, 2)
  (1, "file-name", TypeVarChar, 50, 3)
  (2, "table-id", TypeInt, 4, 1)
  (2, "column-name",  TypeVarChar, 50, 2)
  (2, "column-type", TypeInt, 4, 3)
  (2, "column-length", TypeInt, 4, 4)
  (2, "column-position", TypeInt, 4, 5)


### 3. Internal Record Format (in case you have changed from P1, please re-enter here)
- Show your record format design.
It is the same as P1 start with nullIndicator and follow by actual data:
  | Null Indicator | Field 1 | Field 2 | ... | Field N |



- Describe how you store a null field.
 A null field is not stored in the actual data section.
  Only the null indicator is updated


- Describe how you store a VarChar field.
  First, store the length (4 bytes, unsigned int).
  Then, store the actual characters.


- Describe how your record design satisfies O(1) field access.
  Fixed-length fields (int, float) can be directly accessed using precomputed offsets.
  For variable-length fields (VarChar), access is linear but optimized:
  Since null-indicator size is constant (ceil(numFields / 8)), we can always locate where the actual data starts.
  By scanning only non-null fields, we efficiently locate the position of any requested field.


### 4. Page Format (in case you have changed from P1, please re-enter here)
- Show your page format design.
  | Data Region | Free Space | Slot Directory | 4 bytes SlotNum | 4 bytes FreeSpace |


- Explain your slot directory design if applicable.
it is 8 bytes for each slot entry:
  | Record End Offset (4 bytes) | Record Size (4 bytes) |


### 5. Page Management (in case you have changed from P1, please re-enter here)
- How many hidden pages are utilized in your design?
one page is utilize in my design.


- Show your hidden page(s) format design if applicable
  he hidden page stores metadata for the file:
  4 Counters (16 bytes total):
  Total reads, writes, appends, and the total number of pages.


### 6. Describe the following operation logic.
- Delete a record
  1. Locate the record in the page using the slot directory.
  2. Shift records left to reclaim space:
     - If there are other records after the deleted one, move them left to fill the gap.
     - Update slot entries for all affected records whose offsets were shifted.
  3. Mark the slot as empty:
     - Set the slot's record offset and size to 0.
     - This slot can be reused for future inserts.
  4. Update metadata:
     - Increase the free space available on the page.


- Update a record
  1. Check if the new record size fits in the current space:
     - Case 1: The new record is smaller → Shift records left to reclaim space.
     - Case 2: The new record is larger but still fits in the page → Shift records right to make room.
     - Case 3: The new record does not fit in the page → Migrate it to a new page:
          * Insert the record in a new page.
          * Replace the old record with a tombstone (storing the new page number & slot number).
          * Update the slot directory to indicate the record is a tombstone.
  2. Update metadata:
     - Adjust free space.
     - Maintain integrity of the slot directory.


- Scan on normal records
  1. Iterate through the pages and check each slot.
  2. For each valid slot:
      Read the record.
      Apply any filtering conditions (if a scan condition exists).
      Return the record if it matches the query.


- Scan on deleted records
 1. Check the slot directory:
     If a slot’s offset and size are 0, the record is deleted.
     Skip this record.
 2. Continue scanning the next slot.


- Scan on updated records
 1. Check if the record is a tombstone:
    If the record size in slot directory is the tombstone marker = 0xFFFFFFFF, it is a tombstone (migrated record).
    Read the stored new page and slot number. (I stored this in the tombstone with 8 bytes, and make sure insert record is at least 8 bytes too)
    Follow the tombstone to read the actual record from the new location.
 2. Continue scanning:
    If the record is normal, return it.
    If the record was migrated, follow the pointer and return the updated record. 


### 7. Implementation Detail
- Other implementation details goes here.
I use recursive call to handle the tombstone situation in deleteRecord and readRecord. When I get the rid. I go into the slot entry of that rid.
If its recordSize portion is tombstone marker = 0xFFFFFFFF, I retrieve the tombstone's position(store in the other half of slot entry).
Goes into the tombstone and get the new RID.pageNum and RID.slotNum that is stored.
Then, I recursively call the function again with the new RID.


### 8. Member contribution (for team of two)
- Explain how you distribute the workload in team.



### 9. Other (optional)
- Freely use this section to tell us about things that are related to the project 1, but not related to the other sections (optional)



- Feedback on the project to help improve the project. (optional)