## Debugger and Valgrind Report

### 1. Basic information
 - Team #:
 - Github Repo Link:https://github.com/weichiy/cs222-winter25-weichiy
 - Student 1 UCI NetID: weichiy
 - Student 1 Name: Jay Yen
 - Student 2 UCI NetID (if applicable):
 - Student 2 Name (if applicable):


### 2. Using a Debugger
- Describe how you use a debugger (gdb, or lldb, or CLion debugger) to debug your code and show screenshots. 
For example, using breakpoints, step in/step out/step over, evaluate expressions, etc. 
  - I did not use a debugger.

### 3. Using Valgrind
- Describe how you use Valgrind to detect memory leaks and other problems in your code and show screenshot of the Valgrind report.
- I use valgrind to check over each testcase and analyze the valgrind output. In this project there are just reachable memory, which I believe
is from the test case.
  ![Valgrind result for pfm](pfmValgrind.png)
  ![Valgrind result for rbfm](rbfmValgrind.png)
  ![Valgrind result for rm](rmValgrind.png)