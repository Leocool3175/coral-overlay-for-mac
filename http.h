#pragma once
#include <string>

namespace Http {
    bool Get(const std::string& url, std::string& body, size_t maxBytes);
    std::string Sha1Hex(const std::string& data);
}
