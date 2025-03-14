#include "src/include/qe.h"
#include <cstring>
#include <iostream>
#include <ostream>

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
                    std::cout << "[DEBUG] Extracted INT " << *(int*)attrValue << " for attribute: " << attr.name << std::endl;
                } else if (attr.type == TypeReal) {
                    memcpy(attrValue, (char *)data + offset, sizeof(float));
                    std::cout << "[DEBUG] Extracted REAL " << *(float*)attrValue << " for attribute: " << attr.name << std::endl;
                } else { // TypeVarChar
                    unsigned varCharLen;
                    memcpy(&varCharLen, (char *)data + offset, sizeof(unsigned));
                    std::string strValue((char *)data + offset + sizeof(unsigned), varCharLen);
                    std::cout << "[DEBUG] Extracted VARCHAR " << strValue << " for attribute: " << attr.name << std::endl;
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

        std::cerr << "[ERROR] Attribute " << attrName << " not found in tuple!" << std::endl;
        return -1; // Attribute not found
    }

    bool Filter::evaluateCondition(const void *attrValue, AttrType type) {
        if (condition.op == NO_OP) return true; // No condition applied

        int intAttr, intComp;
        float realAttr, realComp;
        unsigned varCharLen;
        std::string strAttr, strComp;
        bool result = false;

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

    Project::Project(Iterator *input, const std::vector<std::string> &attrNames) {

    }

    Project::~Project() {

    }

    RC Project::getNextTuple(void *data) {
        return -1;
    }

    RC Project::getAttributes(std::vector<Attribute> &attrs) const {
        return -1;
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
