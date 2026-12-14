#pragma once
#include "font_catalog.h"
#include <windows.h>
#include <string>
#include <vector>

namespace fontui {
using std::wstring;
struct Row {
    wstring face, replacement, file;
    bool available=false, temporary=false;
};
struct Catalog {
    std::vector<Row> rows;
    unsigned skipped=0;
    wstring hint;
};
wstring defaultDirectory();
wstring chooseDirectory(HWND owner, const wstring& current);
Catalog inspect(const gw::fonts::Names& requested);
void scan(Catalog& catalog, const wstring& directory);
wstring loadTemporary(HWND owner, const Catalog& catalog);
bool unloadTemporary();
bool hasTemporary();
HANDLE launchInstall(HWND owner, const Catalog& catalog);
int install(int argc, wchar_t** argv);
}
