#include "src/include/qe.h"
#include <cstring>
#include <iostream>
#include <ostream>
#include <cmath>
#include <unordered_map>

namespace PeterDB {
    Filter::Filter(Iterator *input, const Condition &condition) {
        this->input = input;
        this->condition = condition;
    }

    Filter::~Filter() {

    }

    RC Filter::getNextTuple(void *data) {
        std::vector<Attribute> attrs;
        input->getAttributes(attrs);
        char attrValue[PAGE_SIZE]; // Buffer to store extracted attribute value

        while (input->getNextTuple(data) != QE_EOF) { // Keep fetching tuples
            if (extractAttribute(data, attrs, condition.lhsAttr, attrValue) != 0) {
                continue; // Skip tuple if attribute not found
            }

            if (evaluateCondition(attrValue, condition.rhsValue.type)) {
                return 0; // Found a match, return the tuple
            }
        }
        return QE_EOF;
    }

    RC Filter::getAttributes(std::vector<Attribute> &attrs) const {
        attrs.clear();
        input->getAttributes(attrs);
        return 0;
    }

    int Filter::extractAttribute(const void *data, const std::vector<Attribute> &attrs,
                             const std::string &attrName, void *attrValue) {
        int offset = 1; // Null indicator offset

        for (const auto &attr : attrs) {
            if (attr.name == attrName) {
                if (attr.type == TypeInt) {
                    memcpy(attrValue, (char *)data + offset, sizeof(int));
                } else if (attr.type == TypeReal) {
                    memcpy(attrValue, (char *)data + offset, sizeof(float));
                } else { // TypeVarChar
                    unsigned varCharLen;
                    memcpy(&varCharLen, (char *)data + offset, sizeof(unsigned));
                    std::string strValue((char *)data + offset + sizeof(unsigned), varCharLen);
                    memcpy(attrValue, (char *)data + offset, sizeof(unsigned) + varCharLen);
                }
                return 0; // Successfully extracted attribute
            }

            // Move offset to next attribute
            if (attr.type == TypeInt || attr.type == TypeReal) {
                offset += sizeof(int);
            } else { // TypeVarChar
                unsigned varCharLen;
                memcpy(&varCharLen, (char *)data + offset, sizeof(unsigned));
                offset += sizeof(unsigned) + varCharLen;
            }
        }

        return -1; // Attribute not found
    }

    bool Filter::evaluateCondition(const void *attrValue, AttrType type) {
        if (condition.op == NO_OP) return true; // No condition applied

        int intAttr, intComp;
        float realAttr, realComp;
        unsigned varCharLen;
        std::string strAttr, strComp;

        if (type == TypeInt) {
            memcpy(&intAttr, attrValue, sizeof(int));
            memcpy(&intComp, condition.rhsValue.data, sizeof(int));
            if (condition.op == EQ_OP) return intAttr == intComp;
            if (condition.op == LT_OP) return intAttr < intComp;
            if (condition.op == LE_OP) return intAttr <= intComp;
            if (condition.op == GT_OP) return intAttr > intComp;
            if (condition.op == GE_OP) return intAttr >= intComp;
            if (condition.op == NE_OP) return intAttr != intComp;
        } else if (type == TypeReal) {
            memcpy(&realAttr, attrValue, sizeof(float));
            memcpy(&realComp, condition.rhsValue.data, sizeof(float));
            if (condition.op == EQ_OP) return realAttr == realComp;
            if (condition.op == LT_OP) return realAttr < realComp;
            if (condition.op == LE_OP) return realAttr <= realComp;
            if (condition.op == GT_OP) return realAttr > realComp;
            if (condition.op == GE_OP) return realAttr >= realComp;
            if (condition.op == NE_OP) return realAttr != realComp;
        } else { // TypeVarChar
            memcpy(&varCharLen, attrValue, sizeof(unsigned));
            strAttr.assign((char *)attrValue + sizeof(unsigned), varCharLen);

            memcpy(&varCharLen, condition.rhsValue.data, sizeof(unsigned));
            strComp.assign((char *)condition.rhsValue.data + sizeof(unsigned), varCharLen);

            if (condition.op == EQ_OP) return strAttr == strComp;
            if (condition.op == LT_OP) return strAttr < strComp;
            if (condition.op == LE_OP) return strAttr <= strComp;
            if (condition.op == GT_OP) return strAttr > strComp;
            if (condition.op == GE_OP) return strAttr >= strComp;
            if (condition.op == NE_OP) return strAttr != strComp;
        }

    }

