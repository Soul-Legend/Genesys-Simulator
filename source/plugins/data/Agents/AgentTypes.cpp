#include "AgentPersistence.h"

namespace agents {
Values initialValues(const Schema &schema) {
    Values values;
    for (auto &[key, property] : schema)
        values[key] = property.initial;
    return values;
}
Result<bool> validate(const Schema &schema, const Values &values) {
    if (schema.size() != values.size())
        return std::unexpected(Error{"SCHEMA", "", "Unknown or missing property"});
    for (auto &[key, property] : schema) {
        auto it = values.find(key);
        if (key.empty() || it == values.end() || it->second.index() != property.initial.index())
            return std::unexpected(Error{"TYPE", "", key});
        if (auto *n = std::get_if<double>(&it->second); n && !std::isfinite(*n))
            return std::unexpected(Error{"FINITE", "", key});
        if (property.minimum || property.maximum) {
            auto *n = std::get_if<int64_t>(&it->second);
            if (!n || (property.minimum && *n < *property.minimum) ||
                (property.maximum && *n > *property.maximum))
                return std::unexpected(Error{"BOUND", "", key});
        }
    }
    return true;
}
size_t valueBytes(const Values &values) {
    size_t size = 0;
    for (auto &[key, value] : values)
        size += key.size() + encode(value).size();
    return size;
}
std::string encode(const Value &value) {
    return std::visit(
        [](const auto &v) -> std::string {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, std::string>)
                return v;
            else if constexpr (std::is_same_v<T, bool>)
                return v ? "1" : "0";
            else {
                char b[128];
                auto [end, ec] = std::to_chars(b, b + 128, v);
                if (ec != std::errc{})
                    throw std::invalid_argument("Invalid scalar");
                return std::string(b, end);
            }
        },
        value);
}
Value decode(unsigned type, const std::string &text) {
    if (type == 3)
        return text;
    if (type == 2 && (text == "0" || text == "1"))
        return text == "1";
    if (type == 0) {
        int64_t n;
        auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
        if (ec == std::errc{} && end == text.data() + text.size())
            return n;
    }
    if (type == 1) {
        double n;
        auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
        if (ec == std::errc{} && end == text.data() + text.size() && std::isfinite(n))
            return n;
    }
    throw std::invalid_argument("Invalid agent scalar");
}
void saveSchema(PersistenceRecord *f, const Schema &schema) {
    f->saveField("agentVersion", 1u);
    f->saveField("propertyCount", static_cast<unsigned>(schema.size()));
    unsigned i = 0;
    for (auto &[key, p] : schema) {
        auto prefix = "property" + std::to_string(i++) + ".";
        f->saveField(prefix + "key", key);
        f->saveField(prefix + "type", static_cast<unsigned>(p.initial.index()));
        f->saveField(prefix + "value", encode(p.initial));
        f->saveField(prefix + "policy", static_cast<unsigned>(p.policy));
        f->saveField(prefix + "min", p.minimum ? std::to_string(*p.minimum) : std::string(""));
        f->saveField(prefix + "max", p.maximum ? std::to_string(*p.maximum) : std::string(""));
    }
}
Schema loadSchema(PersistenceRecord *f) {
    version(f);
    if (f->find("propertyCount") == f->end())
        throw std::invalid_argument("Missing propertyCount");
    Schema schema;
    auto count = unsignedField(f, "propertyCount", 0);
    if (count > 65536)
        throw std::invalid_argument("Too many properties");
    for (unsigned i = 0; i < count; ++i) {
        auto prefix = "property" + std::to_string(i) + ".";
        for (const auto *field : {"key", "type", "value", "policy", "min", "max"})
            if (f->find(prefix + field) == f->end())
                throw std::invalid_argument("Incomplete property: " + prefix);
        auto key = f->loadField(prefix + "key", std::string(""));
        auto policy = unsignedField(f, prefix + "policy", 0);
        if (policy > 2 || key.empty() || schema.contains(key))
            throw std::invalid_argument("Invalid property");
        Property p{decode(unsignedField(f, prefix + "type", 99),
                          f->loadField(prefix + "value", std::string(""))),
                   static_cast<UpdatePolicy>(policy)};
        auto min = f->loadField(prefix + "min", std::string(""));
        auto max = f->loadField(prefix + "max", std::string(""));
        if (!min.empty())
            p.minimum = std::get<int64_t>(decode(0, min));
        if (!max.empty())
            p.maximum = std::get<int64_t>(decode(0, max));
        schema.emplace(key, p);
    }
    if (!validate(schema, initialValues(schema)))
        throw std::invalid_argument("Invalid initial state");
    return schema;
}
} // namespace agents
