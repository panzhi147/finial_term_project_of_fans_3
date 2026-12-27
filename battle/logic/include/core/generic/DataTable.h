#pragma once

#include "json/document.h"
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace spire {

/**
 * @brief Extensible JSON deserialization traits for primitive, enum, and container types.
 */
template <typename T, typename Enable = void>
struct JsonTraits;

template <>
struct JsonTraits<int> {
    static bool read(const rapidjson::Value& v, int& out) {
        if (v.IsInt()) { out = v.GetInt(); return true; }
        return false;
    }
};

template <>
struct JsonTraits<float> {
    static bool read(const rapidjson::Value& v, float& out) {
        if (v.IsNumber()) { out = static_cast<float>(v.GetDouble()); return true; }
        return false;
    }
};

template <>
struct JsonTraits<double> {
    static bool read(const rapidjson::Value& v, double& out) {
        if (v.IsNumber()) { out = v.GetDouble(); return true; }
        return false;
    }
};

template <>
struct JsonTraits<bool> {
    static bool read(const rapidjson::Value& v, bool& out) {
        if (v.IsBool()) { out = v.GetBool(); return true; }
        return false;
    }
};

template <>
struct JsonTraits<std::string> {
    static bool read(const rapidjson::Value& v, std::string& out) {
        if (v.IsString()) { out.assign(v.GetString(), v.GetStringLength()); return true; }
        return false;
    }
};

template <typename Elem>
struct JsonTraits<std::vector<Elem>> {
    static bool read(const rapidjson::Value& v, std::vector<Elem>& out) {
        if (!v.IsArray()) return false;
        out.clear();
        out.reserve(v.Size());
        for (const auto& item : v.GetArray()) {
            Elem parsed{};
            if (!JsonTraits<Elem>::read(item, parsed)) {
                return false;
            }
            out.push_back(std::move(parsed));
        }
        return true;
    }
};

/**
 * @brief Declarative member-pointer binding connecting JSON keys to C++ struct fields.
 */
template <typename Record>
struct FieldDescriptor {
    const char* jsonKey = nullptr;
    bool required = false;
    std::function<bool(const rapidjson::Value&, Record&)> reader;
};

template <typename Record, typename MemberT>
FieldDescriptor<Record> makeField(const char* key, MemberT Record::* memberPtr, bool required = false) {
    return FieldDescriptor<Record>{
        key,
        required,
        [memberPtr](const rapidjson::Value& obj, Record& rec) -> bool {
            MemberT tmp{};
            if (!JsonTraits<MemberT>::read(obj, tmp)) {
                return false;
            }
            rec.*memberPtr = std::move(tmp);
            return true;
        }
    };
}

template <typename Record, typename EnumT, typename ParserFn>
FieldDescriptor<Record> makeEnumField(const char* key,
                                      EnumT Record::* memberPtr,
                                      ParserFn parser,
                                      bool required = false) {
    return FieldDescriptor<Record>{
        key,
        required,
        [memberPtr, parser = std::move(parser)](const rapidjson::Value& obj, Record& rec) -> bool {
            if (!obj.IsString()) return false;
            std::string s(obj.GetString(), obj.GetStringLength());
            EnumT val{};
            if (!parser(s, val)) return false;
            rec.*memberPtr = val;
            return true;
        }
    };
}

/**
 * @brief Generic keyed data table parsed from JSON array via FieldDescriptor schema.
 */
template <typename Key, typename Record>
class GenericTable {
public:
    using KeySelector = std::function<Key(const Record&)>;

    explicit GenericTable(KeySelector keySelector, std::vector<FieldDescriptor<Record>> schema)
        : keySelector_(std::move(keySelector)), schema_(std::move(schema)) {}

    bool loadFromJsonValue(const rapidjson::Value& doc, bool upsertMode = false, std::string* outError = nullptr) {
        if (!doc.IsArray()) {
            if (outError) *outError = "JSON root must be a valid array";
            return false;
        }
        if (!upsertMode) {
            records_.clear();
            indexByKey_.clear();
        }
        for (rapidjson::SizeType i = 0; i < doc.Size(); ++i) {
            const auto& row = doc[i];
            if (!row.IsObject()) {
                if (outError) *outError = "JSON row is not an object";
                return false;
            }
            Record rec{};
            for (const auto& field : schema_) {
                auto it = row.FindMember(field.jsonKey);
                if (it == row.MemberEnd()) {
                    if (field.required) {
                        if (outError) *outError = std::string("Missing required field: ") + field.jsonKey;
                        return false;
                    }
                    continue;
                }
                if (!field.reader(it->value, rec)) {
                    if (outError) *outError = std::string("Invalid value for field: ") + field.jsonKey;
                    return false;
                }
            }
            if (upsertMode) {
                upsert(std::move(rec));
            } else {
                Key key = keySelector_(rec);
                if (indexByKey_.count(key)) {
                    if (outError) *outError = "Duplicate definition id: " + key;
                    return false;
                }
                indexByKey_[key] = records_.size();
                records_.push_back(std::move(rec));
            }
        }
        return true;
    }

    bool loadFromJsonString(const std::string& jsonText, std::string* outError = nullptr) {
        rapidjson::Document doc;
        doc.Parse(jsonText.c_str());
        if (doc.HasParseError() || !doc.IsArray()) {
            if (outError) *outError = "JSON root must be a valid array";
            return false;
        }
        return loadFromJsonValue(doc, false, outError);
    }

    bool loadFromFile(const std::string& filePath, std::string* outError = nullptr) {
        std::ifstream ifs(filePath, std::ios::binary);
        if (!ifs) {
            if (outError) *outError = "Cannot open JSON file: " + filePath;
            return false;
        }
        std::ostringstream ss;
        ss << ifs.rdbuf();
        return loadFromJsonString(ss.str(), outError);
    }

    const Record* find(const Key& key) const {
        auto it = indexByKey_.find(key);
        if (it == indexByKey_.end()) return nullptr;
        return &records_[it->second];
    }

    void upsert(Record rec) {
        Key key = keySelector_(rec);
        auto it = indexByKey_.find(key);
        if (it != indexByKey_.end()) {
            records_[it->second] = std::move(rec);
        } else {
            indexByKey_[key] = records_.size();
            records_.push_back(std::move(rec));
        }
    }

    const std::vector<Record>& all() const noexcept { return records_; }
    std::size_t size() const noexcept { return records_.size(); }

private:
    KeySelector keySelector_;
    std::vector<FieldDescriptor<Record>> schema_;
    std::vector<Record> records_;
    std::unordered_map<Key, std::size_t> indexByKey_;
};

} // namespace spire