    Project::Project(Iterator *input, const std::vector<std::string> &attrNames)
    : input(input), projectedAttrNames(attrNames){
        input->getAttributes(fullAttrs);

        for (const std::string &projAttr : attrNames) {
            for (const Attribute &attr : fullAttrs) {
                if (attr.name == projAttr) {
                    projectedAttrs.push_back(attr);
                    break;
                }
            }
        }
    }

    Project::~Project() {

    }

    RC Project::getNextTuple(void *data) {
         char inputTuple[PAGE_SIZE];

        // Get next tuple from the input iterator
        if (input->getNextTuple(inputTuple) == QE_EOF) {
            return QE_EOF;
        }

        // **Null Indicator Handling**
        int fullNullIndicatorSize = ceil((float) fullAttrs.size() / 8);
        int projNullIndicatorSize = ceil((float) projectedAttrs.size() / 8);

        char *inputNullIndicator = (char *)inputTuple;
        char *outputNullIndicator = (char *)data;
        memset(outputNullIndicator, 0, projNullIndicatorSize);

        int inputOffset = fullNullIndicatorSize;
        int outputOffset = projNullIndicatorSize;

        // **Compute offsets dynamically**
        std::unordered_map<std::string, int> attributeOffsets;

        // **Step 1: Compute the offset of each attribute in the full schema**
        for (size_t fullIdx = 0; fullIdx < fullAttrs.size(); fullIdx++) {
            attributeOffsets[fullAttrs[fullIdx].name] = inputOffset; // Store offset

            if (fullAttrs[fullIdx].type == TypeInt || fullAttrs[fullIdx].type == TypeReal) {
                inputOffset += sizeof(int);
            } else { // TypeVarChar
                int varCharLen;
                memcpy(&varCharLen, (char *)inputTuple + inputOffset, sizeof(int));
                inputOffset += sizeof(int) + varCharLen;
            }
        }

        // **Step 2: Extract the correct attributes using the precomputed offsets**
        for (size_t projIdx = 0; projIdx < projectedAttrs.size(); projIdx++) {
            const Attribute &projAttr = projectedAttrs[projIdx];

            // Check if the attribute is in the schema
            if (attributeOffsets.find(projAttr.name) == attributeOffsets.end()) {
                continue;
            }

            int attrOffset = attributeOffsets[projAttr.name]; // Get correct offset

            // Check for NULL indicator
            bool isNull = inputNullIndicator[projIdx / 8] & (1 << (7 - (projIdx % 8)));
            if (isNull) {
                outputNullIndicator[projIdx / 8] |= (1 << (7 - (projIdx % 8)));
                continue;
            }

            // **Extract and Copy the Attribute**
            if (projAttr.type == TypeInt) {
                int intValue;
                memcpy(&intValue, (char *)inputTuple + attrOffset, sizeof(int));

                memcpy((char *)data + outputOffset, &intValue, sizeof(int));
                outputOffset += sizeof(int);
            }
            else if (projAttr.type == TypeReal) {
                float realValue;
                memcpy(&realValue, (char *)inputTuple + attrOffset, sizeof(float));;

                memcpy((char *)data + outputOffset, &realValue, sizeof(float));
                outputOffset += sizeof(float);
            }
            else { // TypeVarChar
                int varcharLength;
                memcpy(&varcharLength, (char *)inputTuple + attrOffset, sizeof(int));
                std::string varCharValue((char *)inputTuple + attrOffset + sizeof(int), varcharLength);

                memcpy((char *)data + outputOffset, (char *)inputTuple + attrOffset, sizeof(int) + varcharLength);
                outputOffset += sizeof(int) + varcharLength;
            }
        }

        return 0;
    }

