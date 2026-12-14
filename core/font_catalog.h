#pragma once
#include <string>
#include <vector>

namespace gw::fonts {
using Names = std::vector<std::wstring>;
// Return Windows font family names, not the display filename or PostScript name.
Names families(const std::vector<unsigned char>& data);
bool sameFamily(const std::wstring& a, const std::wstring& b);
std::wstring substitute(const std::wstring& name);
inline constexpr const char* slots[] = {
    "title","body","heading1","heading2","heading3","heading4",
    "mark","signer_name","latin","page_number"
};
}
