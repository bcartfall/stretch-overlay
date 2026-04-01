// Minimal JSON parser compatible with nlohmann/json API.
// Supports the subset used by StretchOverlay: parse from istream, .value(key, default).
// For full functionality, replace with the official single-header from:
//   https://github.com/nlohmann/json/releases/latest/download/json.hpp
#pragma once
#include <string>
#include <map>
#include <istream>
#include <iterator>
#include <cctype>

namespace nlohmann {

class json
{
public:
    enum class value_t { null_t, object_t, string_t };
    using object_type = std::map<std::string, json>;

    json()                              : m_type(value_t::null_t)   {}
    explicit json(const std::string& s) : m_type(value_t::string_t), m_str(s) {}
    explicit json(const object_type& o) : m_type(value_t::object_t), m_obj(o)  {}

    friend std::istream& operator>>(std::istream& is, json& j)
    {
        std::string src((std::istreambuf_iterator<char>(is)),
                         std::istreambuf_iterator<char>());
        size_t pos = 0;
        j = parseValue(src, pos);
        return is;
    }

    // value(key, std::string default)
    std::string value(const std::string& key, const std::string& def) const
    {
        if (m_type != value_t::object_t) return def;
        auto it = m_obj.find(key);
        if (it == m_obj.end() || it->second.m_type != value_t::string_t) return def;
        return it->second.m_str;
    }

    // value(key, const char* default)  -- avoids ambiguous overload
    std::string value(const std::string& key, const char* def) const
    {
        return value(key, std::string(def ? def : ""));
    }

    bool is_null()   const { return m_type == value_t::null_t;   }
    bool is_string() const { return m_type == value_t::string_t; }
    bool is_object() const { return m_type == value_t::object_t; }

private:
    value_t     m_type;
    std::string m_str;
    object_type m_obj;

    static void skipWs(const std::string& s, size_t& p)
    {
        while (p < s.size() && (unsigned char)s[p] <= ' ') ++p;
    }

    static std::string parseString(const std::string& s, size_t& p)
    {
        ++p; // skip opening "
        std::string r;
        while (p < s.size() && s[p] != '"')
        {
            if (s[p] == '\\') {
                ++p;
                if (p < s.size()) {
                    switch (s[p]) {
                    case '"':  r += '"';  break;
                    case '\\': r += '\\'; break;
                    case 'n':  r += '\n'; break;
                    case 'r':  r += '\r'; break;
                    case 't':  r += '\t'; break;
                    default:   r += s[p]; break;
                    }
                }
            } else r += s[p];
            ++p;
        }
        if (p < s.size()) ++p; // skip closing "
        return r;
    }

    static json parseValue(const std::string& s, size_t& p)
    {
        skipWs(s, p);
        if (p >= s.size()) return json();
        char c = s[p];

        if (c == '"') return json(parseString(s, p));

        if (c == '{') {
            ++p;
            object_type obj;
            skipWs(s, p);
            while (p < s.size() && s[p] != '}') {
                skipWs(s, p);
                if (p < s.size() && s[p] == '"') {
                    std::string key = parseString(s, p);
                    skipWs(s, p);
                    if (p < s.size() && s[p] == ':') ++p;
                    json val = parseValue(s, p);
                    obj[key] = std::move(val);
                }
                skipWs(s, p);
                if (p < s.size() && s[p] == ',') ++p;
                skipWs(s, p);
            }
            if (p < s.size()) ++p;
            return json(obj);
        }

        if (c == '[') {
            int depth = 1; ++p;
            while (p < s.size() && depth > 0) {
                if      (s[p] == '[') ++depth;
                else if (s[p] == ']') --depth;
                else if (s[p] == '"') { parseString(s, p); continue; }
                ++p;
            }
            return json();
        }

        // number / bool / null — skip
        while (p < s.size() && s[p] != ',' && s[p] != '}' && s[p] != ']')
            ++p;
        return json();
    }
};

} // namespace nlohmann