    RC Project::getAttributes(std::vector<Attribute> &attrs) const {
        attrs = projectedAttrs;
        return 0;
    }

    BNLJoin::BNLJoin(Iterator *leftIn, TableScan *rightIn, const Condition &condition, const unsigned int numPages)
        : leftIn(leftIn), rightIn(rightIn), condition(condition), numPages(numPages), totalMemoryUsed(0) {
        leftIn->getAttributes(leftAttrs);
        rightIn->getAttributes(rightAttrs);

        // Concatenate left and right attributes for output schema
        joinedAttrs = leftAttrs;
        joinedAttrs.insert(joinedAttrs.end(), rightAttrs.begin(), rightAttrs.end());
        // Identify the join attributes in both relations
        leftAttrIndex = -1;
        rightAttrIndex = -1;

        for (size_t i = 0; i < leftAttrs.size(); i++) {
            if (leftAttrs[i].name == condition.lhsAttr) {
                leftAttrIndex = i;
                leftAttrType = leftAttrs[i].type;
                break;
            }
        }

        for (size_t i = 0; i < rightAttrs.size(); i++) {
            if (rightAttrs[i].name == condition.rhsAttr) {
                rightAttrIndex = i;
                rightAttrType = rightAttrs[i].type;
                break;
            }
        }

        if (leftAttrIndex == -1 || rightAttrIndex == -1) {
            std::cerr << "[BNLJoin ERROR] Join attribute not found in either table schema!" << std::endl;
        }

        // Load the first block of the left table into memory
        loadLeftBlock();

    }

    BNLJoin::~BNLJoin() {

    }

    RC BNLJoin::getNextTuple(void *data) {
        while (rightIn->getNextTuple(rightTuple) != QE_EOF) {
            void *rightKey = extractAttribute(rightTuple, rightAttrs, rightAttrIndex, rightAttrType);
            std::string rightKeyStr((char *)rightKey, sizeof(int)); // Adjust for type

            if (leftBlock.find(rightKeyStr) != leftBlock.end()) {
                for (auto &leftTupleData : leftBlock[rightKeyStr]) {
                    mergeTuples(leftTupleData.data(), rightTuple, data);
                    return 0; // Found a match
                }
            }
        }

        // End of right table, reset and load the next left block
        loadLeftBlock();

        // If no more left tuples, join is complete
        if (leftBlock.empty()) {
            return QE_EOF;
        }

        return getNextTuple(data); // Recursive call to continue join
    }

    RC BNLJoin::getAttributes(std::vector<Attribute> &attrs) const {
        attrs = joinedAttrs;
        return 0;
    }

    void BNLJoin::loadLeftBlock() {
        leftBlock.clear();
        totalMemoryUsed = 0;

        char tuple[PAGE_SIZE];

        while (leftIn->getNextTuple(tuple) != QE_EOF) {
            void *key = extractAttribute(tuple, leftAttrs, leftAttrIndex, leftAttrType);

            std::vector<char> tupleData((char *)tuple, (char *)tuple + PAGE_SIZE);
            std::string keyStr((char *)key, sizeof(int)); // Adjust for type

            leftBlock[keyStr].push_back(tupleData);
            totalMemoryUsed += PAGE_SIZE;

            // Stop loading if memory limit is reached
            if (totalMemoryUsed >= numPages * PAGE_SIZE) {
                break;
            }
        }

        // Reset right table for the next pass
        rightIn->setIterator();
    }

    void *BNLJoin::extractAttribute(const void *tuple, const std::vector<Attribute> &attrs, int attrIndex, AttrType type) {
        int offset = ceil((float)attrs.size() / 8);  // Skip null indicator

        for (int i = 0; i < attrIndex; i++) {
            if (attrs[i].type == TypeInt || attrs[i].type == TypeReal) {
                offset += sizeof(int);
            } else {
                int varcharLen;
                memcpy(&varcharLen, (char *)tuple + offset, sizeof(int));
                offset += sizeof(int) + varcharLen;
            }
        }

        return (void *)((char *)tuple + offset);
    }

