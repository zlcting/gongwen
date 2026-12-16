#pragma once
#include <string>
#include <vector>
namespace gw {
struct Line {
    std::string text, style, role;
    bool centered=false;
    std::size_t inlineEnd=0; // byte offset after removing typed indent
    int leadingIndent=0; // hundredths of a character already supplied by spaces
};
std::size_t leadingSpaces(const std::string &s);
int leadingIndent(const std::string &s);
std::string trim(std::string s);
int chars(const std::string &s);
std::string heading(const std::string &s);
std::size_t headingEnd(const std::string &text, std::size_t formatChange);
bool validRole(const std::string &s);
void classify(std::vector<Line> &lines);
}
