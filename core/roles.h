#pragma once
#include <string>
#include <vector>
namespace gw {
struct Line {
    std::string text, style, role;
};
std::string trim(std::string s);
int chars(const std::string &s);
bool validRole(const std::string &s);
void classify(std::vector<Line> &lines);
}