    void BNLJoin::mergeTuples(const void *leftTuple, const void *rightTuple, void *outputTuple) {
        int leftNullIndicatorSize = ceil((float)leftAttrs.size() / 8);
        int rightNullIndicatorSize = ceil((float)rightAttrs.size() / 8);
        int outputNullIndicatorSize = ceil((float)(leftAttrs.size() + rightAttrs.size()) / 8);

        char *outputData = (char *)outputTuple;
        memset(outputData, 0, outputNullIndicatorSize);

        int leftOffset = leftNullIndicatorSize;
        int rightOffset = rightNullIndicatorSize;
        int outputOffset = outputNullIndicatorSize;

        memcpy(outputData, leftTuple, leftNullIndicatorSize);
        memcpy(outputData + leftNullIndicatorSize, rightTuple, rightNullIndicatorSize);

        for (const auto &attr : leftAttrs) {
            if (attr.type == TypeInt || attr.type == TypeReal) {
                memcpy(outputData + outputOffset, (char *)leftTuple + leftOffset, sizeof(int));
                outputOffset += sizeof(int);
                leftOffset += sizeof(int);
            } else {
                int varcharLen;
                memcpy(&varcharLen, (char *)leftTuple + leftOffset, sizeof(int));
                memcpy(outputData + outputOffset, (char *)leftTuple + leftOffset, sizeof(int) + varcharLen);
                outputOffset += sizeof(int) + varcharLen;
                leftOffset += sizeof(int) + varcharLen;
            }
        }

        for (const auto &attr : rightAttrs) {
            if (attr.type == TypeInt || attr.type == TypeReal) {
                memcpy(outputData + outputOffset, (char *)rightTuple + rightOffset, sizeof(int));
                outputOffset += sizeof(int);
                rightOffset += sizeof(int);
            } else {
                int varcharLen;
                memcpy(&varcharLen, (char *)rightTuple + rightOffset, sizeof(int));
                memcpy(outputData + outputOffset, (char *)rightTuple + rightOffset, sizeof(int) + varcharLen);
                outputOffset += sizeof(int) + varcharLen;
                rightOffset += sizeof(int) + varcharLen;
            }
        }
    }

    INLJoin::INLJoin(Iterator *leftIn, IndexScan *rightIn, const Condition &condition)
        :leftIn(leftIn), rightIn(rightIn), condition(condition), currentLeftTupleValid(false){

        // **Step 1: Retrieve attribute schemas**
        leftIn->getAttributes(leftAttrs);
        rightIn->getAttributes(rightAttrs);

        // **Step 2: Construct output schema (concatenation of left and right attributes)**
        joinedAttrs = leftAttrs;
        joinedAttrs.insert(joinedAttrs.end(), rightAttrs.begin(), rightAttrs.end());

        // **Step 3: Locate the join attribute in both tables**
        leftKeyOffset = -1;
        rightKeyOffset = -1;

        for (size_t i = 0; i < leftAttrs.size(); i++) {
            if (leftAttrs[i].name == condition.lhsAttr) {
                leftKeyOffset = i;
                leftKeyType = leftAttrs[i].type;
                break;
            }
        }

        for (size_t i = 0; i < rightAttrs.size(); i++) {
            if (rightAttrs[i].name == condition.rhsAttr) {
                rightKeyOffset = i;
                rightKeyType = rightAttrs[i].type;
                break;
            }
        }

        if (leftKeyOffset == -1 || rightKeyOffset == -1) {
            std::cerr << "[INLJoin ERROR] Join attribute not found in table schemas!" << std::endl;
        }

    }

    INLJoin::~INLJoin() {

    }

