#include "src/include/qe.h"
#include <cstring>
#include <iostream>
#include <ostream>
#include <cmath>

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
                    std::cout << "[DEBUG] Extracted REAL " << *(float*)attrValue << " for attribute: " << attr.name << std::endl;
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
            std::cout << "[DEBUG] Comparing INT " << intAttr << " with " << intComp << std::endl;
            if (condition.op == EQ_OP) return intAttr == intComp;
            if (condition.op == LT_OP) return intAttr < intComp;
            if (condition.op == LE_OP) return intAttr <= intComp;
            if (condition.op == GT_OP) return intAttr > intComp;
            if (condition.op == GE_OP) return intAttr >= intComp;
            if (condition.op == NE_OP) return intAttr != intComp;
        } else if (type == TypeReal) {
            memcpy(&realAttr, attrValue, sizeof(float));
            memcpy(&realComp, condition.rhsValue.data, sizeof(float));
            std::cout << "[DEBUG] Comparing REAL " << realAttr << " with " << realComp << std::endl;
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

        //DEBUG
        std::cerr << "[Project DEBUG] Full schema attributes:\n";
        for (const auto &attr : fullAttrs) {
            std::cerr << " - " << attr.name << "\n";
        }
        //DEBUG END

        std::cerr << "[Project DEBUG] Projected attributes:\n";
        for (const std::string &projAttr : attrNames) {
            bool found = false;
            for (const Attribute &attr : fullAttrs) {
                if (attr.name == projAttr) {
                    projectedAttrs.push_back(attr);
                    std::cerr << " - " << attr.name << " (Added)\n";
                    found = true;
                    break;
                }
            }
            if (!found) {
                std::cerr << " - ERROR: Attribute '" << projAttr << "' not found in schema!\n";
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
        std::cerr << "[Project DEBUG] Returning projected attributes:\n";
        for (const auto &attr : projectedAttrs) {
            std::cerr << " - " << attr.name << "\n";
        }
        return 0;
    }

    BNLJoin::BNLJoin(Iterator *leftIn, TableScan *rightIn, const Condition &condition, const unsigned int numPages) {

    }

    BNLJoin::~BNLJoin() {

    }

    RC BNLJoin::getNextTuple(void *data) {
        return -1;
    }

    RC BNLJoin::getAttributes(std::vector<Attribute> &attrs) const {
        return -1;
    }

    INLJoin::INLJoin(Iterator *leftIn, IndexScan *rightIn, const Condition &condition) {

    }

    INLJoin::~INLJoin() {

    }

    RC INLJoin::getNextTuple(void *data) {
        return -1;
    }

    RC INLJoin::getAttributes(std::vector<Attribute> &attrs) const {
        return -1;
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

    Aggregate::Aggregate(Iterator *input, const Attribute &aggAttr, AggregateOp op) {

    }

    Aggregate::Aggregate(Iterator *input, const Attribute &aggAttr, const Attribute &groupAttr, AggregateOp op) {

    }

    Aggregate::~Aggregate() {

    }

    RC Aggregate::getNextTuple(void *data) {
        return -1;
    }

    RC Aggregate::getAttributes(std::vector<Attribute> &attrs) const {
        return -1;
    }
} // namespace PeterDB
