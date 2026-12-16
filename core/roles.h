#pragma once
#include <string>
#include <vector>
namespace gw {
struct Line {
    std::string text, style, role;
    bool centered=false;
    int leadingIndent=0; // hundredths of a character already supplied by spaces
};
std::size_t leadingSpaces(const std::string &s);
int leadingIndent(const std::string &s);
std::string trim(std::string s);
int chars(const std::string &s);
bool validRole(const std::string &s);
void classify(std::vector<Line> &lines);
}