    RC INLJoin::getNextTuple(void *data) {
        while (true) {
            // **Step 1: Get new left tuple if necessary**
            if (!currentLeftTupleValid) {
                if (leftIn->getNextTuple(leftTuple) == QE_EOF) {
                    return QE_EOF; // No more tuples
                }

                void *leftKey = extractAttribute(leftTuple, leftAttrs, leftKeyOffset, leftKeyType);
                if (!leftKey) continue; // Skip NULL keys

                // **Step 2: Set the right index scan to find matches**
                rightIn->setIterator(leftKey, leftKey, true, true);
                currentLeftTupleValid = true;
            }

            // **Step 3: Fetch matching right tuples**
            if (rightIn->getNextTuple(rightTuple) == QE_EOF) {
                currentLeftTupleValid = false; // Reset left tuple after all right matches are exhausted
                continue;
            }

            // **Step 4: Merge and return joined tuple**
            mergeTuples(leftTuple, rightTuple, data);
            return 0;
        }
    }

    RC INLJoin::getAttributes(std::vector<Attribute> &attrs) const {
        attrs = joinedAttrs;
        return 0;
    }

    void *INLJoin::extractAttribute(const void *tuple, const std::vector<Attribute> &attrs, int attrIndex, AttrType type) {
        int offset = ceil((float)attrs.size() / 8);  // Skip null indicator

        for (int i = 0; i < attrIndex; i++) {
            if (attrs[i].type == TypeInt || attrs[i].type == TypeReal) {
                offset += sizeof(int);
            } else {
                int varcharLen;
                memcpy(&varcharLen, (char *)tuple + offset, sizeof(int));
                offset += sizeof(int) + varcharLen;
            }
        }

        return (char *)tuple + offset;
    }

    void INLJoin::mergeTuples(const void *leftTuple, const void *rightTuple, void *outputTuple) {
        int leftNullIndicatorSize = ceil((float)leftAttrs.size() / 8);
        int rightNullIndicatorSize = ceil((float)rightAttrs.size() / 8);
        int outputNullIndicatorSize = ceil((float)(leftAttrs.size() + rightAttrs.size()) / 8);

        char *outputData = (char *)outputTuple;
        memset(outputData, 0, outputNullIndicatorSize);

        int leftOffset = leftNullIndicatorSize;
        int rightOffset = rightNullIndicatorSize;
        int outputOffset = outputNullIndicatorSize;

        memcpy(outputData, leftTuple, leftNullIndicatorSize);
        memcpy(outputData + leftNullIndicatorSize, rightTuple, rightNullIndicatorSize);

        for (const auto &attr : leftAttrs) {
            if (attr.type == TypeInt || attr.type == TypeReal) {
                memcpy(outputData + outputOffset, (char *)leftTuple + leftOffset, sizeof(int));
                outputOffset += sizeof(int);
                leftOffset += sizeof(int);
            } else {
                int varcharLen;
                memcpy(&varcharLen, (char *)leftTuple + leftOffset, sizeof(int));
                memcpy(outputData + outputOffset, (char *)leftTuple + leftOffset, sizeof(int) + varcharLen);
                outputOffset += sizeof(int) + varcharLen;
                leftOffset += sizeof(int) + varcharLen;
            }
        }

        for (const auto &attr : rightAttrs) {
            if (attr.type == TypeInt || attr.type == TypeReal) {
                memcpy(outputData + outputOffset, (char *)rightTuple + rightOffset, sizeof(int));
                outputOffset += sizeof(int);
                rightOffset += sizeof(int);
            } else {
                int varcharLen;
                memcpy(&varcharLen, (char *)rightTuple + rightOffset, sizeof(int));
                memcpy(outputData + outputOffset, (char *)rightTuple + rightOffset, sizeof(int) + varcharLen);
                outputOffset += sizeof(int) + varcharLen;
                rightOffset += sizeof(int) + varcharLen;
            }
        }
    }

    GHJoin::GHJoin(Iterator *leftIn, Iterator *rightIn, const Condition &condition, const unsigned int numPartitions) {

    }

    GHJoin::~GHJoin() {

    }

    RC GHJoin::getNextTuple(void *data) {
        return -1;
    }

    RC GHJoin::getAttributes(std::vector<Attribute> &attrs) const {
        return -1;
    }

    Aggregate::Aggregate(Iterator *input, const Attribute &aggAttr, AggregateOp op)
    : input(input), aggAttr(aggAttr), op(op), computed(false), result(0) {}

