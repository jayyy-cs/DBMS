## Project 4 Report


### 1. Basic information
- Team #:
- Github Repo Link:https://github.com/weichiy/cs222-winter25-weichiy/tree/main
- Student 1 UCI NetID: weichiy
- Student 1 Name: Jay Yen
- Student 2 UCI NetID (if applicable):
- Student 2 Name (if applicable):


### 2. Catalog information about Index
- Show your catalog information about an index (tables, columns).
In my implementation, I maintain catalog information about indexes in a dedicated Indexes table. This catalog stores metadata about each index, including:

Table Name: The name of the table that the index belongs to.
Column Name: The attribute on which the index is built.
Index File Name: The physical file that stores the index.


### 3. Filter
- Describe how your filter works (especially, how you check the condition.)
The Filter operator scans each tuple from the input and checks whether it satisfies the given condition. Here's how it works:

1.Extract the attribute specified in the condition from the tuple.
2.Compare the attribute's value against the given condition's right-hand side (rhsValue) using the specified comparison operator (EQ_OP, LT_OP, GE_OP, etc.).
3.If the condition matches, the tuple is returned. Otherwise, it's skipped.
4.The filter continues scanning until all tuples are processed.

### 4. Project
- Describe how your project works.
The Project operator selects only the required attributes from each tuple and removes the rest.

1.Retrieve the tuple from the input.
2.Extract only the attributes specified in the projection list.
3.Build a new tuple containing just these attributes.
4.Return the reduced tuple with unnecessary columns removed.


### 5. Block Nested Loop Join
- Describe how your block nested loop join works (especially, how you manage the given buffers.)

1.Load multiple pages of the left table (outer relation) into memory (up to numPages * PAGE_SIZE).
2.Build an in-memory hash table using a key from the left tuples.
3.Scan the right table (inner relation) and look up matches in the hash table.
4.If a match is found, merge the tuples and return them.
5.When all right tuples are scanned, load the next block of left tuples and repeat the process.
Managing Buffers:
  I allocate numPages pages for storing left tuples.
  A separate in-memory hash table (std::unordered_map<Key, std::vector<Value>>) is used to store the left tuples efficiently.
  The right table is scanned multiple times, once for each block of left tuples.


### 6. Index Nested Loop Join
- Describe how your index nested loop join works.
1.Read each tuple from the left table (outer relation).
2.Extract the join key from the left tuple.
3.Use an index scan on the right table (inner relation) to quickly find matching tuples.
4.If matches exist, merge them and return.
5.Repeat for all left tuples.


### 7. Grace Hash Join (If you have implemented this feature)
- Describe how your grace hash join works (especially, in-memory structure).



### 8. Aggregation
- Describe how your basic aggregation works.
  The basic aggregation operator computes aggregate functions (MIN, MAX, SUM, AVG, COUNT) over a single attribute from an input iterator.

How it Works:
  1.Iterate through all tuples in the input iterator.
  2.Extract the attribute being aggregated.
  3.Update the aggregate values:
    3.1 MIN: Track the smallest value. 
    3.2 MAX: Track the largest value.
    3.3 SUM: Add up all values.
    3.4 AVG: Compute SUM / COUNT at the end.
    3.5 COUNT: Simply count the number of records.
  4.Return a single tuple with the final result.

- Describe how your group-based aggregation works. (If you have implemented this feature)
How it Works:
  1.Scan all tuples from the input iterator.
  2.Extract the group-by attribute and use it as a key in a hash table.
  3.For each group, update the aggregate values:
    3.1 MIN: Track the smallest value in the group.
    3.2 MAX: Track the largest value in the group.
    3.3 SUM: Add up all values for the group.
    3.4 AVG: Compute SUM / COUNT when retrieving results.
    3.5 COUNT: Count the number of records in each group.
  4.Iterate over the hash table and return results one by one.
  5.Each output tuple contains the group-by attribute value and the computed aggregate result.


### 9. Implementation Detail
- Have you added your own module or source file (.cc or .h)?
  Clearly list the changes on files and CMakeLists.txt, if any.
No, I did not add any new .cc or .h files. All implementations were done by modifying the existing files.


- Other implementation details:
Ensured correctness in attribute extraction:
    Fixed issues in Project and Aggregate to extract the correct attributes.
Optimized Index Nested Loop Join (INLJoin):
  Ensured efficient use of IndexScan for lookups.
Improved null handling across all operators.


### 10. Member contribution (for team of two)
- Explain how you distribute the workload in team.



### 11. Other (optional)
- Freely use this section to tell us about things that are related to the project 4, but not related to the other sections (optional)



- Feedback on the project to help improve the project. (optional)