    Aggregate::Aggregate(Iterator *input, const Attribute &aggAttr, const Attribute &groupAttr, AggregateOp op)
        :input(input), aggAttr(aggAttr), groupAttr(groupAttr), op(op), computed(false), isGroupBy(true)
    {
        // Initialize the group-based hash table
        char tuple[PAGE_SIZE];

        // Read all input tuples and aggregate into the hash table
        while (input->getNextTuple(tuple) != QE_EOF) {
            std::string groupKey;
            float aggValue;

            if (!extractGroupValue(tuple, groupAttr, groupKey)) {
                continue; // Skip if failed to extract the group value
            }

            if (!extractAggValue(tuple, aggAttr, aggValue)) {
                continue; // Skip if failed to extract the aggregate value
            }

            // Update aggregation in the hash table
            if (groupHashTable.find(groupKey) == groupHashTable.end()) {
                // Initialize the group entry
                if (op == COUNT) {
                    groupHashTable[groupKey] = {1, 1}; // {sum, count}
                } else {
                    groupHashTable[groupKey] = {aggValue, 1}; // {sum, count}
                }
            } else {
                auto &entry = groupHashTable[groupKey];

                switch (op) {
                    case MAX:
                        entry.first = std::max(entry.first, aggValue);
                    break;
                    case MIN:
                        entry.first = std::min(entry.first, aggValue);
                    break;
                    case SUM:
                        entry.first += aggValue;
                    break;
                    case AVG:
                        entry.first += aggValue;
                    entry.second += 1; // Count
                    break;
                    case COUNT:
                        entry.second += 1;
                    break;
                }
            }
        }

        // Initialize iterator over hash table
        groupIterator = groupHashTable.begin();

    }

    Aggregate::~Aggregate() {

    }

    RC Aggregate::getNextTuple(void *data) {
        if (!isGroupBy) {
            if (computed) {
                return QE_EOF;
            }

            char tuple[PAGE_SIZE];
            int count = 0;
            float sum = 0;
            float maxVal = std::numeric_limits<float>::lowest();
            float minVal = std::numeric_limits<float>::max();

            std::vector<Attribute> fullAttrs;
            input->getAttributes(fullAttrs);
            // Determine the correct offset for `aggAttr`
            int offset = ceil((float) fullAttrs.size() / 8);  // Start after null indicator
            int attrOffset = -1;

            for (const Attribute &attr : fullAttrs) {
                if (attr.name == aggAttr.name) {
                    attrOffset = offset;
                    break;
                }
                // Move offset based on attribute type
                if (attr.type == TypeInt || attr.type == TypeReal) {
                    offset += sizeof(int);
                } else {  // TypeVarChar
                    int varCharLength;
                    memcpy(&varCharLength, (char *)tuple + offset, sizeof(int));
                    offset += sizeof(int) + varCharLength;
                }
            }

            if (attrOffset == -1) {
                std::cerr << "[Aggregate ERROR] Attribute not found in tuple schema: " << aggAttr.name << std::endl;
                return -1; // Attribute not found
            }

            // Scan through all tuples to compute aggregation
            while (input->getNextTuple(tuple) != QE_EOF) {
                void *attrValue = (char *)tuple + attrOffset; // Extract the correct attribute

                if (aggAttr.type == TypeInt) {
                    int value;
                    memcpy(&value, attrValue, sizeof(int));
                    float convertedValue = (float)value;

                    switch (op) {
                        case MAX: maxVal = std::max(maxVal, convertedValue); break;
                        case MIN: minVal = std::min(minVal, convertedValue); break;
                        case SUM:
                        case AVG: sum += convertedValue; break;
                        case COUNT: break;
                    }
                } else if (aggAttr.type == TypeReal) {
                    float value;
                    memcpy(&value, attrValue, sizeof(float));

                    switch (op) {
                        case MAX: maxVal = std::max(maxVal, value); break;
                        case MIN: minVal = std::min(minVal, value); break;
                        case SUM:
                        case AVG: sum += value; break;
                        case COUNT: break;
                    }
                }

                count++;
            }

            // Compute final aggregate result
            switch (op) {
                case MAX: result = maxVal; break;
                case MIN: result = minVal; break;
                case SUM: result = sum; break;
                case AVG: result = (count > 0) ? sum / count : 0; break;
                case COUNT: result = (float)count; break;
            }

            // Return single tuple with the computed result
            char *nullIndicator = (char *)data;
            memset(nullIndicator, 0, 1);
            memcpy(data + 1, &result, sizeof(float));

            computed = true;
            return 0;
        }

        // **Group-Based Hash Aggregation Logic**
        if (groupIterator == groupHashTable.end()) return QE_EOF;

        char *nullIndicator = (char *)data;
        memset(nullIndicator, 0, ceil((float)(1 + 1) / 8));

        int offset = ceil((float)(1 + 1) / 8);

        if (groupAttr.type == TypeInt) {
            int groupInt = std::stoi(groupIterator->first);
            memcpy((char *)data + offset, &groupInt, sizeof(int));
            offset += sizeof(int);
        } else if (groupAttr.type == TypeReal) {
            float groupReal = std::stof(groupIterator->first);
            memcpy((char *)data + offset, &groupReal, sizeof(float));
            offset += sizeof(float);
        } else {
            int length = groupIterator->first.length();
            memcpy((char *)data + offset, &length, sizeof(int));
            offset += sizeof(int);
            memcpy((char *)data + offset, groupIterator->first.c_str(), length);
            offset += length;
        }

        float result;
        if (op == AVG) {
            result = groupIterator->second.first / groupIterator->second.second;
        } else if (op == COUNT) {
            result = (float)groupIterator->second.second;
        } else {
            result = groupIterator->second.first;
        }

        memcpy((char *)data + offset, &result, sizeof(float));

        ++groupIterator;

        return 0;
    }

    RC Aggregate::getAttributes(std::vector<Attribute> &attrs) const {
        attrs.clear();

        if (isGroupBy) {
            attrs.push_back(groupAttr);
        }

        Attribute outputAttr;
        outputAttr.name = "";

        switch (op) {
            case MAX: outputAttr.name += "MAX"; break;
            case MIN: outputAttr.name += "MIN"; break;
            case SUM: outputAttr.name += "SUM"; break;
            case AVG: outputAttr.name += "AVG"; break;
            case COUNT: outputAttr.name += "COUNT"; break;
        }

        outputAttr.name += "(" + aggAttr.name + ")";

        if (op == COUNT) {
            outputAttr.type = TypeInt;
        } else {
            outputAttr.type = TypeReal;
        }
        outputAttr.length = 4;
        attrs.push_back(outputAttr);

        return 0;
    }

    bool Aggregate::extractGroupValue(const void *tuple, const Attribute &groupAttr, std::string &groupKey) {
        int offset = ceil((float)(1) / 8); // Skip null indicator
        if (groupAttr.type == TypeInt) {
            int intVal;
            memcpy(&intVal, (char *)tuple + offset, sizeof(int));
            groupKey = std::to_string(intVal);
            return true;
        } else if (groupAttr.type == TypeReal) {
            float realVal;
            memcpy(&realVal, (char *)tuple + offset, sizeof(float));
            groupKey = std::to_string(realVal);
            return true;
        } else {
            int varcharLen;
            memcpy(&varcharLen, (char *)tuple + offset, sizeof(int));
            char varcharData[varcharLen];
            memcpy(varcharData, (char *)tuple + offset + sizeof(int), varcharLen);
            groupKey = std::string(varcharData, varcharLen);
            return true;
        }
        return false;
    }

    bool Aggregate::extractAggValue(const void *tuple, const Attribute &aggAttr, float &aggValue) {
        int offset = ceil((float)(1) / 8); // Skip null indicator
        if (aggAttr.type == TypeInt) {
            int intVal;
            memcpy(&intVal, (char *)tuple + offset, sizeof(int));
            aggValue = (float)intVal;
            return true;
        } else if (aggAttr.type == TypeReal) {
            float realVal;
            memcpy(&realVal, (char *)tuple + offset, sizeof(float));
            aggValue = realVal;
            return true;
        }
        return false;
    }
} // namespace PeterDB
